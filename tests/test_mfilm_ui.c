/* Tests of the M-Film core screen on a PC: contact sheet keys, the renderer, the JPEG decoder, the
 * canister file and the CR2 thumbnail. Run by tests/run_pc_tests.py, also under ASan + UBSan.
 *
 *   test_mfilm_ui                          the tests
 *   test_mfilm_ui decode IN.JPG OUT.PPM    decode one file (tests/test_pc_integration.py compares it
 *                                          with Pillow) */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mfilm_art.h"
#include "mfilm_cr2.h"
#include "mfilm_dev_s.h"
#include "mfilm_jpgdec.h"
#include "mfilm_ui.h"

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MKDIR(p) mkdir(p, 0755)
#endif

static int g_pass;
#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        exit(1); \
    } \
} while (0)
#define RUN_TEST(fn) do { fn(); g_pass++; printf("[PASS] %s\n", #fn); } while (0)

static mf_menu_state_t st;
static mf_ui_t ui;

static void fill_state(int rolls, int frames) {
    mf_roll_item_t r[MF_MENU_MAX_ROLLS];
    mf_frame_item_t f[MF_MENU_MAX_FRAMES];
    memset(r, 0, sizeof(r));
    memset(f, 0, sizeof(f));
    for (int i = 0; i < rolls; ++i) {
        r[i].number = 999 - i;
        r[i].film = i % MF_FILM_COUNT;
        r[i].frames = i % 37;
        r[i].in_camera = i == 0;
    }
    for (int i = 0; i < frames; ++i) {
        f[i].number = i + 1;
        snprintf(f[i].file, sizeof(f[i].file), "IMG_%04d.CR2", 9000 + i);
        f[i].print = i % 5 == 1 ? MF_PRINT_S : (i % 5 == 3 ? MF_PRINT_NORAW : MF_PRINT_NONE);
    }
    mf_menu_init(&st);
    st.frame_cols = MF_UI_COLS;
    mf_menu_set_roll(&st, 1, 999, 0, 36, frames);
    mf_menu_set_rolls(&st, r, rolls);
    mf_menu_set_frames(&st, f, frames);
}

static void test_contact_sheet_keys(void) {
    fill_state(1, 15);                          /* rows of 6, 6, 3 */
    st.screen = MF_SCR_FRAMES;
    static const struct { mf_key_t key; int at; } STEPS[] = {
        { MF_KEY_LEFT, 0 }, { MF_KEY_UP, 0 }, { MF_KEY_RIGHT, 1 }, { MF_KEY_WHEEL_DOWN, 2 }, { MF_KEY_WHEEL_UP, 1 },
        { MF_KEY_DOWN, 7 }, { MF_KEY_RIGHT, 8 }, { MF_KEY_RIGHT, 9 }, { MF_KEY_RIGHT, 10 },
        { MF_KEY_DOWN, 14 },                    /* the last row is short: its last frame */
        { MF_KEY_DOWN, 14 }, { MF_KEY_RIGHT, 14 }, { MF_KEY_UP, 8 }, { MF_KEY_UP, 2 }, { MF_KEY_UP, 2 },
    };
    for (size_t i = 0; i < sizeof(STEPS) / sizeof(STEPS[0]); ++i) {
        CHECK(mf_menu_key(&st, STEPS[i].key) == MF_ACT_NONE);
        CHECK(st.selected_frame == STEPS[i].at);
    }
}

static void test_ui_keys(void) {
    memset(&ui, 0, sizeof(ui));
    /* New film: Left / Right and the dial change the film, Up / Down 24 / 36 */
    fill_state(1, 15);
    st.screen = MF_SCR_LOAD;
    st.load_film = 0;
    st.load_exposures = 36;
    mf_ui_key(&ui, &st, MF_KEY_RIGHT);
    mf_ui_key(&ui, &st, MF_KEY_WHEEL_DOWN);
    CHECK(st.load_film == 2 && st.load_exposures == 36);
    mf_ui_key(&ui, &st, MF_KEY_DOWN);
    CHECK(st.load_film == 2 && st.load_exposures == 24);
    mf_ui_key(&ui, &st, MF_KEY_LEFT);
    CHECK(st.load_film == 1);

    /* SET develops a frame without a print, shows a print, and refuses one without RAW */
    st.screen = MF_SCR_FRAMES;
    st.selected_frame = 0;
    CHECK(mf_ui_key(&ui, &st, MF_KEY_SET) == MF_ACT_ENTER_SIZE);
    st.screen = MF_SCR_FRAMES;
    st.selected_frame = 3;
    CHECK(mf_ui_key(&ui, &st, MF_KEY_SET) == MF_ACT_NONE && st.screen == MF_SCR_ERROR && st.last_err == MF_ERR_NOCR2);
    st.screen = MF_SCR_FRAMES;
    st.selected_frame = 1;
    CHECK(mf_ui_key(&ui, &st, MF_KEY_SET) == MF_ACT_VIEW_PRINT && ui.viewer && st.screen == MF_SCR_FRAMES);

    /* In the viewer the arrows go from print to print and stop at the ends */
    CHECK(mf_ui_key(&ui, &st, MF_KEY_LEFT) == MF_ACT_NONE && st.selected_frame == 1);
    CHECK(mf_ui_key(&ui, &st, MF_KEY_RIGHT) == MF_ACT_VIEW_PRINT && st.selected_frame == 6);
    CHECK(mf_ui_key(&ui, &st, MF_KEY_RIGHT) == MF_ACT_VIEW_PRINT && st.selected_frame == 11);
    CHECK(mf_ui_key(&ui, &st, MF_KEY_RIGHT) == MF_ACT_NONE && st.selected_frame == 11);
    CHECK(mf_ui_key(&ui, &st, MF_KEY_MENU) == MF_ACT_NONE && !ui.viewer && st.screen == MF_SCR_FRAMES);
    mf_ui_key(&ui, &st, MF_KEY_SET);
    CHECK(mf_ui_key(&ui, &st, MF_KEY_SET) == MF_ACT_ENTER_SIZE && !ui.viewer);      /* develop again */
    st.screen = MF_SCR_FRAMES;
    mf_ui_key(&ui, &st, MF_KEY_SET);
    CHECK(mf_ui_key(&ui, &st, MF_KEY_ALT) == MF_ACT_CLOSE && !ui.viewer && st.screen == MF_SCR_SHOOT);

    /* Saved: SET goes on to the next frame, MENU back to the same one, the arrows do nothing */
    st.screen = MF_SCR_DONE;
    st.cursor = 0;
    st.selected_frame = 4;
    CHECK(mf_ui_key(&ui, &st, MF_KEY_DOWN) == MF_ACT_NONE && st.cursor == 0 && st.screen == MF_SCR_DONE);
    mf_ui_key(&ui, &st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_FRAMES && st.selected_frame == 5);
    st.screen = MF_SCR_DONE;
    mf_ui_key(&ui, &st, MF_KEY_MENU);
    CHECK(st.screen == MF_SCR_FRAMES && st.selected_frame == 5);
}

/* A synthetic print through the real encoder, in RAM */
static int grad_row(void *ctx, int y, uint16_t *row) {
    (void)ctx;
    for (int x = 0; x < 1440; ++x) {
        int ch = (y & 1) + (x & 1);
        row[x] = (uint16_t)(600 + (ch == 0 ? x * 2 : (ch == 2 ? y * 3 : 1500 - x / 2)) + ((x / 40 + y / 40) & 1) * 400);
    }
    return 1;
}

static uint8_t *g_jpg;
static size_t g_jpg_len;

static void make_print(void) {
    static const unsigned char HDR[16] = { 'I', 'I', 42, 0, 16, 0, 0, 0, 'C', 'R', 2, 0, 0, 0, 0, 0 };
    MKDIR("tests/out");
    FILE *f = fopen("tests/out/ui.CR2", "wb");
    CHECK(f && fwrite(HDR, 1, 16, f) == 16);
    fclose(f);
    mf_raw_source_t src;
    memset(&src, 0, sizeof(src));
    src.width = 1440;
    src.height = 960;
    src.bits = 12;
    src.black = 511;
    src.white = 4095;
    src.wb_q12[0] = 7578;
    src.wb_q12[1] = 4096;
    src.wb_q12[2] = 6144;
    src.cfa = MF_CFA_RGGB;
    src.read_row = grad_row;
    mf_dev_request_t req;
    memset(&req, 0, sizeof(req));
    req.cr2_path = "tests/out/ui.CR2";
    req.out_jpg_path = "tests/out/MF_UI.JPG";
    req.requested_size = MF_SIZE_S;
    req.free_ram_bytes = 1800u * 1024u;
    req.max_block_bytes = 512u * 1024u;
    req.sys_free_bytes = 1800u * 1024u;
    req.free_card_kb = 16384u;
    req.battery_pct = 80;
    req.raw_src = &src;
    req.jpg_ram = malloc(MF_JPG_RAM_BYTES);
    req.jpg_ram_cap = MF_JPG_RAM_BYTES;
    /* The host's band hook: the same picture, before the JPEG */
    ui.print = calloc(MF_UI_W * MF_UI_H, 2);
    ui.print_w = 720;
    ui.print_h = 480;
    ui.print_rows = 0;
    mf_dev_set_band_hook(mf_ui_band, &ui);
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 0);
    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    mf_dev_set_band_hook(NULL, NULL);
    CHECK(r.err == MF_ERR_NONE && r.jpg_bytes > 1000);
    CHECK(ui.print_rows == 480);
    g_jpg = req.jpg_ram;
    g_jpg_len = r.jpg_bytes;
    remove("tests/out/ui.CR2");
}

static int diff565(uint16_t a, uint16_t b) {
    int r = abs((a >> 11) - (b >> 11)) * 8, g = abs((a >> 5 & 63) - (b >> 5 & 63)) * 4, bl = abs((a & 31) - (b & 31)) * 8;
    return r > g ? (r > bl ? r : bl) : (g > bl ? g : bl);
}

static mf_jpgdec_t dec;

static void test_decoder_reads_own_print(void) {
    int w = 0, h = 0;
    uint16_t *out = malloc(720 * 480 * 2);
    CHECK(mf_jpg_info(&dec, g_jpg, g_jpg_len, &w, &h) && w == 720 && h == 480);
    CHECK(mf_jpg_decode(&dec, g_jpg, g_jpg_len, out, 720, 720, 480, 1));
    long sum = 0;
    for (int i = 0; i < 720 * 480; ++i) sum += diff565(out[i], ui.print[i]);
    printf("  [INFO] decoded print vs the picture before the JPEG: mean difference %ld.%02ld of 255\n",
           sum / (720 * 480), sum % (720 * 480) * 100 / (720 * 480));
    CHECK(sum < 6L * 720 * 480);
    /* Too small a buffer is refused before anything is written */
    CHECK(!mf_jpg_decode(&dec, g_jpg, g_jpg_len, out, 720, 719, 480, 1));
    CHECK(!mf_jpg_decode(&dec, g_jpg, g_jpg_len, out, 720, 720, 479, 1));
    free(out);
}

/* Cut and damaged files: any result, but no access outside the buffers (ASan) and no endless loop */
static void test_decoder_survives_damage(void) {
    uint16_t *out = malloc(720 * 480 * 2);
    uint32_t seed = 1;
    int ok = 0, n = 0, w, h;
    for (int i = 0; i < 260; ++i) {
        size_t len = i < 60 ? (size_t)i * 12 : (i < 90 ? g_jpg_len * (size_t)(i - 59) / 31 : g_jpg_len);
        uint8_t *bad = malloc(len ? len : 1);       /* exact size: a read past the end is caught */
        memcpy(bad, g_jpg, len);
        for (int k = 0; i >= 90 && k < 1 + i % 7; ++k) {
            seed = seed * 1664525u + 1013904223u;
            size_t at = (seed >> 8) % (i % 3 ? 700u : (unsigned)len);   /* mostly the headers */
            seed = seed * 1664525u + 1013904223u;
            bad[at] = (uint8_t)(seed >> 16);
        }
        if (mf_jpg_info(&dec, bad, len, &w, &h)) ++ok;
        mf_jpg_decode(&dec, bad, len, out, 720, 720, 480, i & 1);
        ++n;
        free(bad);
    }
    printf("  [INFO] %d cut or damaged JPEGs read safely (%d had a readable header)\n", n, ok);
    free(out);
}

static void test_shrink(void) {
    uint16_t src[160 * 120], dst[108 * 72];
    for (int i = 0; i < 160 * 120; ++i) src[i] = MF_RGB565(80, 160, 240);
    for (int x = 0; x < 160; ++x) src[x] = 0;                   /* a black bar the crop leaves out */
    mf_shrink565(src, 160, 0, 7, 160, 106, dst, 108, 108, 72);
    for (int i = 0; i < 108 * 72; ++i) CHECK(diff565(dst[i], MF_RGB565(80, 160, 240)) <= 8);
    mf_shrink565(src, 160, 0, 0, 160, 120, dst, 108, 108, 72);
    CHECK(diff565(dst[0], 0) < 170 && diff565(dst[108], MF_RGB565(80, 160, 240)) <= 8);
}

/* Every screen, with and without pictures, on a canvas of exactly the size it may touch (ASan) */
static void test_render_all_screens(void) {
    ui.px = malloc(MF_UI_W * MF_UI_H * 2);
    ui.thumbs = calloc(MF_MENU_MAX_FRAMES * MF_THUMB_PX, 2);
    int drawn = 0;
    for (int variant = 0; variant < 6; ++variant) {
        static const int ROLLS[6] = { 0, 1, 5, 6, 32, 32 }, FRAMES[6] = { 0, 1, 6, 30, 31, 36 };
        for (int scr = 0; scr <= MF_SCR_ERROR; ++scr)
            for (int sel = 0; sel < 3; ++sel) {
                fill_state(ROLLS[variant], FRAMES[variant]);
                st.screen = (mf_screen_t)scr;
                st.roll_open = variant != 0;
                st.exposures = variant & 1 ? 24 : 36;
                st.shot = sel == 0 ? 0 : (sel == 1 ? st.exposures / 2 : st.exposures);
                st.film = st.load_film = (variant + sel) % MF_FILM_COUNT;
                st.cursor = sel;
                st.roll_sel = ROLLS[variant] ? (ROLLS[variant] - 1) * sel / 2 : 0;
                st.selected_frame = FRAMES[variant] ? (FRAMES[variant] - 1) * sel / 2 : 0;
                st.dev_percent = sel * 50;
                st.dev_step = 1 + sel;
                st.dev_stopping = sel == 2;
                st.last_err = (mf_err_t)(1 + (variant * 3 + sel) % MF_ERR_BATT);
                ui.viewer = scr == MF_SCR_FRAMES && sel == 2;
                ui.print_rows = sel * 240;
                ui.battery_pct = sel * 50;
                memset(ui.thumb_ok, sel, sizeof(ui.thumb_ok));
                memset(ui.px, 0x55, MF_UI_W * MF_UI_H * 2);
                mf_ui_render(&ui, &st);
                if (scr != MF_SCR_SHOOT) {      /* every pixel is drawn: nothing of the old screen stays */
                    int left = 0;
                    for (int i = 0; i < MF_UI_W * MF_UI_H; ++i) left += ui.px[i] == 0x5555;
                    CHECK(left < 50);
                }
                ++drawn;
            }
    }
    int w = 0, h = 0;
    st.film = 6;                                /* the longest name */
    mf_ui_render_toast(&ui, &st, &w, &h);
    CHECK(w > 100 && w <= MF_UI_W && h > 20 && h <= MF_UI_H && !(w & 1) && !(h & 1));
    printf("  [INFO] %d screens drawn\n", drawn);
    free(ui.px);
    free(ui.thumbs);
}

static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> 8 * i); }
static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static void test_art_file(void) {
    const char *path = "tests/out/ART.BIN";
    static uint16_t ram[MF_ART_RAM_BYTES / 2];
    uint8_t b[8 + 12 * 5 + 8 * 4];
    memset(b, 0, sizeof(b));
    memcpy(b, "MFA1", 4);
    put32(b + 4, 5);
    /* film, size, w, h, offset: two good ones, one too large for its slot, one past the end, one unknown film */
    static const uint32_t E[5][5] = { { 0, 0, 2, 2, 68 }, { 3, 1, 2, 2, 76 }, { 1, 2, 999, 999, 68 }, { 2, 2, 4, 4, 90 }, { 77, 0, 2, 2, 68 } };
    for (int i = 0; i < 5; ++i) {
        for (int k = 0; k < 4; ++k) put16(b + 8 + 12 * i + 2 * k, E[i][k]);
        put32(b + 8 + 12 * i + 8, E[i][4]);
    }
    for (int i = 0; i < 16; ++i) put16(b + 68 + 2 * i, 0x1000u + (unsigned)i);
    FILE *f = fopen(path, "wb");
    CHECK(f && fwrite(b, 1, sizeof(b), f) == sizeof(b));
    fclose(f);
    mf_art_t a;
    CHECK(mf_art_open(&a, path, (uint8_t *)ram));
    mf_pic_t p = mf_art_get(&a, 0, MF_ART_BIG);
    CHECK(p.px && p.w == 2 && p.h == 2 && p.px[0] == 0x1000 && p.px[3] == 0x1003);
    p = mf_art_get(&a, 3, MF_ART_SMALL);
    CHECK(p.px && p.px[0] == 0x1004);
    CHECK(mf_art_get(&a, 0, MF_ART_BIG).px[1] == 0x1001);           /* still there */
    CHECK(!mf_art_get(&a, 1, MF_ART_MINI).px && !mf_art_get(&a, 2, MF_ART_MINI).px);
    CHECK(!mf_art_get(&a, 5, MF_ART_BIG).px && !mf_art_get(&a, -1, MF_ART_BIG).px && !mf_art_get(&a, 77, MF_ART_BIG).px);
    CHECK(!mf_art_open(&a, "tests/out/NOART.BIN", (uint8_t *)ram) && !mf_art_get(&a, 0, MF_ART_BIG).px);
    f = fopen(path, "wb");
    CHECK(f && fwrite("MFA1\5\0\0\0\0\0", 1, 10, f) == 10);         /* cut in the directory */
    fclose(f);
    CHECK(!mf_art_open(&a, path, (uint8_t *)ram) && !mf_art_get(&a, 0, MF_ART_BIG).px);
    remove(path);
}

static void test_cr2_thumbnail(void) {
    const char *path = "tests/out/THUMB.CR2";
    uint8_t b[128], got[16];
    memset(b, 0, sizeof(b));
    memcpy(b, "II*\0\x10\0\0\0CR\2\0", 12);
    put16(b + 16, 1);                                               /* IFD0: one entry, then IFD1 at 40 */
    put16(b + 18, 0x0100); put16(b + 20, 3); put32(b + 22, 1); put32(b + 26, 160);
    put32(b + 30, 40);
    put16(b + 40, 2);
    put16(b + 42, 0x0201); put16(b + 44, 4); put32(b + 46, 1); put32(b + 50, 100);
    put16(b + 54, 0x0202); put16(b + 56, 4); put32(b + 58, 1); put32(b + 62, 10);
    memcpy(b + 100, "\xFF\xD8THUMBNAI", 10);
    for (int i = 0; i < 4; ++i) {
        if (i == 1) put32(b + 62, 17);                              /* larger than the buffer */
        if (i == 2) { put32(b + 62, 10); put32(b + 50, 125); }      /* past the end of the file */
        if (i == 3) { put32(b + 50, 100); put32(b + 30, 0); }       /* no IFD1 */
        FILE *f = fopen(path, "wb");
        CHECK(f && fwrite(b, 1, sizeof(b), f) == sizeof(b));
        fclose(f);
        size_t n = mf_cr2_thumb(path, got, sizeof(got));
        CHECK(i == 0 ? n == 10 && memcmp(got, "\xFF\xD8THUMBNAI", 10) == 0 : n == 0);
    }
    remove(path);
    CHECK(mf_cr2_thumb(path, got, sizeof(got)) == 0);
}

static int decode_file(const char *in, const char *out) {
    FILE *f = fopen(in, "rb");
    if (!f) return 2;
    static uint8_t buf[4u << 20];
    size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    int w, h;
    if (!mf_jpg_info(&dec, buf, n, &w, &h)) return 3;
    uint16_t *px = malloc((size_t)w * (size_t)h * 2);
    if (!mf_jpg_decode(&dec, buf, n, px, w, w, h, 0)) return 4;
    f = fopen(out, "wb");
    if (!f) return 5;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; ++i) {
        fputc((px[i] >> 11) * 255 / 31, f);
        fputc((px[i] >> 5 & 63) * 255 / 63, f);
        fputc((px[i] & 31) * 255 / 31, f);
    }
    fclose(f);
    free(px);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 4 && strcmp(argv[1], "decode") == 0) return decode_file(argv[2], argv[3]);
    RUN_TEST(test_contact_sheet_keys);
    RUN_TEST(test_ui_keys);
    make_print();
    RUN_TEST(test_decoder_reads_own_print);
    RUN_TEST(test_decoder_survives_damage);
    RUN_TEST(test_shrink);
    RUN_TEST(test_render_all_screens);
    RUN_TEST(test_art_file);
    RUN_TEST(test_cr2_thumbnail);
    remove("tests/out/MF_UI.JPG");
    free(g_jpg);
    free(ui.print);
    printf("ALL %d SCREEN TESTS PASSED\n", g_pass);
    return 0;
}
