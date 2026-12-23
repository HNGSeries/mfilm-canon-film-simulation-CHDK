/* Draw every screen of the M-Film core (src/mfilm_ui.c) on a PC, as PPM files.
 *
 *   mf_ui_shots OUT_DIR [ART.BIN [PRINT.JPG [THUMB.JPG]]]
 *
 * PRINT.JPG: a size S print (720 x 480) for the develop, done and viewer screens; THUMB.JPG: a
 * 160 x 120 CR2-style thumbnail for the contact sheet. Exits 0 when every screen was written. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mfilm_art.h"
#include "mfilm_jpgdec.h"
#include "mfilm_ui.h"

static uint16_t px[MF_UI_W * MF_UI_H], print[MF_UI_W * MF_UI_H], tmp[160 * 120], art_ram[MF_ART_RAM_BYTES / 2],
    thumbs[MF_MENU_MAX_FRAMES * MF_THUMB_PX];
static mf_menu_state_t st;
static mf_ui_t ui;
static mf_art_t art;
static mf_jpgdec_t dec;
static const char *dir;
static int failed;

static void shot(const char *name) {
    char path[512];
    memset(px, 0xAA, sizeof(px));
    mf_ui_render(&ui, &st);
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { failed = 1; return; }
    fprintf(f, "P6\n%d %d\n255\n", MF_UI_W, MF_UI_H);
    for (int i = 0; i < MF_UI_W * MF_UI_H; ++i) {
        uint16_t p = px[i];
        fputc((p >> 11) << 3 | (p >> 13), f);
        fputc(((p >> 5) & 63) << 2 | ((p >> 9) & 3), f);
        fputc((p & 31) << 3 | ((p >> 2) & 7), f);
    }
    fclose(f);
}

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(len > 0 ? (size_t)len : 1);
    *n = fread(b, 1, (size_t)len, f);
    fclose(f);
    return b;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    dir = argv[1];
    size_t np = 0, nt = 0;
    uint8_t *jpg = slurp(argc > 3 ? argv[3] : NULL, &np), *thumb = slurp(argc > 4 ? argv[4] : NULL, &nt);
    ui.px = px;
    ui.print = print;
    ui.thumbs = thumbs;
    ui.battery_pct = 84;
    if (argc > 2 && mf_art_open(&art, argv[2], (uint8_t *)art_ram)) { ui.art = mf_art_get; ui.art_ctx = &art; }

    mf_menu_init(&st);
    st.frame_cols = MF_UI_COLS;
    mf_menu_key(&st, MF_KEY_ALT);
    shot("01-home-empty");
    mf_menu_set_roll(&st, 1, 3, 0, 36, 12);
    shot("02-home");
    mf_menu_set_roll(&st, 1, 3, 6, 24, 24);
    shot("03-home-full");
    mf_menu_set_roll(&st, 1, 3, 0, 36, 12);

    st.cursor = 1;
    mf_ui_key(&ui, &st, MF_KEY_SET);
    mf_ui_key(&ui, &st, MF_KEY_RIGHT);
    mf_ui_key(&ui, &st, MF_KEY_RIGHT);
    shot("04-new-film");
    mf_ui_key(&ui, &st, MF_KEY_SET);
    shot("05-end-roll");
    mf_ui_key(&ui, &st, MF_KEY_MENU);
    mf_ui_key(&ui, &st, MF_KEY_MENU);

    st.cursor = 2;
    mf_ui_key(&ui, &st, MF_KEY_SET);
    shot("06-darkroom-empty");
    mf_roll_item_t r[7];
    for (int i = 0; i < 7; ++i) {
        r[i].number = 7 - i;
        r[i].film = i;
        r[i].frames = i ? 36 : 12;
        r[i].in_camera = i == 0;
    }
    mf_menu_set_rolls(&st, r, 7);
    shot("07-darkroom");
    mf_ui_key(&ui, &st, MF_KEY_SET);
    shot("08-frames-empty");
    mf_frame_item_t fr[34];
    for (int i = 0; i < 34; ++i) {
        fr[i].number = i + 1;
        snprintf(fr[i].file, sizeof(fr[i].file), "IMG_%04d.CR2", 101 + i);
        fr[i].print = i == 2 || i == 7 ? MF_PRINT_S : (i == 5 ? MF_PRINT_NORAW : MF_PRINT_NONE);
    }
    mf_menu_set_frames(&st, fr, 34);
    shot("09-frames-loading");
    int w, h;
    for (int i = 0; i < 34; ++i) {
        if (fr[i].print == MF_PRINT_NORAW || !thumb || !mf_jpg_info(&dec, thumb, nt, &w, &h)) continue;
        if (!mf_jpg_decode(&dec, thumb, nt, tmp, 160, 160, 120, 0)) { failed = 1; continue; }
        mf_shrink565(tmp, 160, 0, (h - w * 2 / 3) / 2, w, w * 2 / 3, thumbs + i * MF_THUMB_PX, MF_THUMB_W, MF_THUMB_W, MF_THUMB_H);
        ui.thumb_ok[i] = 1;
    }
    for (int i = 0; i < 9; ++i) mf_ui_key(&ui, &st, MF_KEY_RIGHT);
    shot("10-frames");
    for (int i = 0; i < 4; ++i) mf_ui_key(&ui, &st, MF_KEY_DOWN);
    shot("11-frames-end");

    if (jpg && mf_jpg_info(&dec, jpg, np, &w, &h) && w <= MF_UI_W && h <= MF_UI_H) {
        if (!mf_jpg_decode(&dec, jpg, np, print, w, w, h, 1)) failed = 1;
        ui.print_w = w;
        ui.print_h = h;
    }
    if (mf_ui_key(&ui, &st, MF_KEY_SET) != MF_ACT_ENTER_SIZE) failed = 1;
    mf_menu_enter_size(&st, 3u << 20, 2u << 20, 1u << 20, 1u << 20, 80);
    if (mf_menu_key(&st, MF_KEY_SET) != MF_ACT_START_DEV_S) failed = 1;
    mf_menu_dev_progress(&st, 1, 12, 0);
    shot("12-reading");
    ui.print_rows = 256;
    mf_menu_dev_progress(&st, 2, 57, 0);
    shot("13-developing");
    mf_ui_key(&ui, &st, MF_KEY_MENU);
    shot("14-stop");
    mf_ui_key(&ui, &st, MF_KEY_MENU);
    ui.print_rows = 480;
    mf_menu_dev_progress(&st, 4, 92, 1);
    shot("15-saving");
    mf_menu_finish_dev(&st, MF_ERR_NONE, 0, "A/MFILM/PRINTS/R007/MF_0733S.JPG");
    shot("16-done");
    mf_ui_key(&ui, &st, MF_KEY_MENU);
    mf_ui_key(&ui, &st, MF_KEY_SET);
    if (!ui.viewer) failed = 1;
    shot("17-view");
    mf_ui_key(&ui, &st, MF_KEY_MENU);
    mf_menu_show_error(&st, MF_ERR_NOCR2);
    shot("18-error");
    free(jpg);
    free(thumb);
    return failed;
}
