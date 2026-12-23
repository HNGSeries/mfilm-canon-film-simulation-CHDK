#include "mfilm_ui.h"

#include "mfilm_font.h"
#include "mfilm_fmt.h"
#include "mfilm_jpgdec.h"

#include <string.h>

#define C_BG        MF_RGB565(MF_UI_BG_R, MF_UI_BG_G, MF_UI_BG_B)
#define C_PANEL     MF_RGB565(28, 28, 31)
#define C_LINE      MF_RGB565(58, 57, 60)
#define C_TEXT      MF_RGB565(244, 240, 232)
#define C_DIM       MF_RGB565(152, 148, 142)
#define C_AMBER     MF_RGB565(245, 166, 35)
#define C_INK       MF_RGB565(20, 14, 4)
#define C_RED       MF_RGB565(224, 72, 56)
#define C_GREEN     MF_RGB565(118, 196, 108)

/* -------------------------------------------------------------------------
 * Drawing
 * ------------------------------------------------------------------------- */

static uint16_t mix(uint16_t under, uint16_t over, int a16) {   /* a16 0 .. 16 */
    int r = under >> 11, g = (under >> 5) & 63, b = under & 31;
    r += (((over >> 11) - r) * a16) / 16;
    g += ((((over >> 5) & 63) - g) * a16) / 16;
    b += (((over & 31) - b) * a16) / 16;
    return (uint16_t)(r << 11 | g << 5 | b);
}

static void fill(mf_ui_t *ui, int x, int y, int w, int h, uint16_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > MF_UI_W) w = MF_UI_W - x;
    if (y + h > MF_UI_H) h = MF_UI_H - y;
    for (int j = 0; j < h; ++j) {
        uint16_t *p = ui->px + (size_t)(y + j) * MF_UI_W + x;
        for (int i = 0; i < w; ++i) p[i] = c;
    }
}

static void shade(mf_ui_t *ui, int x, int y, int w, int h, uint16_t c, int a16) {
    for (int j = y < 0 ? 0 : y; j < y + h && j < MF_UI_H; ++j)
        for (int i = x < 0 ? 0 : x; i < x + w && i < MF_UI_W; ++i) {
            uint16_t *p = ui->px + (size_t)j * MF_UI_W + i;
            *p = mix(*p, c, a16);
        }
}

/* Coverage (0 .. 16) of the pixel dx, dy inside a corner square of radius r (0,0 is the far corner) */
static int corner(int dx, int dy, int r) {
    int in = 0;
    for (int sy = 1; sy < 8; sy += 2)
        for (int sx = 1; sx < 8; sx += 2) {
            int ax = (r - dx) * 8 - sx, ay = (r - dy) * 8 - sy;
            if (ax * ax + ay * ay <= r * r * 64) ++in;
        }
    return in;
}

static void round_rect(mf_ui_t *ui, int x, int y, int w, int h, int r, uint16_t c) {
    fill(ui, x + r, y, w - 2 * r, h, c);
    fill(ui, x, y + r, r, h - 2 * r, c);
    fill(ui, x + w - r, y + r, r, h - 2 * r, c);
    for (int j = 0; j < r; ++j)
        for (int i = 0; i < r; ++i) {
            int a = corner(i, j, r);
            if (!a) continue;
            shade(ui, x + i, y + j, 1, 1, c, a);
            shade(ui, x + w - 1 - i, y + j, 1, 1, c, a);
            shade(ui, x + i, y + h - 1 - j, 1, 1, c, a);
            shade(ui, x + w - 1 - i, y + h - 1 - j, 1, 1, c, a);
        }
}

static int put_glyph(mf_ui_t *ui, const mf_font_t *f, int gi, int x, int base, uint16_t c) {
    if (gi < 0 || gi >= f->count) return 0;
    const mf_glyph_t *g = &f->glyphs[gi];
    const uint8_t *bits = f->bits + g->off;
    int rb = (g->w + 1) / 2;
    for (int j = 0; j < g->h; ++j) {
        int py = base - g->top + j;
        if (py < 0 || py >= MF_UI_H) continue;
        uint16_t *row = ui->px + (size_t)py * MF_UI_W;
        for (int i = 0; i < g->w; ++i) {
            int a = bits[j * rb + i / 2];
            a = (i & 1) ? a & 15 : a >> 4;
            int px = x + g->x + i;
            if (!a || px < 0 || px >= MF_UI_W) continue;
            row[px] = a == 15 ? c : mix(row[px], c, a + (a > 7));
        }
    }
    return g->adv;
}

static int glyph_index(const mf_font_t *f, char ch) {
    if (f == &MF_FONT_XL) {
        const char *p = strchr(MF_FONT_DIGITS, ch);
        return p && ch ? (int)(p - MF_FONT_DIGITS) : -1;
    }
    if (ch == '\x7f') return 95;                /* middle dot */
    return (ch >= 32 && ch < 127) ? ch - 32 : -1;
}

static int text_w(const mf_font_t *f, const char *s) {
    int w = 0;
    for (; *s; ++s) {
        int gi = glyph_index(f, *s);
        if (gi >= 0) w += f->glyphs[gi].adv;
    }
    return w;
}

/* Text with its baseline at y. Returns the x after it. */
static int text(mf_ui_t *ui, const mf_font_t *f, int x, int y, const char *s, uint16_t c) {
    for (; *s; ++s) x += put_glyph(ui, f, glyph_index(f, *s), x, y, c);
    return x;
}

static void text_right(mf_ui_t *ui, const mf_font_t *f, int x, int y, const char *s, uint16_t c) {
    text(ui, f, x - text_w(f, s), y, s, c);
}

static void text_mid(mf_ui_t *ui, const mf_font_t *f, int x, int y, const char *s, uint16_t c) {
    text(ui, f, x - text_w(f, s) / 2, y, s, c);
}

/* Icon with its box centred on x, y */
static void icon(mf_ui_t *ui, const mf_font_t *f, int id, int x, int y, uint16_t c) {
    const mf_glyph_t *g = &f->glyphs[id];
    put_glyph(ui, f, id, x - g->w / 2 - g->x, y - g->h / 2 + g->top, c);
}

/* a16: 16 as it is, less: faded into the background */
static void picture(mf_ui_t *ui, const uint16_t *src, int w, int h, int x, int y, int rows, int a16) {
    for (int j = 0; j < h && j < rows; ++j) {
        if (y + j < 0 || y + j >= MF_UI_H) continue;
        uint16_t *d = ui->px + (size_t)(y + j) * MF_UI_W;
        for (int i = 0; i < w; ++i) {
            if (x + i < 0 || x + i >= MF_UI_W) continue;
            uint16_t p = src[(size_t)j * (size_t)w + i];
            d[x + i] = a16 >= 16 ? p : mix(C_BG, p, a16);
        }
    }
}

/* Canister centred on x, y */
static void canister(mf_ui_t *ui, int film, mf_art_size_t size, int x, int y, int a16) {
    static const uint8_t BOX[MF_ART_SIZES][2] = { { 130, 200 }, { 84, 140 }, { 30, 48 } };
    mf_pic_t p = { NULL, 0, 0 };
    if (ui->art) p = ui->art(ui->art_ctx, film, size);
    if (p.px) {
        picture(ui, p.px, p.w, p.h, x - p.w / 2, y - p.h / 2, p.h, a16);
        return;
    }
    int w = BOX[size][0], h = BOX[size][1];
    round_rect(ui, x - w / 2, y - h / 2, w, h, size == MF_ART_MINI ? 4 : 12, C_PANEL);
    icon(ui, size == MF_ART_BIG ? &MF_FONT_ICONL : &MF_FONT_ICON, MF_ICON_FILM, x, y, C_DIM);
}

/* A key cap and what it does, left to right. Returns the x after it. */
static int hint(mf_ui_t *ui, int x, const char *key, const char *what) {
    int w = text_w(&MF_FONT_S, key) + 16;
    round_rect(ui, x, MF_UI_H - 36, w, 28, 6, C_LINE);
    text(ui, &MF_FONT_S, x + 8, MF_UI_H - 15, key, C_TEXT);
    return text(ui, &MF_FONT_S, x + w + 10, MF_UI_H - 15, what, C_DIM) + 28;
}

static int hint_w(const char *key, const char *what) {
    return text_w(&MF_FONT_S, key) + 16 + 10 + text_w(&MF_FONT_S, what);
}

/* One or two hints, the second at the right edge */
static void hints(mf_ui_t *ui, const char *k1, const char *w1, const char *k2, const char *w2) {
    if (k1) hint(ui, 24, k1, w1);
    if (k2) hint(ui, MF_UI_W - 24 - hint_w(k2, w2), k2, w2);
}

static void title(mf_ui_t *ui, const char *left, const char *right) {
    text(ui, &MF_FONT_M, 24, 38, left, C_TEXT);
    if (right) text_right(ui, &MF_FONT_S, MF_UI_W - 24, 37, right, C_DIM);
}

static const mf_film_t *film_at(int i) {
    return &MF_FILMS[(i >= 0 && i < MF_FILM_COUNT) ? i : 0];
}

/* -------------------------------------------------------------------------
 * Screens
 * ------------------------------------------------------------------------- */

static void menu_row(mf_ui_t *ui, int y, int ic, const char *label, int selected) {
    const int x = 316, w = 380, h = 48;
    if (selected) round_rect(ui, x, y, w, h, 12, C_AMBER);
    icon(ui, &MF_FONT_ICON, ic, x + 32, y + h / 2, selected ? C_INK : C_DIM);
    text(ui, &MF_FONT_M, x + 64, y + 34, label, selected ? C_INK : C_TEXT);
}

static void home(mf_ui_t *ui, const mf_menu_state_t *st) {
    char line[40];
    const mf_film_t *f = film_at(st->film);
    text(ui, &MF_FONT_S, 24, 37, "M-FILM", C_AMBER);
    if (ui->battery_pct >= 0) {
        mf_snprintf(line, sizeof(line), "%d%%", ui->battery_pct);
        text_right(ui, &MF_FONT_S, MF_UI_W - 24, 37, line, ui->battery_pct < 20 ? C_RED : C_DIM);
    }
    text(ui, &MF_FONT_S, 24, MF_UI_H - 15, MF_GIT_HASH, C_LINE);
    if (!st->roll_open) {
        icon(ui, &MF_FONT_ICONL, MF_ICON_FILM, 160, 230, C_LINE);
        text(ui, &MF_FONT_L, 316, 150, "No film", C_TEXT);
        text(ui, &MF_FONT_S, 316, 196, "Pick one to start a roll.", C_DIM);
        menu_row(ui, 340, MF_ICON_FILM, "New film", st->cursor == 0);
        menu_row(ui, 394, MF_ICON_FLASK, "Darkroom", st->cursor == 1);
        return;
    }
    canister(ui, st->film, MF_ART_BIG, 160, 238, 16);
    mf_snprintf(line, sizeof(line), "ROLL %03d \x7f %s", st->roll_number, f->process);
    text(ui, &MF_FONT_S, 316, 82, line, C_DIM);
    text(ui, &MF_FONT_L, 314, 128, f->name, C_TEXT);
    mf_snprintf(line, sizeof(line), "%02d", st->shot);
    int full = st->shot >= st->exposures;
    int x = text(ui, &MF_FONT_XL, 310, 224, line, full ? C_AMBER : C_TEXT);
    mf_snprintf(line, sizeof(line), "/%d", st->exposures);
    x = text(ui, &MF_FONT_L, x + 8, 224, line, C_DIM);
    if (full) text(ui, &MF_FONT_S, x + 16, 222, "Finished", C_AMBER);
    /* the roll as a strip: one box per exposure */
    int n = st->exposures > 0 ? st->exposures : 36;
    for (int i = 0; i < n; ++i) {
        int x0 = 316 + i * 380 / n, x1 = 316 + (i + 1) * 380 / n - 3;
        fill(ui, x0, 246, x1 - x0, 12, i < st->shot ? C_AMBER : C_LINE);
    }
    menu_row(ui, 286, MF_ICON_CAMERA, "Shoot", st->cursor == 0);
    menu_row(ui, 340, MF_ICON_FILM, "New film", st->cursor == 1);
    menu_row(ui, 394, MF_ICON_FLASK, "Darkroom", st->cursor == 2);
}

static void load(mf_ui_t *ui, const mf_menu_state_t *st) {
    char line[24];
    int i = st->load_film;
    mf_snprintf(line, sizeof(line), "%d/%d", i + 1, MF_FILM_COUNT);
    title(ui, "New film", line);
    if (i > 0) {
        canister(ui, i - 1, MF_ART_SMALL, 104, 188, 7);
        icon(ui, &MF_FONT_ICON, MF_ICON_LEFT, 190, 188, C_DIM);
    }
    if (i + 1 < MF_FILM_COUNT) {
        canister(ui, i + 1, MF_ART_SMALL, 616, 188, 7);
        icon(ui, &MF_FONT_ICON, MF_ICON_RIGHT, 530, 188, C_DIM);
    }
    canister(ui, i, MF_ART_BIG, 360, 190, 16);
    text_mid(ui, &MF_FONT_L, 360, 368, film_at(i)->name, C_TEXT);
    /* 24 | 36 */
    for (int k = 0; k < 2; ++k) {
        int exp = k ? 36 : 24, on = st->load_exposures == exp, x = 270 + k * 92;
        round_rect(ui, x, 386, 88, 42, 10, on ? C_AMBER : C_PANEL);
        mf_snprintf(line, sizeof(line), "%d", exp);
        text_mid(ui, &MF_FONT_M, x + 44, 417, line, on ? C_INK : C_DIM);
    }
    hints(ui, "MENU", "Back", "SET", "Load");
    int w = hint_w("UP/DOWN", "24/36");
    hint(ui, 360 - w / 2, "UP/DOWN", "24/36");
}

/* A card in the middle of the screen. Returns the y of its first text line. */
static int card(mf_ui_t *ui, int h, int ic, uint16_t c, const char *head) {
    int y = (MF_UI_H - 40 - h) / 2;
    round_rect(ui, 40, y, MF_UI_W - 80, h, 18, C_PANEL);
    icon(ui, &MF_FONT_ICON, ic, 84, y + 46, c);
    text(ui, &MF_FONT_M, 116, y + 56, head, C_TEXT);
    return y + 104;
}

static void confirm_end(mf_ui_t *ui, const mf_menu_state_t *st) {
    char line[48];
    mf_snprintf(line, sizeof(line), "End roll %03d?", st->roll_number);
    int y = card(ui, 230, MF_ICON_FILM, C_AMBER, line);
    mf_snprintf(line, sizeof(line), "%s: %d of %d shot.", film_at(st->film)->name, st->shot, st->exposures);
    text(ui, &MF_FONT_S, 68, y, line, C_TEXT);
    text(ui, &MF_FONT_S, 68, y + 32, "You can still develop them later.", C_DIM);
    mf_snprintf(line, sizeof(line), "Next: %s, %d exposures", film_at(st->load_film)->name, st->load_exposures);
    text(ui, &MF_FONT_S, 68, y + 80, line, C_TEXT);
    hints(ui, "MENU", "Cancel", "SET", "End and load");
}

static void rolls(mf_ui_t *ui, const mf_menu_state_t *st) {
    enum { ROWS = 5, PITCH = 76 };
    char line[32];
    if (st->roll_count <= 0) {
        title(ui, "Darkroom", NULL);
        icon(ui, &MF_FONT_ICONL, MF_ICON_FLASK, 360, 190, C_LINE);
        text_mid(ui, &MF_FONT_M, 360, 280, "No rolls yet", C_TEXT);
        text_mid(ui, &MF_FONT_S, 360, 318, "Load a film and shoot first.", C_DIM);
        hints(ui, "MENU", "Back", NULL, NULL);
        return;
    }
    mf_snprintf(line, sizeof(line), "%d/%d", st->roll_sel + 1, st->roll_count);
    title(ui, "Darkroom", line);
    int top = st->roll_sel - ROWS / 2;
    if (top > st->roll_count - ROWS) top = st->roll_count - ROWS;
    if (top < 0) top = 0;
    for (int k = 0; k < ROWS && top + k < st->roll_count; ++k) {
        const mf_roll_item_t *r = &st->rolls[top + k];
        int y = 54 + k * PITCH, on = top + k == st->roll_sel;
        if (on) round_rect(ui, 24, y, MF_UI_W - 48, PITCH - 6, 12, C_AMBER);
        fill(ui, 38, y + 4, 42, PITCH - 14, C_BG);
        canister(ui, r->film, MF_ART_MINI, 59, y + (PITCH - 6) / 2, 16);
        text(ui, &MF_FONT_M, 98, y + 32, film_at(r->film)->name, on ? C_INK : C_TEXT);
        mf_snprintf(line, sizeof(line), "Roll %03d%s", r->number, r->in_camera ? " \x7f in camera" : "");
        text(ui, &MF_FONT_S, 98, y + 58, line, on ? C_INK : C_DIM);
        mf_snprintf(line, sizeof(line), "%d", r->frames);
        text_right(ui, &MF_FONT_L, MF_UI_W - 44, y + 50, line, on ? C_INK : C_TEXT);
    }
    hints(ui, "MENU", "Back", "SET", "Open");
}

static void frames(mf_ui_t *ui, const mf_menu_state_t *st) {
    char line[40];
    static const mf_roll_item_t none = { 0, 0, 0, 0 };
    const mf_roll_item_t *r = st->roll_sel < st->roll_count ? &st->rolls[st->roll_sel] : &none;
    mf_snprintf(line, sizeof(line), "Roll %03d \x7f %s", r->number, film_at(r->film)->name);
    if (st->frame_count <= 0) {
        title(ui, line, NULL);
        icon(ui, &MF_FONT_ICONL, MF_ICON_CAMERA, 360, 190, C_LINE);
        text_mid(ui, &MF_FONT_M, 360, 280, "No frames yet", C_TEXT);
        text_mid(ui, &MF_FONT_S, 360, 318, "Shoot in RAW, then come back.", C_DIM);
        hints(ui, "MENU", "Back", NULL, NULL);
        return;
    }
    const mf_frame_item_t *cur = &st->frames[st->selected_frame];
    title(ui, line, cur->file);
    int rows = (st->frame_count + MF_UI_COLS - 1) / MF_UI_COLS;
    int top = st->selected_frame / MF_UI_COLS - MF_UI_ROWS / 2;
    if (top > rows - MF_UI_ROWS) top = rows - MF_UI_ROWS;
    if (top < 0) top = 0;
    for (int k = 0; k < MF_UI_COLS * MF_UI_ROWS; ++k) {
        int i = top * MF_UI_COLS + k;
        if (i >= st->frame_count) break;
        const mf_frame_item_t *f = &st->frames[i];
        int x = 18 + (k % MF_UI_COLS) * 115 + 1, y = 54 + (k / MF_UI_COLS) * 77;
        int on = i == st->selected_frame;
        if (on) fill(ui, x - 4, y - 4, MF_THUMB_W + 8, MF_THUMB_H + 8, C_AMBER);
        if (ui->thumbs && ui->thumb_ok[i]) {
            picture(ui, ui->thumbs + (size_t)i * MF_THUMB_PX, MF_THUMB_W, MF_THUMB_H, x, y, MF_THUMB_H, 16);
        } else {
            fill(ui, x, y, MF_THUMB_W, MF_THUMB_H, C_PANEL);
            if (f->print == MF_PRINT_NORAW)
                text_mid(ui, &MF_FONT_S, x + MF_THUMB_W / 2, y + 44, "no RAW", C_DIM);
        }
        /* frame number, and a tick when it is developed */
        mf_snprintf(line, sizeof(line), "%d", f->number);
        int w = text_w(&MF_FONT_S, line) + 10;
        shade(ui, x, y + MF_THUMB_H - 24, w, 24, 0, 11);
        text(ui, &MF_FONT_S, x + 5, y + MF_THUMB_H - 4, line, C_TEXT);
        if (f->print == MF_PRINT_S) {
            round_rect(ui, x + MF_THUMB_W - 30, y + 4, 26, 26, 13, C_GREEN);
            icon(ui, &MF_FONT_ICON, MF_ICON_CHECK, x + MF_THUMB_W - 17, y + 17, C_INK);
        }
    }
    hints(ui, "MENU", "Back", "SET", cur->print == MF_PRINT_S ? "Open" : "Develop");
}

/* The print, or the part of it that is ready, full screen */
static void print_picture(mf_ui_t *ui) {
    if (!ui->print || ui->print_w <= 0 || ui->print_w > MF_UI_W || ui->print_h > MF_UI_H) return;
    picture(ui, ui->print, ui->print_w, ui->print_h, (MF_UI_W - ui->print_w) / 2,
            (MF_UI_H - ui->print_h) / 2, ui->print_rows, 16);
}

static void bottom_bar(mf_ui_t *ui) {
    shade(ui, 0, MF_UI_H - 56, MF_UI_W, 56, C_BG, 13);
}

static void developing(mf_ui_t *ui, const mf_menu_state_t *st) {
    char line[24];
    int saving = st->screen == MF_SCR_SAVING;
    const mf_roll_item_t *r = st->roll_sel < st->roll_count ? &st->rolls[st->roll_sel] : NULL;
    canister(ui, r ? r->film : 0, MF_ART_BIG, 360, 210, 8);
    print_picture(ui);
    bottom_bar(ui);
    fill(ui, 0, MF_UI_H - 58, MF_UI_W, 4, C_LINE);
    fill(ui, 0, MF_UI_H - 58, MF_UI_W * st->dev_percent / 100, 4, C_AMBER);
    const char *what = saving ? "Saving, keep it on" : st->dev_stopping ? "Stopping"
                       : st->dev_step <= 1 ? "Reading RAW" : "Developing";
    icon(ui, &MF_FONT_ICON, saving ? MF_ICON_LOCK : MF_ICON_FLASK, 42, MF_UI_H - 27, C_AMBER);
    text(ui, &MF_FONT_M, 72, MF_UI_H - 17, what, C_TEXT);
    mf_snprintf(line, sizeof(line), "%d%%", st->dev_percent);
    text_right(ui, &MF_FONT_M, MF_UI_W - 24, MF_UI_H - 17, line, C_TEXT);
    if (!saving && !st->dev_stopping) {
        int w = hint_w("MENU", "Stop");
        hint(ui, MF_UI_W - 24 - 90 - w, "MENU", "Stop");
    }
}

static void confirm_stop(mf_ui_t *ui, const mf_menu_state_t *st) {
    (void)st;
    print_picture(ui);
    shade(ui, 0, 0, MF_UI_W, MF_UI_H, C_BG, 11);
    int y = card(ui, 170, MF_ICON_ALERT, C_AMBER, "Stop developing?");
    text(ui, &MF_FONT_S, 68, y, "Nothing is saved for this frame.", C_TEXT);
    text(ui, &MF_FONT_S, 68, y + 32, "The RAW file is not touched.", C_DIM);
    hints(ui, "MENU", "Keep going", "SET", "Stop");
}

static void done(mf_ui_t *ui, const mf_menu_state_t *st) {
    print_picture(ui);
    bottom_bar(ui);
    if (ui->print_w <= 0) {
        icon(ui, &MF_FONT_ICONL, MF_ICON_CHECK, 360, 190, C_GREEN);
        text_mid(ui, &MF_FONT_M, 360, 280, st->out_name, C_TEXT);
    }
    icon(ui, &MF_FONT_ICON, MF_ICON_CHECK, 42, MF_UI_H - 27, C_GREEN);
    text(ui, &MF_FONT_M, 72, MF_UI_H - 17, "Saved", C_TEXT);
    int more = st->selected_frame + 1 < st->frame_count;
    int x = MF_UI_W - 24 - hint_w("SET", more ? "Next" : "OK");
    hint(ui, x, "SET", more ? "Next" : "OK");
    hint(ui, x - 28 - hint_w("MENU", "Frames"), "MENU", "Frames");
}

static void viewer(mf_ui_t *ui, const mf_menu_state_t *st) {
    char line[24];
    print_picture(ui);
    if (ui->print_w <= 0) {
        icon(ui, &MF_FONT_ICONL, MF_ICON_IMAGE, 360, 190, C_LINE);
        text_mid(ui, &MF_FONT_M, 360, 280, "Can't show this print", C_TEXT);
    }
    bottom_bar(ui);
    int no = st->frame_count > 0 ? st->frames[st->selected_frame].number : 0;
    mf_snprintf(line, sizeof(line), "Frame %d", no);
    text(ui, &MF_FONT_M, 24, MF_UI_H - 17, line, C_TEXT);
    int x = MF_UI_W - 24 - hint_w("SET", "Develop again");
    hint(ui, x, "SET", "Develop again");
    hint(ui, x - 28 - hint_w("MENU", "Back"), "MENU", "Back");
}

static void error(mf_ui_t *ui, const mf_menu_state_t *st) {
    char lines[MF_ERR_LINES][48];
    const char *head = mf_menu_error_text(st, lines);
    int n = 0;
    for (int i = 0; i < MF_ERR_LINES; ++i) n += lines[i][0] != '\0';
    int y = card(ui, 132 + n * 32, MF_ICON_ALERT, C_RED, head);
    for (int i = 0; i < MF_ERR_LINES; ++i) {
        if (!lines[i][0]) continue;
        text(ui, &MF_FONT_S, 68, y, lines[i], i < 2 ? C_TEXT : C_DIM);
        y += 32;
    }
    text(ui, &MF_FONT_S, 24, MF_UI_H - 15, mf_err_code(st->last_err), C_DIM);
    hints(ui, NULL, NULL, "SET", "OK");
}

void mf_ui_render(mf_ui_t *ui, const mf_menu_state_t *st) {
    if (!ui || !ui->px || !st) return;
    fill(ui, 0, 0, MF_UI_W, MF_UI_H, C_BG);
    switch (st->screen) {
        case MF_SCR_HOME:         home(ui, st); break;
        case MF_SCR_LOAD:         load(ui, st); break;
        case MF_SCR_CONFIRM_END:  confirm_end(ui, st); break;
        case MF_SCR_ROLLS:        rolls(ui, st); break;
        case MF_SCR_FRAMES:
        case MF_SCR_SIZE:         if (ui->viewer) viewer(ui, st); else frames(ui, st); break;
        case MF_SCR_DEV:
        case MF_SCR_SAVING:       developing(ui, st); break;
        case MF_SCR_CONFIRM_STOP: confirm_stop(ui, st); break;
        case MF_SCR_DONE:
        case MF_SCR_VIEW:         done(ui, st); break;
        case MF_SCR_ERROR:        error(ui, st); break;
        default: break;
    }
}

void mf_ui_render_toast(mf_ui_t *ui, const mf_menu_state_t *st, int *w, int *h) {
    char line[40];
    if (st->roll_open)
        mf_snprintf(line, sizeof(line), "%s %d/%d", film_at(st->film)->name, st->shot, st->exposures);
    else
        mf_snprintf(line, sizeof(line), "M-Film: press Wi-Fi");
    *w = (56 + text_w(&MF_FONT_M, line) + 21) & ~1;
    *h = 52;
    fill(ui, 0, 0, *w, *h, C_BG);
    icon(ui, &MF_FONT_ICON, MF_ICON_FILM, 30, *h / 2, C_AMBER);
    text(ui, &MF_FONT_M, 56, 36, line, C_TEXT);
}

void mf_ui_band(void *ctx, const uint8_t *rgb, int width, int y0, int rows) {
    mf_ui_t *ui = (mf_ui_t *)ctx;
    if (!ui || !ui->print || width != ui->print_w || y0 < 0 || y0 + rows > ui->print_h) return;
    for (int y = 0; y < rows; ++y) {
        uint16_t *d = ui->print + (size_t)(y0 + y) * (size_t)width;
        const uint8_t *s = rgb + (size_t)y * (size_t)width * 3u;
        for (int x = 0; x < width; ++x, s += 3) d[x] = mf_dither565(s[0], s[1], s[2], x, y0 + y);
    }
    ui->print_rows = y0 + rows;                 /* last: the screen task draws rows up to here */
}

/* -------------------------------------------------------------------------
 * Keys
 * ------------------------------------------------------------------------- */

static mf_key_t swap_axes(mf_key_t key) {
    switch (key) {
        case MF_KEY_LEFT:  return MF_KEY_UP;
        case MF_KEY_RIGHT: return MF_KEY_DOWN;
        case MF_KEY_UP:    return MF_KEY_LEFT;
        case MF_KEY_DOWN:  return MF_KEY_RIGHT;
        default:           return key;
    }
}

mf_action_t mf_ui_key(mf_ui_t *ui, mf_menu_state_t *st, mf_key_t key) {
    if (!ui || !st || key == MF_KEY_NONE) return MF_ACT_NONE;
    if (st->screen == MF_SCR_LOAD) return mf_menu_key(st, swap_axes(key));
    if (st->screen == MF_SCR_FRAMES && ui->viewer) {
        int step = 0;
        switch (key) {
            case MF_KEY_LEFT:
            case MF_KEY_UP:
            case MF_KEY_WHEEL_UP:   step = -1; break;
            case MF_KEY_RIGHT:
            case MF_KEY_DOWN:
            case MF_KEY_WHEEL_DOWN: step = 1; break;
            case MF_KEY_MENU:
                ui->viewer = 0;
                st->dirty = 1;
                return MF_ACT_NONE;
            default:                            /* SET: develop again; ALT: close M-Film */
                ui->viewer = 0;
                return mf_menu_key(st, key);
        }
        for (int i = st->selected_frame + step; i >= 0 && i < st->frame_count; i += step)
            if (st->frames[i].print == MF_PRINT_S) {
                st->selected_frame = i;
                st->dirty = 1;
                return MF_ACT_VIEW_PRINT;
            }
        return MF_ACT_NONE;
    }
    if (st->screen == MF_SCR_FRAMES && key == MF_KEY_SET && st->frame_count > 0 &&
        st->frames[st->selected_frame].print == MF_PRINT_S) {
        ui->viewer = 1;
        st->dirty = 1;
        return MF_ACT_VIEW_PRINT;
    }
    if (st->screen == MF_SCR_DONE) {
        if (key == MF_KEY_SET) st->cursor = 1;  /* "Develop another frame": on to the next one */
        else if (key != MF_KEY_MENU && key != MF_KEY_ALT) return MF_ACT_NONE;
    }
    return mf_menu_key(st, key);
}
