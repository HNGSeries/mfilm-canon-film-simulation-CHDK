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

static int file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

typedef struct {
    int width;
    int height;
    int black;
    int white;
    int fail_at_row;    /* -1 = never fail */
} synth_raw_t;

static int synth_read_row(void *ctx, int y, uint16_t *row_buf) {
    const synth_raw_t *s = (const synth_raw_t *)ctx;
    if (s->fail_at_row >= 0 && y >= s->fail_at_row) {
        return 0;
    }
    int span = s->white - s->black;
    int row_odd = y & 1;
    for (int x = 0; x < s->width; ++x) {
        float fx = (float)x / (float)s->width;
        float fy = (float)y / (float)s->height;
        float lvl;
        if (!row_odd && !(x & 1))      lvl = 0.15f + 0.65f * fx;
        else if (row_odd && (x & 1))   lvl = 0.15f + 0.65f * fy;
        else                           lvl = 0.20f + 0.50f * (1.0f - fx * fy);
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

    /* S1 Home with open roll: row 0 = Continue shooting (ux-spec.md §5) */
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

    /* S11 Error: E-LOG returns to S1 Home; E-MEM returns to S5 Frames (ux-spec.md §6) */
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
    FILE *bf = fopen(bad_cr2, "wb");
    CHECK(bf != NULL);
    fputs("NOT_A_CR2_FILE", bf);
    fclose(bf);

    synth_raw_t s12 = { 720, 480, 511, 4095, -1 };
    mf_raw_source_t src = { 720, 480, 12, 511, 4095, 1.85f, 1.50f, MF_CFA_RGGB, 0, &s12, synth_read_row };
    mf_dev_request_t req;
    memset(&req, 0, sizeof(req));
    req.cr2_path = "tests/out/does_not_exist.CR2";
    req.out_jpg_path = out;
    req.requested_size = MF_SIZE_S;
    req.free_ram_bytes = 300u * 1024u;      /* all 4 pre-flights failing at once */
    req.max_block_bytes = 64u * 1024u;
    req.sys_free_bytes = 300u * 1024u;
    req.free_card_kb = 100u;
    req.battery_pct = 5;
    req.raw_src = &src;

    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 600u * 1024u);

    /* M and L refused even if caller forces request */
    req.requested_size = MF_SIZE_M;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_DEV);
    req.requested_size = MF_SIZE_L;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_DEV);
    req.requested_size = MF_SIZE_S;

    /* Pre-flight order (ux-spec.md §6): 1) CR2 -> 2) RAM -> 3) Card -> 4) Battery */
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_NOCR2);
    req.cr2_path = bad_cr2;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW);
    req.cr2_path = cr2;

    /* Sliced CR2 (e.g. G15) returns E-RAW in v0 */
    src.cr2_sliced = 1;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW);
    src.cr2_sliced = 0;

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
    CHECK(tr.live_bytes == 0 && tr.alloc_count == tr.free_count);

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
    FILE *tf = fopen(tmp, "wb");
    CHECK(tf != NULL);
    fputs("STALE_TMP_DATA", tf);
    fclose(tf);
    CHECK(file_exists(tmp));

    /* Fail immediately via OOM after stale cleanup -> stale .TMP must be gone */
    synth_raw_t s12 = { 720, 480, 511, 4095, -1 };
    mf_raw_source_t src = { 720, 480, 12, 511, 4095, 1.85f, 1.50f, MF_CFA_RGGB, 0, &s12, synth_read_row };
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 100u * 1024u); /* forces OOM */
    mf_dev_request_t req;
    memset(&req, 0, sizeof(req));
    req.cr2_path = cr2;
    req.out_jpg_path = out;
    req.requested_size = MF_SIZE_S;
    req.free_ram_bytes = 1800u * 1024u;
    req.max_block_bytes = 512u * 1024u;
    req.sys_free_bytes = 1800u * 1024u;
    req.free_card_kb = 8192u;
    req.battery_pct = 80;
    req.raw_src = &src;

    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_MEM);
    CHECK(!file_exists(tmp));
    CHECK(tr.live_bytes == 0 && tr.alloc_count == tr.free_count);
    remove(cr2);
}

static void test_five_consecutive_s_develops_zero_leak(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/g7x_sim.CR2";
    write_fake_cr2(cr2);

    synth_raw_t s_g7x = { 1440, 960, 511, 4095, -1 };
    synth_raw_t s_g5x = { 1440, 960, 2048, 16383, -1 };
    mf_mem_tracker_t tr;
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
            1.85f, 1.50f, MF_CFA_RGGB, 0,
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
        req.sys_free_bytes = 1024u * 1024u;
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
        CHECK(r.mode_used == MF_DEV_MODE_B_STREAMING_S);
        CHECK(r.out_width == MF_S_WIDTH && r.out_height == MF_S_HEIGHT);
        CHECK(pc.entered_saving == 1 && pc.last_step == 4 && pc.last_pct == 100);
        CHECK(tr.live_bytes == 0 && tr.alloc_count == tr.free_count);

        mf_menu_finish_dev(&menu, r.err, r.canceled, out_path);
        CHECK(menu.screen == MF_SCR_DONE);
    }

    printf("  [INFO] 5x S (720x480, 1440px sim) working peak RAM = %zu B (%.1f KB), live = %zu B, allocs = %zu, frees = %zu\n",
           tr.peak_bytes, (double)tr.peak_bytes / 1024.0, tr.live_bytes, tr.alloc_count, tr.free_count);
    CHECK(tr.peak_bytes <= 550u * 1024u);
}

static void test_real_5472_sensor_width_and_gbrg_cfa(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/g7x_5472.CR2";
    const char *out = "tests/out/MF_5472S.JPG";
    write_fake_cr2(cr2);

    /* Real G7 X / G5 X sensor width (5472 px) with GBRG CFA check */
    synth_raw_t s_real = { 5472, 480, 511, 4095, -1 };
    mf_raw_source_t src = { 5472, 480, 12, 511, 4095, 1.85f, 1.50f, MF_CFA_GBRG, 0, &s_real, synth_read_row };
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 500u * 1024u);

    mf_dev_request_t req;
    memset(&req, 0, sizeof(req));
    req.cr2_path = cr2;
    req.out_jpg_path = out;
    req.requested_size = MF_SIZE_S;
    req.free_ram_bytes = 1500u * 1024u;
    req.max_block_bytes = 256u * 1024u;
    req.sys_free_bytes = 1500u * 1024u;
    req.free_card_kb = 16384u;
    req.battery_pct = 80;
    req.raw_src = &src;

    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_NONE);
    CHECK(r.out_width == MF_S_WIDTH && r.out_height == MF_S_HEIGHT);
    CHECK(tr.live_bytes == 0 && tr.alloc_count == tr.free_count);
    printf("  [INFO] Real width 5472px S (720x480) working peak RAM = %zu B (%.1f KB)\n",
           tr.peak_bytes, (double)tr.peak_bytes / 1024.0);
    remove(cr2);
}

static void test_cancel_mid_develop_and_before_step4_returns_s5(void) {
    /* Self-contained: creates its own CR2 */
    MKDIR("tests/out");
    const char *cr2 = "tests/out/cancel_self.CR2";
    const char *out = "tests/out/MF_CANCEL.JPG";
    const char *tmp = "tests/out/MF_CANCEL.TMP";
    write_fake_cr2(cr2);

    synth_raw_t s12 = { 1440, 960, 511, 4095, -1 };
    mf_raw_source_t src = { 1440, 960, 12, 511, 4095, 1.85f, 1.50f, MF_CFA_RGGB, 0, &s12, synth_read_row };

    /* Subcase 1: cancel mid-develop (45%), Subcase 2: cancel during final band (85%, before Step 4 Saving) */
    const int thresholds[2] = { 45, 85 };
    for (int i = 0; i < 2; ++i) {
        remove(out);
        remove(tmp);
        mf_menu_state_t menu;
        mf_menu_init(&menu, 3);
        menu.screen = MF_SCR_DEV;
        menu.selected_frame = 2;

        prog_ctx_t pc = { &menu, 0, 0, 0, thresholds[i] };
        mf_mem_tracker_t tr;
        mf_mem_init(&tr, 550u * 1024u);

        mf_dev_request_t req;
        memset(&req, 0, sizeof(req));
        req.cr2_path = cr2;
        req.out_jpg_path = out;
        req.requested_size = MF_SIZE_S;
        req.free_ram_bytes = 1800u * 1024u;
        req.max_block_bytes = 512u * 1024u;
        req.sys_free_bytes = 1800u * 1024u;
        req.free_card_kb = 16384u;
        req.battery_pct = 85;
        req.raw_src = &src;
        req.cb_ctx = &pc;
        req.on_progress = cb_progress;
        req.on_enter_saving = cb_saving;
        req.should_cancel = cb_cancel;

        mf_dev_result_t r = mf_dev_s_run(&req, &tr);
        CHECK(r.err == MF_ERR_NONE && r.canceled == 1);
        CHECK(pc.entered_saving == 0);
        CHECK(tr.live_bytes == 0 && tr.alloc_count == tr.free_count);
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

    /* Fails halfway through sensor rows after .TMP has already been opened */
    synth_raw_t s_fail = { 1440, 960, 511, 4095, 300 };
    mf_raw_source_t src = { 1440, 960, 12, 511, 4095, 1.85f, 1.50f, MF_CFA_RGGB, 0, &s_fail, synth_read_row };
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 550u * 1024u);

    mf_dev_request_t req;
    memset(&req, 0, sizeof(req));
    req.cr2_path = cr2;
    req.out_jpg_path = out;
    req.requested_size = MF_SIZE_S;
    req.free_ram_bytes = 1800u * 1024u;
    req.max_block_bytes = 512u * 1024u;
    req.sys_free_bytes = 1800u * 1024u;
    req.free_card_kb = 16384u;
    req.battery_pct = 80;
    req.raw_src = &src;

    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    CHECK(r.err == MF_ERR_RAW);
    CHECK(!file_exists(out));
    CHECK(!file_exists(tmp));
    CHECK(tr.live_bytes == 0 && tr.alloc_count == tr.free_count);
    remove(cr2);
}

static void test_atomic_overwrite_existing_jpg(void) {
    MKDIR("tests/out");
    const char *cr2 = "tests/out/over.CR2";
    const char *out = "tests/out/MF_OVER.JPG";
    const char *tmp = "tests/out/MF_OVER.TMP";
    const char *old = "tests/out/MF_OVER.OLD";
    write_fake_cr2(cr2);

    /* Plant an existing JPEG marker */
    FILE *f = fopen(out, "wb");
    CHECK(f != NULL);
    fputs("OLD_JPEG_SENTINEL", f);
    fclose(f);

    /* 1) Mid-develop RAW failure must leave original MF_OVER.JPG completely untouched */
    synth_raw_t s_fail = { 1440, 960, 511, 4095, 100 };
    mf_raw_source_t src_fail = { 1440, 960, 12, 511, 4095, 1.85f, 1.50f, MF_CFA_RGGB, 0, &s_fail, synth_read_row };
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 550u * 1024u);

    mf_dev_request_t req;
    memset(&req, 0, sizeof(req));
    req.cr2_path = cr2;
    req.out_jpg_path = out;
    req.requested_size = MF_SIZE_S;
    req.free_ram_bytes = 1800u * 1024u;
    req.max_block_bytes = 512u * 1024u;
    req.sys_free_bytes = 1800u * 1024u;
    req.free_card_kb = 16384u;
    req.battery_pct = 80;
    req.raw_src = &src_fail;

    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_RAW);
    char check_buf[32] = {0};
    f = fopen(out, "rb");
    CHECK(f != NULL);
    CHECK(fread(check_buf, 1, 17, f) == 17);
    fclose(f);
    CHECK(strcmp(check_buf, "OLD_JPEG_SENTINEL") == 0);
    CHECK(!file_exists(tmp) && !file_exists(old));

    /* 2) Successful re-develop atomically replaces MF_OVER.JPG via .OLD and cleans up .OLD/.TMP */
    synth_raw_t s_ok = { 1440, 960, 511, 4095, -1 };
    mf_raw_source_t src_ok = { 1440, 960, 12, 511, 4095, 1.85f, 1.50f, MF_CFA_RGGB, 0, &s_ok, synth_read_row };
    req.raw_src = &src_ok;
    CHECK(mf_dev_s_run(&req, &tr).err == MF_ERR_NONE);
    CHECK(file_exists(out));
    CHECK(!file_exists(tmp) && !file_exists(old));
    unsigned char magic[2] = {0, 0};
    f = fopen(out, "rb");
    CHECK(f != NULL);
    CHECK(fread(magic, 1, 2, f) == 2);
    fclose(f);
    CHECK(magic[0] == 0xFF && magic[1] == 0xD8);
    CHECK(tr.live_bytes == 0 && tr.alloc_count == tr.free_count);
    remove(cr2);
}

static void test_mode_c_low_ram_fallback_540x360(void) {
    /* Self-contained: creates its own CR2 */
    MKDIR("tests/out");
    const char *cr2 = "tests/out/modec_self.CR2";
    const char *out = "tests/out/MF_FALLBACK_S.JPG";
    write_fake_cr2(cr2);

    synth_raw_t s12 = { 1080, 720, 511, 4095, -1 };
    mf_raw_source_t src = { 1080, 720, 12, 511, 4095, 1.85f, 1.50f, MF_CFA_RGGB, 0, &s12, synth_read_row };
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 320u * 1024u);

    mf_dev_request_t req;
    memset(&req, 0, sizeof(req));
    req.cr2_path = cr2;
    req.out_jpg_path = out;
    req.requested_size = MF_SIZE_S;
    req.free_ram_bytes = 900u * 1024u;
    req.max_block_bytes = 180u * 1024u;
    req.sys_free_bytes = 900u * 1024u;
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
    remove(cr2);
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

    /* Second mf_roll_write_header on same path MUST fail with MF_ERR_LOG (O_EXCL) and keep original bytes */
    mf_roll_header_t hdr2 = { 1, "gold200", 24, "2026-12-08 11:00:00" };
    CHECK(mf_roll_write_header(log_path, &hdr2) == MF_ERR_LOG);

    f = fopen(log_path, "rb");
    CHECK(f != NULL);
    char after[512] = {0};
    size_t n_after = fread(after, 1, sizeof(after) - 1, f);
    fclose(f);
    CHECK(n_after == n_before && memcmp(before, after, n_before) == 0);
}

int main(void) {
    RUN_TEST(test_ram_mode_selection);
    RUN_TEST(test_menu_ux_spec_alignment);
    RUN_TEST(test_preflight_order_and_errors);
    RUN_TEST(test_sibling_83_path_and_stale_tmp_cleanup);
    RUN_TEST(test_five_consecutive_s_develops_zero_leak);
    RUN_TEST(test_real_5472_sensor_width_and_gbrg_cfa);
    RUN_TEST(test_cancel_mid_develop_and_before_step4_returns_s5);
    RUN_TEST(test_raw_read_failure_mid_develop_cleans_tmp);
    RUN_TEST(test_atomic_overwrite_existing_jpg);
    RUN_TEST(test_mode_c_low_ram_fallback_540x360);
    RUN_TEST(test_roll_log_writer_and_o_excl_protection);
    printf("ALL %d C CORE TESTS PASSED\n", g_pass);
    return 0;
}
