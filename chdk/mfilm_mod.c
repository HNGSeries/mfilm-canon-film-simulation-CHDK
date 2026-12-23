/* M-Film CHDK module glue: a CHDK 1.7.0 tool module (MTYPE_TOOL). The same source builds three
 * MFILM.FLT files, one per CHDK processor family (chdk/build_flt.sh): DIGIC 4 / 5 (G12, S95, G15,
 * S110, G1 X, SX50 HS), DIGIC 6 (G7 X, G5 X, G16) and DIGIC 7 (G7 X Mark II). Colours are CHDK's
 * own colour slots and the frame is drawn in CHDK's 360 x 240 screen space, so the palette screens
 * of DIGIC 4 / 5 and the RGBA screens of DIGIC 6 / 7 take the same code.
 *
 * The portable core (src/) knows nothing about CHDK. This file connects it to CHDK's GUI:
 *   - gui_handler: keys -> mf_cam_key, redraw -> mf_menu_render_frame drawn with draw_string
 *   - what a key asks for (roll logs, lists, the develop task) is in chdk/mf_cam.c, shared with
 *     the M-Film core (chdk/core)
 * Only functions in CHDK's module export list are called (modules/module_exportlist.c).
 * What still needs checking on each camera: docs/chdk-module.md. */

#include "camera_info.h"
#include "keyboard.h"
#include "gui.h"
#include "gui_draw.h"
#include "clock.h"
#include "string.h"
#include "module_def.h"
#include "simple_module.h"

#include "mf_cam.h"

static mf_frame_t g_fr;
static int g_running;

/* -------------------------------------------------------------------------
 * GUI mode
 * ------------------------------------------------------------------------- */

static color tok_color(int t) {
    /* Provisional token -> CHDK palette slots; real RGB values to be read on the camera (ux-spec.md 2.3) */
    switch (t) {
        case MF_COL_PANEL:    return COLOR_GREY_DK;
        case MF_COL_TEXT:     return COLOR_WHITE;
        case MF_COL_TEXT_DIM: return COLOR_GREY_LT;
        case MF_COL_DISABLED: return COLOR_GREY;
        case MF_COL_ACCENT:   return COLOR_YELLOW;
        case MF_COL_ERROR:    return COLOR_RED;
        default:              return COLOR_BLACK;
    }
}

static void draw_frame(void) {
    int x0 = camera_screen.disp_left + (camera_screen.disp_width - MF_SCREEN_W) / 2;
    int y0 = (camera_screen.height - MF_SCREEN_H) / 2;
    char run[MF_GRID_COLS + 1];
    mf_menu_render_frame(&g_st, &g_fr);
    for (int r = 0; r < MF_GRID_ROWS; ++r) {
        int c = 0;
        while (c < MF_GRID_COLS) {
            int fg = g_fr.fg[r][c], bg = g_fr.bg[r][c], start = c, n = 0;
            while (c < MF_GRID_COLS && g_fr.fg[r][c] == fg && g_fr.bg[r][c] == bg) {
                int big = g_fr.big_len && r == g_fr.big_row && c >= g_fr.big_col && c < g_fr.big_col + g_fr.big_len;
                run[n++] = big ? ' ' : g_fr.text[r][c];
                ++c;
            }
            run[n] = '\0';
            if (bg != MF_COL_CLEAR)
                draw_string(x0 + start * FONT_WIDTH, y0 + r * FONT_HEIGHT, run, MAKE_COLOR(tok_color(bg), tok_color(fg)));
        }
    }
    if (g_fr.big_len) {
        /* Progress % at 2x (16 x 32 px), centred, ACCENT, over rows big_row..big_row+1 */
        memcpy(run, &g_fr.text[g_fr.big_row][g_fr.big_col], g_fr.big_len);
        run[g_fr.big_len] = '\0';
        int x = x0 + (MF_SCREEN_W - g_fr.big_len * FONT_WIDTH * 2) / 2;
        draw_string_scaled(x, y0 + g_fr.big_row * FONT_HEIGHT, run,
                           MAKE_COLOR(tok_color(MF_COL_BG), tok_color(MF_COL_ACCENT)), 2, 2);
    }
}

static void mf_redraw(int force) {
    mf_cam_poll();
    if (force) g_st.dirty = 1;
    long now = get_tick_count();
    if (mf_menu_need_redraw(&g_st, (uint32_t)now)) {
        draw_frame();
        mf_menu_drawn(&g_st, (uint32_t)now);
    }
}

static void handle_key(mf_key_t key) {
    /* Back to shooting. g_running is cleared by _module_exit_alt, which CHDK calls from exit_alt()
     * after it has left this GUI mode, so the module is never unloaded while gui_set_mode still uses
     * its handler. */
    if (mf_cam_key(key) == MF_ACT_CLOSE) exit_alt();
}

static int mf_kbd(void) {
    mf_key_t key = MF_KEY_NONE;
    switch (kbd_get_autoclicked_key()) {
        case KEY_UP:    key = MF_KEY_UP; break;
        case KEY_DOWN:  key = MF_KEY_DOWN; break;
        case KEY_LEFT:  key = MF_KEY_LEFT; break;
        case KEY_RIGHT: key = MF_KEY_RIGHT; break;
        case KEY_SET:   key = MF_KEY_SET; break;
        default: break;
    }
    if (key == MF_KEY_NONE) {
        long jog = get_jogdial_direction();
        if (jog == JOGDIAL_LEFT) key = MF_KEY_WHEEL_UP;
        else if (jog == JOGDIAL_RIGHT) key = MF_KEY_WHEEL_DOWN;
    }
    if (key != MF_KEY_NONE) handle_key(key);
    return 0;
}

/* MENU belongs to M-Film while it is open (ux-spec.md 4.1), not to the CHDK menu */
static void mf_menu_btn(void) {
    handle_key(MF_KEY_MENU);
}

static gui_handler GUI_MODE_MFILM = {
    GUI_MODE_MODULE, mf_redraw, mf_kbd, mf_menu_btn, 0, GUI_MODE_FLAG_NODRAWRESTORE
};

/* -------------------------------------------------------------------------
 * Module interface
 * ------------------------------------------------------------------------- */

int _run(void) {
    g_running = 1;
    /* Opened again while a develop still runs (the module stays loaded then): keep the state
     * and show S7 / S7b with the progress so far. Never reset it under the running task. */
    if (!mf_menu_reopen(&g_st, mf_cam_busy(), mf_cam_saving())) {
        mf_cam_log_start();
        mf_menu_init(&g_st);
        mf_cam_sync_roll();                            /* N5: count the frames shot since the last open */
        mf_cam_restore_roll();
        mf_menu_key(&g_st, MF_KEY_ALT);         /* S0 -> S1 Home, cursor on the first row */
    }
    gui_set_mode(&GUI_MODE_MFILM);
    return 0;
}

int _module_unload(void) {
    mf_cam_release();
    return 0;
}

int _module_can_unload(void) {
    /* Never unload under a running develop task, nor before its result was taken */
    return g_running == 0 && !mf_cam_busy() && !mf_cam_task_live();
}

int _module_exit_alt(void) {
    g_running = 0;
    return 0;
}

libsimple_sym _librun = {
    { 0, _module_unload, _module_can_unload, _module_exit_alt, _run }
};

ModuleInfo _module_info = {
    MODULEINFO_V1_MAGICNUM,
    sizeof(ModuleInfo),
    SIMPLE_MODULE_VERSION,              /* Module version */
    ANY_CHDK_BRANCH, 0, OPT_ARCHITECTURE,
    ANY_PLATFORM_ALLOWED,
    (int32_t)"M-Film",
    MTYPE_TOOL,
    &_librun.base,
    ANY_VERSION,                        /* CONF version */
    CAM_SCREEN_VERSION,                 /* CAM SCREEN version */
    ANY_VERSION,                        /* CAM SENSOR version */
    CAM_INFO_VERSION,                   /* CAM INFO version: camera_info is read (mf_cam_log_start). {5,0}
                                         * is CHDK 1.7.0; 1.6.x has {3,0} and refuses the module. */
    0,
};
