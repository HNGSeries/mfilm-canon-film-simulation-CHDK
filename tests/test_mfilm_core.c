#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mfilm_config.h"
#include "mfilm_cr2.h"
#include "mfilm_dev_s.h"
#include "mfilm_div.h"
#include "mfilm_fmt.h"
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

static int file_equal(const char *a, const char *b) {
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    int same = (fa && fb);
    while (same) {
        int ca = fgetc(fa), cb = fgetc(fb);
        if (ca != cb) same = 0;
        if (ca == EOF || cb == EOF) break;
    }
    if (fa) fclose(fa);
    if (fb) fclose(fb);
    return same;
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

enum { SCENE_GRADIENT = 0, SCENE_RED = 1, SCENE_FLAT = 2, SCENE_NOISE = 3 };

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
        } else if (s->scene == SCENE_FLAT) {
            permille = 300;
        } else if (s->scene == SCENE_NOISE) {
            /* every print pixel (2 x 2 samples at 1440 x 960) its own random colour: the worst JPEG */
            uint32_t h = (uint32_t)(x / 2) * 2654435761u ^ (uint32_t)(y / 2) * 2246822519u ^ (uint32_t)ch * 3266489917u;
            h = (h ^ h >> 15) * 2654435769u;
            permille = (int)((h ^ h >> 13) % 1000u);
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
        /* Verify ALL keys are locked during Step 4 Saving (UX spec, test plan CAM-04) */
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
    int ob_black;                           /* masked columns level; 0: 1 << (bits - 3) */
    int ob_top;                             /* rows above the picture; 0: as ob_black */
    int cut_rows;                           /* > 0: the scan stops after this many JPEG rows, then EOI */
    int bias_rows;                          /* > 0: from this JPEG row on, every diff is 2000 too high */
} synth_cr2_t;

static int cr2_sample(const synth_cr2_t *c, int y, int x) {
    int black = 1 << (c->bits - 3), white = (1 << c->bits) - 1;
    if (y < c->crop_t && c->ob_top) return c->ob_top;
    if (x < c->crop_l || y < c->crop_t) return c->ob_black ? c->ob_black : black;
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

/* Two Huffman tables for SSSS 0..16: flat 5-bit codes, and lengths from 2 to 12 bits. The second
 * has three 9-bit codes (SSSS 11..13, common in the wild 12/14-bit pictures): the longest codes the
 * decoder's 9-bit fast table holds, next to 10- and 12-bit codes that take the slow path. */
static const uint8_t HT_COUNTS[2][16] = {
    { 0, 0, 0, 0, 17, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 1, 2, 2, 2, 2, 2, 0, 3, 1, 0, 2, 0, 0, 0, 0 }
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

/* The sample at stream position i. A sliced file (cr2_slice [n, sw, lw] with n * sw + lw == raw_w)
 * stores the sensor as vertical strips: strip 0 (sw wide) top to bottom, then the next ones, the
 * last lw wide. Any other cr2_slice value is ignored here, as the camera ignores it. */
static int stream_sample(const synth_cr2_t *c, long i) {
    long n = c->slices[0], sw = c->slices[1], lw = c->slices[2];
    if (n == 0 || n * sw + lw != c->raw_w) return cr2_sample(c, (int)(i / c->raw_w), (int)(i % c->raw_w));
    long strip = sw * c->raw_h, s = i / strip, width = sw;
    if (s >= n) { s = n; width = lw; }
    long j = i - s * strip;
    return cr2_sample(c, (int)(j / width), (int)(j % width + s * sw));
}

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
        if (c->cut_rows > 0 && r >= c->cut_rows) break;     /* scan cut short: EOI follows */
        for (int j = 0; j < wide; ++j) {
            for (int k = 0; k < c->clrs; ++k) {
                long at = (long)r * rowlen + j * c->clrs + k;
#define SAMPLE(i) stream_sample(c, (i))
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
                int diff = x - pred;
                if (c->bias_rows > 0 && r >= c->bias_rows) diff += 2000;     /* damaged data */
                int s = ssss(diff), t = k ? 1 : 0;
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

/* ---- Menu (ux-spec.md section 5 wireframes) ---------------------------------- */

static char g_grid[MF_GRID_ROWS][MF_GRID_COLS + 1];
static mf_frame_t g_fr;

static void render(const mf_menu_state_t *st) {
    mf_menu_render(st, g_grid);
    mf_menu_render_frame(st, &g_fr);
}

/* Row r must equal the wireframe text exactly (padded with spaces to 45 columns). */
static int row_is(int r, const char *want) {
    char buf[MF_GRID_COLS + 1];
    size_t n = strlen(want);
    if (n > MF_GRID_COLS) return 0;
    memset(buf, ' ', MF_GRID_COLS);
    memcpy(buf, want, n);
    buf[MF_GRID_COLS] = '\0';
    if (strcmp(g_grid[r], buf) != 0) {
        fprintf(stderr, "row %d\n got: [%s]\nwant: [%s]\n", r, g_grid[r], buf);
        return 0;
    }
    return 1;
}

static int row_blank(int r) { return row_is(r, ""); }

static int row_bg_all(int r, int bg) {
    for (int c = 0; c < MF_GRID_COLS; ++c)
        if (g_fr.bg[r][c] != bg) return 0;
    return 1;
}

/* Every screen: 45 printable ASCII columns per row, header and button rows on PANEL. */
static int grid_ascii_ok(void) {
    for (int r = 0; r < MF_GRID_ROWS; ++r) {
        if (strlen(g_grid[r]) != MF_GRID_COLS) return 0;
        for (int c = 0; c < MF_GRID_COLS; ++c)
            if (g_grid[r][c] < 0x20 || g_grid[r][c] > 0x7e) return 0;
    }
    return 1;
}

/* Roll 012 (Portra 400, 14 of 36) in the camera; four rolls on the card; 14 frames in roll 012. */
static void demo_state(mf_menu_state_t *st) {
    mf_menu_init(st);
    mf_menu_set_roll(st, 1, 12, 0, 36, 14);
    st->free_card_kb = 64u * 1024u;
}

static void demo_rolls(mf_menu_state_t *st) {
    const mf_roll_item_t rolls[4] = {
        { 12, mf_film_find("portra400"), 14, 1 },
        { 11, mf_film_find("gold200"), 8, 0 },
        { 10, mf_film_find("hp5"), 36, 0 },
        { 9, mf_film_find("ektar100"), 24, 0 },
    };
    mf_menu_set_rolls(st, rolls, 4);
}

static void demo_frames(mf_menu_state_t *st) {
    mf_frame_item_t fr[14];
    for (int i = 0; i < 14; ++i) {
        fr[i].number = i + 1;
        mf_snprintf(fr[i].file, sizeof(fr[i].file), "IMG_%04d.CR2", 101 + i);
        fr[i].print = MF_PRINT_NONE;
    }
    fr[0].print = MF_PRINT_S;
    fr[3].print = MF_PRINT_NORAW;
    mf_menu_set_frames(st, fr, 14);
}

/* From S0 to S5 for roll 012 with the demo lists. */
static void open_frames(mf_menu_state_t *st) {
    demo_state(st);
    mf_menu_key(st, MF_KEY_ALT);
    mf_menu_key(st, MF_KEY_DOWN);
    mf_menu_key(st, MF_KEY_DOWN);
    CHECK(mf_menu_key(st, MF_KEY_SET) == MF_ACT_LIST_ROLLS);
    demo_rolls(st);
    CHECK(mf_menu_key(st, MF_KEY_SET) == MF_ACT_LIST_FRAMES);
    demo_frames(st);
    CHECK(st->screen == MF_SCR_FRAMES);
}

static void test_menu_home_order(void) {
    mf_menu_state_t st;
    mf_menu_init(&st);

    /* S1b: no film -> Load film / Darkroom */
    CHECK(mf_menu_key(&st, MF_KEY_ALT) == MF_ACT_NONE);
    CHECK(st.screen == MF_SCR_HOME && st.cursor == 0);
    render(&st);
    CHECK(row_is(0, " M-FILM | HOME"));
    CHECK(row_blank(1));
    CHECK(row_is(2, "  NO FILM LOADED"));
    CHECK(row_is(3, "  Load a film to start counting frames."));
    CHECK(row_is(6, "> Load film"));
    CHECK(row_is(7, "  Darkroom"));
    CHECK(row_blank(8));
    /* Build id testers read off the screen: version, CHDK family, git hash ("pc nogit" on the PC) */
    CHECK(row_is(13, "  M-Film " MF_VERSION_STR " " MF_BUILD_FAMILY " " MF_GIT_HASH));
    CHECK(g_fr.fg[13][2] == MF_COL_TEXT_DIM);
    CHECK(row_is(14, " [SET] Open   [MENU] Close"));
    CHECK(grid_ascii_ok());
    CHECK(mf_menu_key(&st, MF_KEY_DOWN) == MF_ACT_NONE && st.cursor == 1);
    CHECK(mf_menu_key(&st, MF_KEY_DOWN) == MF_ACT_NONE && st.cursor == 1);   /* no wrap */
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_LIST_ROLLS && st.screen == MF_SCR_ROLLS);
    mf_menu_key(&st, MF_KEY_MENU);
    CHECK(st.screen == MF_SCR_HOME && st.cursor == 0);                      /* always the first row */
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.screen == MF_SCR_LOAD);

    /* S1: roll in the camera -> Continue shooting / Load new film / Darkroom */
    demo_state(&st);
    mf_menu_key(&st, MF_KEY_ALT);
    render(&st);
    CHECK(row_is(0, " M-FILM | HOME"));
    CHECK(row_is(2, "  IN CAMERA"));
    CHECK(row_is(3, "  Portra 400                     Roll 012"));
    CHECK(row_is(4, "  Frame 14 of 36                  22 left"));
    CHECK(row_is(6, "> Continue shooting"));
    CHECK(row_is(7, "  Load new film"));
    CHECK(row_is(8, "  Darkroom"));
    CHECK(row_is(14, " [SET] Open   [MENU] Close"));
    CHECK(g_fr.fg[2][2] == MF_COL_TEXT_DIM && g_fr.fg[3][2] == MF_COL_TEXT && g_fr.fg[4][34] == MF_COL_TEXT_DIM);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_CLOSE && st.screen == MF_SCR_SHOOT);
    mf_menu_key(&st, MF_KEY_ALT);
    mf_menu_key(&st, MF_KEY_DOWN);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.screen == MF_SCR_LOAD);
    mf_menu_key(&st, MF_KEY_MENU);
    mf_menu_key(&st, MF_KEY_DOWN);
    mf_menu_key(&st, MF_KEY_DOWN);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_LIST_ROLLS && st.screen == MF_SCR_ROLLS);
    mf_menu_key(&st, MF_KEY_MENU);
    CHECK(mf_menu_key(&st, MF_KEY_MENU) == MF_ACT_CLOSE && st.screen == MF_SCR_SHOOT);

    /* Full roll: row 4 says so and the cursor starts on Load new film */
    mf_menu_set_roll(&st, 1, 12, 0, 36, 36);
    mf_menu_key(&st, MF_KEY_ALT);
    render(&st);
    CHECK(st.cursor == 1);
    CHECK(row_is(4, "  Roll finished - load new film"));
    CHECK(row_is(6, "  Continue shooting"));
    CHECK(row_is(7, "> Load new film"));
}

static void test_menu_hud_s0(void) {
    mf_menu_state_t st;
    mf_menu_init(&st);
    render(&st);
    CHECK(row_is(0, " No film - ALT to load "));
    CHECK(g_fr.fg[0][1] == MF_COL_TEXT_DIM && g_fr.bg[0][0] == MF_COL_BG && g_fr.bg[0][22] == MF_COL_BG);
    CHECK(g_fr.bg[0][23] == MF_COL_CLEAR && row_bg_all(1, MF_COL_CLEAR) && row_bg_all(14, MF_COL_CLEAR));

    demo_state(&st);
    render(&st);
    CHECK(row_is(0, " Portra 400  14/36 "));                 /* #Portra 400  14/36# */
    CHECK(g_fr.bg[0][18] == MF_COL_BG && g_fr.bg[0][19] == MF_COL_CLEAR && g_fr.fg[0][1] == MF_COL_TEXT);
    for (int i = 0; i < 30; ++i) mf_menu_count_frame(&st);
    CHECK(st.shot == 36);
    render(&st);
    CHECK(row_is(0, " Portra 400  36/36 FULL "));
    mf_menu_show_error(&st, MF_ERR_LOG);
    mf_menu_key(&st, MF_KEY_ALT);
    CHECK(st.screen == MF_SCR_SHOOT);
    render(&st);
    CHECK(row_is(0, " ROLL NOT SAVED "));
    CHECK(g_fr.bg[0][0] == MF_COL_ERROR && g_fr.bg[0][15] == MF_COL_ERROR && g_fr.bg[0][16] == MF_COL_CLEAR);
}

static void test_menu_load_screens(void) {
    mf_menu_state_t st;
    demo_state(&st);
    mf_menu_key(&st, MF_KEY_ALT);
    mf_menu_key(&st, MF_KEY_DOWN);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_LOAD && st.load_film == 0 && st.load_exposures == 36);
    render(&st);
    CHECK(row_is(0, " M-FILM | LOAD FILM"));
    CHECK(row_is(2, "  Film"));
    CHECK(row_is(3, "> Portra 400                    C-41"));
    CHECK(row_is(4, "  Gold 200                      C-41"));
    CHECK(row_is(5, "  Ektar 100                     C-41"));
    CHECK(row_is(6, "  Superia 400                   C-41"));
    CHECK(row_is(7, "  HP5 Plus                      B&W"));
    CHECK(row_is(8, "  Tri-X 400                     B&W"));
    CHECK(row_is(9, "  1-6 of 8"));
    CHECK(row_is(10, "  Exposures          < 36 >"));
    CHECK(row_is(14, " [<>] 24/36   [SET] Load   [MENU] Back"));
    CHECK(row_bg_all(3, MF_COL_ACCENT) && g_fr.fg[3][4] == MF_COL_BG);
    CHECK(row_bg_all(0, MF_COL_PANEL) && row_bg_all(14, MF_COL_PANEL) && g_fr.fg[14][1] == MF_COL_TEXT_DIM);
    CHECK(grid_ascii_ok());

    mf_menu_key(&st, MF_KEY_RIGHT);
    render(&st);
    CHECK(row_is(10, "  Exposures          < 24 >"));
    mf_menu_key(&st, MF_KEY_LEFT);
    CHECK(st.load_exposures == 36);
    for (int i = 0; i < 9; ++i) mf_menu_key(&st, MF_KEY_WHEEL_DOWN);
    CHECK(st.load_film == MF_FILM_COUNT - 1);                                /* no wrap */
    render(&st);
    CHECK(row_is(3, "  CineStill 800T                C-41"));
    CHECK(row_is(4, "> Velvia 50                     E-6"));
    CHECK(row_blank(5));
    CHECK(row_is(9, "  7-8 of 8"));
    for (int i = 0; i < 6; ++i) mf_menu_key(&st, MF_KEY_UP);
    CHECK(st.load_film == 1);                                               /* Gold 200 */

    /* S3: the open roll is not full */
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.screen == MF_SCR_CONFIRM_END);
    render(&st);
    CHECK(row_is(0, " M-FILM | LOAD FILM"));
    CHECK(row_is(2, "  End roll 012 now?"));
    CHECK(row_is(4, "  Portra 400 - 14 of 36 shot."));
    CHECK(row_is(5, "  The 14 frames stay on the card and can"));
    CHECK(row_is(6, "  still be developed."));
    CHECK(row_is(8, "  New roll: Gold 200, 36 exposures"));
    CHECK(row_is(14, " [SET] End and load   [MENU] Cancel"));
    CHECK(mf_menu_key(&st, MF_KEY_MENU) == MF_ACT_NONE && st.screen == MF_SCR_LOAD && st.load_film == 1);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(mf_menu_key(&st, MF_KEY_ALT) == MF_ACT_CLOSE && st.roll_number == 12);    /* ALT: no load */
    mf_menu_key(&st, MF_KEY_ALT);
    mf_menu_key(&st, MF_KEY_DOWN);
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_key(&st, MF_KEY_DOWN);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_LOAD_ROLL);
    CHECK(st.screen == MF_SCR_HOME && st.cursor == 0 && st.roll_number == 13 && st.shot == 0);
    CHECK(st.film == mf_film_find("gold200") && st.exposures == 36);
    render(&st);
    CHECK(row_is(3, "  Gold 200                       Roll 013"));
    CHECK(row_is(4, "  Frame 0 of 36                   36 left"));

    /* Full roll or no roll: SET loads at once, no S3 */
    mf_menu_set_roll(&st, 1, 13, 1, 24, 24);
    mf_menu_key(&st, MF_KEY_ALT);
    mf_menu_key(&st, MF_KEY_ALT);
    CHECK(st.screen == MF_SCR_HOME && st.cursor == 1);                       /* full: Load new film */
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_LOAD && st.load_film == 1);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_LOAD_ROLL && st.roll_number == 14);
    mf_menu_init(&st);
    mf_menu_key(&st, MF_KEY_ALT);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_LOAD_ROLL && st.roll_open == 1 && st.roll_number == 1);

    /* E-LOG after loading: S11, SET back to S1, S0 warns */
    mf_menu_show_error(&st, MF_ERR_LOG);
    render(&st);
    CHECK(row_is(0, " M-FILM | ERROR                       E-LOG"));
    CHECK(row_is(2, "  Roll not saved"));
    CHECK(row_is(4, "  The roll record could not be written."));
    CHECK(row_is(7, "  Frames may be missing from this roll."));
    CHECK(row_is(8, "  Check the card space."));
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_HOME && st.log_failed == 1);
}

static void test_menu_darkroom_screens(void) {
    mf_menu_state_t st;
    demo_state(&st);
    mf_menu_key(&st, MF_KEY_ALT);
    mf_menu_key(&st, MF_KEY_DOWN);
    mf_menu_key(&st, MF_KEY_DOWN);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_LIST_ROLLS);

    /* Empty card */
    render(&st);
    CHECK(row_is(0, " M-FILM | DARKROOM"));
    CHECK(row_is(3, "  No rolls on this card."));
    CHECK(row_is(4, "  Load film and shoot first."));
    CHECK(row_is(14, " [MENU] Back"));
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.screen == MF_SCR_ROLLS);

    /* S4 */
    demo_rolls(&st);
    render(&st);
    CHECK(row_is(0, " M-FILM | DARKROOM"));
    CHECK(row_is(2, "  Rolls on this card"));
    CHECK(row_is(3, "> Roll 012  Portra 400   14 fr  IN CAMERA"));
    CHECK(row_is(4, "  Roll 011  Gold 200      8 fr"));
    CHECK(row_is(5, "  Roll 010  HP5 Plus     36 fr"));
    CHECK(row_is(6, "  Roll 009  Ektar 100    24 fr"));
    CHECK(row_is(11, "  Develops one frame at a time, size S."));
    CHECK(row_blank(12));
    CHECK(row_is(14, " [SET] Frames   [MENU] Back"));
    CHECK(grid_ascii_ok());

    /* More than 8 rolls: pages of 8 and a position line */
    mf_roll_item_t many[20];
    for (int i = 0; i < 20; ++i) {
        many[i].number = 20 - i;
        many[i].film = i % MF_FILM_COUNT;
        many[i].frames = 36;
        many[i].in_camera = (i == 0);
    }
    mf_menu_set_rolls(&st, many, 20);
    mf_menu_key(&st, MF_KEY_RIGHT);
    CHECK(st.roll_sel == 8);
    render(&st);
    CHECK(row_is(3, "> Roll 012  Portra 400   36 fr"));
    CHECK(row_is(12, "  9-16 of 20"));
    mf_menu_key(&st, MF_KEY_RIGHT);
    mf_menu_key(&st, MF_KEY_RIGHT);
    CHECK(st.roll_sel == 19);
    render(&st);
    CHECK(row_is(6, "> Roll 001  Superia 400  36 fr"));
    CHECK(row_is(12, "  17-20 of 20"));
    mf_menu_key(&st, MF_KEY_LEFT);
    CHECK(st.roll_sel == 11);

    /* S5 */
    open_frames(&st);
    render(&st);
    CHECK(row_is(0, " M-FILM | ROLL 012 | PORTRA 400"));
    CHECK(row_is(2, "  Frame  File            Print"));
    CHECK(row_is(3, "> 01     IMG_0101.CR2    S"));
    CHECK(row_is(4, "  02     IMG_0102.CR2    -"));
    CHECK(row_is(5, "  03     IMG_0103.CR2    -"));
    CHECK(row_is(6, "  04     IMG_0104.CR2    NO RAW"));
    CHECK(row_is(7, "  05     IMG_0105.CR2    -"));
    CHECK(row_is(10, "  08     IMG_0108.CR2    -"));
    CHECK(row_blank(11));
    CHECK(row_is(12, "  1-8 of 14"));
    CHECK(row_is(14, " [<>] Page   [SET] Develop   [MENU] Back"));
    CHECK(g_fr.fg[6][25] == MF_COL_TEXT_DIM);
    CHECK(grid_ascii_ok());
    mf_menu_key(&st, MF_KEY_RIGHT);
    render(&st);
    CHECK(st.selected_frame == 8);
    CHECK(row_is(3, "> 09     IMG_0109.CR2    -"));
    CHECK(row_is(8, "  14     IMG_0114.CR2    -"));
    CHECK(row_is(12, "  9-14 of 14"));
    mf_menu_key(&st, MF_KEY_LEFT);
    CHECK(st.selected_frame == 0);

    /* NO RAW frame: SET -> S11 E-NOCR2, SET -> back to the same frame on S5 */
    for (int i = 0; i < 3; ++i) mf_menu_key(&st, MF_KEY_DOWN);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.screen == MF_SCR_ERROR);
    render(&st);
    CHECK(row_is(0, " M-FILM | ERROR                     E-NOCR2"));
    CHECK(row_is(2, "  RAW file not found"));
    CHECK(row_is(4, "  IMG_0104.CR2 is not on the card."));
    CHECK(row_is(7, "  Set image quality to RAW or RAW+JPEG"));
    CHECK(row_is(8, "  before shooting."));
    CHECK(row_is(14, " [SET] OK"));
    CHECK(row_bg_all(0, MF_COL_ERROR));
    mf_menu_key(&st, MF_KEY_MENU);
    CHECK(st.screen == MF_SCR_FRAMES && st.selected_frame == 3);
    mf_menu_key(&st, MF_KEY_MENU);
    CHECK(st.screen == MF_SCR_ROLLS);
}

static void test_menu_size_auto_mode(void) {
    mf_menu_state_t st;
    open_frames(&st);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_ENTER_SIZE && st.screen == MF_SCR_SIZE);

    /* Mode B: 1.5 MB free, 512 KB block, 900 KB Canon heap */
    mf_menu_enter_size(&st, 1536u * 1024u, 512u * 1024u, 900u * 1024u, 64u * 1024u, 80);
    CHECK(st.dev_mode == MF_DEV_MODE_B_STREAMING_S);
    render(&st);
    CHECK(row_is(0, " M-FILM | DEVELOP | FRAME 01"));
    CHECK(row_is(2, "  Portra 400   Roll 012   Frame 01 of 14"));
    CHECK(row_is(3, "  IMG_0101.CR2"));
    CHECK(row_is(5, "  Print size"));
    CHECK(row_is(6, "> (*) S   720 x 480"));
    CHECK(row_is(7, "      M   --                       IN DEV"));
    CHECK(row_is(8, "      L   --                       IN DEV"));
    CHECK(row_is(10, "  M and L are in development."));
    CHECK(row_is(11, "  This test version develops S only."));
    CHECK(row_is(12, "  Replaces the earlier S print."));           /* frame 01 already has S */
    CHECK(row_is(14, " [SET] Develop S   [MENU] Back"));
    CHECK(row_bg_all(6, MF_COL_ACCENT));
    CHECK(g_fr.fg[7][6] == MF_COL_DISABLED && g_fr.fg[7][10] == MF_COL_DISABLED && g_fr.fg[7][35] == MF_COL_TEXT_DIM);
    CHECK(row_is(9, ""));                                               /* known camera: no warning */
    CHECK(grid_ascii_ok());

    /* A frame from a camera model without colour data: S6 warns on row 9, in the error colour */
    mf_menu_set_unknown_camera(&st, 1);
    render(&st);
    CHECK(row_is(9, "  Unknown camera: colours may be wrong."));
    CHECK(g_fr.fg[9][2] == MF_COL_ERROR);
    CHECK(row_is(10, "  M and L are in development.") && row_is(14, " [SET] Develop S   [MENU] Back"));
    CHECK(grid_ascii_ok());
    /* Entering S6 again (another frame) clears the warning until the module checks that frame */
    mf_menu_enter_size(&st, 1536u * 1024u, 512u * 1024u, 900u * 1024u, 64u * 1024u, 80);
    CHECK(st.unknown_camera == 0);
    render(&st);
    CHECK(row_is(9, ""));

    /* Repeated UP/DOWN/WHEEL on S6 MUST keep the cursor on S */
    for (int i = 0; i < 6; ++i) {
        CHECK(mf_menu_key(&st, MF_KEY_DOWN) == MF_ACT_NONE);
        CHECK(mf_menu_key(&st, MF_KEY_WHEEL_DOWN) == MF_ACT_NONE);
        CHECK(mf_menu_key(&st, MF_KEY_UP) == MF_ACT_NONE);
        CHECK(st.selected_size == MF_SIZE_S && st.cursor == 0);
    }

    /* Mode C from a fragmented heap: 540 x 360 */
    mf_menu_enter_size(&st, 900u * 1024u, 120u * 1024u, 900u * 1024u, 64u * 1024u, 80);
    CHECK(st.dev_mode == MF_DEV_MODE_C_FALLBACK_S_LITE);
    render(&st);
    CHECK(row_is(6, "> (*) S   540 x 360"));

    /* Plenty of EXMEM but the Canon system heap below its floor -> E-MEM on SET */
    mf_menu_enter_size(&st, 4096u * 1024u, 2048u * 1024u, 300u * 1024u, 64u * 1024u, 80);
    CHECK(st.dev_mode == MF_DEV_MODE_NONE);
    render(&st);
    CHECK(row_is(6, "> (*) S   720 x 480"));
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.screen == MF_SCR_ERROR && st.last_err == MF_ERR_MEM);
    render(&st);
    CHECK(row_is(0, " M-FILM | ERROR                       E-MEM"));
    CHECK(row_is(2, "  Not enough memory"));
    CHECK(row_is(4, "  There is not enough free memory to"));
    CHECK(row_is(5, "  develop this frame."));
    CHECK(row_is(7, "  Turn the camera off and on, then try"));
    CHECK(row_is(8, "  again. The RAW file is not changed."));
    CHECK(row_is(14, " [SET] OK"));
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_FRAMES);

    /* Card, then battery */
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_enter_size(&st, 1536u * 1024u, 512u * 1024u, 900u * 1024u, 1000u, 80);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.last_err == MF_ERR_CARD);
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_enter_size(&st, 1536u * 1024u, 512u * 1024u, 900u * 1024u, 64u * 1024u, 5);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.last_err == MF_ERR_BATT);
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_enter_size(&st, 1536u * 1024u, 512u * 1024u, 900u * 1024u, 64u * 1024u, -1);   /* unknown */
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_START_DEV_S && st.screen == MF_SCR_DEV);
}

static void test_menu_progress_throttle(void) {
    mf_menu_state_t st;
    open_frames(&st);
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_enter_size(&st, 1536u * 1024u, 512u * 1024u, 900u * 1024u, 64u * 1024u, 80);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_START_DEV_S);

    /* Screen change: redraw at once */
    CHECK(mf_menu_need_redraw(&st, 1000u) == 1);
    mf_menu_drawn(&st, 1000u);
    CHECK(mf_menu_need_redraw(&st, 5000u) == 0);

    /* Progress: not more often than every 500 ms */
    mf_menu_set_progress(&st, 2, 48);
    CHECK(mf_menu_need_redraw(&st, 1001u) == 0);
    CHECK(mf_menu_need_redraw(&st, 1499u) == 0);
    CHECK(mf_menu_need_redraw(&st, 1500u) == 1);
    mf_menu_drawn(&st, 1500u);
    mf_menu_set_progress(&st, 2, 49);
    mf_menu_set_progress(&st, 2, 50);
    CHECK(mf_menu_need_redraw(&st, 1700u) == 0);
    CHECK(mf_menu_need_redraw(&st, 2000u) == 1);
    mf_menu_set_progress(&st, 2, 48);                           /* never backwards */
    CHECK(st.dev_percent == 50 && st.dev_step == 2);
    st.dev_percent = 48;                                         /* the wireframe value */

    render(&st);
    CHECK(row_is(0, " M-FILM | DEVELOPING"));
    CHECK(row_is(2, "  Portra 400   Roll 012   Frame 01"));
    CHECK(row_is(3, "  Size S  720 x 480"));
    CHECK(row_is(5, "  Step 2 of 4"));
    CHECK(row_is(6, "  Developing"));
    CHECK(row_is(8, "                     48%"));
    CHECK(row_blank(9));
    CHECK(row_is(11, "  Keep the camera on."));
    CHECK(row_is(14, " [MENU] Stop"));
    CHECK(g_fr.big_row == 8 && g_fr.big_col == 21 && g_fr.big_len == 3 && g_fr.fg[8][21] == MF_COL_ACCENT);
    CHECK(grid_ascii_ok());

    /* Tick counter wrap-around */
    mf_menu_drawn(&st, 0xFFFFFF00u);
    mf_menu_set_progress(&st, 3, 70);
    CHECK(mf_menu_need_redraw(&st, 0xFFFFFFF0u) == 0);
    CHECK(mf_menu_need_redraw(&st, 0x000000F4u) == 1);           /* 500 ms after, past the wrap */
    render(&st);
    CHECK(row_is(6, "  Making JPEG"));

    /* S8: MENU continues at no lower % */
    mf_menu_drawn(&st, 10000u);
    CHECK(mf_menu_key(&st, MF_KEY_MENU) == MF_ACT_NONE && st.screen == MF_SCR_CONFIRM_STOP);
    CHECK(mf_menu_need_redraw(&st, 10001u) == 1);
    render(&st);
    CHECK(row_is(0, " M-FILM | DEVELOPING"));
    CHECK(row_is(2, "  Stop developing frame 01?"));
    CHECK(row_is(4, "  Nothing is saved for this frame."));
    CHECK(row_is(5, "  The RAW file is not changed."));
    CHECK(row_is(14, " [SET] Stop   [MENU] Keep going"));
    CHECK(mf_menu_key(&st, MF_KEY_ALT) == MF_ACT_NONE && st.screen == MF_SCR_CONFIRM_STOP);
    mf_menu_set_progress(&st, 3, 80);
    mf_menu_key(&st, MF_KEY_MENU);
    CHECK(st.screen == MF_SCR_DEV && st.dev_percent == 80);
    CHECK(mf_menu_key(&st, MF_KEY_ALT) == MF_ACT_NONE && st.screen == MF_SCR_DEV);

    /* S7b: locked, redraw on entry */
    mf_menu_drawn(&st, 20000u);
    mf_menu_enter_saving(&st, 92);
    CHECK(mf_menu_need_redraw(&st, 20001u) == 1);
    render(&st);
    CHECK(row_is(0, " M-FILM | SAVING"));
    CHECK(row_is(2, "  Portra 400   Roll 012   Frame 01"));
    CHECK(row_is(3, "  Size S  720 x 480"));
    CHECK(row_is(5, "  Step 4 of 4"));
    CHECK(row_is(6, "  Saving JPEG"));
    CHECK(row_is(8, "                     92%"));
    CHECK(row_is(11, "  Do not turn off the camera or open the"));
    CHECK(row_is(12, "  card door."));
    CHECK(row_is(14, " Saving - buttons are locked"));
    CHECK(mf_menu_key(&st, MF_KEY_MENU) == MF_ACT_NONE && mf_menu_key(&st, MF_KEY_ALT) == MF_ACT_NONE);
    CHECK(st.screen == MF_SCR_SAVING);
    mf_menu_set_progress(&st, 4, 100);
    render(&st);
    CHECK(g_fr.big_col == 20 && row_is(8, "                    100%"));

    /* S8 SET stops: S7 "Stopping..." until the task ends, then S5 on the same frame, nothing saved */
    st.screen = MF_SCR_DEV;
    mf_menu_key(&st, MF_KEY_MENU);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_ABORT_DEV && st.screen == MF_SCR_DEV && st.dev_stopping == 1);
    mf_menu_finish_dev(&st, MF_ERR_NONE, 1, NULL);
    CHECK(st.screen == MF_SCR_FRAMES && st.selected_frame == 0);
}

/* B1: one develop at a time. A stop keeps S7 locked until the task has really ended. */
static void test_menu_set_during_develop_rejected(void) {
    mf_menu_state_t st;
    open_frames(&st);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_ENTER_SIZE);
    mf_menu_enter_size(&st, 1536u * 1024u, 512u * 1024u, 900u * 1024u, 64u * 1024u, 80);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_START_DEV_S && st.dev_busy == 1 && st.dev_stopping == 0);
    mf_menu_dev_progress(&st, 2, 40, 0);
    CHECK(st.screen == MF_SCR_DEV && st.dev_step == 2 && st.dev_percent == 40);

    /* S8 SET: the stop is asked, S7 stays with "Stopping..." and every key is locked */
    CHECK(mf_menu_key(&st, MF_KEY_MENU) == MF_ACT_NONE && st.screen == MF_SCR_CONFIRM_STOP);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_ABORT_DEV);
    CHECK(st.screen == MF_SCR_DEV && st.dev_stopping == 1 && st.dev_busy == 1);
    render(&st);
    CHECK(row_is(0, " M-FILM | DEVELOPING"));
    CHECK(row_is(5, "  Step 2 of 4"));
    CHECK(row_is(11, "  Stopping..."));
    CHECK(row_is(12, "  Nothing is saved for this frame."));
    CHECK(row_is(14, " Stopping - buttons are locked"));
    CHECK(grid_ascii_ok());
    const mf_key_t keys[] = { MF_KEY_SET, MF_KEY_MENU, MF_KEY_ALT, MF_KEY_UP, MF_KEY_DOWN, MF_KEY_LEFT,
                              MF_KEY_RIGHT, MF_KEY_WHEEL_UP, MF_KEY_WHEEL_DOWN };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        CHECK(mf_menu_key(&st, keys[i]) == MF_ACT_NONE);
        CHECK(st.screen == MF_SCR_DEV && st.dev_busy == 1);
    }

    /* SET on S6 while the last develop has not ended is refused: no second develop, no error */
    st.screen = MF_SCR_SIZE;
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE);
    CHECK(st.screen == MF_SCR_SIZE && st.dev_busy == 1 && mf_menu_take_error(&st) == MF_ERR_NONE);
    render(&st);
    CHECK(row_is(12, "  Stopping the last develop..."));
    CHECK(row_is(14, " [MENU] Back"));
    st.screen = MF_SCR_DEV;

    /* The task ends (canceled): S5 on the same frame, and SET on S6 works again */
    mf_menu_finish_dev(&st, MF_ERR_NONE, 1, NULL);
    CHECK(st.screen == MF_SCR_FRAMES && st.dev_busy == 0 && st.dev_stopping == 0 && st.selected_frame == 0);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_ENTER_SIZE);
    render(&st);
    CHECK(row_is(14, " [SET] Develop S   [MENU] Back"));
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_START_DEV_S && st.dev_busy == 1);

    /* A stop that comes too late (Step 4 already writing): S7b, then S9 with the print */
    mf_menu_key(&st, MF_KEY_MENU);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_ABORT_DEV);
    mf_menu_dev_progress(&st, 4, 90, 1);
    CHECK(st.screen == MF_SCR_SAVING && mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE);
    mf_menu_finish_dev(&st, MF_ERR_NONE, 0, "MF_1201S.JPG");
    CHECK(st.screen == MF_SCR_DONE && st.dev_busy == 0 && st.dev_stopping == 0);
    /* Progress after the end changes nothing */
    mf_menu_dev_progress(&st, 2, 10, 1);
    CHECK(st.screen == MF_SCR_DONE);
}

/* B1: M-Film opened again while the develop task runs goes back to S7 / S7b, state kept. */
static void test_menu_reopen_during_develop_returns_to_s7(void) {
    mf_menu_state_t st;
    open_frames(&st);
    mf_menu_key(&st, MF_KEY_DOWN);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_ENTER_SIZE);
    mf_menu_enter_size(&st, 1536u * 1024u, 512u * 1024u, 900u * 1024u, 64u * 1024u, 80);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_START_DEV_S);
    mf_menu_dev_progress(&st, 2, 55, 0);

    /* CHDK left the menu (ALT mode ended) while the task runs; the module keeps its state */
    st.screen = MF_SCR_SHOOT;
    CHECK(mf_menu_reopen(&st, 1, 0) == 1);
    CHECK(st.screen == MF_SCR_DEV && st.dev_busy == 1 && st.dev_percent == 55 && st.dev_step == 2);
    CHECK(st.roll_number == 12 && st.selected_frame == 1 && st.frame_count == 14);
    render(&st);
    CHECK(row_is(0, " M-FILM | DEVELOPING"));
    CHECK(row_is(2, "  Portra 400   Roll 012   Frame 02"));
    CHECK(row_is(8, "                     55%"));
    CHECK(row_is(14, " [MENU] Stop"));
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.screen == MF_SCR_DEV);

    /* Opened again during Step 4: S7b, keys locked */
    st.screen = MF_SCR_SHOOT;
    CHECK(mf_menu_reopen(&st, 1, 1) == 1);
    CHECK(st.screen == MF_SCR_SAVING && st.dev_step == 4 && st.dev_percent >= 85);
    CHECK(mf_menu_key(&st, MF_KEY_MENU) == MF_ACT_NONE && mf_menu_key(&st, MF_KEY_ALT) == MF_ACT_NONE);
    CHECK(st.screen == MF_SCR_SAVING);
    mf_menu_finish_dev(&st, MF_ERR_NONE, 0, "A/MFILM/PRINTS/R012/MF_1202S.JPG");
    CHECK(st.screen == MF_SCR_DONE && st.frames[1].print == MF_PRINT_S);

    /* Nothing runs: the host starts fresh, the menu is not touched */
    CHECK(mf_menu_reopen(&st, 0, 0) == 0 && st.screen == MF_SCR_DONE && st.dev_busy == 0);
}

/* N4: errors the menu finds itself go to the log once; E-MEM is checked before E-CARD (N8). */
static void test_menu_errors_for_log_and_check_order(void) {
    mf_menu_state_t st;
    open_frames(&st);
    CHECK(mf_menu_take_error(&st) == MF_ERR_NONE);
    /* Frame 04 has no RAW: E-NOCR2 on S5 */
    for (int i = 0; i < 3; ++i) mf_menu_key(&st, MF_KEY_DOWN);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.last_err == MF_ERR_NOCR2);
    CHECK(mf_menu_take_error(&st) == MF_ERR_NOCR2 && mf_menu_take_error(&st) == MF_ERR_NONE);
    mf_menu_key(&st, MF_KEY_SET);
    for (int i = 0; i < 3; ++i) mf_menu_key(&st, MF_KEY_UP);

    /* Memory, card and battery all fail: E-MEM first */
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_ENTER_SIZE);
    mf_menu_enter_size(&st, 500u * 1024u, 64u * 1024u, 300u * 1024u, 100u, 5);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.last_err == MF_ERR_MEM);
    CHECK(mf_menu_take_error(&st) == MF_ERR_MEM && mf_menu_take_error(&st) == MF_ERR_NONE);
    /* Then card (with the battery low too), then battery */
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_enter_size(&st, 1536u * 1024u, 512u * 1024u, 900u * 1024u, 100u, 5);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && mf_menu_take_error(&st) == MF_ERR_CARD);
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_enter_size(&st, 1536u * 1024u, 512u * 1024u, 900u * 1024u, 64u * 1024u, 5);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && mf_menu_take_error(&st) == MF_ERR_BATT);
    CHECK(st.dev_busy == 0);

    /* Errors the host found and logged itself (E-LOG, develop results) are not handed back */
    mf_menu_show_error(&st, MF_ERR_LOG);
    mf_menu_finish_dev(&st, MF_ERR_RAW, 0, NULL);
    CHECK(mf_menu_take_error(&st) == MF_ERR_NONE);
}

static void test_menu_done_view_error(void) {
    mf_menu_state_t st;
    open_frames(&st);
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_enter_size(&st, 1536u * 1024u, 512u * 1024u, 900u * 1024u, 64u * 1024u, 80);
    mf_menu_key(&st, MF_KEY_SET);

    /* Canceled: never S9 */
    mf_menu_finish_dev(&st, MF_ERR_NONE, 1, "MF_SHOULD_NOT_SHOW.JPG");
    CHECK(st.screen == MF_SCR_FRAMES && st.out_name[0] == '\0');

    /* Frame 02 developed: S9 shows the real file name, S5 then shows "S" */
    mf_menu_key(&st, MF_KEY_DOWN);
    mf_menu_key(&st, MF_KEY_SET);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_DEV);
    mf_menu_finish_dev(&st, MF_ERR_NONE, 0, "A/MFILM/PRINTS/R012/MF_1202S.JPG");
    CHECK(st.screen == MF_SCR_DONE && strcmp(st.out_name, "MF_1202S.JPG") == 0);
    render(&st);
    CHECK(row_is(0, " M-FILM | DONE"));
    CHECK(row_is(2, "  Saved"));
    CHECK(row_is(3, "  MF_1202S.JPG"));
    CHECK(row_is(4, "  Portra 400   Roll 012   Frame 02   S"));
    CHECK(row_is(6, "> View print"));
    CHECK(row_is(7, "  Develop another frame"));
    CHECK(row_is(8, "  Back to shooting"));
    CHECK(row_is(14, " [SET] Open   [MENU] Frames"));
    CHECK(grid_ascii_ok());

    /* S10 fallback info page (v0 default) */
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.screen == MF_SCR_VIEW);
    render(&st);
    CHECK(row_is(0, " M-FILM | PRINT | FRAME 02"));
    CHECK(row_is(2, "  MF_1202S.JPG"));
    CHECK(row_is(3, "  Size S  720 x 480"));
    CHECK(row_is(5, "  Open the JPEG on a computer to see it."));
    CHECK(row_is(14, " [SET] OK   [MENU] Back"));
    /* S10 preview: picture rows left to the host, PANEL bar at the bottom */
    st.preview_ok = 1;
    render(&st);
    for (int r = 0; r < 14; ++r) CHECK(row_blank(r) && row_bg_all(r, MF_COL_CLEAR));
    CHECK(row_is(14, " Frame 02  S  Preview colours limited  [MENU]"));
    CHECK(row_bg_all(14, MF_COL_PANEL));
    CHECK(mf_menu_key(&st, MF_KEY_MENU) == MF_ACT_NONE && st.screen == MF_SCR_DONE);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_NONE && st.screen == MF_SCR_DONE);

    /* MENU on S9 -> S5 with the developed frame marked S */
    CHECK(mf_menu_key(&st, MF_KEY_MENU) == MF_ACT_NONE && st.screen == MF_SCR_FRAMES && st.selected_frame == 1);
    render(&st);
    CHECK(row_is(4, "> 02     IMG_0102.CR2    S"));

    /* Develop another frame: cursor moves to the next frame */
    mf_menu_finish_dev(&st, MF_ERR_NONE, 0, "MF_1202S.JPG");
    mf_menu_key(&st, MF_KEY_DOWN);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_FRAMES && st.selected_frame == 2);

    /* Back to shooting closes M-Film */
    mf_menu_finish_dev(&st, MF_ERR_NONE, 0, "MF_1203S.JPG");
    mf_menu_key(&st, MF_KEY_DOWN);
    mf_menu_key(&st, MF_KEY_DOWN);
    CHECK(mf_menu_key(&st, MF_KEY_SET) == MF_ACT_CLOSE && st.screen == MF_SCR_SHOOT);

    /* Every error code renders a title, fits the grid, and SET goes where section 6 says */
    for (int e = MF_ERR_MEM; e <= MF_ERR_BATT; ++e) {
        mf_menu_finish_dev(&st, (mf_err_t)e, 0, NULL);
        CHECK(st.screen == MF_SCR_ERROR);
        render(&st);
        CHECK(grid_ascii_ok());
        CHECK(strstr(g_grid[0], mf_err_code((mf_err_t)e)) != NULL);
        CHECK(g_grid[2][2] != ' ' && row_is(14, " [SET] OK"));
        for (int r = 1; r < 14; ++r) CHECK(g_grid[r][43] == ' ' && g_grid[r][44] == ' ');
        mf_menu_key(&st, MF_KEY_SET);
        CHECK(st.screen == (e == MF_ERR_LOG ? MF_SCR_HOME : MF_SCR_FRAMES));
    }
    mf_menu_finish_dev(&st, MF_ERR_DEV, 0, NULL);
    render(&st);
    CHECK(row_is(7, "  Try again. If it happens again, send the"));
    CHECK(row_is(9, "  not changed."));

    CHECK(mf_size_is_enabled(MF_SIZE_S) == 1);
    CHECK(mf_size_is_enabled(MF_SIZE_M) == 0);
    CHECK(mf_size_is_enabled(MF_SIZE_L) == 0);
    CHECK(strcmp(mf_size_status_tag(MF_SIZE_M), "IN DEV") == 0);
    CHECK(strcmp(mf_size_status_tag(MF_SIZE_L), "IN DEV") == 0);
}

static void test_film_catalog(void) {
    for (int i = 0; i < MF_FILM_COUNT; ++i) {
        CHECK(strlen(MF_FILMS[i].name) <= 14);
        CHECK(strlen(MF_FILMS[i].list_name) <= 12);
        CHECK(mf_film_find(MF_FILMS[i].key) == i);
        CHECK(MF_FILMS[i].lut_index >= 0 && MF_FILMS[i].lut_index < 32);
    }
    CHECK(mf_film_find("nope") == -1 && mf_film_find(NULL) == -1);
    CHECK(MF_FILMS[mf_film_find("velvia50")].slide == 1);
    CHECK(MF_FILMS[mf_film_find("portra400")].ev_q16 == 19661);    /* +0.3 EV */
    CHECK(MF_FILMS[mf_film_find("velvia50")].ev_q16 == -19661);
}

static void test_fmt_and_div64(void) {
    char b[16];
    CHECK(mf_snprintf(b, sizeof(b), "Roll %03d", 12) == 8 && strcmp(b, "Roll 012") == 0);
    CHECK(mf_snprintf(b, sizeof(b), "%d%%", 48) == 3 && strcmp(b, "48%") == 0);
    CHECK(mf_snprintf(b, sizeof(b), "[%-4s|%4s]", "ab", "cd") == 11 && strcmp(b, "[ab  |  cd]") == 0);
    CHECK(mf_snprintf(b, sizeof(b), "%d %u %x %c", -7, 7u, 255u, 'Z') == 9 && strcmp(b, "-7 7 ff Z") == 0);
    CHECK(mf_snprintf(b, sizeof(b), "%05d", -42) == 5 && strcmp(b, "-0042") == 0);
    CHECK(mf_snprintf(b, sizeof(b), "%d", (int)0x80000000u) == 11 && strcmp(b, "-2147483648") == 0);
    CHECK(mf_snprintf(b, 6, "%s", "truncated") == 9 && strcmp(b, "trunc") == 0);
    CHECK(mf_snprintf(b, sizeof(b), "%s", (const char *)NULL) == 0 && b[0] == '\0');
    /* what the film OS uses besides */
    CHECK(mf_snprintf(b, sizeof(b), "%+d %+d %+d", 3, -3, 0) == 8 && strcmp(b, "+3 -3 +0") == 0);
    CHECK(mf_snprintf(b, sizeof(b), "%+04d|%-+4d|", 7, 7) == 10 && strcmp(b, "+007|+7  |") == 0);
    CHECK(mf_snprintf(b, sizeof(b), "[%*d|%*d]", 4, 42, -4, 42) == 11 && strcmp(b, "[  42|42  ]") == 0);
    CHECK(mf_snprintf(b, sizeof(b), "[%.3s|%.*s|%5.2s]", "abcdef", 2, "xyz", "pq") == 14 && strcmp(b, "[abc|xy|   pq]") == 0);
    {
        const char raw[3] = { 'a', 'b', 'c' };      /* a precision reads no further than itself */
        CHECK(mf_snprintf(b, sizeof(b), "%.3s", raw) == 3 && strcmp(b, "abc") == 0);
    }

    unsigned long long seed = 0x9E3779B97F4A7C15ull;
    for (int i = 0; i < 20000; ++i) {
        seed = seed * 6364136223846793005ull + 1442695040888963407ull;
        uint64_t n = (i & 1) ? seed : (seed >> (i % 61));
        uint32_t d = (uint32_t)(seed >> 33) >> (i % 31);
        if (d == 0) d = 1;
        CHECK(mf_udiv64_32(n, d) == n / d);
        int64_t s = (int64_t)n >> (i % 7);
        CHECK(mf_sdiv64_32(s, d) == s / (int64_t)d);
    }
    CHECK(mf_udiv64_32(123u, 0u) == 0u);
    CHECK(mf_sdiv64_32(-7, 2u) == -3);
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
    mf_menu_init(&menu);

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

/* A flat grey picture inside [x0, x1) x [y0, y1), bright red outside it; records the rows read */
typedef struct {
    synth_raw_t s;
    int x0, x1, y0, y1;
    int min_y, max_y;
} framed_raw_t;

static int framed_read_row(void *ctx, int y, uint16_t *row_buf) {
    framed_raw_t *f = (framed_raw_t *)ctx;
    if (!synth_read_row(&f->s, y, row_buf)) return 0;
    if (y < f->min_y) f->min_y = y;
    if (y > f->max_y) f->max_y = y;
    for (int x = 0; x < f->s.width; ++x) {
        if (x >= f->x0 && x < f->x1 && y >= f->y0 && y < f->y1) continue;
        int ch = LAYOUT[f->s.data_cfa][y & 1][x & 1];
        row_buf[x] = (uint16_t)(f->s.black + ((ch == 0 ? 900 : 20) * (f->s.white - f->s.black)) / 1000);
    }
    return 1;
}

static void test_non_3_2_sensor_prints_its_centred_3_2_part(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/aspect.CR2";
    const char *out = "tests/out/MF_ASPECT.JPG";
    write_fake_cr2(cr2);

    /* Reference: a 3:2 flat grey picture */
    synth_raw_t ref_s = { 1440, 960, 511, 4095, -1, SCENE_FLAT, MF_CFA_RGGB };
    mf_raw_source_t ref_src = synth_source(&ref_s, 12, MF_CFA_RGGB);
    memset(ref_src.wb_q12, 0, sizeof(ref_src.wb_q12));
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 534u * 1024u);
    mf_dev_request_t req;
    request_defaults(&req, cr2, out, &ref_src);
    mf_dev_result_t ref = mf_dev_s_run(&req, &tr);
    CHECK(ref.err == MF_ERR_NONE);
    CHECK(LEAK_FREE(tr));

    /* 4:3 (red above and below the 3:2 band) and 16:9 (red left and right of it) */
    const int sizes[2][6] = {
        /* w, h, x0, x1, y0, y1 */
        { 1440, 1080, 0, 1440, 60, 1020 },
        { 1920, 1080, 150, 1770, 0, 1080 },
    };
    for (int i = 0; i < 2; ++i) {
        framed_raw_t f;
        memset(&f, 0, sizeof(f));
        f.s = (synth_raw_t){ sizes[i][0], sizes[i][1], 511, 4095, -1, SCENE_FLAT, MF_CFA_RGGB };
        f.x0 = sizes[i][2]; f.x1 = sizes[i][3]; f.y0 = sizes[i][4]; f.y1 = sizes[i][5];
        f.min_y = 1 << 30; f.max_y = -1;
        mf_raw_source_t src = synth_source(&f.s, 12, MF_CFA_RGGB);
        memset(src.wb_q12, 0, sizeof(src.wb_q12));
        src.ctx = &f;
        src.read_row = framed_read_row;
        request_defaults(&req, cr2, out, &src);
        mf_dev_result_t r = mf_dev_s_run(&req, &tr);
        CHECK(r.err == MF_ERR_NONE);
        CHECK(r.out_width == MF_S_WIDTH && r.out_height == MF_S_HEIGHT);
        printf("  [INFO] %dx%d sensor -> centred 3:2 print: mean RGB = %d %d %d (3:2 reference %d %d %d), rows %d..%d\n",
               f.s.width, f.s.height, r.mean_rgb[0], r.mean_rgb[1], r.mean_rgb[2],
               ref.mean_rgb[0], ref.mean_rgb[1], ref.mean_rgb[2], f.min_y, f.max_y);
        for (int c = 0; c < 3; ++c) CHECK(abs(r.mean_rgb[c] - ref.mean_rgb[c]) <= 1);
        CHECK(f.min_y == f.y0 && f.max_y == f.y1 - 1);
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
    /* One byte more than a film table: not a LOOKnn.LUT */
    const char *lut_long = "tests/out/LOOKLONG.LUT";
    f = fopen(lut_long, "wb");
    CHECK(f != NULL);
    fwrite("FOL1\0\0\0\0", 1, 8, f);
    for (int i = 0; i < MF_LUT_BYTES + 1; ++i) fputc(77, f);
    fclose(f);
    CHECK(mf_dev_load_lut(lut_long, lut) == MF_ERR_DEV);
    remove(lut_long);
    /* NULL: neutral print, the same for the three colours, rising with the grid */
    CHECK(mf_dev_load_lut(NULL, lut) == MF_ERR_NONE);
    CHECK(lut[0] == 0 && lut[MF_LUT_BYTES - 1] == 255);
    size_t mid = ((size_t)(16 * MF_LUT_GRID + 16) * MF_LUT_GRID + 16) * 3u;
    CHECK(lut[mid] == lut[mid + 1] && lut[mid + 1] == lut[mid + 2] && lut[mid] > 0 && lut[mid] < 255);

    /* Tetrahedral lookup against a plain reference on a table that is not the identity: walk from
     * the cell's base corner along the axes in order of their fractions (largest first). */
    uint32_t seed = 12345u;
    for (int i = 0; i < MF_LUT_BYTES; ++i) {
        seed = seed * 1103515245u + 12345u;
        lut[i] = (uint8_t)(seed >> 16);
    }
    for (int t = 0; t < 20000; ++t) {
        int pl[3];
        for (int c = 0; c < 3; ++c) {
            seed = seed * 1103515245u + 12345u;
            pl[c] = (int)((seed >> 8) % (uint32_t)(32 * 256));    /* 0 .. 32 * 256 - 1 */
        }
        if (t < 8) { pl[0] = (t & 1) ? 32 * 256 - 1 : 0; pl[1] = (t & 2) ? 4096 : 0; pl[2] = (t & 4) ? 255 : 0; }
        int base[3], fr3[3], ord[3] = { 0, 1, 2 };
        for (int c = 0; c < 3; ++c) { base[c] = pl[c] >> 8; fr3[c] = pl[c] & 255; }
        for (int a = 0; a < 2; ++a)          /* order axes by fraction, largest first */
            for (int b = 0; b < 2 - a; ++b)
                if (fr3[ord[b]] < fr3[ord[b + 1]]) { int tmp = ord[b]; ord[b] = ord[b + 1]; ord[b + 1] = tmp; }
        int corner[4][3], w[4];
        for (int c = 0; c < 3; ++c) corner[0][c] = base[c];
        for (int k = 1; k < 4; ++k) {
            for (int c = 0; c < 3; ++c) corner[k][c] = corner[k - 1][c];
            corner[k][ord[k - 1]]++;
        }
        w[0] = 256 - fr3[ord[0]];
        w[1] = fr3[ord[0]] - fr3[ord[1]];
        w[2] = fr3[ord[1]] - fr3[ord[2]];
        w[3] = fr3[ord[2]];
        uint8_t got[3];
        mf_dev_lut_apply(lut, pl[0], pl[1], pl[2], got);
        for (int c = 0; c < 3; ++c) {
            int acc = 128;
            for (int k = 0; k < 4; ++k) {
                size_t at = ((size_t)(corner[k][2] * MF_LUT_GRID + corner[k][1]) * MF_LUT_GRID + corner[k][0]) * 3u;
                acc += w[k] * lut[at + (size_t)c];
            }
            CHECK(got[c] == (uint8_t)(acc >> 8));
        }
    }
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
        mf_menu_init(&menu);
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

static int forbidden_rename(const char *from, const char *to) {
    fprintf(stderr, "rename(%s, %s) in a jpg_ram develop\n", from, to);
    CHECK(0);
    return -1;
}

/* jpg_ram (the G7 X Mark II): the print is written once, whole, with no .TMP, .OLD or rename() */
static void test_direct_save_from_ram(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/direct.CR2";
    const char *ref = "tests/out/MF_DREF.JPG";
    const char *out = "tests/out/MF_DIR.JPG";
    const char *tmp = "tests/out/MF_DIR.TMP";
    const char *old = "tests/out/MF_DIR.OLD";
    static uint8_t ram[MF_JPG_RAM_BYTES + 16];
    write_fake_cr2(cr2);
    remove(out);
    remove(tmp);
    remove(old);

    synth_raw_t s = { 1440, 960, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src = synth_source(&s, 12, MF_CFA_RGGB);
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 534u * 1024u);
    mf_dev_request_t req;
    request_defaults(&req, cr2, ref, &src);
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_NONE);

    /* Byte for byte the print of the .TMP path, over an older print, and nothing past the buffer */
    mf_dev_set_rename_hook(forbidden_rename);
    write_text(out, "OLD_JPEG_SENTINEL");
    memset(ram, 0xA5, sizeof(ram));
    req.out_jpg_path = out;
    req.jpg_ram = ram;
    req.jpg_ram_cap = MF_JPG_RAM_BYTES;
    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && r.jpg_bytes > 0);
    CHECK(file_equal(out, ref));
    CHECK(!file_exists(tmp) && !file_exists(old));
    for (int i = 0; i < 16; ++i) CHECK(ram[MF_JPG_RAM_BYTES + i] == 0xA5);
    CHECK(LEAK_FREE(tr));

    /* Exactly enough room works; one byte less is E-MEM and leaves the print that was there */
    req.jpg_ram_cap = r.jpg_bytes;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_NONE);
    req.jpg_ram_cap = r.jpg_bytes - 1;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_MEM);
    CHECK(file_equal(out, ref));
    req.jpg_ram_cap = 100;                  /* not even the headers */
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_MEM);
    CHECK(file_equal(out, ref) && LEAK_FREE(tr));
    req.jpg_ram_cap = MF_JPG_RAM_BYTES;

    /* Stopped, or a damaged RAW: the card is not touched */
    remove(out);
    prog_ctx_t pc = { NULL, 0, 0, 0, 45 };
    req.cb_ctx = &pc;
    req.on_progress = cb_progress;
    req.should_cancel = cb_cancel;
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.canceled == 1 && !file_exists(out) && !file_exists(tmp));
    req.should_cancel = NULL;
    req.on_progress = NULL;
    s.fail_at_row = 958;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW);
    CHECK(!file_exists(out) && !file_exists(tmp));

    /* A folder that is not there: E-SAVE, as with .TMP */
    s.fail_at_row = -1;
    req.out_jpg_path = "tests/out/NODIR/MF_DIR.JPG";
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_SAVE && r.save_step == 6);    /* MFILM.LOG: "SAVE step 6 1" */
    req.out_jpg_path = out;

    /* The worst picture there is still fits in MF_JPG_RAM_BYTES */
    s.scene = SCENE_NOISE;
    r = mf_dev_s_run(&req, &tr);
    printf("  random colour print: %lu of %lu bytes\n", (unsigned long)r.jpg_bytes, (unsigned long)MF_JPG_RAM_BYTES);
    CHECK(r.err == MF_ERR_NONE && is_jpeg(out) && LEAK_FREE(tr));
    mf_dev_set_rename_hook(NULL);
    remove(cr2);
    remove(out);
    remove(ref);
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
    mf_dev_result_t r1 = mf_dev_s_run(&req, &tr);
    CHECK(r1.err == MF_ERR_SAVE && r1.save_step == 5);   /* MFILM.LOG: "SAVE step 5 0" */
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

/* Borrowed EXMEM (S95: 378 KB system heap, under the 400 KB floor): the develop takes every
 * buffer from one block and writes the same print as with malloc. */
static void test_borrowed_exmem_arena(void) {
    /* Mode choice: the arena size picks B or C; the 400 KB floor gives way to 128 KB */
    CHECK(mf_dev_pick_mode(378u * 1024u, 334u * 1024u, 378u * 1024u) == MF_DEV_MODE_NONE);   /* S95 probe */
    CHECK(mf_dev_pick_mode_borrowed(MF_RAM_BORROW_BYTES, 300u * 1024u) == MF_DEV_MODE_B_STREAMING_S);
    CHECK(mf_dev_pick_mode_borrowed(MF_RAM_MODE_B_WORK, 128u * 1024u) == MF_DEV_MODE_B_STREAMING_S);
    CHECK(mf_dev_pick_mode_borrowed(MF_RAM_MODE_B_WORK - 1u, 300u * 1024u) == MF_DEV_MODE_C_FALLBACK_S_LITE);
    CHECK(mf_dev_pick_mode_borrowed(MF_RAM_MODE_C_WORK, 300u * 1024u) == MF_DEV_MODE_C_FALLBACK_S_LITE);
    CHECK(mf_dev_pick_mode_borrowed(MF_RAM_MODE_C_WORK - 1u, 300u * 1024u) == MF_DEV_MODE_NONE);
    CHECK(mf_dev_pick_mode_borrowed(MF_RAM_BORROW_BYTES, 128u * 1024u - 1u) == MF_DEV_MODE_NONE);

    /* Allocator: 8-byte aligned cuts, zeroed, newest given back first, full arena refused */
    static unsigned char block[4096 + 8];
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 0);
    mf_mem_use_arena(&tr, block + 3, 4096);
    CHECK(tr.arena == block + 8 && tr.arena_size == 4088u);
    memset(block, 0xAB, sizeof(block));
    unsigned char *a = (unsigned char *)mf_mem_alloc(&tr, 5);
    unsigned char *b = (unsigned char *)mf_mem_alloc(&tr, 100);
    CHECK(a == tr.arena && b == tr.arena + 8 && tr.arena_used == 8u + 104u);
    CHECK(a[0] == 0 && a[4] == 0 && b[99] == 0);
    CHECK(mf_mem_alloc(&tr, 4000) == NULL && tr.arena_used == 112u);
    mf_mem_free(&tr, a, 5);                 /* not the newest: stays cut out */
    CHECK(tr.arena_used == 112u);
    mf_mem_free(&tr, b, 100);
    CHECK(tr.arena_used == 8u);
    CHECK(LEAK_FREE(tr));
    mf_mem_use_arena(&tr, NULL, 4096);
    CHECK(tr.arena == NULL);

    /* Develop: same JPEG from the arena as from malloc, arena empty again at the end */
    MKDIR("tests/out");
    const char *cr2 = "tests/out/borrow.CR2";
    write_fake_cr2(cr2);
    synth_raw_t s12 = { 1440, 960, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src = synth_source(&s12, 12, MF_CFA_RGGB);

    mf_dev_request_t req;
    request_defaults(&req, cr2, "tests/out/MF_HEAP_S.JPG", &src);
    mf_mem_tracker_t heap;
    mf_mem_init(&heap, 0);
    mf_dev_result_t r0 = mf_dev_s_run(&req, &heap);
    CHECK(r0.err == MF_ERR_NONE && r0.mode_used == MF_DEV_MODE_B_STREAMING_S);

    unsigned char *arena = (unsigned char *)malloc(MF_RAM_BORROW_BYTES);
    CHECK(arena != NULL);
    request_defaults(&req, cr2, "tests/out/MF_EXMEM_S.JPG", &src);
    req.free_ram_bytes = 305u * 1024u;      /* S95 with the module loaded */
    req.max_block_bytes = 260u * 1024u;
    req.sys_free_bytes = 305u * 1024u;
    mf_mem_init(&tr, 0);
    mf_mem_use_arena(&tr, arena, MF_RAM_BORROW_BYTES);
    mf_dev_result_t r1 = mf_dev_s_run(&req, &tr);
    CHECK(r1.err == MF_ERR_NONE && r1.mode_used == MF_DEV_MODE_B_STREAMING_S);
    CHECK(r1.out_width == MF_S_WIDTH && r1.out_height == MF_S_HEIGHT);
    CHECK(LEAK_FREE(tr) && tr.arena_used == 0);
    CHECK(tr.peak_bytes == heap.peak_bytes);
    CHECK(file_equal("tests/out/MF_HEAP_S.JPG", "tests/out/MF_EXMEM_S.JPG"));

    /* Without the arena the same request ends with E-MEM, as on the S95 today */
    mf_mem_init(&tr, 0);
    mf_dev_result_t r2 = mf_dev_s_run(&req, &tr);
    CHECK(r2.err == MF_ERR_MEM && LEAK_FREE(tr));

    /* An arena smaller than Mode B develops Mode C 540 x 360 */
    request_defaults(&req, cr2, "tests/out/MF_EXMEM_C.JPG", &src);
    req.sys_free_bytes = 305u * 1024u;
    mf_mem_init(&tr, 0);
    mf_mem_use_arena(&tr, arena, MF_RAM_MODE_C_WORK + 4096u);
    mf_dev_result_t r3 = mf_dev_s_run(&req, &tr);
    CHECK(r3.err == MF_ERR_NONE && r3.mode_used == MF_DEV_MODE_C_FALLBACK_S_LITE);
    CHECK(LEAK_FREE(tr) && tr.arena_used == 0);
    free(arena);
    printf("  [INFO] borrowed EXMEM: %u B block, Mode B print equal to the heap develop, Mode C peak %zu B\n",
           (unsigned)MF_RAM_BORROW_BYTES, tr.peak_bytes);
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

    /* Sliced files (G15, S110, G12, S95): 2 to 4 vertical strips. [2, 52, 56] ends strip 0 half way
     * through a JPEG row (52 x 100 samples = 32.5 rows of 160), so a strip cursor resumes mid-row. */
    static const int slice_set[3][3] = { { 1, 80, 80 }, { 2, 52, 56 }, { 3, 40, 40 } };
    int sliced_cases = 0;
    for (int ci = 0; ci < 2; ++ci) {
        for (int split = 1; split <= 2; ++split) {
            for (int si = 0; si < 3; ++si) {
                synth_cr2_t c = small_cr2(clrs_set[ci], split, 1, 12);
                memcpy(c.slices, slice_set[si], sizeof(c.slices));
                write_synth_cr2(path, &c);
                mf_cr2_info_t info;
                CHECK(mf_cr2_probe(path, &info) == MF_ERR_NONE);
                CHECK(info.sliced == 1 && info.raw_w == 160 && info.raw_h == 100);
                mf_mem_tracker_t tr;
                mf_mem_init(&tr, 0);
                mf_cr2_reader_t *rd = NULL;
                CHECK(mf_cr2_reader_open(&rd, path, &info, &tr) == MF_ERR_NONE);
                CHECK(mf_cr2_reader_bytes(rd) == tr.live_bytes);
                mf_raw_source_t s;
                mf_cr2_bind_source(&s, rd, &info);
                uint16_t row[112];
                for (int pass = 0; pass < 2; ++pass) {      /* the second pass reuses the strip starts */
                    for (int y = 0; y < info.crop_h; ++y) {
                        CHECK(s.read_row(s.ctx, y, row));
                        for (int x = 0; x < info.crop_w; ++x)
                            CHECK(row[x] == cr2_sample(&c, info.crop_t + y, info.crop_l + x));
                    }
                    CHECK(s.rewind(s.ctx));
                }
                CHECK(mf_cr2_reader_clamped(rd) == 0 && s.black_q4(s.ctx) == 512 * 16);
                mf_cr2_reader_close(rd, &tr);
                CHECK(LEAK_FREE(tr));
                sliced_cases++;
            }
        }
    }
    printf("  [INFO] sliced CR2: %d layouts (2/3/4 strips, a strip edge inside a JPEG row) bit-exact on 2 passes\n",
           sliced_cases);

    {
        mf_cr2_info_t info;
        synth_cr2_t c = small_cr2(2, 1, 1, 12);
        /* Refused sliced headers: predictor other than 1, strips that do not add up to the sensor
         * width, a strip width that splits a pixel's components, more than 4 strips */
        static const int bad_slices[4][3] = { { 1, 80, 80 }, { 1, 80, 72 }, { 1, 81, 79 }, { 4, 32, 32 } };
        for (int i = 0; i < 4; ++i) {
            c = small_cr2(2, 1, i == 0 ? 2 : 1, 12);
            memcpy(c.slices, bad_slices[i], sizeof(c.slices));
            write_synth_cr2(path, &c);
            CHECK(mf_cr2_probe(path, &info) == MF_ERR_RAW);
        }

        /* G16: an unsliced file whose cr2_slice width (156) is not the row width (160, from
         * SensorInfo): the tag is ignored and the rows decode bit-exact */
        c = small_cr2(2, 1, 1, 12);
        c.slices[2] = 156;
        write_synth_cr2(path, &c);
        CHECK(mf_cr2_probe(path, &info) == MF_ERR_NONE && info.sliced == 0 && info.raw_w == 160);
        mf_mem_tracker_t tr;
        mf_mem_init(&tr, 0);
        mf_cr2_reader_t *rd = NULL;
        CHECK(mf_cr2_reader_open(&rd, path, &info, &tr) == MF_ERR_NONE);
        mf_raw_source_t s;
        mf_cr2_bind_source(&s, rd, &info);
        uint16_t row[112];
        for (int y = 0; y < info.crop_h; ++y) {
            CHECK(s.read_row(s.ctx, y, row));
            for (int x = 0; x < info.crop_w; ++x) CHECK(row[x] == cr2_sample(&c, info.crop_t + y, info.crop_l + x));
        }
        mf_cr2_reader_close(rd, &tr);
        CHECK(LEAK_FREE(tr));

        /* Cut sliced files: in strip 0 (its end, so the strip starts, cannot be found) the first
         * row fails; in the last strip the rows fail where it ends. Nothing leaks. */
        for (int cut = 0; cut < 2; ++cut) {
            c = small_cr2(2, 1, 1, 12);
            c.slices[0] = 1; c.slices[1] = 80; c.slices[2] = 80;
            c.truncate = cut == 0 ? 15000 : 2000;
            write_synth_cr2(path, &c);
            CHECK(mf_cr2_probe(path, &info) == MF_ERR_NONE);
            mf_mem_init(&tr, 0);
            CHECK(mf_cr2_reader_open(&rd, path, &info, &tr) == MF_ERR_NONE);
            mf_cr2_bind_source(&s, rd, &info);
            int ok_rows = 0;
            while (ok_rows < info.crop_h && s.read_row(s.ctx, ok_rows, row)) ok_rows++;
            CHECK(cut == 0 ? ok_rows == 0 : ok_rows > 0 && ok_rows < info.crop_h);
            mf_cr2_reader_close(rd, &tr);
            CHECK(LEAK_FREE(tr));
        }
    }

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

/* A CR2 from a model without colour data still develops (identity matrix, RGGB), and the result
 * names it so the module can write "W-CAMERA unknown camera" to MFILM.LOG; known models and
 * caller-provided sources are not reported. */
static void test_unknown_camera_reported(void) {
    MKDIR("tests/out");
    const char *path = "tests/out/synth_unk.CR2";
    const char *out = "tests/out/MF_UNKCAM.JPG";
    synth_cr2_t c;
    memset(&c, 0, sizeof(c));
    c.model = "Canon PowerShot SX60 HS";
    c.raw_w = 1600; c.raw_h = 1000; c.bits = 12; c.clrs = 4; c.split = 1; c.psv = 1;
    c.crop_l = 40; c.crop_t = 20; c.crop_r = 1519; c.crop_b = 979;
    c.slices[2] = 1600;
    c.wb[0] = 1853; c.wb[1] = 878; c.wb[2] = 878; c.wb[3] = 1506;
    c.smooth = 1;
    write_synth_cr2(path, &c);

    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 534u * 1024u);
    mf_dev_request_t req;
    request_defaults(&req, path, out, NULL);
    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && is_jpeg(out) && LEAK_FREE(tr));
    CHECK(r.unknown_camera == 1 && strcmp(r.model, "Canon PowerShot SX60 HS") == 0);

    /* Reported even when the develop then stops: no memory for any mode */
    mf_mem_init(&tr, 534u * 1024u);
    req.free_ram_bytes = 300u * 1024u;
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_MEM && r.unknown_camera == 1 && strcmp(r.model, "Canon PowerShot SX60 HS") == 0);

    /* A known model is not reported */
    c.model = "Canon PowerShot G7 X";
    write_synth_cr2(path, &c);
    mf_mem_init(&tr, 534u * 1024u);
    request_defaults(&req, path, out, NULL);
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && r.unknown_camera == 0 && strcmp(r.model, "Canon PowerShot G7 X") == 0);
    CHECK(LEAK_FREE(tr));

    /* A caller-provided RAW source has no model */
    synth_raw_t s12 = { 1440, 960, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src = synth_source(&s12, 12, MF_CFA_RGGB);
    write_fake_cr2(path);
    mf_mem_init(&tr, 534u * 1024u);
    request_defaults(&req, path, out, &src);
    r = mf_dev_s_run(&req, &tr);
    if (r.err != MF_ERR_NONE) fprintf(stderr, "  raw source develop: %s\n", mf_err_code(r.err));
    CHECK(r.err == MF_ERR_NONE && r.unknown_camera == 0 && r.model[0] == '\0' && LEAK_FREE(tr));
    remove(path);
    remove(out);
}

static void test_cr2_develop_end_to_end_and_sliced(void) {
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

    /* Black from the masked columns beside the picture (520), not from the rows above it (514, the
     * first estimate) nor the default; 600 (light in the mask, more than 15 codes from the 512
     * default at 12-bit) is not believable and the default is used */
    request_defaults(&req, path, out, NULL);
    c.ob_black = 520;
    c.ob_top = 514;
    write_synth_cr2(path, &c);
    mf_mem_init(&tr, 534u * 1024u);
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && r.black_q4 == 520 * 16 && LEAK_FREE(tr));
    c.ob_black = 600;
    c.ob_top = 0;
    write_synth_cr2(path, &c);
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && r.black_q4 == 512 * 16 && LEAK_FREE(tr));
    c.ob_black = 0;

    /* Sliced layout (PowerShot G15 style cr2_slice [1, 800, 800], GBRG, nominal black 128 at
     * 12-bit): develops like the G7 X, in the same RAM */
    remove(out);
    c.model = "Canon PowerShot G15";
    c.slices[0] = 1; c.slices[1] = 800; c.slices[2] = 800;
    c.ob_black = 128;
    write_synth_cr2(path, &c);
    CHECK(mf_cr2_probe(path, &info) == MF_ERR_NONE && info.sliced == 1 && info.raw_w == 1600);
    CHECK(info.known_camera == 1 && info.cfa == MF_CFA_GBRG && info.black_default == 128);
    mf_mem_init(&tr, 534u * 1024u);
    request_defaults(&req, path, out, NULL);
    r = mf_dev_s_run(&req, &tr);
    if (r.err != MF_ERR_NONE) fprintf(stderr, "  sliced CR2 develop: %s\n", mf_err_code(r.err));
    CHECK(r.err == MF_ERR_NONE && r.mode_used == MF_DEV_MODE_B_STREAMING_S && r.black_q4 == 128 * 16);
    CHECK(is_jpeg(out) && LEAK_FREE(tr));
    printf("  [INFO] sliced synthetic CR2 (G15) -> S (720x480): peak RAM %zu B (%zu KB)\n",
           tr.peak_bytes, tr.peak_bytes / 1024u);
    remove(out);
    remove(path);
}

/* A G7 X shaped synthetic CR2 (1600 x 1000, 4 components, predictor 1) */
static synth_cr2_t g7x_synth(void) {
    synth_cr2_t c;
    memset(&c, 0, sizeof(c));
    c.model = "Canon PowerShot G7 X";
    c.raw_w = 1600; c.raw_h = 1000; c.bits = 12; c.clrs = 4; c.split = 1; c.psv = 1;
    c.crop_l = 40; c.crop_t = 20; c.crop_r = 1519; c.crop_b = 979;
    c.slices[2] = 1600;
    c.wb[0] = 1853; c.wb[1] = 878; c.wb[2] = 878; c.wb[3] = 1506;
    c.smooth = 1;
    return c;
}

/* B2 / B3 / B4: damaged scans, oversized headers and the RAM budget the camera module uses */
static void test_cr2_damaged_scan_and_size_limits(void) {
    MKDIR("tests/out");
    const char *path = "tests/out/synth_bad.CR2";
    const char *out = "tests/out/MF_BAD.JPG";
    const char *tmp = "tests/out/MF_BAD.TMP";
    mf_mem_tracker_t tr;
    mf_dev_request_t req;
    mf_dev_result_t r;
    mf_cr2_info_t info;
    remove(out);

    /* B2: the scan stops after 10% of the rows and an EOI marker (FF D9) follows. The header is
     * fine; the decoder must not fill the rest of the picture with zeros: E-RAW, no JPEG. */
    synth_cr2_t c = g7x_synth();
    c.cut_rows = 100;
    write_synth_cr2(path, &c);
    CHECK(mf_cr2_probe(path, &info) == MF_ERR_NONE);
    mf_mem_init(&tr, 0);
    mf_cr2_reader_t *rd = NULL;
    CHECK(mf_cr2_reader_open(&rd, path, &info, &tr) == MF_ERR_NONE);
    mf_raw_source_t s;
    mf_cr2_bind_source(&s, rd, &info);
    uint16_t *row = (uint16_t *)malloc((size_t)info.crop_w * sizeof(uint16_t));
    CHECK(row != NULL);
    int ok_rows = 0;
    while (ok_rows < info.crop_h && s.read_row(s.ctx, ok_rows, row)) ok_rows++;
    CHECK(ok_rows == 100 - c.crop_t);           /* every row before the cut, none after it */
    free(row);
    mf_cr2_reader_close(rd, &tr);
    CHECK(LEAK_FREE(tr));
    mf_mem_init(&tr, 0);
    request_defaults(&req, path, out, NULL);
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_RAW);
    CHECK(!file_exists(out) && !file_exists(tmp) && LEAK_FREE(tr));

    /* B2 second check: data that decodes but clamps (damaged from the middle on): E-RAW, no JPEG */
    c = g7x_synth();
    c.bias_rows = 500;
    write_synth_cr2(path, &c);
    mf_mem_init(&tr, 0);
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_RAW);
    CHECK(!file_exists(out) && !file_exists(tmp) && LEAK_FREE(tr));

    /* B2 bottom rows: pass 1 meters every 4th print row, so it stops at sensor row 973; rows 975..979
     * are first decoded in pass 2. Damage only there must still give E-RAW, remove the .TMP and keep
     * the print already saved under that name. */
    c = g7x_synth();
    c.bias_rows = 975;
    write_synth_cr2(path, &c);
    {
        FILE *f = fopen(out, "wb");
        CHECK(f != NULL);
        fputs("OLDJPEG", f);
        fclose(f);
    }
    mf_mem_init(&tr, 0);
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_RAW);
    CHECK(!file_exists(tmp) && LEAK_FREE(tr));
    {
        char kept[16] = { 0 };
        FILE *f = fopen(out, "rb");
        CHECK(f != NULL);
        if (f) {
            CHECK(fread(kept, 1, sizeof(kept) - 1, f) == 7);
            fclose(f);
        }
        CHECK(strcmp(kept, "OLDJPEG") == 0);
    }
    remove(out);
    /* Damage below the picture (rows 985..999) is never decoded: the print is made as usual */
    c.bias_rows = 985;
    write_synth_cr2(path, &c);
    mf_mem_init(&tr, 0);
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && is_jpeg(out) && !file_exists(tmp) && LEAK_FREE(tr));
    remove(out);

    /* B3: budget 0, as the camera module calls it: the develop gets the mode's working budget */
    c = g7x_synth();
    write_synth_cr2(path, &c);
    mf_mem_init(&tr, 0);
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && r.mode_used == MF_DEV_MODE_B_STREAMING_S);
    CHECK(tr.budget_bytes == MF_RAM_MODE_B_WORK && tr.peak_bytes <= MF_RAM_MODE_B_WORK && LEAK_FREE(tr));
    req.free_ram_bytes = 900u * 1024u;
    req.max_block_bytes = 120u * 1024u;
    req.sys_free_bytes = 900u * 1024u;
    mf_mem_init(&tr, 0);
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && r.mode_used == MF_DEV_MODE_C_FALLBACK_S_LITE);
    CHECK(tr.budget_bytes == MF_RAM_MODE_C_WORK && tr.peak_bytes <= MF_RAM_MODE_C_WORK && LEAK_FREE(tr));
    /* A budget given by the caller is kept */
    mf_mem_init(&tr, 100u * 1024u);
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_MEM && tr.budget_bytes == 100u * 1024u && LEAK_FREE(tr));
    remove(out);

    /* B3: a header wider than 8192 samples per row is refused before any RAM is taken */
    c = g7x_synth();
    c.raw_w = 8320; c.raw_h = 100;                      /* lossless JPEG row 2080 x 4 = 8320 */
    c.crop_t = 20; c.crop_r = 8000; c.crop_b = 91;
    c.slices[2] = 8320;
    write_synth_cr2(path, &c);
    CHECK(mf_cr2_probe(path, &info) == MF_ERR_RAW);
    request_defaults(&req, path, out, NULL);
    mf_mem_init(&tr, 0);
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW && tr.alloc_count == 0 && !file_exists(out));
    /* A sensor row of 16384 stored as four 4096-sample JPEG rows: every other check passes (the
     * JPEG row is narrow, the sizes divide, the crop fits); only the 8192 limit refuses it */
    c = small_cr2(2, 4, 1, 12);
    c.raw_w = 16384; c.raw_h = 100;
    c.crop_r = 16000;
    c.slices[2] = 16384;
    c.smooth = 1;
    write_synth_cr2(path, &c);
    CHECK(mf_cr2_probe(path, &info) == MF_ERR_RAW);

    /* B4: sliced header 65535 x 32769: computed without signed overflow (UBSan), refused as E-RAW */
    c = small_cr2(2, 1, 1, 12);
    c.slices[0] = 65535; c.slices[1] = 32769; c.slices[2] = 160;
    write_synth_cr2(path, &c);
    CHECK(mf_cr2_probe(path, &info) == MF_ERR_RAW);
    c.slices[0] = 65535; c.slices[1] = 65535; c.slices[2] = 65535;
    write_synth_cr2(path, &c);
    CHECK(mf_cr2_probe(path, &info) == MF_ERR_RAW);
    remove(path);
}

/* N8: the JPEG encoder (PSNR, checked in Python against the RGB written here) and the vignette.
 * Vignette bounds: G codes below the centre on the flat print (measured: edge 2, corner 5 for
 * 0.06 x^2 per axis; no vignette gives 0, twice the strength about 4 and 10). */
#define VIG_EDGE_MIN    1
#define VIG_EDGE_MAX    3
#define VIG_CORNER_MIN  4
#define VIG_CORNER_MAX  6
typedef struct { uint8_t *rgb; int w, h; } band_cap_t;

static void band_capture(void *ctx, const uint8_t *rgb, int width, int y0, int rows) {
    band_cap_t *b = (band_cap_t *)ctx;
    CHECK(width == b->w && y0 >= 0 && y0 + rows <= b->h);
    memcpy(b->rgb + (size_t)y0 * (size_t)width * 3u, rgb, (size_t)rows * (size_t)width * 3u);
}

/* Mean of one colour over an 8 x 8 patch whose top-left corner is (x, y) */
static int patch_mean(const band_cap_t *b, int x, int y, int c) {
    int sum = 0;
    for (int j = 0; j < 8; ++j)
        for (int i = 0; i < 8; ++i) sum += b->rgb[((size_t)(y + j) * (size_t)b->w + (size_t)(x + i)) * 3u + (size_t)c];
    return (sum + 32) / 64;
}

/* Max |islow - reference| over the test blocks, in the encoder's 8x scale (measured 1; one IJG
 * constant 3% off already gives more) */
#define DCT_MAX_ERR 2

static void test_jpeg_encoder_output_and_vignette(void) {
    MKDIR("tests/out");

    /* Forward DCT against a double-precision reference (test code only; no libm: the cosines come
     * from the recurrence cos((k+1)t) = 2 cos(t) cos(kt) - cos((k-1)t), t = pi/16) */
    {
        double cs[128];
        cs[0] = 1.0;
        cs[1] = 0.98078528040323044913;
        for (int k = 2; k < 128; ++k) cs[k] = 2.0 * cs[1] * cs[k - 1] - cs[k - 2];
        uint32_t seed = 777u;
        int max_err = 0;
        for (int b = 0; b < 400; ++b) {
            int32_t blk[64];
            int f[64];
            for (int i = 0; i < 64; ++i) {
                seed = seed * 1103515245u + 12345u;
                if (b == 0) f[i] = 127;                                 /* flat white */
                else if (b == 1) f[i] = ((i & 7) + (i >> 3)) & 1 ? 127 : -128;   /* checkerboard */
                else if (b < 100) f[i] = (int)((seed >> 16) % 256u) - 128;       /* noise */
                else f[i] = ((int)(i & 7) * 30 + (int)(i >> 3) * (b % 17) + (int)((seed >> 16) % 9u)) % 256 - 128;
                blk[i] = f[i];
            }
            mf_dev_fdct_islow(blk);
            for (int v = 0; v < 8; ++v)
                for (int u = 0; u < 8; ++u) {
                    double s = 0.0;
                    for (int y = 0; y < 8; ++y)
                        for (int x = 0; x < 8; ++x)
                            s += f[8 * y + x] * cs[(2 * x + 1) * u] * cs[(2 * y + 1) * v];
                    double cu = u ? 1.0 : 0.70710678118654752440, cv = v ? 1.0 : 0.70710678118654752440;
                    double ref = 8.0 * 0.25 * cu * cv * s;
                    double diff = blk[8 * v + u] - ref;
                    int err = (int)(diff < 0 ? -diff + 0.5 : diff + 0.5);
                    if (err > max_err) max_err = err;
                }
        }
        printf("  [INFO] forward DCT: max error %d (8x scale) over 400 blocks\n", max_err);
        CHECK(max_err <= DCT_MAX_ERR);
    }
    const char *cr2 = "tests/out/vig.CR2";
    write_fake_cr2(cr2);
    band_cap_t cap = { NULL, MF_S_WIDTH, MF_S_HEIGHT };
    cap.rgb = (uint8_t *)malloc((size_t)MF_S_WIDTH * MF_S_HEIGHT * 3u);
    CHECK(cap.rgb != NULL);
    mf_dev_set_band_hook(band_capture, &cap);

    /* Gradient print: the RGB the encoder got is kept next to the JPEG (test_pc_integration.py
     * decodes the JPEG and checks the PSNR, which wrong DCT constants would ruin) */
    synth_raw_t g = { 1440, 960, 511, 4095, -1, SCENE_GRADIENT, MF_CFA_RGGB };
    mf_raw_source_t src = synth_source(&g, 12, MF_CFA_RGGB);
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 534u * 1024u);
    mf_dev_request_t req;
    request_defaults(&req, cr2, "tests/out/MF_PSNR.JPG", &src);
    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && r.out_width == MF_S_WIDTH && LEAK_FREE(tr));
    FILE *f = fopen("tests/out/MF_PSNR.RGB", "wb");
    CHECK(f != NULL);
    CHECK(fwrite(cap.rgb, 1, (size_t)MF_S_WIDTH * MF_S_HEIGHT * 3u, f) == (size_t)MF_S_WIDTH * MF_S_HEIGHT * 3u);
    fclose(f);

    /* Flat grey scene: only the vignette (0.06 x^2 per axis, linear light) shapes the print */
    synth_raw_t flat = { 1440, 960, 511, 4095, -1, SCENE_FLAT, MF_CFA_RGGB };
    src = synth_source(&flat, 12, MF_CFA_RGGB);
    request_defaults(&req, cr2, "tests/out/MF_VIG.JPG", &src);
    r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && LEAK_FREE(tr));
    const int W = MF_S_WIDTH, H = MF_S_HEIGHT;
    int centre = patch_mean(&cap, W / 2 - 4, H / 2 - 4, 1);
    int corner[4] = { patch_mean(&cap, 0, 0, 1), patch_mean(&cap, W - 8, 0, 1),
                      patch_mean(&cap, 0, H - 8, 1), patch_mean(&cap, W - 8, H - 8, 1) };
    int left = patch_mean(&cap, 0, H / 2 - 4, 1), right = patch_mean(&cap, W - 8, H / 2 - 4, 1);
    int top = patch_mean(&cap, W / 2 - 4, 0, 1), bottom = patch_mean(&cap, W / 2 - 4, H - 8, 1);
    printf("  [INFO] vignette (G, flat scene): centre %d, edges L %d R %d T %d B %d, corners %d %d %d %d\n",
           centre, left, right, top, bottom, corner[0], corner[1], corner[2], corner[3]);
    for (int k = 1; k < 4; ++k) CHECK(abs(corner[k] - corner[0]) <= 1);     /* symmetric */
    CHECK(abs(left - right) <= 1 && abs(top - bottom) <= 1 && abs(left - top) <= 1);
    CHECK(corner[0] < left && left < centre);                                /* both axes add up */
    CHECK(VIG_EDGE_MIN <= centre - left && centre - left <= VIG_EDGE_MAX);
    CHECK(VIG_CORNER_MIN <= centre - corner[0] && centre - corner[0] <= VIG_CORNER_MAX);

    mf_dev_set_band_hook(NULL, NULL);
    free(cap.rgb);
    remove("tests/out/MF_VIG.JPG");
    remove(cr2);
}

typedef struct { char (*names)[16]; int *nos; int n; } roll_seen_t;

static void roll_frame_cb(void *ctx, int frame_no, const char *filename) {
    roll_seen_t *s = ctx;
    CHECK(s->n < 4);
    s->nos[s->n] = frame_no;
    strncpy(s->names[s->n], filename, 15);
    s->n++;
}

static void test_roll_log_writer_and_o_excl_protection(void) {
    MKDIR("tests/out");
    const char *log_path = "tests/out/ROLL_001.TXT";
    remove(log_path);

    /* With the N5 marker: tests/test_pc_integration.py checks Darkrooms still parses this file */
    mf_roll_header_t hdr = { 1, "portra400", 36, "2026-12-07 10:00:00", "100CANON/IMG_0100.CR2" };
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
    mf_roll_header_t hdr2 = { 1, "gold200", 24, "2026-12-08 11:00:00", "" };    /* no marker */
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

    /* Read back (S4 / S5 lists): header, frames in order, rewind footer */
    mf_roll_info_t info;
    char names[4][16] = {{0}};
    int nos[4] = {0};
    roll_seen_t seen = { names, nos, 0 };
    CHECK(mf_roll_read(log_path, &info, roll_frame_cb, &seen) == MF_ERR_NONE);
    CHECK(info.roll_number == 1 && strcmp(info.film_key, "portra400") == 0 && info.exposures == 36);
    CHECK(info.frame_count == 2 && info.rewound == 1 && seen.n == 2);
    CHECK(info.has_start == 1 && info.start_key == 1000100);
    CHECK(nos[0] == 1 && strcmp(names[0], "IMG_0001.CR2") == 0);
    CHECK(nos[1] == 2 && strcmp(names[1], "IMG_0002.CR2") == 0);
    CHECK(strcmp(info.loaded_at, "2026-12-07 10:00:00") == 0 && info.folder[0] == '\0');
    CHECK(info.last[0].no == 2 && strcmp(info.last[0].when, "2026-12-07 10:02:00") == 0 && strcmp(info.last[0].fstop, "4.0") == 0);
    CHECK(info.last[1].no == 1 && strcmp(info.last[1].fstop, "2.8") == 0 && info.last[2].no == 0);
    CHECK(mf_roll_read(log2, &info, NULL, NULL) == MF_ERR_NONE);
    CHECK(info.roll_number == 1 && strcmp(info.film_key, "gold200") == 0 && info.exposures == 24);
    CHECK(info.last[0].no == 0);
    CHECK(info.frame_count == 0 && info.rewound == 0 && info.has_start == 0);   /* no marker: no sync */
    /* A log kept away from its pictures: the folder lines, and only the newest frames are kept */
    CHECK(mf_roll_append_folder(log2, "") == MF_ERR_LOG);
    CHECK(mf_roll_append_folder(log2, "762___01") == MF_ERR_NONE);
    for (int i = 1; i <= MF_ROLL_LAST + 2; ++i) {
        char file[16], when[24];
        mf_snprintf(file, sizeof(file), "IMG_%04d.CR2", 200 + i);
        mf_snprintf(when, sizeof(when), "2026-12-08 11:%02d:00", i);
        if (i == 4) CHECK(mf_roll_append_folder(log2, "763___02") == MF_ERR_NONE);
        CHECK(mf_roll_append_frame(log2, i, file, when, i == 5 ? NULL : "11") == MF_ERR_NONE);
    }
    CHECK(mf_roll_read(log2, &info, NULL, NULL) == MF_ERR_NONE);
    CHECK(info.frame_count == MF_ROLL_LAST + 2 && strcmp(info.folder, "763___02") == 0);
    for (int i = 0; i < MF_ROLL_LAST; ++i) {
        CHECK(info.last[i].no == MF_ROLL_LAST + 2 - i);
        CHECK(strcmp(info.last[i].fstop, info.last[i].no == 5 ? "" : "11") == 0);
    }
    CHECK(strcmp(info.last[0].when, "2026-12-08 11:07:00") == 0);
    CHECK(mf_roll_read("tests/out/ROLL_404.TXT", &info, NULL, NULL) == MF_ERR_LOG);
    write_text(log2, "not a roll\n");
    CHECK(mf_roll_read(log2, &info, NULL, NULL) == MF_ERR_LOG);

    /* N10: a 7-digit number is no frame ("1234567 X" is not frame 123456 named "7"); a line longer
     * than the reader's buffer is dropped whole, its tail is not read as a frame */
    {
        char text[1024];
        char longline[400];
        memset(longline, 'A', sizeof(longline) - 1);
        longline[0] = '9';
        longline[1] = ' ';
        memcpy(longline + 200, "3 IMG_9999.CR2", 14);   /* would be a fake frame 3 if split at 160 */
        longline[sizeof(longline) - 1] = '\0';
        mf_snprintf(text, sizeof(text),
                    "roll = 7\nfilm = hp5\nexposures = 24\n"
                    "1 IMG_0001.CR2 2026-12-07 10:01:00 2.8\n"
                    "1234567 X\n"
                    "%s\n"
                    "2 IMG_0002.CR2 2026-12-07 10:02:00 2.8\n"
                    "123456 IMG_0003.CR2\n", longline);
        write_text(log2, text);
        char names2[4][16] = {{0}};
        int nos2[4] = {0};
        roll_seen_t seen2 = { names2, nos2, 0 };
        CHECK(mf_roll_read(log2, &info, roll_frame_cb, &seen2) == MF_ERR_NONE);
        CHECK(info.roll_number == 7 && info.exposures == 24 && info.frame_count == 3 && seen2.n == 3);
        CHECK(nos2[0] == 1 && nos2[1] == 2 && strcmp(names2[1], "IMG_0002.CR2") == 0);
        CHECK(nos2[2] == 123456 && strcmp(names2[2], "IMG_0003.CR2") == 0);
    }
    remove(log2);
}

static void sync_known_cb(void *ctx, int frame_no, const char *filename) {
    (void)frame_no;
    mf_roll_sync_known(ctx, "", filename);
}

/* N5: frames shot since the film was loaded are found from Canon's picture numbers alone */
static void test_roll_sync_counts_new_frames(void) {
    /* Folder and picture names */
    CHECK(mf_dcim_folder_num("100CANON") == 100 && mf_dcim_folder_num("101_1210") == 101);
    CHECK(mf_dcim_folder_num("100___01") == 100 && mf_dcim_folder_num("999CANON") == 999);
    CHECK(mf_dcim_folder_num("CANONMSC") == -1 && mf_dcim_folder_num("099CANON") == -1);
    CHECK(mf_dcim_folder_num("100CANO") == -1 && mf_dcim_folder_num(".") == -1 && mf_dcim_folder_num(NULL) == -1);
    CHECK(mf_dcim_key("100CANON", "IMG_0123.CR2") == 1000123);
    CHECK(mf_dcim_key("101_1210", "_MG_0001.JPG") == 1010001);
    CHECK(mf_dcim_key("100CANON", "-") == 1000000);
    CHECK(mf_dcim_key("100CANON", "ROLL_001.TXT") == -1 && mf_dcim_key("100CANON", "IMG_0000.CR2") == -1);
    CHECK(mf_dcim_key("CANONMSC", "IMG_0001.CR2") == -1 && mf_dcim_key("100CANON", "IMG_01.CR2") == -1);
    CHECK(mf_dcim_key("100CANON", "IMG_0001.CR2X") == -1 && mf_dcim_key("100CANON", NULL) == -1);
    int key = 7;
    CHECK(mf_dcim_marker_key("none", &key) == 1 && key == -1);
    CHECK(mf_dcim_marker_key("100CANON/IMG_0123.CR2", &key) == 1 && key == 1000123);
    CHECK(mf_dcim_marker_key("101CANON/-", &key) == 1 && key == 1010000);
    key = 7;
    CHECK(mf_dcim_marker_key("garbage", &key) == 0 && key == 7);
    CHECK(mf_dcim_marker_key("100CANON/ROLL_001.TXT", &key) == 0);
    CHECK(mf_dcim_marker_key("100CANONTOOLONGNAME/IMG_0001.CR2", &key) == 0);
    CHECK(mf_dcim_marker_key("", &key) == 0 && mf_dcim_marker_key(NULL, &key) == 0);

    /* Selection: newer than the marker, CR2 only, not yet logged, oldest first, at most room */
    mf_roll_sync_t s;
    mf_roll_sync_init(&s, 1000123, 3);
    mf_roll_sync_known(&s, "", "IMG_0124.CR2");
    CHECK(mf_roll_sync_folder_ok(&s, "100CANON") && mf_roll_sync_folder_ok(&s, "101CANON"));
    CHECK(!mf_roll_sync_folder_ok(&s, "099CANON") && !mf_roll_sync_folder_ok(&s, "CANONMSC"));
    CHECK(mf_roll_sync_offer(&s, "100CANON", "IMG_0123.CR2") == 0);     /* the marker itself */
    CHECK(mf_roll_sync_offer(&s, "100CANON", "IMG_0122.CR2") == 0);     /* before the film */
    CHECK(mf_roll_sync_offer(&s, "100CANON", "img_0124.cr2") == 0);     /* already logged */
    CHECK(mf_roll_sync_offer(&s, "100CANON", "IMG_0125.JPG") == 0);     /* JPEG: no RAW to develop */
    CHECK(mf_roll_sync_offer(&s, "100CANON", "ROLL_001.TXT") == 0);
    CHECK(mf_roll_sync_offer(&s, "100CANON", "-") == 0 && mf_roll_sync_offer(&s, "100CANON", "IMG_9.CR2") == 0);
    CHECK(mf_roll_sync_offer(&s, "100CANON", "IMG_0127.CR2") == 1);
    CHECK(mf_roll_sync_offer(&s, "101CANON", "IMG_0001.CR2") == 1);
    CHECK(mf_roll_sync_offer(&s, "100CANON", "IMG_0126.cr2") == 1);     /* directory order is any order */
    CHECK(s.n == 3);
    CHECK(mf_roll_sync_offer(&s, "100CANON", "IMG_0128.CR2") == 1);     /* older than 101/0001: kept */
    CHECK(mf_roll_sync_offer(&s, "101CANON", "IMG_0002.CR2") == 0);     /* the roll is full */
    CHECK(mf_roll_sync_offer(&s, "100CANON", "IMG_0127.CR2") == 0);     /* listed once */
    CHECK(s.n == 3);
    CHECK(strcmp(s.items[0].file, "IMG_0126.cr2") == 0 && strcmp(s.items[1].file, "IMG_0127.CR2") == 0);
    CHECK(strcmp(s.items[2].file, "IMG_0128.CR2") == 0 && strcmp(s.items[2].folder, "100CANON") == 0);
    CHECK(s.items[0].key < s.items[1].key && s.items[1].key < s.items[2].key);

    /* Marker in a newer folder: older folders are never read */
    mf_roll_sync_init(&s, 1010005, 36);
    CHECK(!mf_roll_sync_folder_ok(&s, "100CANON") && mf_roll_sync_folder_ok(&s, "101_1210"));
    CHECK(mf_roll_sync_offer(&s, "101_1210", "IMG_0005.CR2") == 0 && mf_roll_sync_offer(&s, "101_1210", "IMG_0006.CR2") == 1);
    /* The same name in a new folder (File Numbering > Auto Reset): another picture, if the log says the folder */
    mf_roll_sync_init(&s, 1000000, 36);
    mf_roll_sync_known(&s, "100CANON", "IMG_0001.CR2");
    mf_roll_sync_known(&s, "", "IMG_0002.CR2");
    CHECK(mf_roll_sync_offer(&s, "100CANON", "IMG_0001.CR2") == 0 && mf_roll_sync_offer(&s, "101CANON", "IMG_0001.CR2") == 1);
    CHECK(mf_roll_sync_offer(&s, "100CANON", "IMG_0002.CR2") == 0 && mf_roll_sync_offer(&s, "101CANON", "IMG_0002.CR2") == 0);
    /* "none": a card without pictures when the film was loaded, every CR2 is a frame */
    mf_roll_sync_init(&s, -1, 36);
    CHECK(mf_roll_sync_folder_ok(&s, "100CANON") && mf_roll_sync_offer(&s, "100CANON", "IMG_0001.CR2") == 1);
    /* room: never below 0, never above MF_SYNC_MAX */
    mf_roll_sync_init(&s, -1, -3);
    CHECK(s.room == 0 && mf_roll_sync_offer(&s, "100CANON", "IMG_0001.CR2") == 0);
    mf_roll_sync_init(&s, -1, 100);
    CHECK(s.room == MF_SYNC_MAX);
    for (int i = 1; i <= 50; ++i) {
        char name[16];
        mf_snprintf(name, sizeof(name), "IMG_%04d.CR2", 51 - i);      /* newest first */
        mf_roll_sync_offer(&s, "100CANON", name);
    }
    CHECK(s.n == MF_SYNC_MAX && s.items[0].key == 1000001 && s.items[MF_SYNC_MAX - 1].key == 1000000 + MF_SYNC_MAX);

    /* Round trip as the module does it: the roll fills to its exposures, a second open adds none */
    MKDIR("tests/out");
    const char *path = "tests/out/ROLL_005.TXT";
    remove(path);
    mf_roll_header_t hdr = { 5, "hp5", 3, "2026-12-07 10:00:00", "100CANON/IMG_0200.CR2" };
    CHECK(mf_roll_write_header(path, &hdr) == MF_ERR_NONE);
    const char *card[] = { "IMG_0199.CR2", "IMG_0200.CR2", "IMG_0201.CR2", "IMG_0201.JPG", "IMG_0202.CR2",
                           "IMG_0203.CR2", "IMG_0204.CR2" };
    mf_roll_info_t info;
    for (int pass = 0; pass < 2; ++pass) {
        CHECK(mf_roll_read(path, &info, NULL, NULL) == MF_ERR_NONE && info.has_start && info.start_key == 1000200);
        mf_roll_sync_init(&s, info.start_key, info.exposures - info.frame_count);
        CHECK(mf_roll_read(path, &info, sync_known_cb, &s) == MF_ERR_NONE);
        int shown = pass == 0 ? 3 : 7;          /* the card at the first open, then at the second */
        for (int i = 0; i < shown; ++i) mf_roll_sync_offer(&s, "100CANON", card[i]);
        for (int i = 0; i < s.n; ++i)
            CHECK(mf_roll_append_frame(path, info.frame_count + 1 + i, s.items[i].file, "2026-12-07 10:10:00", NULL)
                  == MF_ERR_NONE);
        CHECK(s.n == (pass == 0 ? 1 : 2));      /* 0201 first; then 0202, 0203 fill the 3 exposures */
    }
    char names[4][16] = {{0}};
    int nos[4] = {0};
    roll_seen_t seen = { names, nos, 0 };
    CHECK(mf_roll_read(path, &info, roll_frame_cb, &seen) == MF_ERR_NONE && info.frame_count == 3);
    CHECK(nos[0] == 1 && nos[1] == 2 && nos[2] == 3);
    CHECK(strcmp(names[0], "IMG_0201.CR2") == 0 && strcmp(names[1], "IMG_0202.CR2") == 0);
    CHECK(strcmp(names[2], "IMG_0203.CR2") == 0);
    mf_roll_sync_init(&s, info.start_key, info.exposures - info.frame_count);
    CHECK(s.room == 0);                         /* full: the module stops before reading the card */
    remove(path);
}

int main(void) {
    RUN_TEST(test_ram_mode_selection);
    RUN_TEST(test_menu_home_order);
    RUN_TEST(test_menu_hud_s0);
    RUN_TEST(test_menu_load_screens);
    RUN_TEST(test_menu_darkroom_screens);
    RUN_TEST(test_menu_size_auto_mode);
    RUN_TEST(test_menu_progress_throttle);
    RUN_TEST(test_menu_set_during_develop_rejected);
    RUN_TEST(test_menu_reopen_during_develop_returns_to_s7);
    RUN_TEST(test_menu_errors_for_log_and_check_order);
    RUN_TEST(test_menu_done_view_error);
    RUN_TEST(test_film_catalog);
    RUN_TEST(test_fmt_and_div64);
    RUN_TEST(test_preflight_order_and_errors);
    RUN_TEST(test_sibling_83_path_and_stale_tmp_cleanup);
    RUN_TEST(test_five_consecutive_s_develops_zero_leak);
    RUN_TEST(test_real_5472_sensor_size_and_gbrg_cfa);
    RUN_TEST(test_cfa_red_scene_red_exceeds_blue);
    RUN_TEST(test_non_3_2_sensor_prints_its_centred_3_2_part);
    RUN_TEST(test_lut_loader_and_film_table_applied);
    RUN_TEST(test_cancel_mid_develop_and_before_step4_returns_s5);
    RUN_TEST(test_raw_read_failure_mid_develop_cleans_tmp);
    RUN_TEST(test_atomic_overwrite_existing_jpg);
    RUN_TEST(test_direct_save_from_ram);
    RUN_TEST(test_rename_failure_restores_old_and_stale_old_recovery);
    RUN_TEST(test_mode_c_low_ram_fallback_540x360);
    RUN_TEST(test_borrowed_exmem_arena);
    RUN_TEST(test_cr2_stream_decoder_all_predictors);
    RUN_TEST(test_cr2_develop_end_to_end_and_sliced);
    RUN_TEST(test_unknown_camera_reported);
    RUN_TEST(test_cr2_damaged_scan_and_size_limits);
    RUN_TEST(test_jpeg_encoder_output_and_vignette);
    RUN_TEST(test_roll_log_writer_and_o_excl_protection);
    RUN_TEST(test_roll_sync_counts_new_frames);
    printf("ALL %d C CORE TESTS PASSED\n", g_pass);
    return 0;
}
