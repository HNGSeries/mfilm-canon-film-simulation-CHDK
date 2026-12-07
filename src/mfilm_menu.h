#ifndef MFILM_MENU_H
#define MFILM_MENU_H

#include "mfilm_config.h"

/* Screens from Mina ux-spec.md v0.1 (S0..S11) */
typedef enum {
    MF_SCR_SHOOT        = 0,    /* S0: live view counter overlay */
    MF_SCR_HOME         = 1,    /* S1: Home */
    MF_SCR_LOAD         = 2,    /* S2: Load film + 24/36 */
    MF_SCR_CONFIRM_END  = 3,    /* S3: Confirm ending open roll */
    MF_SCR_ROLLS        = 4,    /* S4: Select roll */
    MF_SCR_FRAMES       = 5,    /* S5: Select frame */
    MF_SCR_SIZE         = 6,    /* S6: Size selection (S only; M & L locked IN DEV) */
    MF_SCR_DEV          = 7,    /* S7: Developing (Steps 1-3 + %) */
    MF_SCR_SAVING       = 8,    /* S7b: Saving JPEG (Step 4 + %, ALL keys locked) */
    MF_SCR_CONFIRM_STOP = 9,    /* S8: Confirm stop developing */
    MF_SCR_DONE         = 10,   /* S9: Done */
    MF_SCR_VIEW         = 11,   /* S10: View print / file info */
    MF_SCR_ERROR        = 12    /* S11: Error screen with E-* code */
} mf_screen_t;

typedef enum {
    MF_KEY_NONE = 0,
    MF_KEY_ALT,
    MF_KEY_UP,
    MF_KEY_DOWN,
    MF_KEY_LEFT,
    MF_KEY_RIGHT,
    MF_KEY_WHEEL_UP,
    MF_KEY_WHEEL_DOWN,
    MF_KEY_SET,
    MF_KEY_MENU
} mf_key_t;

typedef enum {
    MF_ACT_NONE = 0,
    MF_ACT_LOAD_ROLL,
    MF_ACT_START_DEV_S,         /* Only S exists in v0; never M or L */
    MF_ACT_ABORT_DEV
} mf_action_t;

typedef struct {
    mf_screen_t screen;
    int dirty;                  /* 1 when screen needs instant full redraw (no animation) */
    int cursor;
    int roll_open;
    int roll_number;
    int exposures;              /* 24 or 36 */
    int shot;
    int selected_film;
    int film_count;
    int selected_frame;
    int frame_count;
    mf_size_t selected_size;    /* Always MF_SIZE_S in v0 */
    int s_width;                /* 720 (Mode B) or 540 (Mode C fallback) */
    int s_height;               /* 480 (Mode B) or 360 (Mode C fallback) */
    int dev_step;               /* 1..4 */
    int dev_percent;            /* 0..100 monotonic non-decreasing */
    mf_err_t last_err;
    char film_name[16];
    char frame_name[16];
    char out_name[32];
} mf_menu_state_t;

void mf_menu_init(mf_menu_state_t *st, int film_count);

/* Update S display resolution on S6 according to selected RAM execution mode (Mode B vs Mode C). */
void mf_menu_set_dev_mode(mf_menu_state_t *st, mf_dev_mode_t mode);

/* Process one key press. Instant state transition; no animations. */
mf_action_t mf_menu_key(mf_menu_state_t *st, mf_key_t key);

/* Update numeric developing progress (Steps 1..4, 0..100% monotonic). */
void mf_menu_set_progress(mf_menu_state_t *st, int step, int percent);

/* Enter saving state (Step 4 of 4, locks all keys until finish/error). */
void mf_menu_enter_saving(mf_menu_state_t *st, int percent);

/* Finish developing:
 * - canceled != 0 -> returns cleanly to S5 (Frames), never S9 Done
 * - err == MF_ERR_NONE -> S9 Done with out_name
 * - err != MF_ERR_NONE -> S11 Error with error code */
void mf_menu_finish_dev(mf_menu_state_t *st, mf_err_t err, int canceled, const char *out_name);

/* Render current screen to a 45x15 ASCII grid (each row 45 chars + '\0'). */
void mf_menu_render(const mf_menu_state_t *st, char grid[MF_GRID_ROWS][MF_GRID_COLS + 1]);

#endif /* MFILM_MENU_H */
