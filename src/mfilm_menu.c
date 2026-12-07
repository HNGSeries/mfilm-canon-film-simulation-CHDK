#include "mfilm_menu.h"

#include <stdio.h>
#include <string.h>

static void copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t len = strlen(src);
    if (len >= cap) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static void grid_clear(char grid[MF_GRID_ROWS][MF_GRID_COLS + 1]) {
    for (int r = 0; r < MF_GRID_ROWS; ++r) {
        memset(grid[r], ' ', MF_GRID_COLS);
        grid[r][MF_GRID_COLS] = '\0';
    }
}

static void grid_put(char grid[MF_GRID_ROWS][MF_GRID_COLS + 1], int row, int col, const char *s) {
    if (row < 0 || row >= MF_GRID_ROWS || col < 0 || !s) return;
    for (int i = 0; s[i] && (col + i) < MF_GRID_COLS; ++i) {
        grid[row][col + i] = s[i];
    }
}

void mf_menu_init(mf_menu_state_t *st, int film_count) {
    memset(st, 0, sizeof(*st));
    st->screen = MF_SCR_SHOOT;
    st->dirty = 1;
    st->exposures = 36;
    st->film_count = (film_count > 0) ? film_count : 1;
    st->selected_size = MF_SIZE_S;
    st->s_width = MF_S_WIDTH;
    st->s_height = MF_S_HEIGHT;
    copy_str(st->film_name, sizeof(st->film_name), "Portra 400");
    copy_str(st->frame_name, sizeof(st->frame_name), "IMG_0001.CR2");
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

static void go_screen(mf_menu_state_t *st, mf_screen_t next, int cursor) {
    st->screen = next;
    st->cursor = cursor;
    st->dirty = 1;
}

mf_action_t mf_menu_key(mf_menu_state_t *st, mf_key_t key) {
    if (!st || key == MF_KEY_NONE) {
        return MF_ACT_NONE;
    }

    /* S7b Saving: ALL keys strictly locked (Mina ux-spec.md §1, §5; Bugy CAM-04) */
    if (st->screen == MF_SCR_SAVING) {
        return MF_ACT_NONE;
    }

    int is_up = (key == MF_KEY_UP || key == MF_KEY_WHEEL_UP);
    int is_dn = (key == MF_KEY_DOWN || key == MF_KEY_WHEEL_DOWN);

    if (key == MF_KEY_ALT) {
        if (st->screen == MF_SCR_SHOOT) {
            go_screen(st, MF_SCR_HOME, 0);
        } else if (st->screen != MF_SCR_DEV && st->screen != MF_SCR_CONFIRM_STOP) {
            go_screen(st, MF_SCR_SHOOT, 0);
        }
        return MF_ACT_NONE;
    }

    switch (st->screen) {
        case MF_SCR_SHOOT:
            return MF_ACT_NONE;

        case MF_SCR_HOME:
            /* ux-spec.md §5: when roll_open=1 -> 0:Continue shooting, 1:Darkroom, 2:Load film;
             * when roll_open=0 -> 0:Load film, 1:Darkroom, 2:Continue shooting. */
            if (is_up && st->cursor > 0) { st->cursor--; st->dirty = 1; }
            else if (is_dn && st->cursor < 2) { st->cursor++; st->dirty = 1; }
            else if (key == MF_KEY_MENU) { go_screen(st, MF_SCR_SHOOT, 0); }
            else if (key == MF_KEY_SET) {
                if (st->cursor == 1) {
                    go_screen(st, MF_SCR_ROLLS, 0);
                } else if ((st->roll_open && st->cursor == 0) || (!st->roll_open && st->cursor == 2)) {
                    go_screen(st, MF_SCR_SHOOT, 0);
                } else {
                    go_screen(st, MF_SCR_LOAD, st->selected_film);
                }
            }
            return MF_ACT_NONE;

        case MF_SCR_LOAD:
            if (is_up && st->selected_film > 0) { st->selected_film--; st->dirty = 1; }
            else if (is_dn && st->selected_film + 1 < st->film_count) { st->selected_film++; st->dirty = 1; }
            else if (key == MF_KEY_LEFT || key == MF_KEY_RIGHT) {
                st->exposures = (st->exposures == 36) ? 24 : 36;
                st->dirty = 1;
            } else if (key == MF_KEY_MENU) {
                go_screen(st, MF_SCR_HOME, 0);
            } else if (key == MF_KEY_SET) {
                if (st->roll_open) {
                    go_screen(st, MF_SCR_CONFIRM_END, 0);
                } else {
                    st->roll_open = 1;
                    st->shot = 0;
                    go_screen(st, MF_SCR_HOME, 0);
                    return MF_ACT_LOAD_ROLL;
                }
            }
            return MF_ACT_NONE;

        case MF_SCR_CONFIRM_END:
            if (key == MF_KEY_MENU) {
                go_screen(st, MF_SCR_LOAD, st->selected_film);
            } else if (key == MF_KEY_SET) {
                st->roll_open = 1;
                st->shot = 0;
                go_screen(st, MF_SCR_HOME, 0);
                return MF_ACT_LOAD_ROLL;
            }
            return MF_ACT_NONE;

        case MF_SCR_ROLLS:
            if (key == MF_KEY_MENU) go_screen(st, MF_SCR_HOME, 1);
            else if (key == MF_KEY_SET) go_screen(st, MF_SCR_FRAMES, st->selected_frame);
            return MF_ACT_NONE;

        case MF_SCR_FRAMES:
            if (is_up && st->selected_frame > 0) { st->selected_frame--; st->dirty = 1; }
            else if (is_dn && st->selected_frame + 1 < st->frame_count) { st->selected_frame++; st->dirty = 1; }
            else if (key == MF_KEY_MENU) go_screen(st, MF_SCR_ROLLS, 0);
            else if (key == MF_KEY_SET) {
                st->selected_size = MF_SIZE_S;
                go_screen(st, MF_SCR_SIZE, 0);
            }
            return MF_ACT_NONE;

        case MF_SCR_SIZE:
            /* S6: M and L are locked (IN DEV). Cursor MUST stay on S; UP/DOWN/WHEEL ignored. */
            st->selected_size = MF_SIZE_S;
            st->cursor = 0;
            if (key == MF_KEY_MENU) {
                go_screen(st, MF_SCR_FRAMES, st->selected_frame);
            } else if (key == MF_KEY_SET) {
                st->dev_step = 1;
                st->dev_percent = 0;
                st->last_err = MF_ERR_NONE;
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
                go_screen(st, MF_SCR_DEV, 0);
            } else if (key == MF_KEY_SET) {
                go_screen(st, MF_SCR_FRAMES, st->selected_frame);
                return MF_ACT_ABORT_DEV;
            }
            return MF_ACT_NONE;

        case MF_SCR_DONE:
            if (is_up && st->cursor > 0) { st->cursor--; st->dirty = 1; }
            else if (is_dn && st->cursor < 2) { st->cursor++; st->dirty = 1; }
            else if (key == MF_KEY_MENU) { go_screen(st, MF_SCR_FRAMES, st->selected_frame); }
            else if (key == MF_KEY_SET) {
                if (st->cursor == 0) {
                    go_screen(st, MF_SCR_VIEW, 0);
                } else if (st->cursor == 1) {
                    /* Advance to next frame when developing another frame (ux-spec.md §5) */
                    if (st->selected_frame + 1 < st->frame_count) {
                        st->selected_frame++;
                    }
                    go_screen(st, MF_SCR_FRAMES, st->selected_frame);
                } else {
                    go_screen(st, MF_SCR_SHOOT, 0);
                }
            }
            return MF_ACT_NONE;

        case MF_SCR_VIEW:
            if (key == MF_KEY_MENU || key == MF_KEY_SET) {
                go_screen(st, MF_SCR_DONE, 0);
            }
            return MF_ACT_NONE;

        case MF_SCR_ERROR:
            /* ux-spec.md §6: E-LOG returns to S1 Home; all other errors return to S5 Frames. */
            if (key == MF_KEY_SET || key == MF_KEY_MENU) {
                if (st->last_err == MF_ERR_LOG) {
                    go_screen(st, MF_SCR_HOME, 0);
                } else {
                    go_screen(st, MF_SCR_FRAMES, st->selected_frame);
                }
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
    /* Monotonic non-decreasing guard (Mina ux-spec.md §5; Bugy CAM-04) */
    if (step < st->dev_step) step = st->dev_step;
    if (percent < st->dev_percent) percent = st->dev_percent;
    if (step != st->dev_step || percent != st->dev_percent) {
        st->dev_step = step;
        st->dev_percent = percent;
        st->dirty = 1;
    }
}

void mf_menu_enter_saving(mf_menu_state_t *st, int percent) {
    if (!st) return;
    st->screen = MF_SCR_SAVING;
    mf_menu_set_progress(st, 4, (percent < 85) ? 85 : percent);
    st->dirty = 1;
}

void mf_menu_finish_dev(mf_menu_state_t *st, mf_err_t err, int canceled, const char *out_name) {
    if (!st) return;
    st->last_err = err;
    if (canceled) {
        /* Canceled: never show S9 DONE; return cleanly to S5 Frames */
        st->out_name[0] = '\0';
        go_screen(st, MF_SCR_FRAMES, st->selected_frame);
        return;
    }
    if (err == MF_ERR_NONE) {
        st->dev_step = 4;
        st->dev_percent = 100;
        copy_str(st->out_name, sizeof(st->out_name), out_name);
        go_screen(st, MF_SCR_DONE, 0);
    } else {
        st->out_name[0] = '\0';
        go_screen(st, MF_SCR_ERROR, 0);
    }
}

static const char *step_label(int step) {
    switch (step) {
        case 1:  return "Reading RAW";
        case 2:  return "Developing";
        case 3:  return "Making JPEG";
        default: return "Saving";
    }
}

void mf_menu_render(const mf_menu_state_t *st, char grid[MF_GRID_ROWS][MF_GRID_COLS + 1]) {
    grid_clear(grid);
    if (!st) return;

    char line[64];
    switch (st->screen) {
        case MF_SCR_SHOOT:
            snprintf(line, sizeof(line), " %s %d/%d", st->film_name, st->shot, st->exposures);
            grid_put(grid, 0, 0, line);
            break;

        case MF_SCR_HOME:
            grid_put(grid, 0, 1, "M-FILM | HOME");
            if (st->roll_open) {
                grid_put(grid, 3, 2, st->cursor == 0 ? "> Continue shooting" : "  Continue shooting");
                grid_put(grid, 4, 2, st->cursor == 1 ? "> Darkroom" : "  Darkroom");
                grid_put(grid, 5, 2, st->cursor == 2 ? "> Load film" : "  Load film");
            } else {
                grid_put(grid, 3, 2, st->cursor == 0 ? "> Load film" : "  Load film");
                grid_put(grid, 4, 2, st->cursor == 1 ? "> Darkroom" : "  Darkroom");
                grid_put(grid, 5, 2, st->cursor == 2 ? "> Continue shooting" : "  Continue shooting");
            }
            grid_put(grid, 14, 1, "[SET] Open   [MENU] Close");
            break;

        case MF_SCR_SIZE:
            grid_put(grid, 0, 1, "M-FILM | SIZE");
            snprintf(line, sizeof(line), "> (*) S   %d x %d", st->s_width, st->s_height);
            grid_put(grid, 4, 0, line);
            grid_put(grid, 6, 0, "      M   --                       IN DEV");
            grid_put(grid, 7, 0, "      L   --                       IN DEV");
            grid_put(grid, 9, 2, "M and L are in development.");
            grid_put(grid, 14, 1, "[SET] Develop S   [MENU] Back");
            break;

        case MF_SCR_DEV:
            grid_put(grid, 0, 1, "M-FILM | DEVELOPING");
            snprintf(line, sizeof(line), "Step %d of 4", st->dev_step);
            grid_put(grid, 3, 2, line);
            grid_put(grid, 4, 2, step_label(st->dev_step));
            snprintf(line, sizeof(line), "%d%%", st->dev_percent);
            grid_put(grid, 7, 2, line);
            grid_put(grid, 14, 1, "[MENU] Stop");
            break;

        case MF_SCR_SAVING:
            grid_put(grid, 0, 1, "M-FILM | SAVING");
            grid_put(grid, 3, 2, "Step 4 of 4");
            grid_put(grid, 4, 2, "Saving JPEG - do not turn off");
            snprintf(line, sizeof(line), "%d%%", st->dev_percent);
            grid_put(grid, 7, 2, line);
            grid_put(grid, 14, 1, "Keys locked");
            break;

        case MF_SCR_CONFIRM_STOP:
            grid_put(grid, 0, 1, "M-FILM | STOP?");
            grid_put(grid, 4, 2, "Stop developing this frame?");
            grid_put(grid, 5, 2, "Nothing is saved.");
            grid_put(grid, 14, 1, "[SET] Stop   [MENU] Keep going");
            break;

        case MF_SCR_DONE:
            grid_put(grid, 0, 1, "M-FILM | DONE");
            grid_put(grid, 3, 2, st->out_name);
            grid_put(grid, 6, 2, st->cursor == 0 ? "> View print" : "  View print");
            grid_put(grid, 7, 2, st->cursor == 1 ? "> Develop another frame" : "  Develop another frame");
            grid_put(grid, 8, 2, st->cursor == 2 ? "> Back to shooting" : "  Back to shooting");
            grid_put(grid, 14, 1, "[SET] Open   [MENU] Frames");
            break;

        case MF_SCR_ERROR:
            snprintf(line, sizeof(line), "M-FILM | ERROR                  %s", mf_err_code(st->last_err));
            grid_put(grid, 0, 1, line);
            grid_put(grid, 4, 2, "The RAW file is not changed.");
            grid_put(grid, 14, 1, "[SET] OK");
            break;

        default:
            grid_put(grid, 0, 1, "M-FILM");
            grid_put(grid, 14, 1, "[SET] OK   [MENU] Back");
            break;
    }
}
