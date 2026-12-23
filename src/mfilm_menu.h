#ifndef MFILM_MENU_H
#define MFILM_MENU_H

#include "mfilm_config.h"

/* Screens from the UX spec v0.1 (S0..S11) */
typedef enum {
    MF_SCR_SHOOT        = 0,    /* S0: live view counter box (M-Film closed) */
    MF_SCR_HOME         = 1,    /* S1 / S1b: Home (with / without a roll in the camera) */
    MF_SCR_LOAD         = 2,    /* S2: Load film + 24/36 */
    MF_SCR_CONFIRM_END  = 3,    /* S3: Confirm ending the open roll */
    MF_SCR_ROLLS        = 4,    /* S4: Darkroom - select roll */
    MF_SCR_FRAMES       = 5,    /* S5: Select frame */
    MF_SCR_SIZE         = 6,    /* S6: Print size (S only; M & L locked IN DEV) */
    MF_SCR_DEV          = 7,    /* S7: Developing (Steps 1-3 + %) */
    MF_SCR_SAVING       = 8,    /* S7b: Saving JPEG (Step 4 + %, ALL keys locked) */
    MF_SCR_CONFIRM_STOP = 9,    /* S8: Confirm stop developing */
    MF_SCR_DONE         = 10,   /* S9: Done */
    MF_SCR_VIEW         = 11,   /* S10: View print (preview or file info page) */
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

/* What the host (CHDK glue or test) must do after a key. */
typedef enum {
    MF_ACT_NONE = 0,
    MF_ACT_LOAD_ROLL,           /* Write ROLL_nnn.TXT for st->roll_number (failure: mf_menu_show_error E-LOG) */
    MF_ACT_START_DEV_S,         /* Only S exists in v0; never M or L. Never while dev_busy. */
    MF_ACT_ABORT_DEV,           /* Ask the develop to stop; S7 stays ("Stopping...") until finish */
    MF_ACT_LIST_ROLLS,          /* S4 opened: fill rolls with mf_menu_set_rolls */
    MF_ACT_LIST_FRAMES,         /* S5 opened for rolls[roll_sel]: fill frames with mf_menu_set_frames */
    MF_ACT_ENTER_SIZE,          /* S6 opened: measure RAM/card/battery, call mf_menu_enter_size */
    MF_ACT_CLOSE,               /* M-Film closed (S0): host leaves its menu */
    MF_ACT_VIEW_PRINT           /* mf_ui_key only: decode the selected frame's print into ui->print */
} mf_action_t;

/* Film catalog (v0): what S2 offers and which film table each roll develops with. */
typedef struct {
    const char *key;            /* Darkrooms film key, written to ROLL_nnn.TXT ("portra400") */
    const char *name;           /* On-screen name, <= 14 characters */
    const char *list_name;      /* <= 12 characters for the S4 roll list column */
    const char *process;        /* "C-41", "B&W", "E-6" */
    int lut_index;              /* LOOKnn.LUT number (M-Film TABLES.txt) */
    int32_t ev_q16;             /* Film EV of the Darkrooms film, stops in Q16 */
    int slide;                  /* 1: reversal film (no scanner metering) */
} mf_film_t;

#define MF_FILM_COUNT           8
extern const mf_film_t MF_FILMS[MF_FILM_COUNT];

/* Index in MF_FILMS for a film key, or -1. */
int mf_film_find(const char *key);

#define MF_MENU_MAX_ROLLS       32
#define MF_MENU_MAX_FRAMES      36

typedef enum {
    MF_PRINT_NONE = 0,          /* "-"      not developed yet */
    MF_PRINT_S    = 1,          /* "S"      size S print on the card */
    MF_PRINT_NORAW = 2          /* "NO RAW" no .CR2 for this frame */
} mf_print_t;

typedef struct {
    int number;                 /* ROLL_nnn.TXT number */
    int film;                   /* MF_FILMS index */
    int frames;                 /* frames logged */
    int in_camera;              /* 1: the open roll */
} mf_roll_item_t;

typedef struct {
    int number;                 /* frame number in the roll, 1.. */
    char file[13];              /* 8.3 name, "IMG_0101.CR2" */
    mf_print_t print;
} mf_frame_item_t;

/* Redraw throttle for the progress screens S7 / S7b (ux-spec.md S7: not more often than 0.5 s) */
#define MF_PROGRESS_REDRAW_MS   500u

typedef struct {
    mf_screen_t screen;
    int dirty;                  /* 1: full redraw now (screen or selection changed; no animation) */
    int progress_dirty;         /* 1: only the progress changed (throttled to MF_PROGRESS_REDRAW_MS) */
    uint32_t last_draw_ms;      /* tick of the last redraw, for the throttle */
    int cursor;                 /* menu row on S1 / S9 */

    /* Roll in the camera */
    int roll_open;
    int roll_number;
    int film;                   /* MF_FILMS index of the open roll */
    int exposures;              /* 24 or 36 */
    int shot;
    int log_failed;             /* 1: ROLL_nnn.TXT could not be written (S0 shows ROLL NOT SAVED) */

    /* S2 choice */
    int load_film;
    int load_exposures;

    /* Darkroom */
    mf_roll_item_t rolls[MF_MENU_MAX_ROLLS];
    int roll_count;
    int roll_sel;
    mf_frame_item_t frames[MF_MENU_MAX_FRAMES];
    int frame_count;
    int selected_frame;
    int frame_cols;             /* S5 as a contact sheet: Left / Right one frame, Up / Down one row of
                                 * this many. 0 (mf_menu_init): a list, Up / Down one, Left / Right a page */

    /* S6 pre-checks (filled by mf_menu_enter_size) */
    mf_size_t selected_size;    /* Always MF_SIZE_S in v0 */
    mf_dev_mode_t dev_mode;
    int s_width;                /* 720 (Mode B) or 540 (Mode C fallback) */
    int s_height;               /* 480 (Mode B) or 360 (Mode C fallback) */
    uint32_t free_card_kb;
    int battery_pct;            /* negative: unknown, not checked */
    int unknown_camera;         /* 1: the frame's CR2 is from a model without colour data (S6 warns) */

    /* Developing */
    int dev_busy;               /* 1: a develop runs (from SET on S6 until mf_menu_finish_dev) */
    int dev_stopping;           /* 1: stop asked on S8; S7 shows "Stopping..." with keys locked */
    int dev_step;               /* 1..4 */
    int dev_percent;            /* 0..100 monotonic non-decreasing */
    mf_err_t last_err;
    mf_err_t err_new;           /* error found by the menu itself, not yet logged (mf_menu_take_error) */
    char out_name[32];          /* file name of the saved print, shown on S9 / S10 */
    int preview_ok;             /* 1: host can draw the print on S10, 0: file info page */
} mf_menu_state_t;

/* One screen cell list for drawing: characters plus colour tokens. */
#define MF_COL_CLEAR            MF_COL_COUNT    /* bg token: draw nothing (S0 live view, S10 picture) */

typedef struct {
    char text[MF_GRID_ROWS][MF_GRID_COLS + 1];
    uint8_t fg[MF_GRID_ROWS][MF_GRID_COLS];
    uint8_t bg[MF_GRID_ROWS][MF_GRID_COLS];
    /* Progress % drawn at 2x (16 x 32 px) over rows big_row..big_row+1, colour ACCENT.
     * big_len == 0: none. The same text is also in text[big_row] at big_col for ASCII tests. */
    int big_row, big_col, big_len;
} mf_frame_t;

void mf_menu_init(mf_menu_state_t *st);

/* Update S display resolution on S6 according to selected RAM execution mode (Mode B vs Mode C). */
void mf_menu_set_dev_mode(mf_menu_state_t *st, mf_dev_mode_t mode);

/* S6 entry (after MF_ACT_ENTER_SIZE): pick Mode B / C from measured RAM with mf_dev_pick_mode,
 * including the Canon system heap free bytes, and keep card / battery values for the SET checks. */
void mf_menu_enter_size(mf_menu_state_t *st, size_t free_ram_bytes, size_t max_block_bytes,
                        size_t sys_free_bytes, uint32_t free_card_kb, int battery_pct);

/* S6: the selected frame's CR2 comes from a camera model without colour data (unknown 1), so the
 * print uses an identity colour matrix and RGGB; S6 shows a warning line. mf_menu_enter_size clears it. */
void mf_menu_set_unknown_camera(mf_menu_state_t *st, int unknown);

/* Roll in the camera, e.g. restored from the card at start. roll_open 0 clears it. */
void mf_menu_set_roll(mf_menu_state_t *st, int roll_open, int roll_number, int film, int exposures, int shot);

/* A new frame was counted (S0). Stops at exposures (FULL). */
void mf_menu_count_frame(mf_menu_state_t *st);

/* Darkroom lists (newest roll first). Copies at most MF_MENU_MAX_* items. */
void mf_menu_set_rolls(mf_menu_state_t *st, const mf_roll_item_t *rolls, int count);
void mf_menu_set_frames(mf_menu_state_t *st, const mf_frame_item_t *frames, int count);

/* Process one key press. Instant state transition; no animations. */
mf_action_t mf_menu_key(mf_menu_state_t *st, mf_key_t key);

/* Update numeric developing progress (Steps 1..4, 0..100% monotonic). */
void mf_menu_set_progress(mf_menu_state_t *st, int step, int percent);

/* Progress from the develop task while dev_busy: saving != 0 shows S7b (keys locked) whatever
 * screen is open, because the card is being written; otherwise the progress is updated. */
void mf_menu_dev_progress(mf_menu_state_t *st, int step, int percent, int saving);

/* M-Film opened again while the menu state is kept (CHDK _run). task_running != 0: a develop
 * still runs, so S7 (or S7b when saving) is shown again with its progress and 1 is returned;
 * the host must NOT reset the state. 0: nothing runs, the host starts fresh. */
int mf_menu_reopen(mf_menu_state_t *st, int task_running, int saving);

/* An error the menu found itself (E-NOCR2 on S5, the S6 SET checks), once, for the host's log
 * (ux-spec.md S11). MF_ERR_NONE when there is none. Errors the host shows are not repeated. */
mf_err_t mf_menu_take_error(mf_menu_state_t *st);

/* Enter saving state (Step 4 of 4, locks all keys until finish/error). */
void mf_menu_enter_saving(mf_menu_state_t *st, int percent);

/* Finish developing (clears dev_busy and dev_stopping):
 * - canceled != 0 -> returns cleanly to S5 (Frames), never S9 Done
 * - err == MF_ERR_NONE -> S9 Done with out_name, the frame shows "S" on S5
 * - err != MF_ERR_NONE -> S11 Error with error code */
void mf_menu_finish_dev(mf_menu_state_t *st, mf_err_t err, int canceled, const char *out_name);

/* Show S11 for an error found by the host (e.g. E-LOG after MF_ACT_LOAD_ROLL). */
void mf_menu_show_error(mf_menu_state_t *st, mf_err_t err);

/* Texts of S11 for st->last_err: the title and up to 5 more lines ("" when unused). */
#define MF_ERR_LINES 5
const char *mf_menu_error_text(const mf_menu_state_t *st, char lines[MF_ERR_LINES][48]);

/* Redraw decision at tick now_ms: 1 when a full redraw is due, or the progress changed and at
 * least MF_PROGRESS_REDRAW_MS passed since the last redraw. mf_menu_drawn records the redraw. */
int mf_menu_need_redraw(const mf_menu_state_t *st, uint32_t now_ms);
void mf_menu_drawn(mf_menu_state_t *st, uint32_t now_ms);

/* Render the current screen with colours. */
void mf_menu_render_frame(const mf_menu_state_t *st, mf_frame_t *fr);

/* Render current screen to a 45x15 ASCII grid (each row 45 chars + '\0'). */
void mf_menu_render(const mf_menu_state_t *st, char grid[MF_GRID_ROWS][MF_GRID_COLS + 1]);

#endif /* MFILM_MENU_H */
