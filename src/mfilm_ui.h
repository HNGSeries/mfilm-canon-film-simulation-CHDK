#ifndef MFILM_UI_H
#define MFILM_UI_H

#include "mfilm_config.h"
#include "mfilm_menu.h"

/* The M-Film core screen (chdk/core): the menu state of mfilm_menu.c drawn as pictures and
 * anti-aliased text on a 720 x 480 RGB565 canvas, instead of the 45 x 15 character grid the CHDK
 * module draws. Pure drawing: no CHDK, no malloc, no files, so tests/mf_ui_shots.c draws the same
 * screens on a PC. The host shows the canvas (halved to CHDK's 360 x 240 layer, or 1:1). */

#define MF_UI_W         720
#define MF_UI_H         480

/* Contact sheet (S5): 6 frames a row, 5 rows on the screen */
#define MF_UI_COLS      6
#define MF_UI_ROWS      5
#define MF_THUMB_W      108
#define MF_THUMB_H      72
#define MF_THUMB_PX     (MF_THUMB_W * MF_THUMB_H)

/* Canister pictures in MFILM/ART.BIN (tools/gen_art.py), RGB565 on the screen's background colour */
typedef enum { MF_ART_BIG = 0, MF_ART_SMALL = 1, MF_ART_MINI = 2, MF_ART_SIZES = 3 } mf_art_size_t;
typedef struct { const uint16_t *px; int w, h; } mf_pic_t;

typedef struct {
    uint16_t *px;               /* MF_UI_W x MF_UI_H */
    /* A canister picture, or .px NULL (no ART.BIN): a drawn placeholder is shown */
    mf_pic_t (*art)(void *ctx, int film, mf_art_size_t size);
    void *art_ctx;
    uint16_t *print;            /* the print (S7 while it develops, S9, viewer), up to MF_UI_W x MF_UI_H */
    int print_w, print_h;       /* its size, no gap between rows (0: none) */
    int print_rows;             /* rows of it ready, from the top */
    uint16_t *thumbs;           /* contact sheet (S5): MF_MENU_MAX_FRAMES pictures of MF_THUMB_PX each */
    uint8_t thumb_ok[MF_MENU_MAX_FRAMES];   /* 1: thumbs holds this frame's picture */
    int viewer;                 /* 1: S5 shows the selected frame's print full screen */
    int battery_pct;            /* negative: not shown */
} mf_ui_t;

/* Background colour of every screen (and of ART.BIN) */
#define MF_UI_BG_R      11
#define MF_UI_BG_G      11
#define MF_UI_BG_B      12

/* Keys of the core screen on top of mf_menu_key:
 *   S2  Left / Right (and the dial) change the film, Up / Down 24 / 36
 *   S5  SET on a developed frame opens its print (MF_ACT_VIEW_PRINT); SET there develops it again
 *   S6  is never shown: the host calls mf_menu_enter_size and then mf_menu_key(st, MF_KEY_SET)
 *   S9  SET goes on to the next frame, MENU back to the contact sheet */
mf_action_t mf_ui_key(mf_ui_t *ui, mf_menu_state_t *st, mf_key_t key);

/* Draw the whole screen for st into ui->px. */
void mf_ui_render(mf_ui_t *ui, const mf_menu_state_t *st);

/* A small "M-Film is on" label at 0,0 of ui->px for the live view just after power-on. */
void mf_ui_render_toast(mf_ui_t *ui, const mf_menu_state_t *st, int *w, int *h);

/* Host hook for mf_dev_set_band_hook: rows of the print as they are developed (ctx: mf_ui_t). */
void mf_ui_band(void *ctx, const uint8_t *rgb, int width, int y0, int rows);

#endif /* MFILM_UI_H */
