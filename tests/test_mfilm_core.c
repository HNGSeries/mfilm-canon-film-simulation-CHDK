#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mfilm_config.h"
#include "mfilm_cr2.h"
#include "mfilm_dev_s.h"
#include "mfilm_menu.h"
#include "mfilm_roll.h"

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MKDIR(p) mkdir((p), 0755)
#endif

static int g_pass = 0;
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)

#define RUN_TEST(fn) do { \
    fn(); \
    g_pass++; \
    printf("[PASS] %s\n", #fn); \
} while (0)

#define LEAK_FREE(tr) ((tr).live_bytes == 0 && (tr).alloc_count == (tr).free_count)

static void write_fake_cr2(const char *path) {
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    /* Minimal valid CR2 header: "II*\0" + IFD0 offset + "CR\x02\x00" */
    const unsigned char hdr[16] = {
        'I','I', 42, 0,  16, 0, 0, 0,  'C','R', 2, 0,  0, 0, 0, 0
    };
    CHECK(fwrite(hdr, 1, sizeof(hdr), f) == sizeof(hdr));
    fclose(f);
}

static int file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static void write_text(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    fputs(text, f);
    fclose(f);
}

static int file_is(const char *path, const char *text) {
    char buf[64] = {0};
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    return n == strlen(text) && memcmp(buf, text, n) == 0;
}

static int is_jpeg(const char *path) {
    unsigned char m[2] = { 0, 0 };
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(m, 1, 2, f);
    fclose(f);
    return n == 2 && m[0] == 0xFF && m[1] == 0xD8;
}

/* -------------------------------------------------------------------------
 * Synthetic Bayer source (integer only)
 * ------------------------------------------------------------------------- */

enum { SCENE_GRADIENT = 0, SCENE_RED = 1 };

typedef struct {
    int width;
    int height;
    int black;
    int white;
    int fail_at_row;    /* -1 = never fail */
    int scene;
    mf_cfa_t data_cfa;  /* the layout the samples are really in */
} synth_raw_t;

static const uint8_t LAYOUT[4][2][2] = {
    { { 0, 1 }, { 1, 2 } }, { { 1, 2 }, { 0, 1 } }, { { 1, 0 }, { 2, 1 } }, { { 2, 1 }, { 1, 0 } }
};

static int synth_read_row(void *ctx, int y, uint16_t *row_buf) {
    const synth_raw_t *s = (const synth_raw_t *)ctx;
    if (s->fail_at_row >= 0 && y >= s->fail_at_row) {
        return 0;
    }
    int span = s->white - s->black;
    for (int x = 0; x < s->width; ++x) {
        int ch = LAYOUT[s->data_cfa][y & 1][x & 1];
        int permille;
        if (s->scene == SCENE_RED) {
            permille = (ch == 0) ? 600 : 20;
        } else if (ch == 0) {
            permille = 150 + (650 * x) / s->width;
        } else if (ch == 2) {
            permille = 150 + (650 * y) / s->height;
        } else {
            permille = 200 + (int)(500 - (500LL * x * y) / ((long long)s->width * s->height));
        }
        int v = s->black + (permille * span) / 1000;
        if (v > s->white) v = s->white;
        row_buf[x] = (uint16_t)v;
    }
    return 1;
}

static mf_raw_source_t synth_source(synth_raw_t *s, int bits, mf_cfa_t cfa) {
    mf_raw_source_t src;
    memset(&src, 0, sizeof(src));
    src.width = s->width;
    src.height = s->height;
    src.bits = bits;
    src.black = s->black;
    src.white = s->white;
    src.wb_q12[0] = 7578;   /* 1.85 */
    src.wb_q12[1] = 4096;
    src.wb_q12[2] = 6144;   /* 1.50 */
    src.cfa = cfa;
    src.ctx = s;
    src.read_row = synth_read_row;
    return src;
}

static void request_defaults(mf_dev_request_t *req, const char *cr2, const char *out, const mf_raw_source_t *src) {
    memset(req, 0, sizeof(*req));
    req->cr2_path = cr2;
    req->out_jpg_path = out;
    req->requested_size = MF_SIZE_S;
    req->free_ram_bytes = 1800u * 1024u;
    req->max_block_bytes = 512u * 1024u;
    req->sys_free_bytes = 1800u * 1024u;
    req->free_card_kb = 16384u;
    req->battery_pct = 80;
    req->raw_src = src;
}

typedef struct {
    mf_menu_state_t *menu;
    int last_step;
    int last_pct;
    int entered_saving;
    int cancel_after_pct;
} prog_ctx_t;

static void cb_progress(void *ctx, int step, int pct) {
    prog_ctx_t *p = (prog_ctx_t *)ctx;
    CHECK(step >= p->last_step);
    CHECK(pct >= p->last_pct);
    p->last_step = step;
    p->last_pct = pct;
    if (p->menu) mf_menu_set_progress(p->menu, step, pct);
}

static void cb_saving(void *ctx, int pct) {
    prog_ctx_t *p = (prog_ctx_t *)ctx;
    p->entered_saving = 1;
    if (p->menu) {
        mf_menu_enter_saving(p->menu, pct);
        /* Verify ALL keys are locked during Step 4 Saving (Mina ux-spec.md & Bugy CAM-04) */
        CHECK(mf_menu_key(p->menu, MF_KEY_MENU) == MF_ACT_NONE);
        CHECK(mf_menu_key(p->menu, MF_KEY_SET)  == MF_ACT_NONE);
        CHECK(mf_menu_key(p->menu, MF_KEY_ALT)  == MF_ACT_NONE);
        CHECK(mf_menu_key(p->menu, MF_KEY_UP)   == MF_ACT_NONE);
        CHECK(p->menu->screen == MF_SCR_SAVING);
    }
}

static int cb_cancel(void *ctx) {
    prog_ctx_t *p = (prog_ctx_t *)ctx;
    return (p->cancel_after_pct > 0 && p->last_pct >= p->cancel_after_pct);
}

/* -------------------------------------------------------------------------
 * Synthetic CR2 writer: TIFF + Canon maker note + lossless JPEG (SOF3), so the stream decoder
 * is checked sample for sample without any real RAW file in the repository.
 * ------------------------------------------------------------------------- */

typedef struct {
    const char *model;
    int raw_w, raw_h, bits, clrs, split, psv;
    int crop_l, crop_t, crop_r, crop_b;     /* SensorInfo: right and bottom inclusive */
    int slices[3];
    int wb[4];                              /* ColorData R, G, G, B */
    int smooth;                             /* 1: a gentle picture, 0: wild jumps */
    long truncate;                          /* bytes cut from the end of the file */
} synth_cr2_t;

static int cr2_sample(const synth_cr2_t *c, int y, int x) {
    int black = 1 << (c->bits - 3), white = (1 << c->bits) - 1;
    if (x < c->crop_l || y < c->crop_t) return black;
    if (c->smooth) {
        int ch = LAYOUT[0][y & 1][x & 1];
        int permille = 100 + (ch == 0 ? (500 * x) / c->raw_w : ch == 2 ? (500 * y) / c->raw_h : 300);
        return black + (permille * (white - black)) / 1000;
    }
    unsigned h = (unsigned)(x * x * 7 + y * 131) ^ (unsigned)(x * y * 53);
    return black + (int)(h % (unsigned)(white - black + 1));
}

typedef struct { uint8_t *p; size_t n, cap; } buf_t;

static void b_put(buf_t *b, const void *src, size_t n) {
    if (b->n + n > b->cap) {
        size_t cap = b->cap ? b->cap * 2 : 65536;
        while (cap < b->n + n) cap *= 2;
        b->p = (uint8_t *)realloc(b->p, cap);
        CHECK(b->p != NULL);
        b->cap = cap;
    }
    memcpy(b->p + b->n, src, n);
    b->n += n;
}
static void b_u8(buf_t *b, unsigned v) { uint8_t x = (uint8_t)v; b_put(b, &x, 1); }
static void b_u16(buf_t *b, unsigned v) { b_u8(b, v & 255); b_u8(b, (v >> 8) & 255); }
static void b_be16(buf_t *b, unsigned v) { b_u8(b, (v >> 8) & 255); b_u8(b, v & 255); }
static void b_u32(buf_t *b, uint32_t v) { b_u16(b, v & 0xFFFF); b_u16(b, v >> 16); }
static void b_entry(buf_t *b, unsigned tag, unsigned type, uint32_t count, uint32_t value) {
    b_u16(b, tag); b_u16(b, type); b_u32(b, count); b_u32(b, value);
}

typedef struct { buf_t *b; uint32_t acc; int n; } bits_t;

static void put_bits(bits_t *w, uint32_t code, int len) {
    for (int i = len - 1; i >= 0; --i) {
        w->acc = (w->acc << 1) | ((code >> i) & 1u);
        if (++w->n == 8) {
            b_u8(w->b, w->acc & 255u);
            if ((w->acc & 255u) == 0xFF) b_u8(w->b, 0);
            w->acc = 0;
            w->n = 0;
        }
    }
}

/* Two Huffman tables for SSSS 0..16: flat 5-bit codes, and lengths from 2 to 12 bits */
static const uint8_t HT_COUNTS[2][16] = {
    { 0, 0, 0, 0, 17, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 1, 2, 2, 2, 2, 2, 2, 0, 2, 0, 2, 0, 0, 0, 0 }
};

static void canon_codes(const uint8_t counts[16], uint16_t codes[17], uint8_t lens[17]) {
    unsigned code = 0;
    int sym = 0;
    for (int len = 1; len <= 16; ++len) {
        for (int i = 0; i < counts[len - 1]; ++i, ++sym) {
            codes[sym] = (uint16_t)code++;
            lens[sym] = (uint8_t)len;
        }
        code <<= 1;
    }
}

static int ssss(int v) {
    int a = v < 0 ? -v : v, n = 0;
    while (a) { a >>= 1; n++; }
    return n;
}

static int asr1(int v) { return v >= 0 ? v >> 1 : -((-v + 1) >> 1); }

static void write_synth_cr2(const char *path, const synth_cr2_t *c) {
    buf_t b = { NULL, 0, 0 };
    const uint32_t ifd0 = 16, model_off = ifd0 + 42;
    const uint32_t model_len = (uint32_t)strlen(c->model) + 1;
    const uint32_t exif = (model_off + model_len + 1u) & ~1u;
    const uint32_t mn = exif + 18, si = mn + 30, cd = si + 34, raw_ifd = cd + 160;
    const uint32_t sl = raw_ifd + 42, lj = sl + 6;

    /* header */
    b_put(&b, "II*\0", 4); b_u32(&b, ifd0); b_put(&b, "CR\2\0", 4); b_u32(&b, raw_ifd);
    /* IFD0: Model, Orientation, Exif */
    b_u16(&b, 3);
    b_entry(&b, 0x0110, 2, model_len, model_off);
    b_entry(&b, 0x0112, 3, 1, 1);
    b_entry(&b, 0x8769, 4, 1, exif);
    b_u32(&b, 0);
    b_put(&b, c->model, model_len);
    if (b.n & 1) b_u8(&b, 0);
    /* Exif IFD: MakerNote */
    b_u16(&b, 1);
    b_entry(&b, 0x927C, 7, 30 + 34 + 160, mn);
    b_u32(&b, 0);
    /* Canon maker note: SensorInfo, ColorData (80 values: as-shot WB at index 63) */
    b_u16(&b, 2);
    b_entry(&b, 0x00E0, 3, 17, si);
    b_entry(&b, 0x4001, 3, 80, cd);
    b_u32(&b, 0);
    const unsigned sinfo[17] = { 34, (unsigned)c->raw_w, (unsigned)c->raw_h, 1, 0, (unsigned)c->crop_l,
                                 (unsigned)c->crop_t, (unsigned)c->crop_r, (unsigned)c->crop_b };
    for (int i = 0; i < 17; ++i) b_u16(&b, sinfo[i]);
    for (int i = 0; i < 80; ++i) b_u16(&b, (i >= 63 && i < 67) ? (unsigned)c->wb[i - 63] : 0u);
    /* Raw IFD: strip, length (patched below), cr2_slice */
    CHECK(b.n == raw_ifd);
    b_u16(&b, 3);
    b_entry(&b, 0x0111, 4, 1, lj);
    size_t len_at = b.n + 8;
    b_entry(&b, 0x0117, 4, 1, 0);
    b_entry(&b, 0xC640, 3, 3, sl);
    b_u32(&b, 0);
    for (int i = 0; i < 3; ++i) b_u16(&b, (unsigned)c->slices[i]);
    CHECK(b.n == lj);

    /* Lossless JPEG */
    const int wide = c->raw_w / c->clrs / c->split, high = c->raw_h * c->split;
    b_be16(&b, 0xFFD8);
    b_be16(&b, 0xFFC4); b_be16(&b, 2 + 2 * (1 + 16 + 17));
    for (int t = 0; t < 2; ++t) {
        b_u8(&b, (unsigned)t);
        b_put(&b, HT_COUNTS[t], 16);
        for (int s = 0; s <= 16; ++s) b_u8(&b, (unsigned)s);
    }
    b_be16(&b, 0xFFC3); b_be16(&b, (unsigned)(8 + 3 * c->clrs));
    b_u8(&b, (unsigned)c->bits); b_be16(&b, (unsigned)high); b_be16(&b, (unsigned)wide); b_u8(&b, (unsigned)c->clrs);
    for (int i = 0; i < c->clrs; ++i) { b_u8(&b, (unsigned)i + 1); b_u8(&b, 0x11); b_u8(&b, 0); }
    b_be16(&b, 0xFFDA); b_be16(&b, (unsigned)(6 + 2 * c->clrs)); b_u8(&b, (unsigned)c->clrs);
    for (int i = 0; i < c->clrs; ++i) { b_u8(&b, (unsigned)i + 1); b_u8(&b, (unsigned)((i ? 1 : 0) << 4)); }
    b_u8(&b, (unsigned)c->psv); b_u8(&b, 0); b_u8(&b, 0);

    uint16_t codes[2][17];
    uint8_t lens[2][17];
    canon_codes(HT_COUNTS[0], codes[0], lens[0]);
    canon_codes(HT_COUNTS[1], codes[1], lens[1]);
    bits_t w = { &b, 0, 0 };
    const int rowlen = wide * c->clrs;
    for (int r = 0; r < high; ++r) {
        for (int j = 0; j < wide; ++j) {
            for (int k = 0; k < c->clrs; ++k) {
                long at = (long)r * rowlen + j * c->clrs + k;
#define SAMPLE(i) cr2_sample(c, (int)((i) / c->raw_w), (int)((i) % c->raw_w))
                int x = SAMPLE(at), pred;
                if (j == 0) {
                    pred = r == 0 ? 1 << (c->bits - 1) : SAMPLE(at - rowlen);
                } else if (r == 0 || c->psv == 1) {
                    pred = SAMPLE(at - c->clrs);
                } else {
                    int ra = SAMPLE(at - c->clrs), rb = SAMPLE(at - rowlen), rc = SAMPLE(at - rowlen - c->clrs);
                    switch (c->psv) {
                        case 2: pred = rb; break;
                        case 3: pred = rc; break;
                        case 4: pred = ra + rb - rc; break;
                        case 5: pred = ra + asr1(rb - rc); break;
                        case 6: pred = rb + asr1(ra - rc); break;
                        default: pred = asr1(ra + rb); break;
                    }
                }
#undef SAMPLE
                int diff = x - pred, s = ssss(diff), t = k ? 1 : 0;
                put_bits(&w, codes[t][s], lens[t][s]);
                if (s) put_bits(&w, (uint32_t)(diff < 0 ? diff + (1 << s) - 1 : diff), s);
            }
        }
    }
    if (w.n) put_bits(&w, (1u << (8 - w.n)) - 1u, 8 - w.n);
    b_be16(&b, 0xFFD9);
    uint32_t lj_len = (uint32_t)(b.n - lj);
    memcpy(b.p + len_at, &lj_len, 4);       /* little-endian host (x86 / ARM) */

    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    size_t n = b.n - (size_t)c->truncate;
    CHECK(fwrite(b.p, 1, n, f) == n);
    fclose(f);
    free(b.p);
}

static synth_cr2_t small_cr2(int clrs, int split, int psv, int bits) {
    synth_cr2_t c;
    memset(&c, 0, sizeof(c));
    c.model = "Test Camera";
    c.raw_w = 160; c.raw_h = 100; c.bits = bits; c.clrs = clrs; c.split = split; c.psv = psv;
    c.crop_l = 40; c.crop_t = 20; c.crop_r = 151; c.crop_b = 91;
    c.slices[2] = 160;
    c.wb[0] = 2000; c.wb[1] = 1000; c.wb[2] = 1000; c.wb[3] = 1500;
    return c;
}

/* -------------------------------------------------------------------------
 * Tests
 * ------------------------------------------------------------------------- */

static void test_ram_mode_selection(void) {
    /* G5 X (4 MB EXMEM + 1 MB system heap) -> v0 runs Mode B streaming 720x480 */
    CHECK(mf_dev_pick_mode(5120u * 1024u, 2048u * 1024u, 1024u * 1024u) == MF_DEV_MODE_B_STREAMING_S);
    /* G7 X typical ~1.5 MB free Canon heap, no EXMEM -> Mode B streaming 720x480 */
    CHECK(mf_dev_pick_mode(1536u * 1024u, 512u * 1024u, 1536u * 1024u) == MF_DEV_MODE_B_STREAMING_S);
    /* Exact Mode B boundary: 1024 KB total, 140 KB maxblk, 400 KB sys */
    CHECK(mf_dev_pick_mode(1024u * 1024u, 140u * 1024u, 400u * 1024u) == MF_DEV_MODE_B_STREAMING_S);
    /* Tight camera 850 KB free heap -> Mode C fallback 540x360 */
    CHECK(mf_dev_pick_mode(850u * 1024u, 200u * 1024u, 850u * 1024u) == MF_DEV_MODE_C_FALLBACK_S_LITE);
    /* Fragmented max_block < 140 KB -> falls back to Mode C */
    CHECK(mf_dev_pick_mode(1500u * 1024u, 120u * 1024u, 1500u * 1024u) == MF_DEV_MODE_C_FALLBACK_S_LITE);
    /* System heap below 400 KB floor MUST be refused even if EXMEM has 4 MB! */
    CHECK(mf_dev_pick_mode(4300u * 1024u, 2048u * 1024u, 300u * 1024u) == MF_DEV_MODE_NONE);
    /* Below Mode C total or maxblk -> NONE (E-MEM) */
    CHECK(mf_dev_pick_mode(700u * 1024u, 500u * 1024u, 700u * 1024u) == MF_DEV_MODE_NONE);
    CHECK(mf_dev_pick_mode(1200u * 1024u, 64u * 1024u, 1200u * 1024u) == MF_DEV_MODE_NONE);
}

static void test_menu_ux_spec_alignment(void) {
    mf_menu_state_t st;
    mf_menu_init(&st, 4);
    st.frame_count = 5;
    char grid[MF_GRID_ROWS][MF_GRID_COLS + 1];

    /* S1 Home with no open roll: row 0 = Load film */
    mf_menu_key(&st, MF_KEY_ALT);
    CHECK(st.screen == MF_SCR_HOME);
    mf_menu_render(&st, grid);
    CHECK(strstr(grid[3], "> Load film") != NULL);

    /* S1 Home with open roll: row 0 = Continue shooting (ux-spec.md section 5) */
    st.roll_open = 1;
    mf_menu_render(&st, grid);
    CHECK(strstr(grid[3], "> Continue shooting") != NULL);
    CHECK(strstr(grid[4], "  Darkroom") != NULL);
    CHECK(strstr(grid[5], "  Load film") != NULL);
    /* SET on row 0 with roll_open=1 returns to shooting */
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_SHOOT);

    /* Navigate: ALT -> S1 -> Down -> Darkroom -> SET -> S4 -> SET -> S5 -> SET -> S6 */
    mf_menu_key(&st, MF_KEY_ALT);
    mf_menu_key(&st, MF_KEY_DOWN);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_ROLLS);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_FRAMES);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_SIZE);
    CHECK(st.selected_size == MF_SIZE_S);

    /* S6 renders 720 x 480 in Mode B, and 540 x 360 in Mode C */
    mf_menu_set_dev_mode(&st, MF_DEV_MODE_B_STREAMING_S);
    mf_menu_render(&st, grid);
    CHECK(strstr(grid[4], "(*) S   720 x 480") != NULL);
    CHECK(strstr(grid[6], "M") != NULL && strstr(grid[6], "IN DEV") != NULL);
    CHECK(strstr(grid[7], "L") != NULL && strstr(grid[7], "IN DEV") != NULL);
    CHECK(strstr(grid[9], "M and L are in development.") != NULL);

    mf_menu_set_dev_mode(&st, MF_DEV_MODE_C_FALLBACK_S_LITE);
    mf_menu_render(&st, grid);
    CHECK(strstr(grid[4], "(*) S   540 x 360") != NULL);
    mf_menu_set_dev_mode(&st, MF_DEV_MODE_B_STREAMING_S);

    /* Repeated UP/DOWN/WHEEL on S6 MUST keep cursor locked on S */
    for (int i = 0; i < 6; ++i) {
        CHECK(mf_menu_key(&st, MF_KEY_DOWN) == MF_ACT_NONE);
        CHECK(st.selected_size == MF_SIZE_S && st.cursor == 0);
        CHECK(mf_menu_key(&st, MF_KEY_WHEEL_DOWN) == MF_ACT_NONE);
        CHECK(st.selected_size == MF_SIZE_S && st.cursor == 0);
        CHECK(mf_menu_key(&st, MF_KEY_UP) == MF_ACT_NONE);
        CHECK(st.selected_size == MF_SIZE_S && st.cursor == 0);
    }

    /* SET on S6 ALWAYS starts Develop S */
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_START_DEV_S);
    CHECK(st.screen == MF_SCR_DEV);

    /* Progress must be monotonic non-decreasing */
    mf_menu_set_progress(&st, 2, 40);
    mf_menu_set_progress(&st, 1, 10);
    CHECK(st.dev_step == 2 && st.dev_percent == 40);

    /* Canceled finish_dev MUST go back to S5 Frames, NOT S9 DONE */
    mf_menu_finish_dev(&st, MF_ERR_NONE, 1, "MF_SHOULD_NOT_SHOW.JPG");
    CHECK(st.screen == MF_SCR_FRAMES);
    CHECK(st.out_name[0] == '\0');

    /* S9 Done -> Develop another frame advances selected_frame */
    st.selected_frame = 1;
    mf_menu_finish_dev(&st, MF_ERR_NONE, 0, "MF_0102S.JPG");
    CHECK(st.screen == MF_SCR_DONE);
    mf_menu_key(&st, MF_KEY_DOWN); /* cursor 1 = Develop another frame */
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_FRAMES && st.selected_frame == 2);

    /* S11 Error: E-LOG returns to S1 Home; E-MEM returns to S5 Frames (ux-spec.md section 6) */
    mf_menu_finish_dev(&st, MF_ERR_LOG, 0, NULL);
    CHECK(st.screen == MF_SCR_ERROR);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_HOME);

    mf_menu_finish_dev(&st, MF_ERR_MEM, 0, NULL);
    CHECK(st.screen == MF_SCR_ERROR);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_FRAMES);

    CHECK(mf_size_is_enabled(MF_SIZE_S) == 1);
    CHECK(mf_size_is_enabled(MF_SIZE_M) == 0);
    CHECK(mf_size_is_enabled(MF_SIZE_L) == 0);
    CHECK(strcmp(mf_size_status_tag(MF_SIZE_M), "IN DEV") == 0);
    CHECK(strcmp(mf_size_status_tag(MF_SIZE_L), "IN DEV") == 0);
}

static void test_preflight_order_and_errors(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/pf_valid.CR2";
    const char *bad_cr2 = "tests/out/pf_bad.CR2";
    const char *out = "tests/out/pf_out.JPG";
    write_fake_cr2(cr2);
    write_text(bad_cr2, "NOT_A_CR2_FILE");

    synth_raw_t s12 = { 1440, 960, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src = synth_source(&s12, 12, MF_CFA_RGGB);
    mf_dev_request_t req;
    request_defaults(&req, "tests/out/does_not_exist.CR2", out, &src);
    req.free_ram_bytes = 300u * 1024u;      /* all 4 pre-flights failing at once */
    req.max_block_bytes = 64u * 1024u;
    req.sys_free_bytes = 300u * 1024u;
    req.free_card_kb = 100u;
    req.battery_pct = 5;

    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 600u * 1024u);

    /* M and L refused even if caller forces request */
    req.requested_size = MF_SIZE_M;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_DEV);
    req.requested_size = MF_SIZE_L;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_DEV);
    req.requested_size = MF_SIZE_S;

    /* Pre-flight order (ux-spec.md section 6): 1) CR2 -> 2) RAM -> 3) Card -> 4) Battery */
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_NOCR2);
    req.cr2_path = bad_cr2;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW);
    req.cr2_path = cr2;

    /* Sliced CR2 (e.g. G15) returns E-RAW in v0 */
    src.cr2_sliced = 1;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW);
    src.cr2_sliced = 0;

    /* A RAW smaller than 2x the S print each way cannot be binned: E-RAW */
    src.width = 1000;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW);
    src.width = 1440;

    /* The built-in CR2 reader rejects a file that is only a header */
    req.raw_src = NULL;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW);
    req.raw_src = &src;

    /* 2) RAM checked before Card & Battery */
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_MEM);
    req.free_ram_bytes = 1800u * 1024u;
    req.max_block_bytes = 512u * 1024u;
    req.sys_free_bytes = 1800u * 1024u;

    /* 3) Card checked before Battery */
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_CARD);
    req.free_card_kb = 8192u;

    /* 4) Battery */
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_BATT);
    CHECK(LEAK_FREE(tr));

    remove(bad_cr2);
    remove(cr2);
    remove(out);
}

static void test_sibling_83_path_and_stale_tmp_cleanup(void) {
    char buf[128];
    CHECK(mf_make_sibling_path(buf, sizeof(buf), "tests/out/MF_0101S.JPG", ".TMP") == 1);
    CHECK(strcmp(buf, "tests/out/MF_0101S.TMP") == 0);
    CHECK(mf_make_sibling_path(buf, sizeof(buf), "A/MFILM/PRINTS/R001/MF_0101S.JPG", ".OLD") == 1);
    CHECK(strcmp(buf, "A/MFILM/PRINTS/R001/MF_0101S.OLD") == 0);

    /* Stale .TMP from an earlier power loss is removed before starting */
    MKDIR("tests/out");
    const char *cr2 = "tests/out/stale_test.CR2";
    const char *out = "tests/out/MF_STALE.JPG";
    const char *tmp = "tests/out/MF_STALE.TMP";
    write_fake_cr2(cr2);
    write_text(tmp, "STALE_TMP_DATA");
    CHECK(file_exists(tmp));

    /* Fail immediately via OOM after stale cleanup -> stale .TMP must be gone */
    synth_raw_t s12 = { 1440, 960, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src = synth_source(&s12, 12, MF_CFA_RGGB);
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 100u * 1024u); /* forces OOM */
    mf_dev_request_t req;
    request_defaults(&req, cr2, out, &src);

    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_MEM);
    CHECK(!file_exists(tmp));
    CHECK(LEAK_FREE(tr));
    remove(cr2);
}

static void test_five_consecutive_s_develops_zero_leak(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/g7x_sim.CR2";
    write_fake_cr2(cr2);

    synth_raw_t s_g7x = { 1440, 960, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    synth_raw_t s_g5x = { 1440, 960, 2048, 16383, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 534u * 1024u);

    mf_menu_state_t menu;
    mf_menu_init(&menu, 3);

    for (int i = 1; i <= 5; ++i) {
        char out_path[128];
        snprintf(out_path, sizeof(out_path), "tests/out/MF_010%dS.JPG", i);
        int is_g5x = (i % 2 == 0);
        mf_raw_source_t src = is_g5x ? synth_source(&s_g5x, 14, MF_CFA_RGGB) : synth_source(&s_g7x, 12, MF_CFA_RGGB);
        prog_ctx_t pc = { &menu, 0, 0, 0, 0 };
        menu.screen = MF_SCR_DEV;
        menu.dev_step = 1;
        menu.dev_percent = 0;

        mf_dev_request_t req;
        request_defaults(&req, cr2, out_path, &src);
        req.free_ram_bytes = is_g5x ? (4096u * 1024u) : (1800u * 1024u);
        req.sys_free_bytes = 1024u * 1024u;
        req.battery_pct = 85;
        req.cb_ctx = &pc;
        req.on_progress = cb_progress;
        req.on_enter_saving = cb_saving;
        req.should_cancel = cb_cancel;

        mf_dev_result_t r = mf_dev_s_run(&req, &tr);
        CHECK(r.err == MF_ERR_NONE);
        CHECK(r.canceled == 0);
        CHECK(r.mode_used == MF_DEV_MODE_B_STREAMING_S);
        CHECK(r.out_width == MF_S_WIDTH && r.out_height == MF_S_HEIGHT);
        CHECK(r.black_q4 == src.black * 16);
        CHECK(r.ev_q16 >= -2 * 65536 && r.ev_q16 <= 229376);
        CHECK(pc.entered_saving == 1 && pc.last_step == 4 && pc.last_pct == 100);
        CHECK(LEAK_FREE(tr));
        CHECK(is_jpeg(out_path));

        mf_menu_finish_dev(&menu, r.err, r.canceled, out_path);
        CHECK(menu.screen == MF_SCR_DONE);
    }

    printf("  [INFO] 5x S (720x480, 1440px sim) working peak RAM = %zu B (%zu KB), live = %zu B, allocs = %zu, frees = %zu\n",
           tr.peak_bytes, tr.peak_bytes / 1024u, tr.live_bytes, tr.alloc_count, tr.free_count);
    CHECK(tr.peak_bytes <= 534u * 1024u);
}

static void test_real_5472_sensor_size_and_gbrg_cfa(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/g7x_5472.CR2";
    const char *out = "tests/out/MF_5472S.JPG";
    write_fake_cr2(cr2);

    /* Real G7 X / G5 X active area (5472 x 3648) with a GBRG CFA */
    synth_raw_t s_real = { 5472, 3648, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_GBRG };
    mf_raw_source_t src = synth_source(&s_real, 12, MF_CFA_GBRG);
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 534u * 1024u);

    mf_dev_request_t req;
    request_defaults(&req, cr2, out, &src);
    req.free_ram_bytes = 1500u * 1024u;
    req.max_block_bytes = 256u * 1024u;
    req.sys_free_bytes = 1500u * 1024u;

    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE);
    CHECK(r.out_width == MF_S_WIDTH && r.out_height == MF_S_HEIGHT);
    CHECK(LEAK_FREE(tr));
    printf("  [INFO] 5472 x 3648 S (720x480) working peak RAM = %zu B (%zu KB), mean RGB = %d %d %d\n",
           tr.peak_bytes, tr.peak_bytes / 1024u, r.mean_rgb[0], r.mean_rgb[1], r.mean_rgb[2]);
    remove(cr2);
}

static void test_cfa_red_scene_red_exceeds_blue(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/red.CR2";
    const char *out = "tests/out/MF_RED.JPG";
    write_fake_cr2(cr2);
    const mf_cfa_t cfas[2] = { MF_CFA_RGGB, MF_CFA_GBRG };

    for (int i = 0; i < 2; ++i) {
        /* A pure red scene, with neutral balance and identity colour, in each CFA layout */
        synth_raw_t s = { 1440, 960, 511, 4095, -1, SCENE_RED, cfas[i] };
        mf_raw_source_t src = synth_source(&s, 12, cfas[i]);
        memset(src.wb_q12, 0, sizeof(src.wb_q12));
        mf_mem_tracker_t tr;
        mf_mem_init(&tr, 534u * 1024u);
        mf_dev_request_t req;
        request_defaults(&req, cr2, out, &src);

        mf_dev_result_t r = mf_dev_s_run(&req, &tr);
        CHECK(r.err == MF_ERR_NONE);
        printf("  [INFO] red scene %s: mean RGB = %d %d %d\n", i ? "GBRG" : "RGGB",
               r.mean_rgb[0], r.mean_rgb[1], r.mean_rgb[2]);
        CHECK(r.mean_rgb[0] > r.mean_rgb[2] + 60);
        CHECK(r.mean_rgb[0] > r.mean_rgb[1] + 60);
        CHECK(LEAK_FREE(tr));

        /* The same samples read with the other layout must NOT come out red */
        src.cfa = cfas[1 - i];
        r = mf_dev_s_run(&req, &tr);
        CHECK(r.err == MF_ERR_NONE);
        CHECK(!(r.mean_rgb[0] > r.mean_rgb[2] + 60));
        CHECK(LEAK_FREE(tr));
    }
    remove(out);
    remove(cr2);
}

static void test_lut_loader_and_film_table_applied(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/lut.CR2";
    const char *out = "tests/out/MF_LUT.JPG";
    const char *lut_ok = "tests/out/LOOK99.LUT";
    const char *lut_bad = "tests/out/LOOKBAD.LUT";
    const char *lut_short = "tests/out/LOOKSHRT.LUT";
    write_fake_cr2(cr2);

    /* A film table whose every point prints (10, 200, 30) */
    FILE *f = fopen(lut_ok, "wb");
    CHECK(f != NULL);
    fwrite("FOL1\x01\x02\x03\x04", 1, 8, f);
    for (int i = 0; i < MF_LUT_GRID * MF_LUT_GRID * MF_LUT_GRID; ++i) {
        const uint8_t px[3] = { 10, 200, 30 };
        fwrite(px, 1, 3, f);
    }
    fclose(f);
    write_text(lut_bad, "XXXX0000 not a film table");
    f = fopen(lut_short, "wb");
    CHECK(f != NULL);
    fwrite("FOL1\0\0\0\0", 1, 8, f);
    for (int i = 0; i < 1000; ++i) fputc(128, f);
    fclose(f);

    uint8_t *lut = (uint8_t *)malloc(MF_LUT_BYTES);
    CHECK(lut != NULL);
    CHECK(mf_dev_load_lut(lut_ok, lut) == MF_ERR_NONE && lut[0] == 10 && lut[MF_LUT_BYTES - 2] == 200);
    CHECK(mf_dev_load_lut(lut_bad, lut) == MF_ERR_DEV);
    CHECK(mf_dev_load_lut(lut_short, lut) == MF_ERR_DEV);
    CHECK(mf_dev_load_lut("tests/out/NO_SUCH.LUT", lut) == MF_ERR_DEV);
    /* NULL: neutral print, the same for the three colours, rising with the grid */
    CHECK(mf_dev_load_lut(NULL, lut) == MF_ERR_NONE);
    CHECK(lut[0] == 0 && lut[MF_LUT_BYTES - 1] == 255);
    size_t mid = ((size_t)(16 * MF_LUT_GRID + 16) * MF_LUT_GRID + 16) * 3u;
    CHECK(lut[mid] == lut[mid + 1] && lut[mid + 1] == lut[mid + 2] && lut[mid] > 0 && lut[mid] < 255);
    free(lut);

    synth_raw_t s = { 1440, 960, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src = synth_source(&s, 12, MF_CFA_RGGB);
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 534u * 1024u);
    mf_dev_request_t req;
    request_defaults(&req, cr2, out, &src);

    req.lut_path = lut_ok;
    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && r.lut_loaded == 1);
    CHECK(r.mean_rgb[0] == 10 && r.mean_rgb[1] == 200 && r.mean_rgb[2] == 30);
    CHECK(LEAK_FREE(tr));

    /* A broken table: E-DEV, nothing written, nothing leaked */
    remove(out);
    req.lut_path = lut_bad;
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_DEV);
    CHECK(!file_exists(out) && !file_exists("tests/out/MF_LUT.TMP"));
    CHECK(LEAK_FREE(tr));

    /* Film exposure moves the print: +2 EV is brighter than -2 EV on the neutral print */
    req.lut_path = NULL;
    req.film_ev_q16 = 2 * 65536;
    mf_dev_result_t hi = mf_dev_s_run(&req, &tr);
    req.film_ev_q16 = -2 * 65536;
    mf_dev_result_t lo = mf_dev_s_run(&req, &tr);
    CHECK(hi.err == MF_ERR_NONE && lo.err == MF_ERR_NONE && hi.lut_loaded == 0);
    CHECK(hi.ev_q16 == lo.ev_q16 + 4 * 65536);
    CHECK(hi.mean_rgb[1] > lo.mean_rgb[1] + 20);
    /* Slide film: no metering, +1 EV */
    req.film_ev_q16 = 0;
    req.film_slide = 1;
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && r.ev_q16 == 65536);
    CHECK(LEAK_FREE(tr));

    remove(lut_ok);
    remove(lut_bad);
    remove(lut_short);
    remove(out);
    remove(cr2);
}

static void test_cancel_mid_develop_and_before_step4_returns_s5(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/cancel_self.CR2";
    const char *out = "tests/out/MF_CANCEL.JPG";
    const char *tmp = "tests/out/MF_CANCEL.TMP";
    write_fake_cr2(cr2);

    synth_raw_t s12 = { 1440, 960, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src = synth_source(&s12, 12, MF_CFA_RGGB);

    /* 1) during metering (15%), 2) mid-develop (45%), 3) final band (85%, before Step 4 Saving) */
    const int thresholds[3] = { 15, 45, 85 };
    for (int i = 0; i < 3; ++i) {
        remove(out);
        remove(tmp);
        mf_menu_state_t menu;
        mf_menu_init(&menu, 3);
        menu.screen = MF_SCR_DEV;
        menu.selected_frame = 2;

        prog_ctx_t pc = { &menu, 0, 0, 0, thresholds[i] };
        mf_mem_tracker_t tr;
        mf_mem_init(&tr, 534u * 1024u);

        mf_dev_request_t req;
        request_defaults(&req, cr2, out, &src);
        req.battery_pct = 85;
        req.cb_ctx = &pc;
        req.on_progress = cb_progress;
        req.on_enter_saving = cb_saving;
        req.should_cancel = cb_cancel;

        mf_dev_result_t r = mf_dev_s_run(&req, &tr);
        CHECK(r.err == MF_ERR_NONE && r.canceled == 1);
        CHECK(pc.entered_saving == 0);
        CHECK(LEAK_FREE(tr));
        CHECK(!file_exists(out));
        CHECK(!file_exists(tmp));

        mf_menu_finish_dev(&menu, r.err, r.canceled, out);
        CHECK(menu.screen == MF_SCR_FRAMES);
        CHECK(menu.selected_frame == 2);
        CHECK(menu.out_name[0] == '\0');
    }
    remove(cr2);
}

static void test_raw_read_failure_mid_develop_cleans_tmp(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/rawfail.CR2";
    const char *out = "tests/out/MF_RAWFAIL.JPG";
    const char *tmp = "tests/out/MF_RAWFAIL.TMP";
    write_fake_cr2(cr2);
    remove(out);
    remove(tmp);

    /* 1) fails during metering, 2) fails in pass 2 after .TMP has been opened (read_row is random
     *    access here, so the failing row is reached in both passes; use a source that fails late) */
    const int fail_rows[2] = { 300, 958 };
    for (int i = 0; i < 2; ++i) {
        synth_raw_t s_fail = { 1440, 960, 511, 4095, fail_rows[i], SCENE_GRADIENT, MF_CFA_RGGB };
        mf_raw_source_t src = synth_source(&s_fail, 12, MF_CFA_RGGB);
        mf_mem_tracker_t tr;
        mf_mem_init(&tr, 534u * 1024u);
        mf_dev_request_t req;
        request_defaults(&req, cr2, out, &src);

        mf_dev_result_t r = mf_dev_s_run(&req, &tr);
        CHECK(r.err == MF_ERR_RAW);
        CHECK(!file_exists(out));
        CHECK(!file_exists(tmp));
        CHECK(LEAK_FREE(tr));
    }
    remove(cr2);
}

static void test_atomic_overwrite_existing_jpg(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/over.CR2";
    const char *out = "tests/out/MF_OVER.JPG";
    const char *tmp = "tests/out/MF_OVER.TMP";
    const char *old = "tests/out/MF_OVER.OLD";
    write_fake_cr2(cr2);
    write_text(out, "OLD_JPEG_SENTINEL");

    /* 1) Mid-develop RAW failure must leave original MF_OVER.JPG completely untouched */
    synth_raw_t s_fail = { 1440, 960, 511, 4095, 100, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src_fail = synth_source(&s_fail, 12, MF_CFA_RGGB);
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 534u * 1024u);
    mf_dev_request_t req;
    request_defaults(&req, cr2, out, &src_fail);

    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW);
    CHECK(file_is(out, "OLD_JPEG_SENTINEL"));
    CHECK(!file_exists(tmp) && !file_exists(old));

    /* 2) Successful re-develop atomically replaces MF_OVER.JPG via .OLD and cleans up .OLD/.TMP */
    synth_raw_t s_ok = { 1440, 960, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src_ok = synth_source(&s_ok, 12, MF_CFA_RGGB);
    req.raw_src = &src_ok;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_NONE);
    CHECK(is_jpeg(out));
    CHECK(!file_exists(tmp) && !file_exists(old));
    CHECK(LEAK_FREE(tr));
    remove(cr2);
}

static int g_fail_tmp = 0, g_fail_old = 0;

static int ends_with(const char *s, const char *suffix) {
    size_t n = strlen(s), m = strlen(suffix);
    return n >= m && strcmp(s + n - m, suffix) == 0;
}

/* rename() that fails like a full or pulled card for the chosen moves */
static int failing_rename(const char *from, const char *to) {
    if (g_fail_tmp && ends_with(from, ".TMP")) return -1;
    if (g_fail_old && ends_with(from, ".OLD")) return -1;
    return rename(from, to);
}

static void test_rename_failure_restores_old_and_stale_old_recovery(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/ren.CR2";
    const char *out = "tests/out/MF_REN.JPG";
    const char *tmp = "tests/out/MF_REN.TMP";
    const char *old = "tests/out/MF_REN.OLD";
    write_fake_cr2(cr2);
    remove(old);
    write_text(out, "OLD_JPEG_SENTINEL");

    synth_raw_t s = { 1440, 960, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src = synth_source(&s, 12, MF_CFA_RGGB);
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 534u * 1024u);
    mf_dev_request_t req;
    request_defaults(&req, cr2, out, &src);

    /* 1) .TMP -> .JPG fails: the old print is renamed back, nothing else is left */
    mf_dev_set_rename_hook(failing_rename);
    g_fail_tmp = 1;
    g_fail_old = 0;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_SAVE);
    CHECK(file_is(out, "OLD_JPEG_SENTINEL"));
    CHECK(!file_exists(tmp) && !file_exists(old));
    CHECK(LEAK_FREE(tr));

    /* 2) the restore fails too (power loss): only .OLD is left on the card ... */
    g_fail_old = 1;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_SAVE);
    CHECK(!file_exists(out) && file_is(old, "OLD_JPEG_SENTINEL") && !file_exists(tmp));

    /* ... and the next develop puts it back first, even when that develop stops at pre-flight */
    mf_dev_set_rename_hook(NULL);
    g_fail_tmp = g_fail_old = 0;
    req.battery_pct = 5;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_BATT);
    CHECK(file_is(out, "OLD_JPEG_SENTINEL") && !file_exists(old));

    /* A .OLD next to a .JPG is not touched by recovery (the .JPG is the newer print) */
    write_text(old, "STRAY_OLD");
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_BATT);
    CHECK(file_is(out, "OLD_JPEG_SENTINEL") && file_is(old, "STRAY_OLD"));
    /* and a successful develop replaces the .JPG and removes the stray .OLD */
    req.battery_pct = 80;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_NONE);
    CHECK(is_jpeg(out) && !file_exists(old) && !file_exists(tmp));
    CHECK(LEAK_FREE(tr));
    remove(out);
    remove(cr2);
}

static void test_mode_c_low_ram_fallback_540x360(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/modec_self.CR2";
    const char *out = "tests/out/MF_FALLBACK_S.JPG";
    write_fake_cr2(cr2);

    synth_raw_t s12 = { 1080, 720, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src = synth_source(&s12, 12, MF_CFA_RGGB);
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 300u * 1024u);

    mf_dev_request_t req;
    request_defaults(&req, cr2, out, &src);
    req.free_ram_bytes = 900u * 1024u;
    req.max_block_bytes = 120u * 1024u;
    req.sys_free_bytes = 900u * 1024u;
    req.free_card_kb = 8192u;
    req.battery_pct = 70;

    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE);
    CHECK(r.mode_used == MF_DEV_MODE_C_FALLBACK_S_LITE);
    CHECK(r.out_width == MF_S_FALLBACK_WIDTH && r.out_height == MF_S_FALLBACK_HEIGHT);
    CHECK(LEAK_FREE(tr));
    printf("  [INFO] Mode C fallback (540x360) working peak RAM = %zu B (%zu KB)\n",
           tr.peak_bytes, tr.peak_bytes / 1024u);
    remove(cr2);
}

static void test_cr2_stream_decoder_all_predictors(void) {
    MKDIR("tests/out");
    const char *path = "tests/out/synth_lj.CR2";
    const int clrs_set[2] = { 2, 4 };
    int cases = 0;
    for (int ci = 0; ci < 2; ++ci) {
        for (int split = 1; split <= 2; ++split) {
            for (int psv = 1; psv <= 7; ++psv) {
                int bits = (psv & 1) ? 14 : 12;
                synth_cr2_t c = small_cr2(clrs_set[ci], split, psv, bits);
                write_synth_cr2(path, &c);

                mf_cr2_info_t info;
                CHECK(mf_cr2_probe(path, &info) == MF_ERR_NONE);
                CHECK(strcmp(info.model, "Test Camera") == 0 && info.known_camera == 0);
                CHECK(info.raw_w == 160 && info.raw_h == 100 && info.bits == bits);
                CHECK(info.crop_l == 40 && info.crop_t == 20 && info.crop_w == 112 && info.crop_h == 72);
                CHECK(info.sliced == 0 && info.lj_psv == psv && info.lj_clrs == clrs_set[ci]);
                CHECK(info.cfa == MF_CFA_RGGB && info.white == (1 << bits) - 1);
                CHECK(info.wb_from_camera == 1 && info.wb_q12[0] == 8192 && info.wb_q12[1] == 4096 &&
                      info.wb_q12[2] == 6144);
                CHECK(info.matrix_q12[0][0] == 4096 && info.matrix_q12[0][1] == 0);

                mf_mem_tracker_t tr;
                mf_mem_init(&tr, 0);
                mf_cr2_reader_t *rd = NULL;
                CHECK(mf_cr2_reader_open(&rd, path, &info, &tr) == MF_ERR_NONE);
                CHECK(mf_cr2_reader_bytes(rd) == tr.live_bytes);
                mf_raw_source_t s;
                mf_cr2_bind_source(&s, rd, &info);
                uint16_t row[112];
                for (int y = 0; y < info.crop_h; ++y) {
                    CHECK(s.read_row(s.ctx, y, row));
                    for (int x = 0; x < info.crop_w; ++x)
                        CHECK(row[x] == cr2_sample(&c, info.crop_t + y, info.crop_l + x));
                }
                CHECK(!s.read_row(s.ctx, 3, row));      /* rows only go forward within a pass */
                CHECK(s.black_q4(s.ctx) == (1 << (bits - 3)) * 16);
                CHECK(s.rewind(s.ctx));
                CHECK(s.read_row(s.ctx, 5, row) && row[7] == cr2_sample(&c, info.crop_t + 5, info.crop_l + 7));
                CHECK(mf_cr2_reader_clamped(rd) == 0);
                mf_cr2_reader_close(rd, &tr);
                CHECK(LEAK_FREE(tr));
                cases++;
            }
        }
    }
    printf("  [INFO] lossless JPEG decoder: %d layouts (2/4 components, 1/2 JPEG rows per RAW row, predictors 1..7) bit-exact\n",
           cases);

    /* A cut file: rows fail cleanly, nothing leaks */
    synth_cr2_t c = small_cr2(2, 1, 1, 12);
    c.truncate = 8000;     /* well inside the picture rows */
    write_synth_cr2(path, &c);
    mf_cr2_info_t info;
    CHECK(mf_cr2_probe(path, &info) == MF_ERR_NONE);
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 0);
    mf_cr2_reader_t *rd = NULL;
    CHECK(mf_cr2_reader_open(&rd, path, &info, &tr) == MF_ERR_NONE);
    mf_raw_source_t s;
    mf_cr2_bind_source(&s, rd, &info);
    uint16_t row[112];
    int ok_rows = 0;
    while (ok_rows < info.crop_h && s.read_row(s.ctx, ok_rows, row)) ok_rows++;
    CHECK(ok_rows < info.crop_h);
    mf_cr2_reader_close(rd, &tr);
    CHECK(LEAK_FREE(tr));

    /* Not a CR2 / missing */
    CHECK(mf_cr2_probe("tests/out/NO_SUCH.CR2", &info) == MF_ERR_NOCR2);
    write_fake_cr2(path);
    CHECK(mf_cr2_probe(path, &info) == MF_ERR_RAW);
    remove(path);
}

static void test_cr2_develop_end_to_end_and_sliced_rejected(void) {
    MKDIR("tests/out");
    const char *path = "tests/out/synth_g7x.CR2";
    const char *out = "tests/out/MF_SYNCR2.JPG";

    synth_cr2_t c;
    memset(&c, 0, sizeof(c));
    c.model = "Canon PowerShot G7 X";
    c.raw_w = 1600; c.raw_h = 1000; c.bits = 12; c.clrs = 4; c.split = 1; c.psv = 1;
    c.crop_l = 40; c.crop_t = 20; c.crop_r = 1519; c.crop_b = 979;
    c.slices[2] = 1600;
    c.wb[0] = 1853; c.wb[1] = 878; c.wb[2] = 878; c.wb[3] = 1506;    /* the G7 X sample's as-shot */
    c.smooth = 1;
    write_synth_cr2(path, &c);

    mf_cr2_info_t info;
    CHECK(mf_cr2_probe(path, &info) == MF_ERR_NONE);
    CHECK(info.known_camera == 1 && info.matrix_q12[0][0] == 5787 && info.crop_w == 1480 && info.crop_h == 960);

    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 534u * 1024u);
    mf_dev_request_t req;
    request_defaults(&req, path, out, NULL);
    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    if (r.err != MF_ERR_NONE) fprintf(stderr, "  synthetic CR2 develop: %s\n", mf_err_code(r.err));
    CHECK(r.err == MF_ERR_NONE && r.mode_used == MF_DEV_MODE_B_STREAMING_S);
    CHECK(r.black_q4 == 512 * 16);
    CHECK(is_jpeg(out));
    CHECK(LEAK_FREE(tr));
    printf("  [INFO] synthetic CR2 -> S (720x480): peak RAM %zu B (%zu KB), black %d/16, ev %d/65536, mean RGB %d %d %d\n",
           tr.peak_bytes, tr.peak_bytes / 1024u, r.black_q4, (int)r.ev_q16, r.mean_rgb[0], r.mean_rgb[1], r.mean_rgb[2]);

    /* Same file in Mode C, inside the 300 KB budget */
    mf_mem_init(&tr, 300u * 1024u);
    req.free_ram_bytes = 900u * 1024u;
    req.max_block_bytes = 120u * 1024u;
    req.sys_free_bytes = 900u * 1024u;
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && r.mode_used == MF_DEV_MODE_C_FALLBACK_S_LITE);
    CHECK(LEAK_FREE(tr));
    printf("  [INFO] synthetic CR2 -> S lite (540x360): peak RAM %zu B (%zu KB)\n", tr.peak_bytes, tr.peak_bytes / 1024u);

    /* Sliced layout (PowerShot G15 style cr2_slice [1, 800, 800]): E-RAW, nothing written */
    remove(out);
    c.model = "Canon PowerShot G15";
    c.slices[0] = 1; c.slices[1] = 800; c.slices[2] = 800;
    write_synth_cr2(path, &c);
    CHECK(mf_cr2_probe(path, &info) == MF_ERR_NONE && info.sliced == 1 && info.raw_w == 1600);
    mf_mem_init(&tr, 534u * 1024u);
    request_defaults(&req, path, out, NULL);
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW);
    CHECK(!file_exists(out) && LEAK_FREE(tr) && tr.alloc_count == 0);
    remove(path);
}

static void test_roll_log_writer_and_o_excl_protection(void) {
    MKDIR("tests/out");
    const char *log_path = "tests/out/ROLL_001.TXT";
    remove(log_path);

    mf_roll_header_t hdr = { 1, "portra400", 36, "2026-12-07 10:00:00" };
    CHECK(mf_roll_write_header(log_path, &hdr) == MF_ERR_NONE);
    CHECK(mf_roll_append_frame(log_path, 1, "IMG_0001.CR2", "2026-12-07 10:01:00", "2.8") == MF_ERR_NONE);
    CHECK(mf_roll_append_frame(log_path, 2, "IMG_0002.CR2", "2026-12-07 10:02:00", "4.0") == MF_ERR_NONE);
    CHECK(mf_roll_append_rewind(log_path, "2026-12-07 10:05:00", 2, 36) == MF_ERR_NONE);

    /* Capture original file bytes */
    FILE *f = fopen(log_path, "rb");
    CHECK(f != NULL);
    char before[512] = {0};
    size_t n_before = fread(before, 1, sizeof(before) - 1, f);
    fclose(f);
    CHECK(n_before > 50);

    /* Second mf_roll_write_header on same path MUST fail with MF_ERR_LOG and keep original bytes,
     * with O_EXCL and on a DryOS without it (stat() guard alone) */
    mf_roll_header_t hdr2 = { 1, "gold200", 24, "2026-12-08 11:00:00" };
    for (int excl = 1; excl >= 0; --excl) {
        mf_roll_set_excl_supported(excl);
        CHECK(mf_roll_write_header(log_path, &hdr2) == MF_ERR_LOG);
        f = fopen(log_path, "rb");
        CHECK(f != NULL);
        char after[512] = {0};
        size_t n_after = fread(after, 1, sizeof(after) - 1, f);
        fclose(f);
        CHECK(n_after == n_before && memcmp(before, after, n_before) == 0);
    }
    /* Without O_EXCL a new roll log is still created */
    const char *log2 = "tests/out/ROLL_002.TXT";
    remove(log2);
    CHECK(mf_roll_write_header(log2, &hdr2) == MF_ERR_NONE && file_exists(log2));
    mf_roll_set_excl_supported(1);
    remove(log2);
}

int main(void) {
    RUN_TEST(test_ram_mode_selection);
    RUN_TEST(test_menu_ux_spec_alignment);
    RUN_TEST(test_preflight_order_and_errors);
    RUN_TEST(test_sibling_83_path_and_stale_tmp_cleanup);
    RUN_TEST(test_five_consecutive_s_develops_zero_leak);
    RUN_TEST(test_real_5472_sensor_size_and_gbrg_cfa);
    RUN_TEST(test_cfa_red_scene_red_exceeds_blue);
    RUN_TEST(test_lut_loader_and_film_table_applied);
    RUN_TEST(test_cancel_mid_develop_and_before_step4_returns_s5);
    RUN_TEST(test_raw_read_failure_mid_develop_cleans_tmp);
    RUN_TEST(test_atomic_overwrite_existing_jpg);
    RUN_TEST(test_rename_failure_restores_old_and_stale_old_recovery);
    RUN_TEST(test_mode_c_low_ram_fallback_540x360);
    RUN_TEST(test_cr2_stream_decoder_all_predictors);
    RUN_TEST(test_cr2_develop_end_to_end_and_sliced_rejected);
    RUN_TEST(test_roll_log_writer_and_o_excl_protection);
    printf("ALL %d C CORE TESTS PASSED\n", g_pass);
    return 0;
}
