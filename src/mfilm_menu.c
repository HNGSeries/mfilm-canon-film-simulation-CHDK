#include "mfilm_menu.h"

#include "mfilm_dev_s.h"
#include "mfilm_fmt.h"

#include <string.h>

/* -------------------------------------------------------------------------
 * Film catalog (v0). Order and names follow ux-spec.md S2; film EV and the slide flag follow
 * the Darkrooms film catalogue; lut_index is the LOOKnn.LUT number in M-Film TABLES.txt.
 * ------------------------------------------------------------------------- */
/* EV in 0.1 steps to Q16, rounded to nearest (0.3 EV -> 19661, as run_pc_tests.py uses) */
#define EV_Q16(tenths) ((int32_t)(((tenths) * 65536 + ((tenths) < 0 ? -5 : 5)) / 10))

const mf_film_t MF_FILMS[MF_FILM_COUNT] = {
    { "portra400",     "Portra 400",     "Portra 400",  "C-41", 0, EV_Q16(3),  0 },
    { "gold200",       "Gold 200",       "Gold 200",    "C-41", 3, EV_Q16(2),  0 },
    { "ektar100",      "Ektar 100",      "Ektar 100",   "C-41", 2, EV_Q16(0),  0 },
    { "superia400",    "Superia 400",    "Superia 400", "C-41", 4, EV_Q16(1),  0 },
    { "hp5",           "HP5 Plus",       "HP5 Plus",    "B&W",  6, EV_Q16(2),  0 },
    { "trix400",       "Tri-X 400",      "Tri-X 400",   "B&W",  7, EV_Q16(0),  0 },
    { "cinestill800t", "CineStill 800T", "Cine 800T",   "C-41", 1, EV_Q16(0),  0 },
    { "velvia50",      "Velvia 50",      "Velvia 50",   "E-6",  5, EV_Q16(-3), 1 },
};

int mf_film_find(const char *key) {
    if (!key) return -1;
    for (int i = 0; i < MF_FILM_COUNT; ++i)
        if (strcmp(MF_FILMS[i].key, key) == 0) return i;
    return -1;
}

static const mf_film_t *film_at(int i) {
    return &MF_FILMS[(i >= 0 && i < MF_FILM_COUNT) ? i : 0];
}

/* -------------------------------------------------------------------------
 * State
 * ------------------------------------------------------------------------- */

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    size_t len = src ? (size_t)strlen(src) : 0u;
    if (len >= cap) len = cap - 1;
    if (len) memcpy(dst, src, (long)len);
    dst[len] = '\0';
}

static int roll_full(const mf_menu_state_t *st) {
    return st->roll_open && st->shot >= st->exposures;
}

static void go_screen(mf_menu_state_t *st, mf_screen_t next, int cursor) {
    st->screen = next;
    st->cursor = cursor;
    st->dirty = 1;
}

static void open_home(mf_menu_state_t *st) {
    /* Cursor always starts on the first row; a full roll starts on "Load new film". */
    go_screen(st, MF_SCR_HOME, roll_full(st) ? 1 : 0);
}

void mf_menu_init(mf_menu_state_t *st) {
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->screen = MF_SCR_SHOOT;
    st->dirty = 1;
    st->exposures = 36;
    st->load_exposures = 36;
    st->selected_size = MF_SIZE_S;
    st->dev_mode = MF_DEV_MODE_NONE;
    st->s_width = MF_S_WIDTH;
    st->s_height = MF_S_HEIGHT;
    st->battery_pct = -1;
}

void mf_menu_set_dev_mode(mf_menu_state_t *st, mf_dev_mode_t mode) {
    if (!st) return;
    int w = (mode == MF_DEV_MODE_C_FALLBACK_S_LITE) ? MF_S_FALLBACK_WIDTH : MF_S_WIDTH;
    int h = (mode == MF_DEV_MODE_C_FALLBACK_S_LITE) ? MF_S_FALLBACK_HEIGHT : MF_S_HEIGHT;
    if (st->s_width != w || st->s_height != h) {
        st->s_width = w;
        st->s_height = h;
        st->dirty = 1;
    }
}

void mf_menu_enter_size(mf_menu_state_t *st, size_t free_ram_bytes, size_t max_block_bytes,
                        size_t sys_free_bytes, uint32_t free_card_kb, int battery_pct) {
    if (!st) return;
    st->dev_mode = mf_dev_pick_mode(free_ram_bytes, max_block_bytes, sys_free_bytes);
    mf_menu_set_dev_mode(st, st->dev_mode);
    st->free_card_kb = free_card_kb;
    st->battery_pct = battery_pct;
    st->unknown_camera = 0;
    st->dirty = 1;
}

void mf_menu_set_unknown_camera(mf_menu_state_t *st, int unknown) {
    if (!st) return;
    st->unknown_camera = unknown ? 1 : 0;
    st->dirty = 1;
}

void mf_menu_set_roll(mf_menu_state_t *st, int roll_open, int roll_number, int film, int exposures, int shot) {
    if (!st) return;
    st->roll_open = roll_open ? 1 : 0;
    st->roll_number = (roll_number > 0) ? roll_number : 0;
    st->film = (film >= 0 && film < MF_FILM_COUNT) ? film : 0;
    st->exposures = (exposures == 24) ? 24 : 36;
    st->shot = (shot < 0) ? 0 : (shot > st->exposures ? st->exposures : shot);
    st->load_film = st->film;
    st->dirty = 1;
}

void mf_menu_count_frame(mf_menu_state_t *st) {
    if (!st || !st->roll_open || st->shot >= st->exposures) return;
    st->shot++;
    st->dirty = 1;
}

void mf_menu_set_rolls(mf_menu_state_t *st, const mf_roll_item_t *rolls, int count) {
    if (!st) return;
    if (count < 0 || !rolls) count = 0;
    if (count > MF_MENU_MAX_ROLLS) count = MF_MENU_MAX_ROLLS;
    if (count) memcpy(st->rolls, rolls, (long)((size_t)count * sizeof(*rolls)));
    st->roll_count = count;
    if (st->roll_sel >= count) st->roll_sel = count ? count - 1 : 0;
    st->dirty = 1;
}

void mf_menu_set_frames(mf_menu_state_t *st, const mf_frame_item_t *frames, int count) {
    if (!st) return;
    if (count < 0 || !frames) count = 0;
    if (count > MF_MENU_MAX_FRAMES) count = MF_MENU_MAX_FRAMES;
    if (count) memcpy(st->frames, frames, (long)((size_t)count * sizeof(*frames)));
    st->frame_count = count;
    if (st->selected_frame >= count) st->selected_frame = count ? count - 1 : 0;
    st->dirty = 1;
}

void mf_menu_show_error(mf_menu_state_t *st, mf_err_t err) {
    if (!st) return;
    st->last_err = err;
    if (err == MF_ERR_LOG) st->log_failed = 1;
    go_screen(st, MF_SCR_ERROR, 0);
}

/* An error found by the menu: shown, and kept once for the host's log */
static void menu_error(mf_menu_state_t *st, mf_err_t err) {
    st->err_new = err;
    mf_menu_show_error(st, err);
}

mf_err_t mf_menu_take_error(mf_menu_state_t *st) {
    if (!st) return MF_ERR_NONE;
    mf_err_t e = st->err_new;
    st->err_new = MF_ERR_NONE;
    return e;
}

/* Move a list selection: Up/Down one row, Left/Right one page, no wrap. */
static int list_move(int sel, int count, int page, int is_up, int is_dn, mf_key_t key) {
    if (count <= 0) return 0;
    if (is_up) sel--;
    else if (is_dn) sel++;
    else if (key == MF_KEY_LEFT) sel -= page;
    else if (key == MF_KEY_RIGHT) sel += page;
    if (sel < 0) sel = 0;
    if (sel > count - 1) sel = count - 1;
    return sel;
}

static mf_action_t load_roll(mf_menu_state_t *st) {
    st->roll_open = 1;
    st->roll_number++;
    st->film = st->load_film;
    st->exposures = st->load_exposures;
    st->shot = 0;
    st->log_failed = 0;
    open_home(st);
    return MF_ACT_LOAD_ROLL;
}

/* S6 SET: checks in ux-spec.md order: CR2 -> memory -> card space -> battery (if known). */
static mf_err_t size_prechecks(const mf_menu_state_t *st) {
    if (st->frame_count <= 0 || st->frames[st->selected_frame].print == MF_PRINT_NORAW) return MF_ERR_NOCR2;
    if (st->dev_mode == MF_DEV_MODE_NONE) return MF_ERR_MEM;
    if (st->free_card_kb < MF_CARD_MIN_FREE_KB) return MF_ERR_CARD;
    if (st->battery_pct >= 0 && st->battery_pct < MF_BATT_MIN_PCT) return MF_ERR_BATT;
    return MF_ERR_NONE;
}

mf_action_t mf_menu_key(mf_menu_state_t *st, mf_key_t key) {
    if (!st || key == MF_KEY_NONE) {
        return MF_ACT_NONE;
    }

    /* S7b Saving: ALL keys strictly locked (ux-spec.md S7b). S7 after a stop: locked until the
     * develop task has really ended (mf_menu_finish_dev), so no second develop can start. */
    if (st->screen == MF_SCR_SAVING || (st->screen == MF_SCR_DEV && st->dev_stopping)) {
        return MF_ACT_NONE;
    }

    int is_up = (key == MF_KEY_UP || key == MF_KEY_WHEEL_UP);
    int is_dn = (key == MF_KEY_DOWN || key == MF_KEY_WHEEL_DOWN);

    if (key == MF_KEY_ALT) {
        if (st->screen == MF_SCR_SHOOT) {
            open_home(st);
        } else if (st->screen != MF_SCR_DEV && st->screen != MF_SCR_CONFIRM_STOP) {
            go_screen(st, MF_SCR_SHOOT, 0);
            return MF_ACT_CLOSE;
        }
        return MF_ACT_NONE;
    }

    switch (st->screen) {
        case MF_SCR_SHOOT:
            return MF_ACT_NONE;

        case MF_SCR_HOME: {
            /* S1: 0 Continue shooting, 1 Load new film, 2 Darkroom. S1b: 0 Load film, 1 Darkroom. */
            int last = st->roll_open ? 2 : 1;
            if (is_up && st->cursor > 0) { st->cursor--; st->dirty = 1; }
            else if (is_dn && st->cursor < last) { st->cursor++; st->dirty = 1; }
            else if (key == MF_KEY_MENU) { go_screen(st, MF_SCR_SHOOT, 0); return MF_ACT_CLOSE; }
            else if (key == MF_KEY_SET) {
                int item = st->roll_open ? st->cursor : st->cursor + 1;
                if (item == 0) {
                    go_screen(st, MF_SCR_SHOOT, 0);
                    return MF_ACT_CLOSE;
                } else if (item == 1) {
                    st->load_film = st->film;       /* default: the film used last */
                    st->load_exposures = 36;
                    go_screen(st, MF_SCR_LOAD, 0);
                } else {
                    st->roll_sel = 0;
                    go_screen(st, MF_SCR_ROLLS, 0);
                    return MF_ACT_LIST_ROLLS;
                }
            }
            return MF_ACT_NONE;
        }

        case MF_SCR_LOAD:
            if (is_up && st->load_film > 0) { st->load_film--; st->dirty = 1; }
            else if (is_dn && st->load_film + 1 < MF_FILM_COUNT) { st->load_film++; st->dirty = 1; }
            else if (key == MF_KEY_LEFT || key == MF_KEY_RIGHT) {
                st->load_exposures = (st->load_exposures == 36) ? 24 : 36;
                st->dirty = 1;
            } else if (key == MF_KEY_MENU) {
                open_home(st);
            } else if (key == MF_KEY_SET) {
                if (st->roll_open && !roll_full(st)) {
                    go_screen(st, MF_SCR_CONFIRM_END, 0);
                } else {
                    return load_roll(st);
                }
            }
            return MF_ACT_NONE;

        case MF_SCR_CONFIRM_END:
            if (key == MF_KEY_MENU) {
                go_screen(st, MF_SCR_LOAD, 0);
            } else if (key == MF_KEY_SET) {
                return load_roll(st);
            }
            return MF_ACT_NONE;

        case MF_SCR_ROLLS:
            if (is_up || is_dn || key == MF_KEY_LEFT || key == MF_KEY_RIGHT) {
                int sel = list_move(st->roll_sel, st->roll_count, 8, is_up, is_dn, key);
                if (sel != st->roll_sel) { st->roll_sel = sel; st->dirty = 1; }
            } else if (key == MF_KEY_MENU) {
                open_home(st);
            } else if (key == MF_KEY_SET && st->roll_count > 0) {
                st->selected_frame = 0;
                st->frame_count = 0;
                go_screen(st, MF_SCR_FRAMES, 0);
                return MF_ACT_LIST_FRAMES;
            }
            return MF_ACT_NONE;

        case MF_SCR_FRAMES:
            if (is_up || is_dn || key == MF_KEY_LEFT || key == MF_KEY_RIGHT) {
                int sel;
                if (st->frame_cols > 0) {
                    int by = (key == MF_KEY_UP || key == MF_KEY_DOWN) ? st->frame_cols : 1;
                    int fwd = (is_dn || key == MF_KEY_RIGHT);
                    sel = st->selected_frame + (fwd ? by : -by);
                    /* Down into a short last row stops on its last frame; no wrap anywhere */
                    if (sel >= st->frame_count &&
                        st->selected_frame / st->frame_cols < (st->frame_count - 1) / st->frame_cols)
                        sel = st->frame_count - 1;
                    if (sel < 0 || sel >= st->frame_count) sel = st->selected_frame;
                } else {
                    sel = list_move(st->selected_frame, st->frame_count, 8, is_up, is_dn, key);
                }
                if (sel != st->selected_frame) { st->selected_frame = sel; st->dirty = 1; }
            } else if (key == MF_KEY_MENU) {
                go_screen(st, MF_SCR_ROLLS, 0);
            } else if (key == MF_KEY_SET && st->frame_count > 0) {
                if (st->frames[st->selected_frame].print == MF_PRINT_NORAW) {
                    menu_error(st, MF_ERR_NOCR2);
                    return MF_ACT_NONE;
                }
                st->selected_size = MF_SIZE_S;
                go_screen(st, MF_SCR_SIZE, 0);
                return MF_ACT_ENTER_SIZE;
            }
            return MF_ACT_NONE;

        case MF_SCR_SIZE:
            /* S6: M and L are locked (IN DEV). Cursor MUST stay on S; UP/DOWN/WHEEL ignored. */
            st->selected_size = MF_SIZE_S;
            st->cursor = 0;
            if (key == MF_KEY_MENU) {
                go_screen(st, MF_SCR_FRAMES, 0);
            } else if (key == MF_KEY_SET) {
                if (st->dev_busy) {
                    st->dirty = 1;              /* the last develop has not ended: SET is locked */
                    return MF_ACT_NONE;
                }
                mf_err_t err = size_prechecks(st);
                if (err != MF_ERR_NONE) {
                    menu_error(st, err);
                    return MF_ACT_NONE;
                }
                st->dev_busy = 1;
                st->dev_stopping = 0;
                st->dev_step = 1;
                st->dev_percent = 0;
                st->last_err = MF_ERR_NONE;
                st->out_name[0] = '\0';
                go_screen(st, MF_SCR_DEV, 0);
                return MF_ACT_START_DEV_S;
            }
            return MF_ACT_NONE;

        case MF_SCR_DEV:
            if (key == MF_KEY_MENU) {
                go_screen(st, MF_SCR_CONFIRM_STOP, 0);
            }
            return MF_ACT_NONE;

        case MF_SCR_CONFIRM_STOP:
            if (key == MF_KEY_MENU) {
                go_screen(st, MF_SCR_DEV, 0);       /* the % shown is never lower than before */
            } else if (key == MF_KEY_SET) {
                /* S7 "Stopping..." with keys locked until the task ends; then S5 (finish_dev) */
                st->dev_stopping = 1;
                go_screen(st, MF_SCR_DEV, 0);
                return MF_ACT_ABORT_DEV;
            }
            return MF_ACT_NONE;

        case MF_SCR_DONE:
            if (is_up && st->cursor > 0) { st->cursor--; st->dirty = 1; }
            else if (is_dn && st->cursor < 2) { st->cursor++; st->dirty = 1; }
            else if (key == MF_KEY_MENU) { go_screen(st, MF_SCR_FRAMES, 0); }
            else if (key == MF_KEY_SET) {
                if (st->cursor == 0) {
                    go_screen(st, MF_SCR_VIEW, 0);
                } else if (st->cursor == 1) {
                    /* Develop another frame: the cursor moves to the next frame (ux-spec.md S5) */
                    if (st->selected_frame + 1 < st->frame_count) st->selected_frame++;
                    go_screen(st, MF_SCR_FRAMES, 0);
                } else {
                    go_screen(st, MF_SCR_SHOOT, 0);
                    return MF_ACT_CLOSE;
                }
            }
            return MF_ACT_NONE;

        case MF_SCR_VIEW:
            if (key == MF_KEY_MENU || key == MF_KEY_SET) {
                go_screen(st, MF_SCR_DONE, 0);
            }
            return MF_ACT_NONE;

        case MF_SCR_ERROR:
            /* ux-spec.md section 6: E-LOG returns to S1 Home; all other errors return to S5 Frames. */
            if (key == MF_KEY_SET || key == MF_KEY_MENU) {
                if (st->last_err == MF_ERR_LOG) open_home(st);
                else go_screen(st, MF_SCR_FRAMES, 0);
            }
            return MF_ACT_NONE;

        default:
            return MF_ACT_NONE;
    }
}

void mf_menu_set_progress(mf_menu_state_t *st, int step, int percent) {
    if (!st) return;
    if (step < 1) step = 1;
    if (step > 4) step = 4;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    /* Monotonic non-decreasing guard (ux-spec.md S7) */
    if (step < st->dev_step) step = st->dev_step;
    if (percent < st->dev_percent) percent = st->dev_percent;
    if (step != st->dev_step || percent != st->dev_percent) {
        st->dev_step = step;
        st->dev_percent = percent;
        st->progress_dirty = 1;     /* throttled: see mf_menu_need_redraw */
    }
}

void mf_menu_enter_saving(mf_menu_state_t *st, int percent) {
    if (!st) return;
    st->screen = MF_SCR_SAVING;
    mf_menu_set_progress(st, 4, (percent < 85) ? 85 : percent);
    st->dirty = 1;
}

void mf_menu_dev_progress(mf_menu_state_t *st, int step, int percent, int saving) {
    if (!st || !st->dev_busy) return;
    if (saving && st->screen != MF_SCR_SAVING) mf_menu_enter_saving(st, percent);
    else mf_menu_set_progress(st, saving ? 4 : step, percent);
}

int mf_menu_reopen(mf_menu_state_t *st, int task_running, int saving) {
    if (!st || !task_running) return 0;
    st->dev_busy = 1;
    if (saving) mf_menu_enter_saving(st, st->dev_percent);
    else go_screen(st, MF_SCR_DEV, 0);
    return 1;
}

void mf_menu_finish_dev(mf_menu_state_t *st, mf_err_t err, int canceled, const char *out_name) {
    if (!st) return;
    st->dev_busy = 0;
    st->dev_stopping = 0;
    st->last_err = err;
    if (canceled) {
        /* Canceled: never show S9 DONE; return cleanly to S5 Frames */
        st->out_name[0] = '\0';
        go_screen(st, MF_SCR_FRAMES, 0);
        return;
    }
    if (err == MF_ERR_NONE) {
        st->dev_step = 4;
        st->dev_percent = 100;
        const char *base = out_name ? out_name : "";
        for (const char *p = base; *p; ++p)
            if (*p == '/' || *p == '\\') base = p + 1;
        copy_str(st->out_name, sizeof(st->out_name), base);
        if (st->selected_frame < st->frame_count) st->frames[st->selected_frame].print = MF_PRINT_S;
        go_screen(st, MF_SCR_DONE, 0);
    } else {
        st->out_name[0] = '\0';
        go_screen(st, MF_SCR_ERROR, 0);
    }
}

int mf_menu_need_redraw(const mf_menu_state_t *st, uint32_t now_ms) {
    if (!st) return 0;
    if (st->dirty) return 1;
    return st->progress_dirty && (uint32_t)(now_ms - st->last_draw_ms) >= MF_PROGRESS_REDRAW_MS;
}

void mf_menu_drawn(mf_menu_state_t *st, uint32_t now_ms) {
    if (!st) return;
    st->dirty = 0;
    st->progress_dirty = 0;
    st->last_draw_ms = now_ms;
}

/* -------------------------------------------------------------------------
 * Rendering (ux-spec.md section 5 wireframes, 45 x 15 grid)
 * ------------------------------------------------------------------------- */

static void fr_clear(mf_frame_t *fr) {
    for (int r = 0; r < MF_GRID_ROWS; ++r) {
        memset(fr->text[r], ' ', MF_GRID_COLS);
        fr->text[r][MF_GRID_COLS] = '\0';
        memset(fr->fg[r], MF_COL_TEXT, MF_GRID_COLS);
        memset(fr->bg[r], MF_COL_BG, MF_GRID_COLS);
    }
    fr->big_row = fr->big_col = fr->big_len = 0;
}

static void put(mf_frame_t *fr, int row, int col, const char *s, mf_color_t fg) {
    if (row < 0 || row >= MF_GRID_ROWS || col < 0 || !s) return;
    for (int i = 0; s[i] && (col + i) < MF_GRID_COLS; ++i) {
        fr->text[row][col + i] = s[i];
        fr->fg[row][col + i] = (uint8_t)fg;
    }
}

/* Right-aligned so that the text ends just before column end */
static void put_right(mf_frame_t *fr, int row, int end, const char *s, mf_color_t fg) {
    int n = (int)strlen(s);
    put(fr, row, end - n > 0 ? end - n : 0, s, fg);
}

static void row_bg(mf_frame_t *fr, int row, int bg) {
    memset(fr->bg[row], bg, MF_GRID_COLS);
}

static void header(mf_frame_t *fr, const char *title) {
    row_bg(fr, 0, MF_COL_PANEL);
    put(fr, 0, 1, title, MF_COL_TEXT);
}

static void buttons(mf_frame_t *fr, const char *s) {
    row_bg(fr, MF_GRID_ROWS - 1, MF_COL_PANEL);
    put(fr, MF_GRID_ROWS - 1, 1, s, MF_COL_TEXT_DIM);
}

/* Selected row: ACCENT across all 45 columns, BG text, '>' at column 0 */
static void select_row(mf_frame_t *fr, int row) {
    fr->text[row][0] = '>';
    row_bg(fr, row, MF_COL_ACCENT);
    memset(fr->fg[row], MF_COL_BG, MF_GRID_COLS);
}

static void item(mf_frame_t *fr, int row, const char *s, int selected) {
    put(fr, row, 2, s, MF_COL_TEXT);
    if (selected) select_row(fr, row);
}

/* "1-8 of 14" for lists longer than one page */
static void position_line(mf_frame_t *fr, int row, int top, int shown, int count) {
    char line[24];
    mf_snprintf(line, sizeof(line), "%d-%d of %d", top + 1, top + shown, count);
    put(fr, row, 2, line, MF_COL_TEXT_DIM);
}

static void upcase(char *dst, size_t cap, const char *s) {
    size_t i = 0;
    for (; s[i] && i + 1 < cap; ++i) dst[i] = (s[i] >= 'a' && s[i] <= 'z') ? (char)(s[i] - 32) : s[i];
    dst[i] = '\0';
}

static const mf_roll_item_t *cur_roll(const mf_menu_state_t *st) {
    static const mf_roll_item_t none = { 0, 0, 0, 0 };
    return (st->roll_count > 0 && st->roll_sel < st->roll_count) ? &st->rolls[st->roll_sel] : &none;
}

static int cur_frame_no(const mf_menu_state_t *st) {
    return (st->frame_count > 0) ? st->frames[st->selected_frame].number : 0;
}

/* "Portra 400   Roll 012   Frame 01" (S6, S7, S7b, S9 row 2/4) */
static void roll_frame_line(mf_frame_t *fr, const mf_menu_state_t *st, int row, int with_total) {
    const mf_roll_item_t *r = cur_roll(st);
    char buf[24];
    put(fr, row, 2, film_at(r->film)->list_name, MF_COL_TEXT);
    mf_snprintf(buf, sizeof(buf), "Roll %03d", r->number);
    put(fr, row, 15, buf, MF_COL_TEXT);
    if (with_total) mf_snprintf(buf, sizeof(buf), "Frame %02d of %d", cur_frame_no(st), st->frame_count);
    else mf_snprintf(buf, sizeof(buf), "Frame %02d", cur_frame_no(st));
    put(fr, row, 26, buf, MF_COL_TEXT);
}

static void big_percent(mf_frame_t *fr, int percent) {
    char buf[8];
    int n = mf_snprintf(buf, sizeof(buf), "%d%%", percent);
    fr->big_row = 8;
    fr->big_col = (MF_GRID_COLS - n) / 2;
    fr->big_len = n;
    put(fr, 8, fr->big_col, buf, MF_COL_ACCENT);
}

static const char *step_label(int step) {
    switch (step) {
        case 1:  return "Reading RAW";
        case 2:  return "Developing";
        case 3:  return "Making JPEG";
        default: return "Saving JPEG";
    }
}

typedef struct {
    mf_err_t err;
    const char *title;
    const char *cause[2];
    const char *action[3];
} err_text_t;

/* ux-spec.md section 6 texts, wrapped to fit 41 columns (E-MEM wraps exactly as the S11 wireframe).
 * "%s" in E-NOCR2 is the frame's CR2 file name. */
static const err_text_t ERR_TEXTS[] = {
    { MF_ERR_MEM, "Not enough memory",
      { "There is not enough free memory to", "develop this frame." },
      { "Turn the camera off and on, then try", "again. The RAW file is not changed.", 0 } },
    { MF_ERR_CARD, "Card is full",
      { "There is no space for the JPEG.", 0 },
      { "Free up space on the card, then try", "again.", 0 } },
    { MF_ERR_NOCR2, "RAW file not found",
      { "%s is not on the card.", 0 },
      { "Set image quality to RAW or RAW+JPEG", "before shooting.", 0 } },
    { MF_ERR_RAW, "Can't read this RAW",
      { "This file can't be read.", 0 },
      { "This test version reads Canon CR2 only.", 0, 0 } },
    { MF_ERR_DEV, "Develop failed",
      { "Something went wrong while developing.", 0 },
      { "Try again. If it happens again, send the", "log to the M-Film team. The RAW file is", "not changed." } },
    { MF_ERR_SAVE, "Could not save JPEG",
      { "The JPEG was not saved.", 0 },
      { "Check the card, then try again.", 0, 0 } },
    { MF_ERR_LOG, "Roll not saved",
      { "The roll record could not be written.", 0 },
      { "Frames may be missing from this roll.", "Check the card space.", 0 } },
    { MF_ERR_BATT, "Battery too low",
      { 0, 0 },
      { "Charge the battery before developing.", 0, 0 } },
};

const char *mf_menu_error_text(const mf_menu_state_t *st, char lines[MF_ERR_LINES][48]) {
    const err_text_t *t = &ERR_TEXTS[0];
    for (size_t i = 0; i < sizeof(ERR_TEXTS) / sizeof(ERR_TEXTS[0]); ++i)
        if (ERR_TEXTS[i].err == st->last_err) t = &ERR_TEXTS[i];
    const char *file = (st->frame_count > 0) ? st->frames[st->selected_frame].file : "";
    for (int i = 0; i < MF_ERR_LINES; ++i) lines[i][0] = '\0';
    for (int i = 0; i < 2; ++i)
        if (t->cause[i]) mf_snprintf(lines[i], 48, t->cause[i], file);
    for (int i = 0; i < 3; ++i)
        if (t->action[i]) mf_snprintf(lines[2 + i], 48, "%s", t->action[i]);
    return t->title;
}

static void render_error(mf_frame_t *fr, const mf_menu_state_t *st) {
    row_bg(fr, 0, MF_COL_ERROR);
    put(fr, 0, 1, "M-FILM | ERROR", MF_COL_TEXT);
    put_right(fr, 0, MF_GRID_COLS - 2, mf_err_code(st->last_err), MF_COL_TEXT);
    const err_text_t *t = &ERR_TEXTS[0];
    for (size_t i = 0; i < sizeof(ERR_TEXTS) / sizeof(ERR_TEXTS[0]); ++i)
        if (ERR_TEXTS[i].err == st->last_err) t = &ERR_TEXTS[i];
    put(fr, 2, 2, t->title, MF_COL_TEXT);
    char line[48];
    const char *file = (st->frame_count > 0) ? st->frames[st->selected_frame].file : "";
    for (int i = 0; i < 2; ++i)
        if (t->cause[i]) {
            mf_snprintf(line, sizeof(line), t->cause[i], file);
            put(fr, 4 + i, 2, line, MF_COL_TEXT);
        }
    for (int i = 0; i < 3; ++i)
        if (t->action[i]) put(fr, 7 + i, 2, t->action[i], MF_COL_TEXT);
    buttons(fr, "[SET] OK");
}

void mf_menu_render_frame(const mf_menu_state_t *st, mf_frame_t *fr) {
    if (!fr) return;
    fr_clear(fr);
    if (!st) return;

    char line[64];
    const mf_film_t *film = film_at(st->film);
    switch (st->screen) {
        case MF_SCR_SHOOT: {
            /* One solid box at the top left over live view; everything else is left alone. */
            for (int r = 0; r < MF_GRID_ROWS; ++r) row_bg(fr, r, MF_COL_CLEAR);
            mf_color_t fg = MF_COL_TEXT, bg = MF_COL_BG;
            if (st->log_failed) {
                mf_snprintf(line, sizeof(line), "ROLL NOT SAVED");
                bg = MF_COL_ERROR;
            } else if (!st->roll_open) {
                mf_snprintf(line, sizeof(line), "No film - ALT to load");
                fg = MF_COL_TEXT_DIM;
            } else if (roll_full(st)) {
                mf_snprintf(line, sizeof(line), "%s  %d/%d FULL", film->name, st->shot, st->exposures);
            } else {
                mf_snprintf(line, sizeof(line), "%s  %d/%d", film->name, st->shot, st->exposures);
            }
            int box = (int)strlen(line) + 2;
            memset(fr->bg[0], bg, (long)box);
            put(fr, 0, 1, line, fg);
            break;
        }

        case MF_SCR_HOME:
            header(fr, "M-FILM | HOME");
            if (st->roll_open) {
                put(fr, 2, 2, "IN CAMERA", MF_COL_TEXT_DIM);
                put(fr, 3, 2, film->name, MF_COL_TEXT);
                mf_snprintf(line, sizeof(line), "Roll %03d", st->roll_number);
                put_right(fr, 3, 41, line, MF_COL_TEXT);
                if (roll_full(st)) {
                    put(fr, 4, 2, "Roll finished - load new film", MF_COL_TEXT);
                } else {
                    mf_snprintf(line, sizeof(line), "Frame %d of %d", st->shot, st->exposures);
                    put(fr, 4, 2, line, MF_COL_TEXT);
                    mf_snprintf(line, sizeof(line), "%d left", st->exposures - st->shot);
                    put_right(fr, 4, 41, line, MF_COL_TEXT_DIM);
                }
                item(fr, 6, "Continue shooting", st->cursor == 0);
                item(fr, 7, "Load new film", st->cursor == 1);
                item(fr, 8, "Darkroom", st->cursor == 2);
            } else {
                put(fr, 2, 2, "NO FILM LOADED", MF_COL_TEXT_DIM);
                put(fr, 3, 2, "Load a film to start counting frames.", MF_COL_TEXT);
                item(fr, 6, "Load film", st->cursor == 0);
                item(fr, 7, "Darkroom", st->cursor == 1);
            }
            put(fr, 13, 2, "M-Film " MF_BUILD_ID, MF_COL_TEXT_DIM);  /* testers report this line */
            buttons(fr, "[SET] Open   [MENU] Close");
            break;

        case MF_SCR_LOAD: {
            header(fr, "M-FILM | LOAD FILM");
            put(fr, 2, 2, "Film", MF_COL_TEXT_DIM);
            int top = (st->load_film / 6) * 6;
            int shown = 0;
            for (int i = top; i < MF_FILM_COUNT && shown < 6; ++i, ++shown) {
                put(fr, 3 + shown, 2, MF_FILMS[i].name, MF_COL_TEXT);
                put(fr, 3 + shown, 32, MF_FILMS[i].process, MF_COL_TEXT_DIM);
                if (i == st->load_film) select_row(fr, 3 + shown);
            }
            if (MF_FILM_COUNT > 6) position_line(fr, 9, top, shown, MF_FILM_COUNT);
            put(fr, 10, 2, "Exposures", MF_COL_TEXT);
            mf_snprintf(line, sizeof(line), "< %d >", st->load_exposures);
            put(fr, 10, 21, line, MF_COL_TEXT);
            buttons(fr, "[<>] 24/36   [SET] Load   [MENU] Back");
            break;
        }

        case MF_SCR_CONFIRM_END:
            header(fr, "M-FILM | LOAD FILM");
            mf_snprintf(line, sizeof(line), "End roll %03d now?", st->roll_number);
            put(fr, 2, 2, line, MF_COL_TEXT);
            mf_snprintf(line, sizeof(line), "%s - %d of %d shot.", film->name, st->shot, st->exposures);
            put(fr, 4, 2, line, MF_COL_TEXT);
            if (st->shot == 1) mf_snprintf(line, sizeof(line), "The 1 frame stays on the card and can");
            else mf_snprintf(line, sizeof(line), "The %d frames stay on the card and can", st->shot);
            put(fr, 5, 2, line, MF_COL_TEXT);
            put(fr, 6, 2, "still be developed.", MF_COL_TEXT);
            mf_snprintf(line, sizeof(line), "New roll: %s, %d exposures", film_at(st->load_film)->name, st->load_exposures);
            put(fr, 8, 2, line, MF_COL_TEXT);
            buttons(fr, "[SET] End and load   [MENU] Cancel");
            break;

        case MF_SCR_ROLLS: {
            header(fr, "M-FILM | DARKROOM");
            put(fr, 2, 2, "Rolls on this card", MF_COL_TEXT_DIM);
            if (st->roll_count <= 0) {
                put(fr, 3, 2, "No rolls on this card.", MF_COL_TEXT);
                put(fr, 4, 2, "Load film and shoot first.", MF_COL_TEXT);
                buttons(fr, "[MENU] Back");
                break;
            }
            int top = (st->roll_sel / 8) * 8;
            int shown = 0;
            for (int i = top; i < st->roll_count && shown < 8; ++i, ++shown) {
                const mf_roll_item_t *r = &st->rolls[i];
                int row = 3 + shown;
                mf_snprintf(line, sizeof(line), "Roll %03d", r->number);
                put(fr, row, 2, line, MF_COL_TEXT);
                put(fr, row, 12, film_at(r->film)->list_name, MF_COL_TEXT);
                mf_snprintf(line, sizeof(line), "%d fr", r->frames);
                put_right(fr, row, 30, line, MF_COL_TEXT);
                if (r->in_camera) put(fr, row, 32, "IN CAMERA", MF_COL_TEXT_DIM);
                if (i == st->roll_sel) select_row(fr, row);
            }
            put(fr, 11, 2, "Develops one frame at a time, size S.", MF_COL_TEXT_DIM);
            if (st->roll_count > 8) position_line(fr, 12, top, shown, st->roll_count);
            buttons(fr, "[SET] Frames   [MENU] Back");
            break;
        }

        case MF_SCR_FRAMES: {
            const mf_roll_item_t *r = cur_roll(st);
            char up[16];
            upcase(up, sizeof(up), film_at(r->film)->name);
            mf_snprintf(line, sizeof(line), "M-FILM | ROLL %03d | %s", r->number, up);
            header(fr, line);
            if (st->frame_count <= 0) {
                put(fr, 3, 2, "No frames in this roll yet.", MF_COL_TEXT);
                buttons(fr, "[MENU] Back");
                break;
            }
            put(fr, 2, 2, "Frame  File            Print", MF_COL_TEXT_DIM);
            int top = (st->selected_frame / 8) * 8;
            int shown = 0;
            for (int i = top; i < st->frame_count && shown < 8; ++i, ++shown) {
                const mf_frame_item_t *f = &st->frames[i];
                int row = 3 + shown;
                mf_snprintf(line, sizeof(line), "%02d", f->number);
                put(fr, row, 2, line, MF_COL_TEXT);
                put(fr, row, 9, f->file, MF_COL_TEXT);
                if (f->print == MF_PRINT_NORAW) put(fr, row, 25, "NO RAW", MF_COL_TEXT_DIM);
                else put(fr, row, 25, f->print == MF_PRINT_S ? "S" : "-", MF_COL_TEXT);
                if (i == st->selected_frame) select_row(fr, row);
            }
            if (st->frame_count > 8) position_line(fr, 12, top, shown, st->frame_count);
            buttons(fr, "[<>] Page   [SET] Develop   [MENU] Back");
            break;
        }

        case MF_SCR_SIZE:
            mf_snprintf(line, sizeof(line), "M-FILM | DEVELOP | FRAME %02d", cur_frame_no(st));
            header(fr, line);
            roll_frame_line(fr, st, 2, 1);
            if (st->frame_count > 0) put(fr, 3, 2, st->frames[st->selected_frame].file, MF_COL_TEXT);
            put(fr, 5, 2, "Print size", MF_COL_TEXT_DIM);
            put(fr, 6, 2, "(*) S", MF_COL_TEXT);
            mf_snprintf(line, sizeof(line), "%d x %d", st->s_width, st->s_height);
            put(fr, 6, 10, line, MF_COL_TEXT);
            select_row(fr, 6);
            put(fr, 7, 6, "M", MF_COL_DISABLED);
            put(fr, 7, 10, "--", MF_COL_DISABLED);
            put(fr, 7, 35, mf_size_status_tag(MF_SIZE_M), MF_COL_TEXT_DIM);
            put(fr, 8, 6, "L", MF_COL_DISABLED);
            put(fr, 8, 10, "--", MF_COL_DISABLED);
            put(fr, 8, 35, mf_size_status_tag(MF_SIZE_L), MF_COL_TEXT_DIM);
            if (st->unknown_camera) put(fr, 9, 2, "Unknown camera: colours may be wrong.", MF_COL_ERROR);
            put(fr, 10, 2, "M and L are in development.", MF_COL_TEXT);
            put(fr, 11, 2, "This test version develops S only.", MF_COL_TEXT);
            if (st->dev_busy) {
                put(fr, 12, 2, "Stopping the last develop...", MF_COL_TEXT_DIM);
                buttons(fr, "[MENU] Back");
                break;
            }
            if (st->frame_count > 0 && st->frames[st->selected_frame].print == MF_PRINT_S)
                put(fr, 12, 2, "Replaces the earlier S print.", MF_COL_TEXT);
            buttons(fr, "[SET] Develop S   [MENU] Back");
            break;

        case MF_SCR_DEV:
        case MF_SCR_SAVING: {
            int saving = (st->screen == MF_SCR_SAVING);
            header(fr, saving ? "M-FILM | SAVING" : "M-FILM | DEVELOPING");
            roll_frame_line(fr, st, 2, 0);
            put(fr, 3, 2, "Size S", MF_COL_TEXT);
            mf_snprintf(line, sizeof(line), "%d x %d", st->s_width, st->s_height);
            put(fr, 3, 10, line, MF_COL_TEXT);
            int step = saving ? 4 : (st->dev_step < 1 ? 1 : st->dev_step);
            mf_snprintf(line, sizeof(line), "Step %d of 4", step);
            put(fr, 5, 2, line, MF_COL_TEXT);
            put(fr, 6, 2, step_label(step), MF_COL_TEXT);
            big_percent(fr, st->dev_percent);
            if (saving) {
                put(fr, 11, 2, "Do not turn off the camera or open the", MF_COL_TEXT);
                put(fr, 12, 2, "card door.", MF_COL_TEXT);
                buttons(fr, "Saving - buttons are locked");
            } else if (st->dev_stopping) {
                put(fr, 11, 2, "Stopping...", MF_COL_TEXT);
                put(fr, 12, 2, "Nothing is saved for this frame.", MF_COL_TEXT);
                buttons(fr, "Stopping - buttons are locked");
            } else {
                put(fr, 11, 2, "Keep the camera on.", MF_COL_TEXT);
                buttons(fr, "[MENU] Stop");
            }
            break;
        }

        case MF_SCR_CONFIRM_STOP:
            header(fr, "M-FILM | DEVELOPING");
            mf_snprintf(line, sizeof(line), "Stop developing frame %02d?", cur_frame_no(st));
            put(fr, 2, 2, line, MF_COL_TEXT);
            put(fr, 4, 2, "Nothing is saved for this frame.", MF_COL_TEXT);
            put(fr, 5, 2, "The RAW file is not changed.", MF_COL_TEXT);
            buttons(fr, "[SET] Stop   [MENU] Keep going");
            break;

        case MF_SCR_DONE:
            header(fr, "M-FILM | DONE");
            put(fr, 2, 2, "Saved", MF_COL_TEXT);
            put(fr, 3, 2, st->out_name, MF_COL_TEXT);
            roll_frame_line(fr, st, 4, 0);
            put(fr, 4, 37, "S", MF_COL_TEXT);
            item(fr, 6, "View print", st->cursor == 0);
            item(fr, 7, "Develop another frame", st->cursor == 1);
            item(fr, 8, "Back to shooting", st->cursor == 2);
            buttons(fr, "[SET] Open   [MENU] Frames");
            break;

        case MF_SCR_VIEW:
            if (st->preview_ok) {
                /* Rows 0-13: the print, drawn by the host (720 x 480 halved to 360 x 224 visible) */
                for (int r = 0; r < MF_GRID_ROWS - 1; ++r) row_bg(fr, r, MF_COL_CLEAR);
                row_bg(fr, MF_GRID_ROWS - 1, MF_COL_PANEL);
                mf_snprintf(line, sizeof(line), "Frame %02d", cur_frame_no(st));
                put(fr, 14, 1, line, MF_COL_TEXT);
                put(fr, 14, 11, "S", MF_COL_TEXT);
                put(fr, 14, 14, "Preview colours limited", MF_COL_TEXT_DIM);
                put(fr, 14, 39, "[MENU]", MF_COL_TEXT_DIM);
            } else {
                /* Fallback file info page (no JPEG decoder or spare RAM in the v0 module) */
                mf_snprintf(line, sizeof(line), "M-FILM | PRINT | FRAME %02d", cur_frame_no(st));
                header(fr, line);
                put(fr, 2, 2, st->out_name, MF_COL_TEXT);
                mf_snprintf(line, sizeof(line), "Size S  %d x %d", st->s_width, st->s_height);
                put(fr, 3, 2, line, MF_COL_TEXT);
                put(fr, 5, 2, "Open the JPEG on a computer to see it.", MF_COL_TEXT);
                buttons(fr, "[SET] OK   [MENU] Back");
            }
            break;

        case MF_SCR_ERROR:
            render_error(fr, st);
            break;

        default:
            header(fr, "M-FILM");
            buttons(fr, "[MENU] Back");
            break;
    }
}

void mf_menu_render(const mf_menu_state_t *st, char grid[MF_GRID_ROWS][MF_GRID_COLS + 1]) {
    static mf_frame_t fr;   /* ~2 KB: kept off the small camera task stacks */
    mf_menu_render_frame(st, &fr);
    for (int r = 0; r < MF_GRID_ROWS; ++r) memcpy(grid[r], fr.text[r], MF_GRID_COLS + 1);
}
