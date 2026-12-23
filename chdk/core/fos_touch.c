/* fos_touch: the buttons, marks and pictures both looks of M-Film on a PowerShot are made of (fos_touch.h) */

#include "fos_touch.h"
#include "fos_dev.h"
#include "fos_spr.h"
#include <string.h>

/* ---------------------------------------------------------------- buttons */

static const struct { fcol face, lit, ink, sub; } kinds[] =
{
    [BTN_AMBER] = { FC(RAMP_AMBER, 186), FC(RAMP_AMBER, 214), FC(RAMP_GRAY, 12),  FC(RAMP_GRAY, 12) },
    [BTN_DARK]  = { FC(RAMP_GRAY, 30),   FC(RAMP_GRAY, 60),   FC(RAMP_GRAY, 240), FC(RAMP_GRAY, 184) },
    [BTN_PANEL] = { FC(RAMP_GRAY, 48),   FC(RAMP_GRAY, 78),   FC(RAMP_GRAY, 240), FC(RAMP_GRAY, 200) },
    [BTN_LIGHT] = { FC(RAMP_GRAY, 236),  FC(RAMP_GRAY, 252),  FC(RAMP_GRAY, 14),  FC(RAMP_GRAY, 40) },
    [BTN_RED]   = { FC(RAMP_RED, 128),   FC(RAMP_RED, 150),   FC(RAMP_GRAY, 255), FC(RAMP_GRAY, 240) },
    [BTN_LAMP]  = { FC(RAMP_ORANGE, 200), FC(RAMP_ORANGE, 220), FC(RAMP_RED, 12), FC(RAMP_RED, 12) },
    [BTN_ROOM]  = { FC(RAMP_RED, 62),    FC(RAMP_RED, 92),    FC(RAMP_RED, 226),  FC(RAMP_RED, 200) },
};

fcol ui_button_ink(int kind) { return kinds[kind].ink; }

/* the key pressed last: a button that has it is lit for LIT_MS */
#define LIT_MS 140
static int press_key, press_at, press_lit;
static unsigned shown;                                  /* the keys there are buttons for on this screen */
#define KEY_BIT(key) (1u << ((key) == KEY_STAR ? 31 : (key)))

void ui_press(int key)
{
    if (!key) { shown = 0; press_lit = 0; }
    press_key = key && shown & KEY_BIT(key) ? key : 0;
    press_at = ui_now;
    if (press_key) press_lit = -1;
}

int ui_pressed(int key)
{
    return key && key == press_key && ui_now - press_at < LIT_MS;
}

int ui_press_change(void)
{
    int lit = press_key && ui_now - press_at < LIT_MS;
    if (lit == press_lit) return 0;
    press_lit = lit;
    if (!lit) press_key = 0;
    return 1;
}

static const char *key_word(int key)
{
    switch (key)
    {
        case FK_SET:   return "SET";
        case FK_INFO:  return FOS_KEY_INFO;
        case FK_MENU:  return "MENU";
        case FK_PLAY:  return "PLAY";
        case FK_HOME:  return FOS_KEY_TRASH;
        case KEY_STAR: return T("HOLD");
    }
    return "";
}

static int is_arrow(int key) { return key >= FK_LEFT && key <= FK_DOWN; }

#define KEY_H 28
int ui_key_w(int key)
{
    if (!key) return 0;
    if (is_arrow(key)) return KEY_H + 4;
    return fos_text_w(&fos_font_md, key_word(key), 0) + 16 + (key == KEY_STAR ? 18 : 0);
}

int ui_key(int x, int cy, int key, fcol c)
{
    int w = ui_key_w(key);
    if (!key) return 0;
    fos_rrect_line(cv, x, cy - KEY_H / 2, w, KEY_H, 7, 2, c, 150);
    static const uint8_t dirs[] = { [FK_LEFT] = 2, [FK_RIGHT] = 0, [FK_UP] = 3, [FK_DOWN] = 1 };
    if (is_arrow(key)) fos_tri(cv, x + w / 2, cy, 9, dirs[key], c, OPAQUE);
    else fos_text(cv, &fos_font_md, x + 8, cy + 7, key_word(key), c, OPAQUE, 0);
    if (key == KEY_STAR) fos_tri(cv, x + w - 17, cy, 8, 1, c, OPAQUE);
    return w;
}

void ui_button_face(int x, int y, int w, int h, int r, int kind, int key)
{
    fcol c = ui_pressed(key) ? kinds[kind].lit : kinds[kind].face;
    if (key) shown |= KEY_BIT(key);
    if (r) fos_rrect(cv, x, y, w, h, r, c, OPAQUE);
    else fos_fill(cv, x, y, w, h, c);
}

/* small: a narrow one has its key under its label */
static void button(int x, int y, int w, int h, int r, int kind, const char *label, const char *sub, int key, int small)
{
    fcol ink = kinds[kind].ink;
    ui_button_face(x, y, w, h, r, kind, key);
    int pad = small ? 14 : 22, kw = ui_key_w(key);
    if (small)
    {
        /* its label, and the key where another button has its second line */
        const struct fos_font *const f[] = { &fos_font_s23, &fos_font_mdb, &fos_font_sm, 0 };
        if (!kw && !sub)
        {
            int lw = fos_text_w(&fos_font_s23, label, 0);
            ui_text_in(f, lw < w - 2 * pad ? x + (w - lw) / 2 : x + pad, y + h / 2 + 8, label, ink, OPAQUE, w - 2 * pad);
            return;
        }
        ui_text_in(f, x + pad, y + h / 2 - 6, label, ink, OPAQUE, w - 2 * pad + 6);
        if (sub) fos_text_fit(cv, &fos_font_mdb, x + pad, y + h / 2 + 22, sub, kinds[kind].sub, OPAQUE, 0, w - pad - 4);
        else ui_key(x + pad, y + h / 2 + 20, key, ink);
        return;
    }
    int room = w - 2 * pad - (kw ? kw + 12 : 0);
    const struct fos_font *const f[] = { &fos_font_b32, &fos_font_lg, &fos_font_s23, 0 };
    if (kw) ui_key(x + w - pad - kw, sub ? y + h / 2 - 12 : y + h / 2, key, ink);
    ui_text_in(f, x + pad, sub ? y + h / 2 - 2 : y + h / 2 + 11, label, ink, OPAQUE, room);
    if (sub) fos_text_fit(cv, &fos_font_mdb, x + pad, y + h / 2 + 26, sub, kinds[kind].sub, OPAQUE, 0, w - 2 * pad);
}

/* its label, and its key beside it, don't fit w */
static int narrow(int w, const char *label, int key)
{
    return ui_key_w(key) + fos_text_w(&fos_font_s23, label, 0) + 56 > w;
}

void ui_button(int x, int y, int w, int h, int r, int kind, const char *label, const char *sub, int key)
{
    button(x, y, w, h, r, kind, label, sub, key, w < 180 || (!sub && narrow(w, label, key)));
}

/* ---------------------------------------------------------------- text */

int ui_text_in(const struct fos_font *const *fonts, int x, int y, const char *s, fcol c, int alpha, int w)
{
    while (fonts[1] && fos_text_w(fonts[0], s, 0) > w) fonts++;
    return fos_text_fit(cv, fonts[0], x, y, s, c, alpha, 0, w);
}

void ui_text_cin(int cx, int y, const char *s, fcol c, int w)
{
    static const struct fos_font *const f[] = { &fos_font_lg, &fos_font_s23, &fos_font_mdb, 0 };
    int k = 0;
    while (f[k + 1] && fos_text_w(f[k], s, 0) > w) k++;
    fos_text_cfit(cv, f[k], cx, y, s, c, OPAQUE, 0, w);
}

int ui_text_wrap(const struct fos_font *f, int x, int y, int dy, int w, int n, const char *s, fcol c)
{
    char b[240];
    int lines = 0;
    while (*s && lines < n)
    {
        int len = (int) strlen(s), cut = len;
        if (len > (int) sizeof(b) - 1) len = cut = sizeof(b) - 1;
        if (lines < n - 1)
            for (;;)
            {
                fos_copy(b, sizeof(b), s, cut);
                if (fos_text_w(f, b, 0) <= w) break;
                int k = cut - 1;
                while (k > 0 && s[k] != ' ') k--;
                if (k <= 0) break;              /* one long word: cut short below */
                cut = k;
            }
        fos_copy(b, sizeof(b), s, cut);
        fos_text_fit(cv, f, x, y + lines * dy, b, c, OPAQUE, 0, w);
        lines++;
        s += cut;
        while (*s == ' ') s++;
    }
    return lines;
}

/* ---------------------------------------------------------------- marks */

void ui_chevron(int x, int cy, int dir, int size, fcol c, int alpha)
{
    int s = size * 256, X = x * 256, Y = cy * 256, w = 3 * 256;
    int dx = dir == 0 ? s / 2 : dir == 2 ? -s / 2 : 0, dy = dir == 1 ? s / 2 : dir == 3 ? -s / 2 : 0;
    if (dx)
    {
        fos_line(cv, X - dx, Y - s, X + dx, Y, w, c, alpha);
        fos_line(cv, X + dx, Y, X - dx, Y + s, w, c, alpha);
    }
    else
    {
        fos_line(cv, X - s, Y - dy, X, Y + dy, w, c, alpha);
        fos_line(cv, X, Y + dy, X + s, Y - dy, w, c, alpha);
    }
}

void ui_back(int x, int cy, fcol c) { ui_chevron(x, cy, 2, 12, c, OPAQUE); }

void ui_tick(int cx, int cy, int s, fcol c)
{
    int w = s * 256 / 4;
    fos_line(cv, (cx - s) * 256, cy * 256, (cx - s / 4) * 256, (cy + s * 3 / 4) * 256, w, c, OPAQUE);
    fos_line(cv, (cx - s / 4) * 256, (cy + s * 3 / 4) * 256, (cx + s) * 256, (cy - s * 3 / 4) * 256, w, c, OPAQUE);
}

void ui_star(int cx, int cy, int r, fcol c, int filled)
{
    int ox[5], oy[5], ix[5], iy[5], ri = r * 10 / 23;
    for (int k = 0; k < 5; k++)
    {
        int ao = 49152 + k * 13107, ai = ao + 6554;     /* 65536 a turn; 49152 is straight up */
        ox[k] = cx * 256 + fos_cos(ao) * r / 16; oy[k] = cy * 256 + fos_sin(ao) * r / 16;
        ix[k] = cx * 256 + fos_cos(ai) * ri / 16; iy[k] = cy * 256 + fos_sin(ai) * ri / 16;
    }
    if (filled)
    {
        int pent[10];
        for (int k = 0; k < 5; k++) { pent[2 * k] = ix[k]; pent[2 * k + 1] = iy[k]; }
        fos_convex(cv, pent, 5, c, OPAQUE);
    }
    for (int k = 0; k < 5; k++)
    {
        int j = (k + 4) % 5;
        int tri[6] = { ix[j], iy[j], ox[k], oy[k], ix[k], iy[k] };
        if (filled) fos_convex(cv, tri, 3, c, OPAQUE);
        else
        {
            fos_line(cv, tri[0], tri[1], tri[2], tri[3], 2 * 256, c, OPAQUE);
            fos_line(cv, tri[2], tri[3], tri[4], tri[5], 2 * 256, c, OPAQUE);
        }
    }
}

void ui_clock(int y, fcol text)
{
    char b[16];
    int rx = FOS_W - 16;
    rx -= ui_battery(rx, y - 13);
    fos_port_clock(b, sizeof(b));
    fos_text_r(cv, &fos_font_mdb, rx, y, b, text, OPAQUE, 0);
}

void ui_camera(int cx, int cy, fcol c)
{
    fos_rrect_line(cv, cx - 13, cy - 8, 27, 19, 4, 2, c, OPAQUE);
    fos_fill(cv, cx - 5, cy - 11, 11, 4, c);
    fos_ring(cv, cx * 256 + 128, (cy + 1) * 256 + 128, 5 * 256, 2 * 256, c, OPAQUE);
}

void ui_brand(void)
{
    int px = 0, py = 0;
    for (int i = 0; i <= 6; i++)
    {
        int a = i * 65536 / 6 + 65536 / 12, x = 28 * 256 + fos_cos(a) * 9 / 16, y = 30 * 256 + fos_sin(a) * 9 / 16;
        if (i) fos_line(cv, px, py, x, y, 640, C_ACCENT, OPAQUE);
        px = x; py = y;
    }
    fos_text(cv, &fos_font_mdb, 48, 37, FOS_NAME, C_TEXT, OPAQUE, 32);
}

void ui_photo_ink(const struct fos_font *f, int cx, int y, const char *s, int px)
{
    uint8_t map[16];
    for (int i = 0; i < 16; i++) map[i] = i > 6 ? px : 0;
    fos_text_map(cv->px, cv->pitch, FOS_W, FOS_H, f, cx - fos_text_w(f, s, 0) / 2, y, s, map, 0);
}

void ui_top(const char *title)
{
    ui_back(28, 30, C_ACCENT);
    fos_text(cv, &fos_font_mdb, 52, 37, title, C_TEXT, OPAQUE, 32);
    ui_clock(37, C_TEXT);
}

/* ---------------------------------------------------------------- a question */

#define ASK_H 212
void ui_ask(float s, const char *title, const char *body, const char *yes, const char *alt, const char *no, int kind)
{
    if (s <= 0.002f) return;
    int y = FOS_H - (int) (ASK_H * ease_out(s));
    fos_scale_levels(cv, 0, 0, FOS_W, y + 18, (int) (256 - s * 150));
    fos_rrect(cv, 8, y, FOS_W - 16, ASK_H + 24, 18, FC(RAMP_GRAY, 26), OPAQUE);
    ui_text_in((const struct fos_font *const[]) { &fos_font_b32, &fos_font_lg, 0 }, 32, y + 42, title, C_TEXT, OPAQUE, FOS_W - 64);
    ui_text_wrap(&fos_font_md, 32, y + 72, 25, FOS_W - 64, 2, body, FC(RAMP_GRAY, 196));
    int n = alt ? 3 : 2, gap = 14, w = (FOS_W - 48 - gap * (n - 1)) / n, x = 24, by = y + ASK_H - 98;
    /* all of them alike */
    int small = narrow(w, yes, FK_SET) || narrow(w, no, FK_MENU) || (alt && narrow(w, alt, FK_INFO));
    button(x, by, w, 84, 12, kind, yes, 0, FK_SET, small);
    if (alt) button(x += w + gap, by, w, 84, 12, BTN_PANEL, alt, 0, FK_INFO, small);
    button(x + w + gap, by, w, 84, 12, BTN_PANEL, no, 0, FK_MENU, small);
}

/* ---------------------------------------------------------------- canisters */

#define CANS 12
static struct can { int film, exposures, scale, cx, floor; struct fos_spr *s; unsigned used; } kept[CANS];
static unsigned kept_clock;

void ui_can_sprites_free(void)
{
    for (int i = 0; i < CANS; i++) { fos_spr_free(kept[i].s); kept[i].s = 0; }
}

static struct can *can_find(int film, int exposures, int scale)
{
    for (int i = 0; i < CANS; i++)
        if (kept[i].s && kept[i].film == film && kept[i].exposures == exposures && kept[i].scale == scale) return &kept[i];
    return 0;
}

int ui_can_make(int film, int exposures, int cx, int floor, int scale)
{
    if (can_find(film, exposures, scale)) return 1;
    int t0 = fos_port_ms();
    ui_cans_exposures(exposures);
    struct fos_can *c = ui_can(film);
    if (!c) return -1;
    /* its box: the shadow at its foot, the end of the film at its right */
    int half = fos_can_width(scale) * 7 / 10, w = fos_clamp(2 * half + 60 * scale / 256, 0, FOS_W - cx + half);
    int up = fos_can_height(scale) + 6, h = fos_clamp(up + 40 * scale / 256, 0, FOS_H - floor + up);
    /* rows as long as the screen's: only then is the label filtered. What is behind it is kept beside it */
    if (2 * w > FOS_W) w = FOS_W / 2;
    uint8_t *box = fos_port_alloc(FOS_W * h);
    if (!box) return -1;
    for (int j = 0; j < h; j++)
        for (int k = 0; k < 2; k++) memcpy(box + j * FOS_W + k * w, &ui_bg[(floor - up + j) * FOS_W + cx - half], w);
    struct fos_canvas b;
    fos_canvas_init(&b, box, FOS_W, w, h);
    struct fos_can_pose p = { .cx8 = half << 8, .floor_y = up, .scale = scale, .light = 256,
                              .leader = scale > 160 ? 256 : 0 };
    struct fos_canvas *keep = cv;
    cv = &b;
    ui_can_shadow(half, up, fos_can_width(scale) * 6 / 10, 7 * scale / 256 + 2, 150);
    fos_can_draw(cv, c, &p);
    cv = keep;
    struct can *k = &kept[0];
    for (int i = 1; i < CANS; i++)
        if (k->s && (!kept[i].s || kept[i].used < k->used)) k = &kept[i];
    fos_spr_free(k->s);
    *k = (struct can) { film, exposures, scale, half, up, fos_spr_take(&b, box + w, 0, 0, w, h), ++kept_clock };
    fos_port_free(box);
    if (k->s) ui_can_done(film);
    ui_paint_ms += fos_port_ms() - t0;
    return k->s ? 1 : -1;
}

int ui_can_put(int film, int exposures, int cx, int floor, int scale, int dy, int light)
{
    struct can *k = can_find(film, exposures, scale);
    if (!k) return 0;
    k->used = ++kept_clock;
    static uint8_t dim[256];
    static int dim_light;
    if (light < 250 && light != dim_light)
    {
        for (int ix = 0; ix < 256; ix++)
        {
            int r = fos_rev_ramp[ix];
            dim[ix] = ix == IX_CLEAR || ix == IX_TILE ? ix : fos_ixd(r, fos_ramp_pos(r, (fos_rev_lv[ix] * light) >> 8), 1, 1);
        }
        dim_light = light;
    }
    fos_spr_put(cv, k->s, cx - k->cx + k->s->ox, floor - k->floor + k->s->oy + dy, light < 250 ? dim : 0);
    return 1;
}

/* ---------------------------------------------------------------- pictures */

/* a print is 720 x 480; one held upright has black at its sides, which stays */
void ui_tile_make(uint16_t *px, int w, int h, const struct fos_print *p)
{
    uint8_t pal[256][3];
    memset(pal, 0, sizeof(pal));
    memcpy(pal[1], p->pal, FOS_PRINT_COLOURS * 3);
    int half = p->w < FOS_PRINT_W ? p->x0 : 0;
    for (int y = 0; y < h; y++, px += w)
    {
        int y0 = y * FOS_PRINT_H / h, y1 = (y + 1) * FOS_PRINT_H / h;
        const uint8_t *bay = fos_bayer[y & 3];
        for (int x = 0; x < w; x++)
        {
            int x0 = x * FOS_PRINT_W / w, x1 = (x + 1) * FOS_PRINT_W / w;
            if (x1 <= half || x0 >= FOS_PRINT_W - half) { px[x] = 0; continue; }
            unsigned r = 0, g = 0, b = 0, n = 0;
            for (int j = y0; j < y1; j++)
                for (int i = x0; i < x1; i++, n++)
                {
                    const uint8_t *c = pal[p->px[j * FOS_PRINT_W + i]];
                    r += c[0]; g += c[1]; b += c[2];
                }
            unsigned d = bay[x & 3], k = 65536 / n;
            r = (r * k >> 16) + (d >> 1); g = (g * k >> 16) + (d >> 2); b = (b * k >> 16) + (d >> 1);
            px[x] = (uint16_t) ((r > 255 ? 31 : r >> 3) << 11 | (g > 255 ? 63 : g >> 2) << 5 | (b > 255 ? 31 : b >> 3));
        }
    }
}
