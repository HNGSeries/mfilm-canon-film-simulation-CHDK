/* fos_lite: MLite, M-Film at its lightest, for cameras with very little memory. Plain black, one film's label at
 * a time in the middle of it as in the little window of a film camera's back, the keys along the bottom, and next
 * to nothing that moves: no canisters, no second screen to draw backgrounds in, no fades. What it needs beside
 * the canvas is the label, 81 KB, and that only on the pages that show one.
 *
 *   left, right, ring    another film, another row     SET        the amber key's word
 *   up, down, dial       another kind of film          RING FUNC. the key beside it
 *   down held            the star                      MENU       back
 *
 * A finger: sideways is the next film, and everything written can be touched.
 *
 * Developing and the prints are fos_dark.c's and fos_room.inc's, which have MLite's drawings of both. */

#include "fos_touch.h"
#include "fos_dev.h"
#include <string.h>

#define SOFT    FC(RAMP_GRAY, 190)
#define DIM     FC(RAMP_GRAY, 150)
#define LINE    FC(RAMP_GRAY, 52)
#define PRESSED FC(RAMP_GRAY, 40)
#define C_WARN  FC(RAMP_RED, 200)
#define INK     FC(RAMP_GRAY, 12)       /* on amber */
#define FOOT_Y  (FOS_H - LITE_FOOT)
enum { SPOT_LINE = 1, SPOT_KIND_NO, SPOT_FAV };       /* what can be touched and is no key (SPOT) */

static int d_all, d_part;               /* what has to be drawn again: the page, or what of it moves */

static int page_wanted(void)
{
    int all = d_all || ui_clobbered;
    d_all = ui_clobbered = 0;
    if (all) { ui_damage_all(); ui_bg_restore(0, 0, FOS_W, FOS_H); }
    return all;
}

/* ---------------------------------------------------------------- the keys along the bottom */

void lite_keys(const struct lite_key *k, int n)
{
    const struct fos_font *f = &fos_font_s23;
    int w[6], all;
    const struct fos_font *less = &fos_font_mdb_fine;
    for (;; f = less)
    {
        all = 0;
        for (int i = 0; i < n; i++)
        {
            w[i] = ui_key_w(k[i].key) + fos_text_w(f, k[i].label, 0) + 37;
            if (w[i] < 92) w[i] = 92;
            all += w[i];
        }
        if (all <= FOS_W - 20 || f == less) break;
    }
    int over = all - (FOS_W - 20), red = 0;
    for (int i = 0; i < n; i++) red |= FC_RAMP(k[i].c) == RAMP_RED;     /* the darkroom's lamp is on: nothing grey */
    ui_bg_restore(0, FOOT_Y, FOS_W, LITE_FOOT);
    for (int i = 0, x = 10; i < n; i++)
    {
        int cell = w[i] - (over > 0 ? over * w[i] / all + 1 : 0);
        if (ui_pressed(k[i].key)) fos_fill(cv, x, FOOT_Y, cell, LITE_FOOT, red ? FC(RAMP_RED, 62) : PRESSED);
        ui_spot(x, FOOT_Y, cell, LITE_FOOT, k[i].key);
        int kw = ui_key(x + 14, FOOT_Y + 40, k[i].key, k[i].c);
        fos_text_fit(cv, f, x + 23 + kw, FOOT_Y + 48, k[i].label, k[i].c, OPAQUE, 0, cell - 32 - kw);
        x += cell;
    }
}

static void bar_box(int x, int y, int w, int h, uint8_t ix)
{
    for (int j = 0; j < h; j++)
    {
        uint8_t *p = &cv->px[(y + j) * cv->pitch + x];
        if (j < 2 || j >= h - 2) memset(p, ix, w);
        else p[0] = p[1] = p[w - 2] = p[w - 1] = ix;
    }
}

#define BAR_FONT FOS_BIG(fos_font_md, fos_font_mdb_fine)
void lite_photo_bar(const char *name, const char *info, const struct lite_key *k, int n)
{
    int y = FOS_H - LITE_BAR, x = FOS_W - 10;
    for (int j = y; j < FOS_H; j++) memset(&cv->px[j * cv->pitch], PX_PANEL, FOS_W);
    while (n-- > 0)
    {
        static const uint8_t inks[] = { PX_WHITE, PX_AMBER, PX_RED };
        const char *cap = ui_key_name(k[n].key);
        int ink = inks[k[n].c], cw = fos_text_w(&BAR_FONT, cap, 0) + 14, lw = fos_text_w(&fos_font_s23, k[n].label, 0);
        int w = cw + lw + 37;
        x -= w;
        ui_spot(x, FOS_H - LITE_FOOT, w, LITE_FOOT, k[n].key);          /* higher than it looks, for a finger */
        bar_box(x + 14, y + 13, cw, 30, ink);
        ui_photo_ink(&BAR_FONT, x + 14 + cw / 2, y + 35, cap, ink);
        ui_photo_ink(&fos_font_s23, x + 23 + cw + lw / 2, y + 36, k[n].label, ink);
    }
    x -= 10;
    int nw = fos_text_w(&fos_font_s23, name, 0), iw = fos_text_w(&BAR_FONT, info, 0);
    ui_photo_text(24 + nw <= x ? &fos_font_s23 : &fos_font_mdb_fine, 24, y + 36, name, 0, 0);
    if (24 + nw + 14 + iw <= x) ui_photo_text(&BAR_FONT, 24 + nw + 14, y + 36, info, 0, 0);
}

/* The row the keys are on is amber all over, with black letters: a thin line beside it is not seen on a small
 * screen in daylight. row_ground lays the ground of a row; what is written on it takes its colours through on() */
static int lit;
static fcol on(fcol c) { return lit ? INK : c; }

static void row_ground(int x, int y, int w, int h, int chosen, int id)
{
    lit = chosen;
    if (lit) fos_rrect(cv, x, y, w, h, 6, ui_pressed(id) ? FC(RAMP_AMBER, 214) : C_ACCENT, OPAQUE);
    else if (ui_pressed(id)) fos_rrect(cv, x, y, w, h, 6, PRESSED, OPAQUE);
}

/* the name, the page's, the time and the battery */
static void top(const char *where)
{
    ui_brand();
    fos_text(cv, &fos_font_mdb, 48 + fos_text_w(&fos_font_mdb, FOS_NAME, 32) + 16, 37, where, DIM, OPAQUE, 32);
    ui_clock(37, C_TEXT);
}

/* ---------------------------------------------------------------- a film's label
 *
 * Lying flat in its own colours, with the film's speed and the roll's length in a strip under it. The labels are
 * in ML/DATA/FOSCOVER.BIN (mkcovers.py has the format); one is in memory at a time. */

#define LB_W    230
#define LB_H    136
#define STRIP   44
#define LB_ALL  (LB_H + STRIP)

static uint16_t *lb;                    /* its pixels */
static int lb_film, lb_exp, lb_roll;    /* what they show; lb_roll: "Loaded, roll .." in place of the speed */
static uint16_t lb_paper, lb_ink;

static unsigned le16(const uint8_t *p) { return p[0] | p[1] << 8; }
static unsigned le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }
#define RGB(r, g, b) ((uint16_t) ((r) >> 3 << 11 | (g) >> 2 << 5 | (b) >> 3))

/* Text goes onto a piece of the label as coverage first, in the second half of the piece's own memory, and then
 * the piece is coloured from its start: a pixel is written only after its coverage has been read. */
static uint8_t *cover_of(uint16_t *px, int h)
{
    uint8_t *c = (uint8_t *) px + LB_W * h;
    memset(c, 0, LB_W * h);
    return c;
}

static int cover_text(uint8_t *c, int h, const struct fos_font *f, int x, int y, const char *s)
{
    static const uint8_t as_is[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    fos_text_map(c, LB_W, LB_W, h, f, x, y, s, as_is, 0);
    return fos_text_w(f, s, 0);
}

static void cover_ink(uint16_t *px, int h, uint16_t paper, uint16_t ink)
{
    const uint8_t *c = (const uint8_t *) px + LB_W * h;
    uint16_t shade[16];
    uint32_t a = (paper | (uint32_t) paper << 16) & 0x07E0F81F, b = (ink | (uint32_t) ink << 16) & 0x07E0F81F;
    for (int k = 0; k < 16; k++)
    {
        int n = (k * 34 + 8) >> 4;                      /* 0 .. 32 */
        uint32_t m = ((a * (32 - n) + b * n) >> 5) & 0x07E0F81F;
        shade[k] = (uint16_t) (m | m >> 16);
    }
    for (int i = 0; i < LB_W * h; i++) { int k = c[i] & 15; px[i] = shade[k]; }
}

/* the label from the card: 1 when it is there. It is read into the strip's memory, which is made after it */
static int label_read(int film)
{
    enum { ROOM = LB_W * STRIP * 2, ENTRY = 32 };
    uint8_t *in = (uint8_t *) (lb + LB_W * LB_H);
    char path[64];
    int ok = 0, n;
    snprintf(path, sizeof(path), "%sML/DATA/FOSCOVER.BIN", fos_port_card());
    void *f = fos_port_open(path, 0);
    if (!f) return 0;
    if (fos_port_read(f, in, 16) != 16 || memcmp(in, "FOSV\1", 5) || le16(in + 8) != LB_W || le16(in + 10) != LB_H) goto out;
    n = fos_clamp(le16(in + 6), 0, ROOM / ENTRY);
    if (fos_port_read(f, in, n * ENTRY) != n * ENTRY) goto out;
    for (int i = 0; i < n; i++)
    {
        const uint8_t *e = in + i * ENTRY;
        if (strncmp((const char *) e, fos_films[film].key, 16)) continue;
        unsigned at = le32(e + 16), size = le32(e + 20);
        lb_paper = le16(e + 24);
        lb_ink = le16(e + 26);
        if (size < 64 || size > ROOM || fos_port_seek(f, at) < 0 || fos_port_read(f, in, size) != (int) size) goto out;
        const uint8_t *p = in + 64, *end = in + size;
        uint16_t *o = lb, *last = lb + LB_W * LB_H;
        while (p < end && o < last)
        {
            uint16_t c = le16(in + 2 * (*p & 31));
            int run = 1 + (*p++ >> 5);
            if (run == 8 && p < end) run += *p++;
            while (run-- && o < last) *o++ = c;
        }
        ok = o == last;
        break;
    }
out:
    fos_port_close(f);
    return ok;
}

/* a film whose label is not on the card: its name */
static void label_plain(int film)
{
    const struct fos_film *f = &fos_films[film];
    uint8_t *c = cover_of(lb, LB_H);
    const struct fos_font *big = fos_text_w(&fos_font_lg, f->name, 0) <= LB_W - 26 ? &fos_font_lg : &fos_font_mdb;
    cover_text(c, LB_H, &fos_font_mdb, 13, 36, f->brand);
    cover_text(c, LB_H, big, 13, 76, f->name);
    lb_paper = RGB(40, 38, 36);
    lb_ink = RGB(236, 232, 225);
    cover_ink(lb, LB_H, lb_paper, lb_ink);
}

static void label_strip(void)
{
    uint16_t *px = lb + LB_W * LB_H;
    uint8_t *c = cover_of(px, STRIP);
    char b[32];
    if (lb_roll)
    {
        cover_text(c, STRIP, &fos_font_s23, 13, 30, T("Loaded"));
        snprintf(b, sizeof(b), T("Roll %03d"), lb_roll);
        cover_text(c, STRIP, &fos_font_mdb, LB_W - 13 - fos_text_w(&fos_font_mdb, b, 0), 29, b);
        cover_ink(px, STRIP, RGB(244, 168, 28), RGB(23, 17, 10));
        return;
    }
    int x = 13 + cover_text(c, STRIP, &fos_font_mdb, 13, 27, "ISO") + 7;
    snprintf(b, sizeof(b), "%d", fos_films[lb_film].box_iso);
    cover_text(c, STRIP, &fos_font_lg, x, 27, b);
    snprintf(b, sizeof(b), "%d EXP", lb_exp);
    cover_text(c, STRIP, &fos_font_mdb, LB_W - 13 - fos_text_w(&fos_font_mdb, b, 0), 27, b);
    cover_ink(px, STRIP, lb_paper, lb_ink);
}

static void label_free(void)
{
    fos_port_tiles(0, 0);
    fos_port_free(lb);
    lb = 0;
    lb_film = -1;
}

/* film's label on the page with its left upper corner at x, y */
static void label(int film, int exposures, int roll, int x, int y)
{
    static struct fos_tile tile;
    if (!lb) { lb = fos_port_alloc(LB_W * LB_ALL * 2); lb_film = -1; }
    if (!lb)
    {
        fos_rrect_line(cv, x, y, LB_W, LB_ALL, 1, 2, LINE, OPAQUE);
        fos_text_cfit(cv, &fos_font_lg, x + LB_W / 2, y + LB_ALL / 2, fos_films[film].name, C_TEXT, OPAQUE, 0, LB_W - 20);
        return;
    }
    if (film != lb_film)
    {
        if (!label_read(film)) label_plain(film);
        lb_film = film;
        lb_exp = -1;
    }
    if (exposures != lb_exp || roll != lb_roll)
    {
        lb_exp = exposures;
        lb_roll = roll;
        label_strip();
    }
    tile = (struct fos_tile) { x, y, LB_W, LB_ALL, lb };
    fos_port_tiles(&tile, 1);
    fos_fill_ix(cv, x, y, LB_W, LB_ALL, IX_TILE);
}

/* ---------------------------------------------------------------- a list, for the settings and the darkroom */

static struct { int n, y, h, rows, sel, first; struct spring s; struct roller r; } li;

static void list_show(int now)
{
    int last = li.n > li.rows ? li.n - li.rows : 0;
    li.first = fos_clamp(li.r.runs ? (int) li.r.goal : li.first, li.sel - li.rows + 1, li.sel);
    li.first = fos_clamp(li.first, 0, last);
    li.r.runs = 0;
    if (now) { li.s.x = li.first; li.s.v = 0; }
    d_part = 1;
}

static void list_open(int n, int y, int h, int sel)
{
    li.n = n; li.y = y; li.h = h;
    li.rows = (FOOT_Y - y) / h;
    li.sel = fos_clamp(sel, 0, n > 0 ? n - 1 : 0);
    li.first = 0;
    li.r.runs = li.r.held = 0;
    list_show(1);
}

static void list_move(int d)
{
    if (li.n) li.sel = (li.sel + d + li.n) % li.n;
    list_show(1);
}

static int list_finger(int what, const struct finger *f)
{
    float last = li.n > li.rows ? li.n - li.rows : 0;
    if (!li.n) return 0;
    switch (what)
    {
        case FG_DOWN: return ui_roll_stop(&li.r, &li.s);
        case FG_DRAG: if (!f->across) ui_roll_by(&li.r, &li.s, -f->dy / (float) li.h, 0, last); break;
        case FG_DROP: ui_roll_off(&li.r, &li.s, f->across ? 0 : -f->vy / li.h, 0, last, 1); break;
    }
    d_part = 1;
    return 0;
}

static int list_step(int dt)
{
    int moves = ui_roll_step(&li.r, &li.s, li.first, dt, 3.0f, 0.95f) | li.r.held;
    if (moves) d_part = 1;
    return moves;
}

static int row_y(int i) { return li.y + (int) ((i - li.s.x) * li.h + 1000.5f) - 1000; }

/* the rows that show, each on its own ground; the rest of a row is draw's */
static void list_draw(void (*draw)(int i, int y))
{
    struct fos_canvas save = *cv;
    int y1 = li.y + li.rows * li.h;
    ui_bg_restore(0, li.y, FOS_W, y1 - li.y);
    fos_clip(cv, 0, li.y, FOS_W, y1);
    for (int i = 0; i < li.n; i++)
    {
        int y = row_y(i), id = SPOT(SPOT_LINE, i);
        if (y <= li.y - li.h || y >= y1) continue;
        ui_spot(0, y, FOS_W, li.h, id);
        fos_fill(cv, 24, y + li.h - 1, FOS_W - 48, 1, LINE);
        row_ground(12, y + 1, FOS_W - 24, li.h - 3, i == li.sel, id);
        draw(i, y);
    }
    lit = 0;
    *cv = save;
    if (li.n > li.rows)
    {
        int h = y1 - li.y;
        fos_fill(cv, 712, li.y, 3, h, LINE);
        fos_fill(cv, 712, li.y + (int) (clampf(li.s.x, 0, li.n - li.rows) * h / li.n), 3, h * li.rows / li.n, DIM);
    }
    ui_damage(li.y, y1);
}

/* a round or a square mark at the left of a row */
static void box(int y, int square, int full)
{
    int cx = 24 + 36, cy = y + li.h / 2;
    if (square)
    {
        fos_rrect_line(cv, cx - 13, cy - 13, 26, 26, 2, 2, on(full ? C_ACCENT : DIM), OPAQUE);
        if (full) ui_tick(cx, cy, 8, on(C_ACCENT));
        return;
    }
    fos_ring(cv, cx * 256, cy * 256, 12 * 256, 2 * 256 + 128, on(full ? C_ACCENT : DIM), OPAQUE);
    if (full) fos_disc(cv, cx * 256, cy * 256, 6 * 256, on(C_ACCENT), OPAQUE);
}

/* ---------------------------------------------------------------- choosing a film */

#define LB_X    ((FOS_W - LB_W) / 2)
#define LB_Y    117
#define STEP_MS 70                      /* the next label comes from this side for so long, then it is there */
#define WIND_MS 1300                    /* a film goes in: its strip is out of the can and on frame 1 */
#define TOLD_MS 2300                    /* .. and for how long that is told, in all */

enum { K_STAR = FOS_NGROUPS, KINDS };   /* the kinds of film are FOS_GROUP_*, and the starred ones */
static int kind, at[KINDS], count;
static uint8_t films[128];
static int exp_at;                      /* index into fos_exposure_choices */
static int asked;                       /* there is a roll in the camera: SET once more */
static int told, told_t;                /* the roll that has just been loaded, and for how long that is told by now */
static int told_said;                   /* the words under it are there */
static int dx, dx_t;                    /* the label is off its place: with a finger, or for a moment */
static int calm_drawn;
static int down_at;                     /* DOWN is held since then; -1: held, and starred already */
static int has_samples;

enum { S_OFF, S_WAIT, S_IN, S_SHOW, S_OUT };
static int s_state, s_load, s_have, s_dirty;    /* the sample: s_load: SET, so its film goes into the camera */
static struct fos_print s_print;

static int here(void) { return films[at[kind]]; }
static int in_progress(void) { return ui_roll.loaded && ui_roll.shot > 0 && ui_roll.shot < ui_roll.exposures; }

/* the films of a kind, at film if it is one of them; 1 if it is */
static int film_list(int k, int film)
{
    int favs[FOS_NFAV], nf = fos_fav_list(favs), found = 0;
    kind = k;
    count = 0;
    for (int j = 0; j < (k == K_STAR ? nf : fos_nfilms) && count < (int) sizeof(films); j++)
    {
        int i = k == K_STAR ? favs[j] : j;
        if (!fos_film_shown(i) || (k != K_STAR && fos_films[i].group != k)) continue;
        if (i == film) { at[k] = count; found = 1; }
        films[count++] = i;
    }
    at[k] = fos_clamp(at[k], 0, count ? count - 1 : 0);
    return found;
}

static void sample_path(char *b, int size, int film) { snprintf(b, size, "%sML/SAMPLES/F%03d.BMP", fos_port_card(), film); }

static void choose_enter(int arg)
{
    char path[64];
    (void) arg;
    fos_port_roll(&ui_roll);
    exp_at = fos_clamp(fos_port_get(FS_EXP), 0, FOS_NEXP - 1);
    int film = fos_clamp(ui_roll.loaded ? ui_roll.film : fos_port_get(FS_FILM), 0, fos_nfilms - 1);
    film_list(fos_clamp(fos_films[film].group, 0, FOS_NGROUPS - 1), film);
    asked = told = dx = dx_t = down_at = 0;
    s_state = S_OFF;
    s_have = 0;
    sample_path(path, sizeof(path), 0);
    void *f = fos_port_open(path, 0);
    has_samples = f != 0;
    if (f) fos_port_close(f);
    d_all = 1;
}

static void choose_leave(void)
{
    label_free();
    if (s_have) fos_print_free(&s_print);
    if (s_state != S_OFF) fos_port_palette();
    s_have = 0;
    s_state = S_OFF;
}

static void turn(int d)
{
    if (count < 2) { dx = dx_t = 0; d_part = 1; return; }
    at[kind] = (at[kind] + d + count) % count;
    dx = d * 44;
    dx_t = STEP_MS;
    d_part = 1;
    if (asked) { asked = 0; d_all = 1; }
}

static void to_kind(int k)
{
    film_list(k, -1);
    asked = dx = dx_t = 0;
    d_all = 1;
}

static void load(void)
{
    if (!count) return;
    d_all = 1;
    if (in_progress() && !asked) { asked = 1; return; }
    asked = 0;
    ui_load(here(), exp_at);
    told = ui_roll.number;
    told_t = 0;
}

static void star(void)
{
    if (!count) return;
    if (fos_fav_toggle(here()) < 0) ui_toast(T("Five films are starred. Take a star off first"));
    if (kind == K_STAR) film_list(kind, -1);
    d_all = 1;
}

/* ---- its sample photograph: the screen's colours are the picture's then, and change while it is black */

static void sample_go(int then_load) { if (s_state == S_SHOW) { s_state = S_OUT; s_load = then_load; } }

static void sample_key(int k)
{
    int d = k == FK_LEFT || k == FK_WHEEL_L || k == FK_DIAL_L ? -1 : k == FK_RIGHT || k == FK_WHEEL_R || k == FK_DIAL_R ? 1 : 0;
    if (s_state != S_SHOW) return;
    if (d) { at[kind] = (at[kind] + d + count) % count; s_state = S_WAIT; s_dirty = 1; return; }
    if (k == FK_SET) sample_go(1);
    if (k == FK_MENU || k == FK_PLAY || k == FK_HOME) sample_go(0);
}

static void sample_colours(int k)
{
    static const uint8_t black[1][3] = { { 0, 0, 0 } };
    fos_port_photo(s_have ? (const uint8_t (*)[3]) s_print.pal : black, s_have ? FOS_PRINT_COLOURS : 1, k);
}

static int sample_update(void)
{
    char path[64];
    if (s_dirty) return 1;
    switch (s_state)
    {
        case S_WAIT:                    /* black by now */
            if (s_have) fos_print_free(&s_print);
            sample_path(path, sizeof(path), here());
            s_have = fos_print_load(path, &s_print);
            if (s_have && s_print.film != here()) { fos_print_free(&s_print); s_have = 0; }     /* another set's */
            sample_colours(0);
            s_state = S_IN;
            s_dirty = 1;
            return 1;
        case S_IN:
            sample_colours(256);
            s_state = S_SHOW;
            ui_damage_all();
            return 1;
        case S_OUT:
            memset(cv->px, fos_ix(FC(RAMP_GRAY, 0)), FOS_W * FOS_H);
            fos_port_present(cv->px, FOS_W, 0, FOS_H);
            fos_port_palette();
            if (s_have) fos_print_free(&s_print);
            s_have = 0;
            s_state = S_OFF;
            d_all = 1;
            if (s_load) load();
            return 1;
    }
    return 0;
}

static void sample_draw(void)
{
    if (!s_dirty && !ui_clobbered) return;
    s_dirty = ui_clobbered = 0;
    ui_damage_all();
    ui_spots_over();
    if (s_state == S_WAIT) { memset(cv->px, s_have ? PX_BLACK : fos_ix(FC(RAMP_GRAY, 0)), FOS_W * FOS_H); return; }
    const struct lite_key k[] = { { FK_SET, T("Load film"), 1 }, { FK_MENU, T("Back"), 0 } };
    char b[32];
    if (s_have) memcpy(cv->px, s_print.px, FOS_W * FOS_H);
    else
    {
        memset(cv->px, PX_BLACK, FOS_W * FOS_H);
        ui_photo_text(&fos_font_lg, 360, 220, T("No sample"), 0, 1);
    }
    snprintf(b, sizeof(b), "ISO %d", fos_films[here()].box_iso);
    lite_photo_bar(fos_films[here()].name, b, k, 2);
}

/* ---- the page */

static void choose_released(int key)
{
    if (key != FK_DOWN) return;
    if (down_at > 0) to_kind((kind + 1) % KINDS);
    down_at = 0;
}

static void choose_key(int k)
{
    if (told) { if (k == FK_SET || k == FK_HOME || k == FK_MENU) ui_leave(); return; }
    if (s_state != S_OFF) { sample_key(k); return; }
    switch (k)
    {
        case FK_LEFT: case FK_WHEEL_L:  turn(-1); break;
        case FK_RIGHT: case FK_WHEEL_R: turn(1); break;
        case FK_UP: case FK_DIAL_L:     to_kind((kind + KINDS - 1) % KINDS); break;
        case FK_DIAL_R:                 to_kind((kind + 1) % KINDS); break;
        case FK_DOWN:                   /* held it is the star: it waits for the finger to go */
            if (!down_at) down_at = ui_now ? ui_now : 1;
            break;
        case FK_SET: load(); break;
        case FK_INFO:
            exp_at = (exp_at + 1) % FOS_NEXP;
            d_part = 1;
            break;
        case FK_PLAY:
            if (!has_samples || !count) break;
            ui_toast_off();
            fos_port_tiles(0, 0);
            s_state = S_WAIT;
            s_dirty = 1;
            break;
        case FK_MENU:
            if (asked) { asked = 0; d_all = 1; }
            else ui_go(SCR_HOME, HOME_FILM, GO_POP);
            break;
        case FK_HOME: ui_leave(); break;
    }
}

static void choose_spot(int id)
{
    if (told || s_state != S_OFF) return;
    if (SPOT_KIND(id) == SPOT_KIND_NO) to_kind(SPOT_AT(id));
    if (SPOT_KIND(id) == SPOT_FAV) star();
}

static int choose_finger(int what, const struct finger *f)
{
    int d = what == FG_DROP && f->across ? ui_swipe(f->x - f->x0, f->vx) : 0;
    if (told) return 0;
    if (s_state != S_OFF)
    {
        if (d) sample_key(d < 0 ? FK_RIGHT : FK_LEFT);
        else if (what == FG_DROP && !f->across && ui_swipe(f->y - f->y0, f->vy) > 0) sample_key(FK_MENU);
        return 0;
    }
    if (f->y0 < 62 || f->y0 >= FOOT_Y) return 0;
    if (what == FG_TAP && (f->x < 170 || f->x > FOS_W - 170)) turn(f->x < 170 ? -1 : 1);
    if (what == FG_DRAG && f->across && count) { dx = f->x - f->x0; dx_t = 0; d_part = 1; }
    if (what == FG_DROP)
    {
        if (d) turn(-d);
        else { dx = 0; d_part = 1; }
    }
    return 0;
}

static int choose_update(int dt)
{
    if (s_state != S_OFF) return sample_update();
    if (told)
    {
        /* by the time that was drawn, not the clock's: writing the roll to the card takes a while */
        d_part = 1;
        if ((told_t += dt < 60 ? dt : 60) >= TOLD_MS) ui_leave();
    }
    if (dx_t > 0 && (dx_t -= dt) <= 0) { dx = dx_t = 0; d_part = 1; }
    if (down_at > 0 && ui_now - down_at >= 400) { down_at = -1; star(); }
    if (d_all) ui_damage_all();
    else if (d_part) ui_damage(LB_Y, LB_Y + LB_ALL);
    return d_all || d_part || told || dx_t || down_at;
}

static void kinds(void)
{
    int w[KINDS], all = 0;
    for (int i = 0; i < KINDS; i++)
    {
        int tw = i == K_STAR ? 24 : fos_text_w(&fos_font_mdb, T(fos_group_names[i]), 48);
        w[i] = tw + 36 < 96 ? 96 : tw + 36;
        all += w[i];
    }
    for (int i = 0, x = (FOS_W - all) / 2; i < KINDS; x += w[i++])
    {
        int on = i == kind, cx = x + w[i] / 2, id = SPOT(SPOT_KIND_NO, i);
        fcol c = on ? C_ACCENT : SOFT;
        if (ui_pressed(id)) fos_fill(cv, x, 0, w[i], 62, PRESSED);
        if (i == K_STAR) ui_star(cx, 31, 11, c, 1);
        else fos_text_c(cv, &fos_font_mdb, cx, 38, T(fos_group_names[i]), c, OPAQUE, 48);
        if (on) fos_fill(cv, cx - 14, 48, 28, 3, C_ACCENT);
        ui_spot(x, 0, w[i], 62, id);
    }
}

static void choose_keys(void)
{
    struct lite_key k[4];
    int n = 0;
    if (count) k[n++] = (struct lite_key) { FK_SET, asked ? T("Yes, load") : T("Load film"), C_ACCENT };
    if (count && !asked) k[n++] = (struct lite_key) { FK_INFO, "EXP", C_TEXT };
    if (count && !asked && has_samples) k[n++] = (struct lite_key) { FK_PLAY, T("Sample"), C_TEXT };
    k[n++] = (struct lite_key) { FK_MENU, asked ? T("Cancel") : T("Back"), C_TEXT };
    lite_keys(k, n);
}

/* ---- a film goes in: its label moves aside, and the strip is pulled out of it over to the right as onto the
 * camera's spool, the narrow tongue first, until frame 1 is where the shutter is */

#define CAN_X   24
#define STRIP_Y (LB_Y + 22)
#define STRIP_H 136
#define FRAME_W 146
#define FRAME_1 260                     /* from the tongue's end to the first frame's */
#define PITCH   158

static void film_strip(int x0, int out, int ready)
{
    struct fos_canvas save = *cv;
    int end = x0 + out;                 /* the tongue's */
    fos_clip(cv, x0, STRIP_Y, FOS_W, STRIP_Y + STRIP_H);
    fos_fill(cv, x0, STRIP_Y, out - 110, STRIP_H, FC(RAMP_LEADER, 128));
    fos_rrect(cv, end - 130, STRIP_Y + 56, 130, STRIP_H - 56, 14, FC(RAMP_LEADER, 128), OPAQUE);
    for (int u = 14; u < out + 10; u += 26)
    {
        int x = end - u - 10;
        if (x >= FOS_W || x < x0 - 10) continue;
        if (u > 110) fos_fill(cv, x, STRIP_Y + 7, 10, 13, FC(RAMP_GRAY, 0));
        fos_fill(cv, x, STRIP_Y + STRIP_H - 20, 10, 13, FC(RAMP_GRAY, 0));
    }
    for (int i = 0; i < 4; i++)
    {
        int x = end - FRAME_1 - i * PITCH - FRAME_W, now = ready && !i;
        char b[12];
        if (x >= FOS_W || x + FRAME_W <= x0) continue;
        fos_fill(cv, x, STRIP_Y + 27, FRAME_W, STRIP_H - 54, now ? C_ACCENT : FC(RAMP_LEADER, 58));
        snprintf(b, sizeof(b), "%d", i + 1);
        fos_text_c(cv, &fos_font_b32, x + FRAME_W / 2, STRIP_Y + STRIP_H / 2 + 11, b, now ? INK : FC(RAMP_LEADER, 235), OPAQUE, 0);
    }
    *cv = save;
}

static void told_draw(void)
{
    char b[120];
    int ready = told_t >= WIND_MS;
    int x = LB_X - (int) ((LB_X - CAN_X) * ease_in_out(clampf(told_t / 350.0f, 0, 1)));
    int out = (int) (585 * ease_in_out(clampf((told_t - 250) / (WIND_MS - 250.0f), 0, 1)));
    ui_bg_restore(0, LB_Y, FOS_W, LB_ALL);
    if (out > 0) film_strip(x + LB_W, out, ready);
    label(here(), fos_exposure_choices[exp_at], ready ? told : 0, x, LB_Y);
    ui_damage(LB_Y, LB_Y + LB_ALL);
    if (!ready || told_said) return;
    told_said = 1;
    snprintf(b, sizeof(b), T("%s is in the camera"), fos_films[here()].name);
    fos_text_cfit(cv, &fos_font_lg, FOS_W / 2, LB_Y + LB_ALL + 62, b, C_TEXT, OPAQUE, 0, FOS_W - 40);
    ui_damage(LB_Y + LB_ALL, FOOT_Y);
}

/* all but the label: what of it stands beside the label is away while that is moved */
static void around_label(void)
{
    char b[120];
    ui_bg_restore(0, 62, FOS_W, FOOT_Y - 62);
    if (!count || !calm_drawn) return;
    const struct fos_film *f = &fos_films[here()];
    snprintf(b, sizeof(b), "%d/%d", at[kind] + 1, count);
    fos_text(cv, &fos_font_md, 26, 88, b, SOFT, OPAQUE, 0);
    if (ui_roll.loaded && here() == ui_roll.film) fos_text_fit(cv, &fos_font_md, 82, 88, T("In the camera"), C_ACCENT, OPAQUE, 0, 230);
    int favs[FOS_NFAV], fav = 0;
    for (int i = fos_fav_list(favs); i-- > 0; ) fav |= favs[i] == here();
    ui_star(680, 80, 14, fav ? C_ACCENT : DIM, fav);
    ui_spot(634, 56, 86, 78, SPOT(SPOT_FAV, 0));
    if (asked) snprintf(b, sizeof(b), T("%s goes to the darkroom first"), fos_films[ui_roll.film].name);
    else snprintf(b, sizeof(b), "%s", T(f->desc));
    fos_text_cfit(cv, &fos_font_md, FOS_W / 2, LB_Y + LB_ALL + 42, b, asked ? C_ACCENT : SOFT, OPAQUE, 0, FOS_W - 40);
}

static void choose_draw(void)
{
    if (s_state != S_OFF) { sample_draw(); return; }
    int calm = dx > -60 && dx < 60, all = page_wanted();
    if (told)
    {
        if (all) told_said = 0;
        if (all || d_part) told_draw();
        d_part = 0;
        return;
    }
    if (all) { kinds(); choose_keys(); }
    if (!all && !d_part) return;
    if (all || calm != calm_drawn || calm)
    {
        /* another film has another number and another note */
        calm_drawn = calm;
        around_label();
        ui_damage(62, FOOT_Y);
    }
    d_part = 0;
    if (!count)
    {
        fos_rrect_line(cv, 215, LB_Y, 290, LB_ALL, 1, 2, LINE, OPAQUE);
        fos_text_cfit(cv, &fos_font_md, 360, LB_Y + 84, T("No starred films"), SOFT, OPAQUE, 0, 270);
        fos_text_cfit(cv, &fos_font_md, 360, LB_Y + 112, T("Hold down on a film to star it"), SOFT, OPAQUE, 0, 280);
        fos_port_tiles(0, 0);
        return;
    }
    ui_bg_restore(0, LB_Y, FOS_W, LB_ALL);
    if (count > 1)
    {
        ui_chevron(30, LB_Y + LB_ALL / 2, 2, 18, DIM, OPAQUE);
        ui_chevron(FOS_W - 30, LB_Y + LB_ALL / 2, 0, 18, DIM, OPAQUE);
    }
    label(here(), fos_exposure_choices[exp_at], 0, LB_X + dx, LB_Y);
    ui_damage(LB_Y, LB_Y + LB_ALL);
}

/* ---------------------------------------------------------------- the roll in the camera, beside home and its own page */

#define OWN_X 24
#define OWN_Y 92
static int finished(void) { return ui_roll.loaded && ui_roll.shot >= ui_roll.exposures; }

static void own_roll(void)
{
    char b[16];
    if (!ui_roll.loaded)
    {
        fos_rrect_line(cv, OWN_X, OWN_Y, LB_W, LB_ALL, 1, 2, LINE, OPAQUE);
        fos_text_cfit(cv, &fos_font_md, OWN_X + LB_W / 2, OWN_Y + LB_ALL / 2 + 7, T("No film"), SOFT, OPAQUE, 0, LB_W - 20);
        return;
    }
    label(ui_roll.film, ui_roll.exposures, 0, OWN_X, OWN_Y);
    snprintf(b, sizeof(b), "%d", ui_roll.shot);
    int x = OWN_X + fos_text(cv, &fos_font_xl, OWN_X, 362, b, C_TEXT, OPAQUE, 0);
    snprintf(b, sizeof(b), " / %d", ui_roll.exposures);
    fos_text(cv, &fos_font_lg, x + 2, 362, b, SOFT, OPAQUE, 0);
    fos_fill(cv, OWN_X, 384, LB_W, 6, LINE);
    fos_fill(cv, OWN_X, 384, ui_roll.exposures ? fos_clamp(ui_roll.shot, 0, ui_roll.exposures) * LB_W / ui_roll.exposures : 0, 6, C_ACCENT);
}

/* ---------------------------------------------------------------- home */

enum { DO_ROLL, DO_END, DO_FILM, DO_DARK, DO_SETTINGS };
static int8_t rows[4];
static int nrows, row;
static char dark_note[64];
#define ROW_X 290
#define ROW_H 80
#define ROWS_Y 72

static void lite_home_enter(int arg)
{
    int waiting, prints;
    fos_port_roll(&ui_roll);
    nrows = 0;
    if (ui_roll.loaded) rows[nrows++] = finished() ? DO_END : DO_ROLL;
    rows[nrows++] = DO_FILM;
    rows[nrows++] = DO_DARK;
    rows[nrows++] = DO_SETTINGS;
    row = 0;
    for (int i = 0; i < nrows; i++)
        if ((arg == HOME_FILM && rows[i] == DO_FILM) || (arg == HOME_DARK && rows[i] == DO_DARK) || (arg == HOME_SETTINGS && rows[i] == DO_SETTINGS)) row = i;
    dk_count(&waiting, &prints);
    if (waiting) snprintf(dark_note, sizeof(dark_note), T(waiting > 1 ? "%d rolls to develop" : "%d roll to develop"), waiting);
    else snprintf(dark_note, sizeof(dark_note), prints ? T(prints > 1 ? "Prints of %d rolls" : "Prints of %d roll") : T("Develop your rolls"), prints);
    d_all = 1;
}

static void home_do(int what)
{
    switch (what)
    {
        case DO_ROLL:     ui_go(SCR_ROLL, 0, GO_PUSH); break;
        case DO_END:      ui_go(SCR_ROLL, 1, GO_PUSH); break;
        case DO_FILM:     ui_go(SCR_SHELF, 1, GO_PUSH); break;
        case DO_DARK:     ui_go(SCR_DARK, 0, GO_PUSH); break;
        case DO_SETTINGS: ui_go(SCR_PAGE, 0, GO_PUSH); break;
    }
}

static void lite_home_key(int k)
{
    switch (k)
    {
        case FK_UP: case FK_WHEEL_L:   row = (row + nrows - 1) % nrows; d_all = 1; break;
        case FK_DOWN: case FK_WHEEL_R: row = (row + 1) % nrows; d_all = 1; break;
        case FK_SET: case FK_RIGHT:    home_do(rows[row]); break;
        case FK_LEFT: if (ui_roll.loaded) home_do(rows[0]); break;
        case FK_INFO: home_do(DO_SETTINGS); break;
        case FK_PLAY: ui_go(SCR_PRINTS, 0, GO_PUSH); break;
        case FK_MENU: case FK_HOME: ui_leave(); break;
    }
}

static void lite_home_spot(int id)
{
    if (SPOT_KIND(id) != SPOT_LINE || SPOT_AT(id) >= nrows) return;
    row = SPOT_AT(id);
    home_do(rows[row]);
}

static int page_update_plain(int dt)
{
    (void) dt;
    if (d_all) ui_damage_all();
    return d_all;
}

static void lite_home_draw(void)
{
    static const struct fos_font *const f[] = { &fos_font_b32, &fos_font_lg, &fos_font_s23, 0 };
    if (!page_wanted()) return;
    top(T("Home"));
    own_roll();
    ui_spot(0, 62, ROW_X - 14, FOOT_Y - 62, SPOT(SPOT_LINE, 0));
    for (int i = 0; i < nrows; i++)
    {
        int y = ROWS_Y + i * ROW_H, id = SPOT(SPOT_LINE, i);
        char t[96];
        const char *title = t, *sub = "";
        switch (rows[i])
        {
            case DO_ROLL:
                snprintf(t, sizeof(t), T("%s, %d of %d"), fos_films[ui_roll.film].name, ui_roll.shot, ui_roll.exposures);
                sub = T("The last frames, finish the roll");
                break;
            case DO_END:
                snprintf(t, sizeof(t), ui_realistic() ? T("Rewind roll %03d") : T("Develop roll %03d"), ui_roll.number);
                sub = T("All frames are shot");
                break;
            case DO_FILM:
                title = !ui_roll.loaded ? T("Load film") : finished() ? T("Load a new film") : T("Change film");
                sub = !ui_roll.loaded ? T("Choose a film") : finished() ? T("This roll waits in the darkroom") :
                      !ui_roll.shot ? T("No frame yet") : ui_realistic() ? T("Rewinds this roll first") : T("Finishes this roll first");
                break;
            case DO_DARK: title = T("Darkroom"); sub = dark_note; break;
            case DO_SETTINGS: title = T("Settings"); sub = T("Look, viewfinder, prints"); break;
        }
        row_ground(ROW_X, y + 2, FOS_W - 12 - ROW_X, ROW_H - 4, i == row, id);
        ui_text_in(f, ROW_X + 24, y + FOS_BIG(38, 35), title, on(C_TEXT), OPAQUE, FOS_W - ROW_X - 52);
        fos_text_fit(cv, &fos_font_md, ROW_X + 24, y + FOS_BIG(63, 66), sub, on(SOFT), OPAQUE, 0, FOS_W - ROW_X - 52);
        ui_spot(ROW_X - 14, y, FOS_W - ROW_X + 14, ROW_H, id);
    }
    lit = 0;
    const struct lite_key k[] = { { FK_SET, T("Open"), C_ACCENT }, { FK_INFO, T("Settings"), C_TEXT }, { FK_PLAY, T("Prints"), C_TEXT }, { FK_MENU, T("Camera"), C_TEXT } };
    lite_keys(k, 4);
}

/* ---------------------------------------------------------------- the roll */

#define INFO_X 300
#define INFO_W (FOS_W - INFO_X - 24)
static int asking;

static void lite_roll_enter(int arg)
{
    fos_port_roll(&ui_roll);
    asking = arg == 1 && ui_roll.loaded;
    d_all = 1;
}

static void roll_end(int develop)
{
    int number = ui_roll.number;
    fos_port_action(FA_REWIND, 0, 0);
    fos_port_roll(&ui_roll);
    if (!develop) { ui_go(SCR_SHELF, 1, GO_PUSH); return; }
    dark_queue_clear();
    dark_queue_add(number);
    ui_go(SCR_DEVELOP, 0, GO_PUSH);
}

static void lite_roll_key(int k)
{
    d_all = 1;
    if (k == FK_HOME || k == FK_PLAY) { ui_leave(); return; }
    if (asking)
    {
        if (k == FK_MENU) asking = 0;
        else if ((k == FK_SET && ui_roll.shot) || k == FK_INFO) roll_end(k == FK_SET);
        return;
    }
    if (k == FK_MENU || k == FK_LEFT) ui_go(SCR_HOME, HOME_MAIN, GO_POP);
    else if (k == FK_SET && !ui_roll.loaded) ui_go(SCR_SHELF, 1, GO_PUSH);
    else if (k == FK_SET) asking = 1;
}

static void lite_roll_draw(void)
{
    static const struct fos_font *const f[] = { &fos_font_b32, &fos_font_lg, &fos_font_s23, 0 };
    char b[96];
    if (!page_wanted()) return;
    top(T("Roll"));
    own_roll();
    struct lite_key k[3];
    int n = 0, left = ui_roll.exposures - ui_roll.shot;
    if (!ui_roll.loaded)
    {
        ui_text_wrap(&fos_font_lg, INFO_X, 126, 32, INFO_W, 3, T("Load a roll to start shooting"), C_TEXT);
        k[n++] = (struct lite_key) { FK_SET, T("Load film"), C_ACCENT };
        k[n++] = (struct lite_key) { FK_MENU, T("Back"), C_TEXT };
        lite_keys(k, n);
        return;
    }
    const struct fos_film *film = &fos_films[ui_roll.film];
    ui_text_in(f, INFO_X, 118, film->name, C_TEXT, OPAQUE, INFO_W);
    snprintf(b, sizeof(b), T("Roll %d, %s"), ui_roll.number, film->process);
    fos_text_fit(cv, &fos_font_md, INFO_X, 148, b, SOFT, OPAQUE, 0, INFO_W);
    if (asking)
    {
        ui_text_in(f, INFO_X, 218, left > 0 ? ui_realistic() ? T("Rewind this roll?") : T("Finish this roll?") : T("All frames are shot"), C_ACCENT, OPAQUE, INFO_W);
        if (!ui_roll.shot) snprintf(b, sizeof(b), "%s", T("No frame yet"));
        else if (left > 0) snprintf(b, sizeof(b), T(left > 1 ? "%d frames stay unexposed." : "%d frame stays unexposed."), left);
        else snprintf(b, sizeof(b), "%s", T("Develop it now, or load a new roll first."));
        ui_text_wrap(&fos_font_md, INFO_X, 252, 27, INFO_W, 2, b, C_TEXT);
        if (ui_roll.shot) k[n++] = (struct lite_key) { FK_SET, T("Develop now"), C_ACCENT };
        k[n++] = (struct lite_key) { FK_INFO, T("New roll"), C_TEXT };
        k[n++] = (struct lite_key) { FK_MENU, left > 0 ? T("Cancel") : T("Not now"), C_TEXT };
        lite_keys(k, n);
        return;
    }
    int m = ui_roll.nrecent < 4 ? ui_roll.nrecent : 4, y = 204;
    fos_text(cv, &fos_font_md, INFO_X, y, m ? T("Last frames") : T("No frame yet"), SOFT, OPAQUE, 0);
    fos_fill(cv, INFO_X, y + 12, INFO_W, 1, LINE);
    for (int i = 0; i < m; i++)
    {
        y += i ? 38 : 48;
        snprintf(b, sizeof(b), "%d", ui_roll.recent[i].no);
        fos_text(cv, &FOS_BIG(fos_font_s23, fos_font_lg), INFO_X, y, b, C_TEXT, OPAQUE, 0);
        fos_text(cv, &fos_font_md, INFO_X + 74, y, ui_roll.recent[i].time, C_TEXT, OPAQUE, 0);
        snprintf(b, sizeof(b), "f/%s", ui_roll.recent[i].fstop);
        fos_text(cv, &fos_font_md, INFO_X + 180, y, b, SOFT, OPAQUE, 0);
    }
    k[n++] = (struct lite_key) { FK_SET, ui_realistic() ? T("Rewind roll") : T("Finish roll"), C_ACCENT };
    k[n++] = (struct lite_key) { FK_MENU, T("Back"), C_TEXT };
    lite_keys(k, n);
}

/* ---------------------------------------------------------------- the darkroom */

#define ROLLS FOS_MAX_ROLLS
static uint8_t rolls[ROLLS], marks[ROLLS];      /* the list's; marks by the darkroom's own numbers (dk_*) */
static int waiting;
static int armed, armed_t;              /* a key that asks to be pressed once more */
#define ARMED_MS 3000

enum { R_NONE, R_DEVELOP, R_MARK, R_LOST, R_PRINTS };

static int roll_here(void) { return rolls[li.sel]; }

/* what SET does to the roll chosen */
static int roll_can(void)
{
    if (!li.n) return R_NONE;
    int i = roll_here();
    if (!dk_waiting(i)) return R_PRINTS;
    if (!dk_prints(i) && !dk_raws(i)) return R_LOST;
    return waiting == 1 ? R_DEVELOP : R_MARK;
}

static int marked(int *frames)
{
    int n = 0;
    *frames = 0;
    for (int k = 0; k < li.n; k++)
        if (marks[rolls[k]]) { n++; *frames += dk_due(rolls[k]); }
    return n;
}

static void lite_dark_enter(int arg)
{
    int n = dk_scan(), m = 0, sel = 0;
    waiting = armed = 0;
    memset(marks, 0, sizeof(marks));
    for (int i = 0; i < n && m < ROLLS; i++)
    {
        if (!dk_waiting(i) && !dk_prints(i)) continue;
        if (arg && dk_roll(i)->number == arg) sel = m;
        if (dk_waiting(i) && !waiting++) marks[i] = 1;          /* the newest is to be developed as it is */
        rolls[m++] = i;
    }
    list_open(m, 88, 78, sel);
    d_all = 1;
}

static int twice(int key)
{
    int two = armed == key;
    armed = two ? 0 : key;
    armed_t = 0;
    d_all = 1;
    return two;
}

static void lite_dark_key(int k)
{
    int frames, n = marked(&frames), can = roll_can();
    if (armed && k != armed) { armed = 0; d_all = 1; if (k == FK_MENU) return; }
    switch (k)
    {
        case FK_UP: case FK_WHEEL_L:   list_move(-1); d_all = 1; break;
        case FK_DOWN: case FK_WHEEL_R: list_move(1); d_all = 1; break;
        case FK_SET:
            if (can == R_NONE) ui_go(SCR_HOME, HOME_DARK, GO_POP);
            if (can == R_DEVELOP) dk_develop(roll_here());
            if (can == R_MARK) { marks[roll_here()] ^= 1; d_all = 1; }
            if (can == R_PRINTS) ui_go(SCR_PRINTS, dk_roll(roll_here())->number, GO_PUSH);
            if (can == R_LOST && twice(FK_SET)) { dk_clear(roll_here(), 1); lite_dark_enter(0); }
            break;
        case FK_INFO:
            if (can == R_PRINTS && dk_again(roll_here())) { if (twice(FK_INFO)) dk_develop(roll_here()); }
            else if (can == R_MARK && n) dk_develop_these(marks);
            break;
        case FK_PLAY: ui_go(SCR_PRINTS, 0, GO_PUSH); break;
        case FK_MENU: case FK_LEFT: ui_go(SCR_HOME, HOME_DARK, GO_POP); break;
        case FK_HOME: ui_leave(); break;
    }
}

/* a roll touched is the one chosen, and touched again what SET is; its box is a touch of its own */
static void lite_dark_spot(int id)
{
    int i = SPOT_AT(id), same = i == li.sel;
    if (i >= li.n) return;
    li.sel = i;
    armed = 0;
    list_show(1);
    d_all = 1;
    int can = roll_can();
    if (can == R_MARK || (same && can == R_PRINTS)) lite_dark_key(FK_SET);
}

static int lite_dark_update(int dt)
{
    if (armed && (armed_t += dt) >= ARMED_MS) { armed = 0; d_all = 1; }
    int moves = list_step(dt);
    if (d_all) ui_damage_all();
    else if (d_part) ui_damage(li.y, FOOT_Y);
    return d_all || d_part || moves || armed;
}

static void roll_row(int k, int y)
{
    char b[96];
    int i = rolls[k], wait = dk_waiting(i), x = wait && waiting > 1 ? 92 : 48;
    const struct fos_lab_roll *r = dk_roll(i);
    if (wait && waiting > 1) box(y, 1, marks[i]);
    if (wait) snprintf(b, sizeof(b), T(dk_due(i) == 1 ? "%d frame" : "%d frames"), dk_due(i));
    else snprintf(b, sizeof(b), T(r->developed == 1 ? "%d print" : "%d prints"), r->developed);
    int w = fos_text_r(cv, &FOS_BIG(fos_font_s23, fos_font_lg), FOS_W - 28, y + 47, b, on(wait ? C_TEXT : SOFT), OPAQUE, 0);
    fos_text_fit(cv, &FOS_BIG(fos_font_lg, fos_font_b32), x, y + FOS_BIG(35, 34), dk_name(i), on(C_TEXT), OPAQUE, 0, FOS_W - 48 - w - x);
    if (r->in_camera) snprintf(b, sizeof(b), T("Roll %d, in the camera"), r->number);
    else snprintf(b, sizeof(b), T("Roll %d, %s"), r->number, dk_date(i));
    fos_text_fit(cv, &fos_font_md, x, y + FOS_BIG(62, 65), b, on(SOFT), OPAQUE, 0, FOS_W - 48 - w - x);
}

static void lite_dark_draw(void)
{
    char b[96], e[48];
    struct lite_key k[3];
    int all = page_wanted(), can = roll_can(), frames, n = marked(&frames), m = 0;
    if (all)
    {
        top(T("Darkroom"));
        if (!li.n)
        {
            fos_text_cfit(cv, &fos_font_b32, 360, 210, T("No rolls yet"), C_TEXT, OPAQUE, 0, FOS_W - 80);
            fos_text_cfit(cv, &fos_font_md, 360, 246, T("Shoot a roll and it waits here to be developed."), SOFT, OPAQUE, 0, FOS_W - 60);
            k[m++] = (struct lite_key) { FK_SET, T("Back"), C_ACCENT };
            lite_keys(k, m);
            return;
        }
        const char *note = b;
        fcol c = SOFT;
        if (armed == FK_SET) { note = T("Its RAW files are not on the card"); c = C_ACCENT; }
        else if (armed) { note = T("New prints replace these"); c = C_ACCENT; }
        else if (n && dk_worry()) { note = dk_worry(); c = C_ACCENT; }
        else if (n)
        {
            dk_time(e, sizeof(e), frames);
            snprintf(b, sizeof(b), T(frames > 1 ? "%d frames, %s" : "%d frame, %s"), frames, e);
        }
        else if (waiting) snprintf(b, sizeof(b), T(waiting > 1 ? "%d rolls to develop" : "%d roll to develop"), waiting);
        else note = T("All developed");
        fos_text_fit(cv, &fos_font_md, 24, 74, note, c, OPAQUE, 0, FOS_W - 48);
        if (can == R_DEVELOP) k[m++] = (struct lite_key) { FK_SET, T("Develop"), C_ACCENT };
        if (can == R_LOST) k[m++] = (struct lite_key) { FK_SET, armed ? T("Remove?") : T("Remove roll"), armed ? C_WARN : C_ACCENT };
        if (can == R_PRINTS) k[m++] = (struct lite_key) { FK_SET, T("Prints"), C_ACCENT };
        if (can == R_PRINTS && dk_again(roll_here())) k[m++] = (struct lite_key) { FK_INFO, armed ? T("Press again") : T("Develop again"), armed ? C_ACCENT : C_TEXT };
        if (can == R_MARK)
        {
            /* the amber one is what comes next: to choose a roll, or to develop those chosen */
            k[m++] = (struct lite_key) { FK_SET, marks[roll_here()] ? T("Unmark") : T("Mark"), n ? C_TEXT : C_ACCENT };
            if (n)
            {
                snprintf(e, sizeof(e), T(n > 1 ? "Develop %d rolls" : "Develop %d roll"), n);
                k[m++] = (struct lite_key) { FK_INFO, e, C_ACCENT };
            }
        }
        k[m++] = (struct lite_key) { FK_MENU, T("Back"), C_TEXT };
        lite_keys(k, m);
    }
    if (all || d_part) list_draw(roll_row);
    d_part = 0;
}

/* ---------------------------------------------------------------- the settings */

static int set_at, opened;              /* the setting chosen; its own page is open */

static void sets_open(void)
{
    opened = 0;
    list_open(st_count(), 58, 68, set_at);
    d_all = 1;
}

static void options_open(void)
{
    int n = st_options(set_at);
    opened = 1;
    list_open(n, 58, n && st_note(set_at, 0) ? 84 : 68, n ? st_at(set_at) : 0);
    d_all = 1;
}

static void lite_page_enter(int arg)
{
    (void) arg;
    if (ui_from() == SCR_HOME) set_at = 0;
    sets_open();
}

static void option_pick(int i)
{
    st_pick(set_at, i);
    if (ui_look() != LOOK_LITE) ui_go(SCR_PAGE, 0, GO_POP);     /* the other look's settings */
    else sets_open();
}

static void set_do(void)
{
    int n = st_options(set_at);
    d_all = 1;
    if (n == 2 && !st_note(set_at, 0)) { st_pick(set_at, !st_at(set_at)); sets_open(); }
    else if (!n && st_action(set_at)) st_do(set_at);
    else options_open();
}

static void lite_page_key(int k)
{
    switch (k)
    {
        case FK_UP: case FK_WHEEL_L:   if (li.n) list_move(-1); d_all = 1; break;
        case FK_DOWN: case FK_WHEEL_R: if (li.n) list_move(1); d_all = 1; break;
        case FK_SET: case FK_RIGHT:
            if (opened && li.n) option_pick(li.sel);
            else if (opened) sets_open();
            else set_do();
            break;
        case FK_MENU: case FK_LEFT:
            if (opened) sets_open();
            else ui_go(SCR_HOME, HOME_SETTINGS, GO_POP);
            break;
        case FK_HOME: case FK_PLAY: ui_leave(); break;
    }
    if (!opened) set_at = li.sel;
}

static void lite_page_spot(int id)
{
    if (SPOT_KIND(id) != SPOT_LINE || SPOT_AT(id) >= li.n) return;
    li.sel = SPOT_AT(id);
    if (opened) { option_pick(li.sel); return; }
    set_at = li.sel;
    set_do();
}

static int lite_page_update(int dt)
{
    int moves = list_step(dt);
    if (d_all) ui_damage_all();
    else if (d_part) ui_damage(li.y, FOOT_Y);
    return d_all || d_part || moves;
}

static void set_row(int i, int y)
{
    char b[96];
    int n = st_options(i), w = 0;
    if (n) w = fos_text_r(cv, &FOS_BIG(fos_font_s23, fos_font_lg), FOS_W - 28, y + 42, st_option(i, st_at(i), b, sizeof(b)), on(SOFT), OPAQUE, 0);
    else if (!st_action(i))
    {
        ui_chevron(FOS_W - 36, y + li.h / 2, 0, 9, on(SOFT), OPAQUE);
        w = 34 + fos_text_r(cv, &FOS_BIG(fos_font_s23, fos_font_lg), FOS_W - 62, y + 42, st_value(i, b, sizeof(b)), on(SOFT), OPAQUE, 0);
    }
    fos_text_fit(cv, &FOS_BIG(fos_font_lg, fos_font_b32), 48, y + 43, st_label(i), on(C_TEXT), OPAQUE, 0, FOS_W - 96 - w);
}

static void option_row(int i, int y)
{
    char b[96];
    const char *note = st_note(set_at, i), *s = st_option(set_at, i, b, sizeof(b));
    int now = i == st_at(set_at), w = 0;
    box(y, 0, now);
    if (!i && ui_look_at(0) && !strcmp(s, T(ui_look_name(ui_look_at(0)))))
        w = fos_text_r(cv, &fos_font_md, FOS_W - 28, y + li.h / 2 + 7, T("Default"), on(SOFT), OPAQUE, 0) + 20;
    fos_text_fit(cv, &fos_font_lg, 92, y + (note ? 37 : 43), s, on(now ? C_ACCENT : C_TEXT), OPAQUE, 0, FOS_W - 130 - w);
    if (note) fos_text_fit(cv, &fos_font_md, 92, y + 65, note, on(SOFT), OPAQUE, 0, FOS_W - 130 - w);
}

static void lite_page_draw(void)
{
    int all = page_wanted();
    if (all)
    {
        struct lite_key k[2];
        int m = 0;
        top(opened ? st_label(set_at) : T("Settings"));
        if (opened && !li.n)
        {
            int y = 92 + st_codes(set_at, 48, 72, FOS_W - 96);
            ui_text_wrap(&fos_font_md, 48, y, 28, FOS_W - 96, (FOOT_Y - y) / 28, st_help(set_at), C_TEXT);
        }
        if (!opened || li.n)
            k[m++] = (struct lite_key) { FK_SET, opened ? T("Use this") : st_options(set_at) ? T("Change") : T("Open"), C_ACCENT };
        k[m++] = (struct lite_key) { FK_MENU, T("Back"), C_TEXT };
        lite_keys(k, m);
    }
    if (li.n && (all || d_part)) list_draw(opened ? option_row : set_row);
    d_part = 0;
}

/* ---------------------------------------------------------------- */

const struct fos_page fos_lite_pages[SCR_DIAL] =
{
    [SCR_SHELF]   = { choose_enter, choose_leave, choose_key, choose_update, choose_draw, choose_spot, choose_finger, choose_released },
    [SCR_HOME]    = { lite_home_enter, label_free, lite_home_key, page_update_plain, lite_home_draw, lite_home_spot, 0, 0 },
    [SCR_PAGE]    = { lite_page_enter, 0, lite_page_key, lite_page_update, lite_page_draw, lite_page_spot, list_finger, 0 },
    [SCR_ROLL]    = { lite_roll_enter, label_free, lite_roll_key, page_update_plain, lite_roll_draw, 0, 0, 0 },
    [SCR_DARK]    = { lite_dark_enter, 0, lite_dark_key, lite_dark_update, lite_dark_draw, lite_dark_spot, list_finger, 0 },
    [SCR_DEVELOP] = { develop_enter, develop_leave, develop_key, develop_update, develop_draw, 0, develop_finger, 0 },
    [SCR_PRINTS]  = { prints_enter, prints_leave, prints_key, prints_update, prints_draw, prints_spot, prints_finger, 0 },
};
