#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mfilm_config.h"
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

typedef struct {
    int width;
    int height;
    int black;
    int white;
} synth_raw_t;

static int synth_read_row(void *ctx, int y, uint16_t *row_buf) {
    const synth_raw_t *s = (const synth_raw_t *)ctx;
    int span = s->white - s->black;
    int row_odd = y & 1;
    for (int x = 0; x < s->width; ++x) {
        /* Smooth diagonal color gradient so developed JPEG is visually verifiable */
        float fx = (float)x / (float)s->width;
        float fy = (float)y / (float)s->height;
        float lvl;
        if (!row_odd && !(x & 1))      lvl = 0.15f + 0.65f * fx;              /* R */
        else if (row_odd && (x & 1))   lvl = 0.15f + 0.65f * fy;              /* B */
        else                           lvl = 0.20f + 0.50f * (1.0f - fx * fy);/* G */
        int v = s->black + (int)(lvl * (float)span);
        if (v > s->white) v = s->white;
        row_buf[x] = (uint16_t)v;
    }
    return 1;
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

static void test_ram_mode_selection(void) {
    /* G5 X with 4 MB EXMEM -> Mode A */
    CHECK(mf_dev_pick_mode(4096u * 1024u, 2048u * 1024u) == MF_DEV_MODE_A_SINGLE_PASS);
    /* G7 X typical ~1.8 MB free Canon heap, no EXMEM -> Mode B streaming 720x480 */
    CHECK(mf_dev_pick_mode(1800u * 1024u, 512u * 1024u) == MF_DEV_MODE_B_STREAMING_S);
    /* Tight camera ~950 KB free heap -> Mode C fallback 540x360 */
    CHECK(mf_dev_pick_mode(950u * 1024u, 200u * 1024u) == MF_DEV_MODE_C_FALLBACK_S_LITE);
    /* Too fragmented (max block < 140 KB even with 1.5 MB total) -> falls back to Mode C */
    CHECK(mf_dev_pick_mode(1500u * 1024u, 120u * 1024u) == MF_DEV_MODE_C_FALLBACK_S_LITE);
    /* Below safety floor -> NONE (E-MEM) */
    CHECK(mf_dev_pick_mode(700u * 1024u, 500u * 1024u) == MF_DEV_MODE_NONE);
    CHECK(mf_dev_pick_mode(1200u * 1024u, 64u * 1024u) == MF_DEV_MODE_NONE);
}

static void test_menu_s6_locks_m_and_l_in_dev(void) {
    mf_menu_state_t st;
    mf_menu_init(&st, 4);
    st.frame_count = 5;

    /* Navigate: S0 -> ALT -> S1 Home -> Down -> Darkroom -> SET -> S4 -> SET -> S5 -> SET -> S6 */
    mf_menu_key(&st, MF_KEY_ALT);
    CHECK(st.screen == MF_SCR_HOME);
    mf_menu_key(&st, MF_KEY_DOWN);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_ROLLS);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_FRAMES);
    mf_menu_key(&st, MF_KEY_SET);
    CHECK(st.screen == MF_SCR_SIZE);
    CHECK(st.selected_size == MF_SIZE_S);

    /* Render S6 and verify M and L show IN DEV and cannot be selected */
    char grid[MF_GRID_ROWS][MF_GRID_COLS + 1];
    mf_menu_render(&st, grid);
    CHECK(strstr(grid[4], "(*) S   720 x 480") != NULL);
    CHECK(strstr(grid[6], "M") != NULL && strstr(grid[6], "IN DEV") != NULL);
    CHECK(strstr(grid[7], "L") != NULL && strstr(grid[7], "IN DEV") != NULL);
    CHECK(strstr(grid[9], "M and L are in development.") != NULL);

    /* Repeatedly press UP/DOWN/WHEEL: cursor must stay locked on S */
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
    mf_menu_set_progress(&st, 1, 10); /* attempted regression ignored */
    CHECK(st.dev_step == 2 && st.dev_percent == 40);

    /* MENU on S7 opens S8 Confirm Stop; MENU returns to S7 without losing % */
    mf_menu_key(&st, MF_KEY_MENU);
    CHECK(st.screen == MF_SCR_CONFIRM_STOP);
    mf_menu_key(&st, MF_KEY_MENU);
    CHECK(st.screen == MF_SCR_DEV && st.dev_percent == 40);

    /* M and L helper checks */
    CHECK(mf_size_is_enabled(MF_SIZE_S) == 1);
    CHECK(mf_size_is_enabled(MF_SIZE_M) == 0);
    CHECK(mf_size_is_enabled(MF_SIZE_L) == 0);
    CHECK(strcmp(mf_size_status_tag(MF_SIZE_M), "IN DEV") == 0);
    CHECK(strcmp(mf_size_status_tag(MF_SIZE_L), "IN DEV") == 0);
}

static void test_preflight_errors_and_ml_refusal(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/valid.CR2";
    const char *bad_cr2 = "tests/out/bad.CR2";
    const char *out = "tests/out/err_out.JPG";
    write_fake_cr2(cr2);
    FILE *bf = fopen(bad_cr2, "wb");
    CHECK(bf != NULL);
    fputs("NOT_A_CR2_FILE", bf);
    fclose(bf);

    synth_raw_t s12 = { 720, 480, 511, 4095 };
    mf_raw_source_t src = { 720, 480, 12, 511, 4095, 1.85f, 1.50f, &s12, synth_read_row };
    mf_dev_request_t req;
    memset(&req, 0, sizeof(req));
    req.cr2_path = cr2;
    req.out_jpg_path = out;
    req.requested_size = MF_SIZE_S;
    req.free_ram_bytes = 1800u * 1024u;
    req.max_block_bytes = 512u * 1024u;
    req.free_card_kb = 8192u;
    req.battery_pct = 80;
    req.raw_src = &src;

    mf_mem_tracker_t tr;

    /* 1. M and L refused even if caller forces request */
    req.requested_size = MF_SIZE_M;
    mf_mem_init(&tr, 600u * 1024u);
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_DEV);
    CHECK(tr.live_bytes == 0);
    req.requested_size = MF_SIZE_L;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_DEV);
    req.requested_size = MF_SIZE_S;

    /* 2. E-MEM */
    req.free_ram_bytes = 500u * 1024u;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_MEM);
    CHECK(strcmp(mf_err_code(MF_ERR_MEM), "E-MEM") == 0);
    req.free_ram_bytes = 1800u * 1024u;

    /* 3. E-CARD */
    req.free_card_kb = 100u;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_CARD);
    CHECK(strcmp(mf_err_code(MF_ERR_CARD), "E-CARD") == 0);
    req.free_card_kb = 8192u;

    /* 4. E-BATT */
    req.battery_pct = 5;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_BATT);
    CHECK(strcmp(mf_err_code(MF_ERR_BATT), "E-BATT") == 0);
    req.battery_pct = 80;

    /* 5. E-NOCR2 */
    req.cr2_path = "tests/out/does_not_exist.CR2";
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_NOCR2);
    CHECK(strcmp(mf_err_code(MF_ERR_NOCR2), "E-NOCR2") == 0);

    /* 6. E-RAW */
    req.cr2_path = bad_cr2;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW);
    CHECK(strcmp(mf_err_code(MF_ERR_RAW), "E-RAW") == 0);
    CHECK(tr.live_bytes == 0 && tr.alloc_count == tr.free_count);

    remove(bad_cr2);
    remove(out);
}

static void test_five_consecutive_s_develops_zero_leak(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/g7x_sim.CR2";
    write_fake_cr2(cr2);

    /* Simulate G7 X (12-bit, Mode B streaming) and G5 X (14-bit, Mode A/B) */
    synth_raw_t s_g7x = { 1440, 960, 511, 4095 };   /* 2x scaled test sensor for fast CI */
    synth_raw_t s_g5x = { 1440, 960, 2048, 16383 };
    mf_mem_tracker_t tr;
    /* Strict 550 KB working buffer budget for Mode B streaming 720x480! */
    mf_mem_init(&tr, 550u * 1024u);

    mf_menu_state_t menu;
    mf_menu_init(&menu, 3);

    for (int i = 1; i <= 5; ++i) {
        char out_path[128];
        snprintf(out_path, sizeof(out_path), "tests/out/MF_010%dS.JPG", i);
        int is_g5x = (i % 2 == 0);
        mf_raw_source_t src = {
            1440, 960, is_g5x ? 14 : 12,
            is_g5x ? 2048 : 511,
            is_g5x ? 16383 : 4095,
            1.85f, 1.50f,
            is_g5x ? (void *)&s_g5x : (void *)&s_g7x,
            synth_read_row
        };
        prog_ctx_t pc = { &menu, 0, 0, 0, 0 };
        menu.screen = MF_SCR_DEV;
        menu.dev_step = 1;
        menu.dev_percent = 0;

        mf_dev_request_t req;
        memset(&req, 0, sizeof(req));
        req.cr2_path = cr2;
        req.out_jpg_path = out_path;
        req.requested_size = MF_SIZE_S;
        req.free_ram_bytes = is_g5x ? (4096u * 1024u) : (1800u * 1024u);
        req.max_block_bytes = 512u * 1024u;
        req.free_card_kb = 16384u;
        req.battery_pct = 85;
        req.raw_src = &src;
        req.cb_ctx = &pc;
        req.on_progress = cb_progress;
        req.on_enter_saving = cb_saving;
        req.should_cancel = cb_cancel;

        mf_dev_result_t r = mf_dev_s_run(&req, &tr);
        CHECK(r.err == MF_ERR_NONE);
        CHECK(r.canceled == 0);
        CHECK(r.out_width == MF_S_WIDTH && r.out_height == MF_S_HEIGHT);
        CHECK(pc.entered_saving == 1 && pc.last_step == 4 && pc.last_pct == 100);
        /* Zero leak after EVERY single frame */
        CHECK(tr.live_bytes == 0);
        CHECK(tr.alloc_count == tr.free_count);

        mf_menu_finish_dev(&menu, r.err, out_path);
        CHECK(menu.screen == MF_SCR_DONE);
    }

    printf("  [INFO] 5x S (720x480) working peak RAM = %zu B (%.1f KB), live = %zu B, allocs = %zu, frees = %zu\n",
           tr.peak_bytes, (double)tr.peak_bytes / 1024.0, tr.live_bytes, tr.alloc_count, tr.free_count);
    CHECK(tr.peak_bytes <= 550u * 1024u);
}

static void test_cancel_mid_develop_leaves_no_temp_or_jpg(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/g7x_sim.CR2";
    const char *out = "tests/out/MF_CANCEL.JPG";
    const char *tmp = "tests/out/MF_CANCEL.JPG.TMP";
    remove(out);
    remove(tmp);

    synth_raw_t s12 = { 1440, 960, 511, 4095 };
    mf_raw_source_t src = { 1440, 960, 12, 511, 4095, 1.85f, 1.50f, &s12, synth_read_row };
    prog_ctx_t pc = { NULL, 0, 0, 0, 45 }; /* cancel once >= 45% */
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 550u * 1024u);

    mf_dev_request_t req;
    memset(&req, 0, sizeof(req));
    req.cr2_path = cr2;
    req.out_jpg_path = out;
    req.requested_size = MF_SIZE_S;
    req.free_ram_bytes = 1800u * 1024u;
    req.max_block_bytes = 512u * 1024u;
    req.free_card_kb = 16384u;
    req.battery_pct = 85;
    req.raw_src = &src;
    req.cb_ctx = &pc;
    req.on_progress = cb_progress;
    req.should_cancel = cb_cancel;

    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE && r.canceled == 1);
    CHECK(tr.live_bytes == 0 && tr.alloc_count == tr.free_count);
    CHECK(fopen(out, "rb") == NULL);
    CHECK(fopen(tmp, "rb") == NULL);
}

static void test_mode_c_low_ram_fallback_540x360(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/g7x_sim.CR2";
    const char *out = "tests/out/MF_FALLBACK_S.JPG";
    synth_raw_t s12 = { 1080, 720, 511, 4095 };
    mf_raw_source_t src = { 1080, 720, 12, 511, 4095, 1.85f, 1.50f, &s12, synth_read_row };
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 320u * 1024u); /* Strict 320 KB working RAM cap for Mode C */

    mf_dev_request_t req;
    memset(&req, 0, sizeof(req));
    req.cr2_path = cr2;
    req.out_jpg_path = out;
    req.requested_size = MF_SIZE_S;
    req.free_ram_bytes = 950u * 1024u;
    req.max_block_bytes = 180u * 1024u;
    req.free_card_kb = 8192u;
    req.battery_pct = 70;
    req.raw_src = &src;

    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE);
    CHECK(r.mode_used == MF_DEV_MODE_C_FALLBACK_S_LITE);
    CHECK(r.out_width == MF_S_FALLBACK_WIDTH && r.out_height == MF_S_FALLBACK_HEIGHT);
    CHECK(tr.live_bytes == 0 && tr.alloc_count == tr.free_count);
    printf("  [INFO] Mode C fallback (540x360) working peak RAM = %zu B (%.1f KB)\n",
           tr.peak_bytes, (double)tr.peak_bytes / 1024.0);
}

static void test_roll_log_writer(void) {
    MKDIR("tests/out");
    const char *log_path = "tests/out/ROLL_001.TXT";
    mf_roll_header_t hdr = { 1, "portra400", 36, "2026-12-07 10:00:00" };
    CHECK(mf_roll_write_header(log_path, &hdr) == MF_ERR_NONE);
    CHECK(mf_roll_append_frame(log_path, 1, "IMG_0001.CR2", "2026-12-07 10:01:00", "2.8") == MF_ERR_NONE);
    CHECK(mf_roll_append_frame(log_path, 2, "IMG_0002.CR2", "2026-12-07 10:02:00", "4.0") == MF_ERR_NONE);
    CHECK(mf_roll_append_rewind(log_path, "2026-12-07 10:05:00", 2, 36) == MF_ERR_NONE);
}

int main(void) {
    RUN_TEST(test_ram_mode_selection);
    RUN_TEST(test_menu_s6_locks_m_and_l_in_dev);
    RUN_TEST(test_preflight_errors_and_ml_refusal);
    RUN_TEST(test_five_consecutive_s_develops_zero_leak);
    RUN_TEST(test_cancel_mid_develop_leaves_no_temp_or_jpg);
    RUN_TEST(test_mode_c_low_ram_fallback_540x360);
    RUN_TEST(test_roll_log_writer);
    printf("ALL %d C CORE TESTS PASSED\n", g_pass);
    return 0;
}
