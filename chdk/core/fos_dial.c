/* fos_dial: M-Film's other look on a PowerShot. One dial, as large as the thumb that turns it, stands at the
 * right of every page: the films, the rolls, the prints and the settings go round on it, and what it points
 * at is on the left. The button under it is always the thing to do next.
 *
 *   wheel, lens ring    turn the dial           left, right   the four pages
 *   up, down            what is on the left     SET           the amber button
 *   RING FUNC.          the button beside it    MENU          back
 *
 * A finger turns the dial by its face, and a name touched comes to the middle. Everything written on the left
 * and along the bottom can be touched; there up and down is the next canister, or scrolls the prints and the
 * options, and sideways is the next page.
 */

#include "fos_touch.h"
#include "fos_dev.h"
#include <string.h>

#define PANE    424                     /* what is left of the dial */
#define BAND    392                     /* the line of pages and the amber button start here */
#define CX      868                     /* the dial's centre, off the screen */
#define CY      214
#define R       424
#define R_NAME  374                     /* where the names begin */
#define STEP    2080                    /* between two of them, 65536 a turn */
#define SOFT    FC(RAMP_GRAY, 196)
enum { SPOT_TAB = 1, SPOT_FILTER, SPOT_OPTION };        /* what can be touched and is no button (SPOT) */

/* ---------------------------------------------------------------- the dial */

static fcol tone(int room, int lv) { return room ? FC(RAMP_RED, lv) : FC(RAMP_GRAY, lv); }

/* the dial without what turns: its face, lit from the left, on the dark it stands in */
void dial_face(int room, int cy, int y1)
{
    int r = R + 20, ramp = room ? RAMP_RED : RAMP_METAL;
    for (int y = 0; y < y1; y++)
    {
        uint8_t *px = &cv->px[y * cv->pitch];
        int dy2 = (y - cy) * (y - cy);
        for (int x = PANE - 12; x < FOS_W; x++)
        {
            int d2 = (CX - x) * (CX - x) + dy2;
            if (x == PANE - 12) r = 520;
            while (r * r > d2) r--;
            int f = r * 16 + (d2 - r * r) * 8 / r;                     /* how far from the centre, 1/16 */
            int lv, rp = ramp;
            if (f >= (R + 18) * 16) continue;
            if (f >= (R + 1) * 16) { lv = 6 * 16; rp = room ? RAMP_RED : RAMP_GRAY; }
            else if (f >= (R - 1) * 16) lv = (room ? 120 : 96) * 16;   /* the rim */
            else
            {
                /* brightest just inside the rim, gone by the middle */
                int k = f - (R - 200) * 16;
                lv = (room ? 20 : 17) * 16;
                if (k > 0) lv += k * k / ((room ? 1450 : 1250) * 8 / 10) * 16 / 160;
            }
            px[x] = fos_ixd(rp, fos_ramp_pos(rp, LV12(lv) / 16), x, y);
        }
    }
}

static void spoke(int cy, int a, int r0, int r1, int w8, fcol c, int alpha)
{
    int s = fos_sin(a & 0xFFFF), k = fos_cos(a & 0xFFFF);
    fos_line(cv, CX * 256 - r0 * k / 16, cy * 256 + r0 * s / 16, CX * 256 - r1 * k / 16, cy * 256 + r1 * s / 16, w8, c, alpha);
}

/* its edge, turned to at */
static void rim(int room, float at, int cy, int y1)
{
    int turn = (int) (at * STEP), lo = -5700, hi = (y1 - cy) * 27 + 300;
    const int grip = STEP / 13, tick = STEP / 5;
    for (int a = -((turn % grip + grip) % grip) - lo / -grip * grip; a < hi; a += grip)
        if (a > lo) spoke(cy, a, R + 4, R + 15, 3 * 256, room ? FC(RAMP_RED, 74) : FC(RAMP_GRAY, 62), OPAQUE);
    int j = (turn + lo) / tick;
    for (int a = j * tick - turn; a < hi; j++, a += tick)
    {
        if (a < lo) continue;
        if (j % 5) spoke(cy, a, R - 6, R - 18, 2 * 256, tone(room, 120), OPAQUE);
        else spoke(cy, a, R - 6, R - 28, 3 * 256, tone(room, 220), OPAQUE);
    }
}

/* what it points with */
static void index_mark(int room, int cy)
{
    int xy[6] = { 400 * 256, (cy - 14) * 256, 424 * 256, cy * 256, 400 * 256, (cy + 14) * 256 };
    fos_convex(cv, xy, 3, room ? FC(RAMP_ORANGE, 200) : C_ACCENT, OPAQUE);
}

static int place(float d, int cy, int *x)
{
    int a = (int) (d * STEP) & 0xFFFF;
    *x = CX - R_NAME * fos_cos(a) / 4096;
    return cy + R_NAME * fos_sin(a) / 4096;
}

static float absf(float v) { return v < 0 ? -v : v; }

void dial_numbers(int room, float at, int n, int cy, int y1)
{
    struct fos_canvas save = *cv;
    char b[12];
    fos_clip(cv, PANE - 14, 0, FOS_W, y1);
    rim(room, at, cy, y1);
    fos_clip(cv, PANE, 46, FOS_W, y1);
    for (int i = 0; i <= n; i++)
    {
        float d = i - at;
        int x, y;
        if (d < -3 || d > 3) continue;
        y = place(d, cy, &x);
        snprintf(b, sizeof(b), "%d", i);
        if (absf(d) < 0.5f) fos_text(cv, &fos_font_num, x, y + 29, b, tone(room, 240), OPAQUE, 0);
        else fos_text(cv, &fos_font_c42, x, y + 14, b, tone(room, absf(d) < 1.5f ? 190 : 130), OPAQUE, 0);
    }
    *cv = save;
    index_mark(room, cy);
}

/* ---------------------------------------------------------------- what goes round on it */

static int tab, alone, ended;
static int at[TABS];                    /* where the dial stands on each page */
static int count;
static struct spring pos;
static struct roller roll;              /* pos, with a finger on it */

/* the films */
enum { F_ALL, F_COLOUR, F_SLIDE, F_BW, F_CINE, F_STAR, FILTERS };
static int filter;
static uint8_t films[128];
static int film_now;                    /* the film the dial is at, when another list comes */
static int favs[FOS_NFAV], nfavs;
static int exp_at;                      /* index into fos_exposure_choices */

/* the rolls: those that wait first, then those with prints */
#define ROLLS 200
static uint8_t rolls[ROLLS];
static int waiting, all, all_frames;    /* the first of them wait; all of them are to be developed; their frames */

static struct spring sm;                /* the settings: options gone off the top */
static int sm_first;                    /* where it is going */
static struct roller sm_roller;

/* asked twice: the button that has been pressed once */
static int armed, armed_t;
#define ARMED_MS 3000

static int d_dial, d_left, d_band;      /* what has to be drawn again */
static int lit_film, lit_t;             /* a canister that has just been painted comes up out of the dark */

static int cur(void) { return at[tab]; }
static int roll_of(int i) { return rolls[i]; }
static int is_loaded(int i) { return tab == TAB_FILM && ui_roll.loaded && films[i] == ui_roll.film; }
static int finished(void) { return ui_roll.loaded && ui_roll.shot >= ui_roll.exposures; }

static int is_fav(int film)
{
    for (int i = 0; i < nfavs; i++)
        if (favs[i] == film) return 1;
    return 0;
}

static void film_list(void)
{
    static const int8_t groups[] = { [F_COLOUR] = FOS_GROUP_COLOUR, [F_SLIDE] = FOS_GROUP_SLIDE, [F_BW] = FOS_GROUP_BW, [F_CINE] = FOS_GROUP_CINE };
    nfavs = fos_fav_list(favs);
    count = 0;
    int to = 0;
    for (int k = 0; k < (filter == F_STAR ? nfavs : fos_nfilms) && count < (int) sizeof(films); k++)
    {
        int i = filter == F_STAR ? favs[k] : k;
        if (!fos_film_shown(i) || (filter > F_ALL && filter < F_STAR && fos_films[i].group != groups[filter])) continue;
        if (i == film_now) to = count;
        films[count++] = i;
    }
    at[TAB_FILM] = to;
}

static void roll_list(int number)
{
    int n = dk_scan();
    count = waiting = all_frames = 0;
    at[tab] = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < n && count < ROLLS; i++)
        {
            if (pass ? !dk_prints(i) || (tab == TAB_DARK && dk_waiting(i)) : tab != TAB_DARK || !dk_waiting(i)) continue;
            if (number && dk_roll(i)->number == number) at[tab] = count;
            if (!pass) { waiting++; all_frames += dk_due(i); }
            rolls[count++] = i;
        }
    if (waiting < 2) all = 0;
}

static const char *name_of(int i)
{
    return tab == TAB_FILM ? fos_films[films[i]].name : tab == TAB_SETTINGS ? st_label(i) : dk_name(roll_of(i));
}

static const char *sub_of(int i, char *b, int size)
{
    if (tab == TAB_FILM)
    {
        const struct fos_film *f = &fos_films[films[i]];
        if (is_loaded(i)) snprintf(b, size, T("In the camera, ISO %d"), f->box_iso);
        else snprintf(b, size, f->brand[0] ? "%s, ISO %d" : "%sISO %d", f->brand, f->box_iso);
        return b;
    }
    if (tab == TAB_SETTINGS) return st_options(i) ? st_option(i, st_at(i), b, size) : "";
    const struct fos_lab_roll *r = dk_roll(roll_of(i));
    if (tab == TAB_DARK && i < waiting) snprintf(b, size, T("Roll %d, %s"), r->number, dk_date(roll_of(i)));
    else snprintf(b, size, T(r->developed == 1 ? "Roll %d, %d print" : "Roll %d, %d prints"), r->number, r->developed);
    return b;
}

static void draw_dial(void)
{
    struct fos_canvas save = *cv;
    char b[96];
    ui_bg_restore(PANE - 14, 0, FOS_W - PANE + 14, BAND);
    fos_clip(cv, PANE - 14, 0, FOS_W, BAND);
    rim(0, pos.x, CY, BAND);
    fos_clip(cv, PANE, 50, FOS_W, BAND);
    for (int i = (int) pos.x - 3; i <= (int) pos.x + 4; i++)
    {
        float d = i - pos.x, near = absf(d);
        int x, y;
        if (i < 0 || i >= count || near > 3) continue;
        y = place(d, CY, &x);
        int on = is_loaded(i) || (tab == TAB_DARK && all && i < waiting);
        if (on) spoke(CY, (int) (d * STEP), R - 5, R - 32, 6 * 256, C_ACCENT, OPAQUE);
        /* the name in the middle grows as it comes */
        int big = fos_clamp((int) ((0.60f - near) * 1280), 0, 256), small = 256 - fos_clamp((int) ((0.55f - near) * 1280), 0, 256);
        const char *s = name_of(i);
        int room = FOS_W - 8 - x;
        if (big)
        {
            static const struct fos_font *const f[] = { &fos_font_c42, &fos_font_c35, &fos_font_c28, 0 };
            ui_text_in(f, x, y + 14, s, on ? C_ACCENT : C_TEXT, big, room);
        }
        if (small)
        {
            int lv = near < 1 ? 196 : (int) (196 - (near - 1) * 56);
            fos_text_fit(cv, &fos_font_c28, x, y + 10, s, on ? FC(RAMP_AMBER, 170) : FC(near < 1.5f ? RAMP_GRAY : RAMP_METAL, lv), small, 0, room);
        }
        int a = fos_clamp((int) ((0.35f - near) * 1280), 0, 256);
        if (a) fos_text_fit(cv, &fos_font_md, x + 1, y + 43, sub_of(i, b, sizeof(b)), SOFT, a, 0, room);
    }
    *cv = save;
    ui_clock(37, C_TEXT);
}

/* ---------------------------------------------------------------- the left */

#define CAN_X     76
#define CAN_FLOOR 306
#define CAN_S     300
#define COL_X     268                   /* the numbers and buttons beside the canister */
#define COL_W     132

/* the light on the table the canister stands on, and the dial's face */
static void bake(void)
{
    ui_to_bg(1);
    for (int y = 0; y < BAND; y++)
        for (int x = 0; x < PANE + 24; x++)
        {
            int dx = x - 150, dy = (y - 180) * 5 / 4, d = 260 * 260 - dx * dx - dy * dy, lv = 10 * 16;
            if (d > 0) { d >>= 8; lv += d * d / 260; }
            if (y > 322) lv = lv * 10 / 16;
            else if (y > 316) lv = lv * (16 - (y - 316)) / 16;
            ui_bg[y * FOS_W + x] = fos_ixd(RAMP_GRAY, fos_ramp_pos(RAMP_GRAY, LV12(lv) / 16), x, y);
        }
    fos_fill(cv, PANE + 24, 0, FOS_W - PANE - 24, BAND, FC(RAMP_GRAY, 10));
    dial_face(0, CY, BAND);
    fos_fill(cv, 0, BAND, PANE, FOS_H - BAND, FC(RAMP_GRAY, 22));
    ui_to_bg(0);
}

static int exposures_at(void)
{
    if (tab == TAB_DARK) return dk_roll(roll_of(cur()))->exposures;
    return fos_exposure_choices[exp_at];
}
static int exposures_of(int i)
{
    return tab == TAB_DARK ? dk_roll(roll_of(i))->exposures : is_loaded(i) ? ui_roll.exposures : exposures_at();
}
static int film_of(int i)
{
    if (tab == TAB_FILM) return films[i];
    return dk_roll(roll_of(i))->gone[0] ? -1 : dk_roll(roll_of(i))->film;
}

/* the next canister that is missing, the chosen film's first and then those beside it. 1 when there was one */
static int can_step(int beside)
{
    static const int8_t ahead[] = { 0, 1, -1, 2, -2, 3, -3 };
    for (int k = 0; k < (beside ? (int) sizeof(ahead) : 1); k++)
    {
        int i = cur() + ahead[k];
        if (i < 0 || i >= count || film_of(i) < 0) continue;
        int r = ui_can_make(film_of(i), exposures_of(i), CAN_X, CAN_FLOOR, CAN_S);
        if (r > 0) continue;
        if (r < 0) return 0;
        if (!k && lit_film != film_of(i)) { lit_film = film_of(i); lit_t = 0; }
        if (!k) d_left = 1;
        return 1;
    }
    return 0;
}

/* the one it starts at is there from the first frame */
static void can_first(void)
{
    if ((tab != TAB_FILM && tab != TAB_DARK) || !count || film_of(cur()) < 0) return;
    ui_can_make(film_of(cur()), exposures_of(cur()), CAN_X, CAN_FLOOR, CAN_S);
}

static void canisters(void)
{
    struct fos_canvas save = *cv;
    fos_clip(cv, 0, 62, COL_X - 10, 334);
    for (int i = (int) pos.x - 1; i <= (int) pos.x + 2; i++)
    {
        float d = i - pos.x;
        if (i < 0 || i >= count || d <= -1 || d >= 1 || film_of(i) < 0) continue;
        int light = (int) (256 - absf(d) * 220);
        if (film_of(i) == lit_film && lit_t < 180) light = light * (76 + lit_t) / 256;
        /* another length of roll: the canister as it was until its label is painted again */
        if (ui_can_put(film_of(i), exposures_of(i), CAN_X, CAN_FLOOR, CAN_S, (int) (d * 280), light)) continue;
        for (int k = 0; k < FOS_NEXP; k++)
            if (ui_can_put(film_of(i), fos_exposure_choices[k], CAN_X, CAN_FLOOR, CAN_S, (int) (d * 280), light)) break;
    }
    *cv = save;
}

static void big_number(int n, const char *of, int y)
{
    char b[12];
    snprintf(b, sizeof(b), "%d", n);
    fos_text(cv, &fos_font_n118, COL_X - 4, y, b, C_TEXT, OPAQUE, 0);
    fos_text_fit(cv, &fos_font_s23, COL_X, y + 32, of, SOFT, OPAQUE, 0, COL_W + 6);
}

/* a kind of film: in another language as the shelf has it ("Colour" alone is a screen's, there) */
static const char *filter_name(int i)
{
    static const char *const names[] = { N_("All"), "Colour", "Slide", "B&W", "Cine" };
    if (!i) return T(names[0]);
    const char *s = T(fos_group_names[i - 1]);
    return strcmp(s, fos_group_names[i - 1]) ? s : names[i];
}

/* the kinds of film along the top: the room there is shared out so that none is narrower than a finger */
static void filters(void)
{
    int w[FILTERS], wide = 64, all_w;
    do
    {
        all_w = 0;
        for (int i = 0; i < FILTERS; i++)
        {
            w[i] = (i == F_STAR ? 26 : fos_text_w(&fos_font_mdb, filter_name(i), 0)) + 12;
            if (w[i] < wide) w[i] = wide;
            all_w += w[i];
        }
    }
    while (all_w > 388 && (wide -= 4) >= 40);
    for (int i = 0, x = 0; i < FILTERS; i++)
    {
        int on = i == filter, z = w[i] + (388 - all_w) / FILTERS, cx = x + z / 2, id = SPOT(SPOT_FILTER, i);
        int tw = i == F_STAR ? 26 : fos_text_w(&fos_font_mdb, filter_name(i), 0);
        fcol c = on || ui_pressed(id) ? C_TEXT : FC(RAMP_GRAY, 170);
        if (i == F_STAR) ui_star(cx, 31, 11, on ? C_ACCENT : c, 1);
        else fos_text(cv, &fos_font_mdb, cx - tw / 2, 38, filter_name(i), c, OPAQUE, 0);
        if (on) fos_fill(cv, cx - tw / 2 - 4, 50, tw + 8, 3, C_ACCENT);
        ui_spot(x, 0, z, 70, id);
        x += z;
    }
}

static void left_film(void)
{
    char b[96];
    filters();
    fos_tri(cv, 398, 25, 8, 3, FC(RAMP_GRAY, 150), OPAQUE);
    fos_tri(cv, 398, 39, 8, 1, FC(RAMP_GRAY, 150), OPAQUE);
    if (!count)
    {
        fos_text_fit(cv, &fos_font_b32, 24, 190, T("No starred films"), C_TEXT, OPAQUE, 0, PANE - 60);
        ui_text_wrap(&fos_font_md, 24, 224, 26, PANE - 70, 2, T("Hold down on a film to star it. Up to five."), SOFT);
        return;
    }
    canisters();
    int i = cur(), film = films[i];
    if (is_loaded(i))
    {
        snprintf(b, sizeof(b), T("of %d"), ui_roll.exposures);
        big_number(ui_roll.shot, b, 166);
        int two = armed == FK_INFO;
        ui_button(COL_X, 222, COL_W, 92, 6, two ? BTN_LIGHT : BTN_PANEL, two ? T("Press again") : finished() ? T("New roll") : ui_realistic() ? T("Rewind") : T("Finish roll"), 0, FK_INFO);
    }
    else
    {
        ui_button_face(COL_X, 92, COL_W, 92, 6, BTN_PANEL, KEY_STAR);
        ui_star(COL_X + COL_W / 2, 122, 17, is_fav(film) ? C_ACCENT : C_TEXT, is_fav(film));
        ui_key(COL_X + (COL_W - ui_key_w(KEY_STAR)) / 2, 162, KEY_STAR, C_TEXT);
        snprintf(b, sizeof(b), T("%d frames"), fos_exposure_choices[exp_at]);
        ui_button(COL_X, 198, COL_W, 92, 6, BTN_PANEL, b, 0, FK_INFO);
    }
    fos_text_fit(cv, &fos_font_md, 24, 364, T(fos_films[film].desc), C_TEXT, OPAQUE, 0, PANE - 48);
}

static void left_dark(void)
{
    char b[96];
    if (!count)
    {
        fos_text_fit(cv, &fos_font_b32, 24, 190, T("No rolls yet"), C_TEXT, OPAQUE, 0, PANE - 60);
        ui_text_wrap(&fos_font_md, 24, 224, 26, PANE - 70, 3, T("Shoot a roll and it waits here to be developed."), SOFT);
        return;
    }
    int i = cur(), k = roll_of(i);
    const struct fos_lab_roll *r = dk_roll(k);
    snprintf(b, sizeof(b), T(waiting == 1 ? "%d roll to develop" : "%d rolls to develop"), waiting);
    fos_text_fit(cv, &fos_font_lg, 24, 42, waiting ? b : T("All developed"), C_TEXT, OPAQUE, 0, PANE - 40);
    canisters();
    int frames = i < waiting ? (all ? all_frames : dk_due(k)) : r->developed;
    big_number(frames, i < waiting ? T(frames == 1 ? "frame" : "frames") : T(frames == 1 ? "print" : "prints"), 166);
    const char *note = i < waiting ? T("Exposed, ready for the developer") : dk_again(k) ? T("Developed. Its RAW files are here still") :
                       dk_raws(k) ? T("Developed. Some RAW files are gone") : T("Developed. Its RAW files are gone");
    fcol nc = C_TEXT;
    if (i < waiting && dk_worry()) { note = dk_worry(); nc = C_ACCENT; }
    if (i >= waiting)
    {
        int two = armed == FK_INFO;
        ui_button(COL_X, 222, COL_W, 92, 6, two ? BTN_RED : BTN_PANEL, two ? T("Delete?") : T("Delete"), 0, FK_INFO);
        if (two) note = dk_again(k) ? T("The prints go, the RAW files stay") : T("The only prints: RAW files are gone");
    }
    else if (waiting > 1)
    {
        snprintf(b, sizeof(b), T("All %d rolls"), waiting);
        ui_button(COL_X, 222, COL_W, 92, 6, all ? BTN_LIGHT : BTN_PANEL, all ? T("Only one") : b, 0, FK_INFO);
    }
    fos_text_fit(cv, &fos_font_md, 24, 364, note, nc, OPAQUE, 0, PANE - 48);
}

static void left_prints(void)
{
    if (count) { gr_draw(); return; }
    fos_text_fit(cv, &fos_font_b32, 24, 190, T("No prints yet"), C_TEXT, OPAQUE, 0, PANE - 60);
    ui_text_wrap(&fos_font_md, 24, 224, 26, PANE - 70, 2, T("Develop a roll and its prints show here."), SOFT);
}

#define ROW 98
static int sm_last(void) { int n = st_options(cur()); return n > 4 ? n - 4 : 0; }

/* the option it is set to shows, with one above it */
static void sm_show(int now)
{
    sm_first = fos_clamp(st_at(cur()) - 1, 0, sm_last());
    sm_roller.runs = 0;
    if (now) { sm.x = sm_first; sm.v = 0; }
}

static void left_settings(void)
{
    char b[96];
    int i = cur(), n = st_options(i), is = st_at(i), y = 0;
    struct fos_canvas save = *cv;
    fos_clip(cv, 0, 0, PANE - 14, BAND);
    fos_fill(cv, 0, 0, PANE - 14, BAND, FC(RAMP_GRAY, 10));
    for (int k = 0; k < n; k++)
    {
        y = (int) ((k - sm.x) * ROW + ROW + 0.5f) - ROW;
        if (y <= -ROW || y >= BAND) continue;
        const char *note = st_note(i, k);
        int on = k == is, id = SPOT(SPOT_OPTION, k);
        if (ui_pressed(id)) fos_fill(cv, 0, y, PANE - 14, ROW - 1, FC(RAMP_GRAY, 34));
        ui_spot(0, y, PANE - 14, ROW, id);
        fos_text_fit(cv, &fos_font_lg, 24, y + (note ? 47 : 59), st_option(i, k, b, sizeof(b)), on ? C_ACCENT : C_TEXT, OPAQUE, 0, 320);
        if (note) fos_text_fit(cv, &fos_font_md, 24, y + 74, note, SOFT, OPAQUE, 0, 330);
        if (on) ui_tick(372, y + 48, 13, C_ACCENT);
        fos_fill(cv, 0, y + ROW - 1, PANE - 14, 1, FC(RAMP_GRAY, 34));
    }
    y = n * ROW;
    *cv = save;
    if (n) { fos_tri(cv, 398, 30, 9, 3, FC(RAMP_GRAY, is ? 170 : 60), OPAQUE); fos_tri(cv, 398, 48, 9, 1, FC(RAMP_GRAY, is < n - 1 ? 170 : 60), OPAQUE); }
    if (!n) y = st_codes(i, 24, 28, 360);
    if (y < BAND - 60 && !st_note(i, 0)) ui_text_wrap(&fos_font_md, 24, y + (n ? 40 : 60), 27, 344, n > 2 ? 2 : 6, st_help(i), SOFT);
}

/* the amber button: what it says, and what SET does */
enum { DO_NONE, DO_SHOOT, DO_LOAD, DO_DEVELOP, DO_FINISHED, DO_AGAIN, DO_REMOVE, DO_PRINTS, DO_VIEW, DO_FILM, DO_DARK, DO_SETTING };

static int action(char *t, int ts, char *s, int ss, int *kind)
{
    int i = cur(), two = armed == FK_SET;
    char e[48];
    *s = 0;
    *kind = BTN_AMBER;
    if (tab == TAB_FILM && !count) { snprintf(t, ts, "%s", T("All films")); return DO_FILM; }
    if (tab == TAB_FILM && !is_loaded(i))
    {
        snprintf(t, ts, "%s", two ? T("Swap now") : T("Load"));
        if (ui_roll.loaded) snprintf(s, ss, "%s", T("Finishes this roll first"));
        else snprintf(s, ss, T("%d frames"), fos_exposure_choices[exp_at]);
        return DO_LOAD;
    }
    if (tab == TAB_FILM && finished())
    {
        dk_time(e, sizeof(e), ui_roll.shot);
        snprintf(t, ts, "%s", T("Develop"));
        snprintf(s, ss, T("%d frames, %s"), ui_roll.shot, e);
        return DO_FINISHED;
    }
    if (tab == TAB_DARK && count)
    {
        int k = roll_of(i), n = all ? all_frames : dk_due(k);
        if (i < waiting && !all && !dk_prints(k) && !dk_raws(k))
        {
            snprintf(t, ts, "%s", two ? T("Remove?") : T("Remove roll"));
            snprintf(s, ss, "%s", T("Its RAW files are gone"));
            *kind = two ? BTN_RED : BTN_AMBER;
            return DO_REMOVE;
        }
        if (i < waiting)
        {
            dk_time(e, sizeof(e), n);
            snprintf(t, ts, all ? T("Develop %d rolls") : T("Develop"), waiting);
            snprintf(s, ss, T(n == 1 ? "%d frame, %s" : "%d frames, %s"), n, e);
            return DO_DEVELOP;
        }
        if (dk_again(k))
        {
            int of = dk_raws(k);
            dk_time(e, sizeof(e), of);
            snprintf(t, ts, "%s", two ? T("Press again") : T("Develop again"));
            if (two) snprintf(s, ss, "%s", T("New prints replace these"));
            else snprintf(s, ss, T(of == 1 ? "%d frame, %s" : "%d frames, %s"), of, e);
            return DO_AGAIN;
        }
        snprintf(t, ts, "%s", T("See prints"));
        return DO_PRINTS;
    }
    if (tab == TAB_PRINTS && count)
    {
        snprintf(t, ts, "%s", T("View"));
        snprintf(s, ss, T("Print %d of %d"), gr_at(), dk_roll(roll_of(i))->shot);
        return DO_VIEW;
    }
    if (tab == TAB_PRINTS) { snprintf(t, ts, "%s", T("Darkroom")); return DO_DARK; }
    if (tab == TAB_SETTINGS)
    {
        snprintf(t, ts, "%s", st_options(i) ? T("Change") : st_action(i) ? st_action(i) : "");
        return DO_SETTING;
    }
    if (ui_roll.loaded && !finished())
    {
        snprintf(t, ts, "%s", T("Shoot"));
        snprintf(s, ss, T("%s, frame %d"), fos_films[ui_roll.film].name, ui_roll.shot + 1);
        return DO_SHOOT;
    }
    snprintf(t, ts, "%s", ui_roll.loaded ? T("Film") : T("Load film"));
    return DO_FILM;
}

static void draw_band(void)
{
    static const char *const names[] = { N_("Film"), N_("Darkroom"), N_("Prints"), N_("Settings") };
    char t[64], s[96];
    int kind;
    ui_bg_restore(0, BAND, PANE, FOS_H - BAND);
    for (int i = 0, x = 0; i < TABS; i++)
    {
        static const uint8_t w[] = { 84, 124, 96, 120 };
        int on = i == tab, cx = x + w[i] / 2, id = SPOT(SPOT_TAB, i);
        if (ui_pressed(id)) fos_fill(cv, x, BAND, w[i], FOS_H - BAND, FC(RAMP_GRAY, 48));
        ui_spot(x, BAND, w[i], FOS_H - BAND, id);
        fos_text_cfit(cv, &fos_font_mdb, cx, BAND + 51, T(names[i]), on ? C_ACCENT : C_TEXT, OPAQUE, 0, w[i] - 8);
        if (on)
        {
            fos_tri(cv, cx, BAND + 6, 11, 1, C_ACCENT, OPAQUE);
            if (i) fos_tri(cv, cx - 12, BAND + 71, 8, 2, FC(RAMP_GRAY, 150), OPAQUE);
            if (i < TABS - 1) fos_tri(cv, cx + 12, BAND + 71, 8, 0, FC(RAMP_GRAY, 150), OPAQUE);
        }
        x += w[i];
    }
    action(t, sizeof(t), s, sizeof(s), &kind);
    if (t[0]) ui_button(PANE, BAND, FOS_W - PANE, FOS_H - BAND, 0, kind, t, s[0] ? s : 0, FK_SET);
    else fos_fill(cv, PANE, BAND, FOS_W - PANE, FOS_H - BAND, FC(RAMP_GRAY, 28));        /* one only to read */
}

/* ---------------------------------------------------------------- the page */

static void turned(void)                /* the dial points at something else */
{
    armed = 0;
    if (tab == TAB_FILM && count) film_now = films[cur()];
    if (tab == TAB_PRINTS && count) gr_open(roll_of(cur()));
    if (tab == TAB_SETTINGS) sm_show(1);
    d_dial = d_left = d_band = 1;
}

static void go_tab(int to, int number)
{
    if (tab == TAB_PRINTS) gr_close();
    tab = to;
    ui_press(0);
    switch (tab)
    {
        case TAB_FILM:     film_list(); break;
        case TAB_SETTINGS: count = st_count(); at[tab] = fos_clamp(at[tab], 0, count - 1); break;
        default:           roll_list(number); break;
    }
    pos.x = cur() - (count > 1 ? 0.6f : 0);
    pos.v = 0;
    roll.runs = 0;
    can_first();
    turned();
    ui_clobbered = 1;
}

static int down_at;                     /* DOWN is held since then, on the films; -1: held, and starred already */

void dial_enter(int arg)
{
    fos_port_roll(&ui_roll);
    exp_at = fos_clamp(fos_port_get(FS_EXP), 0, FOS_NEXP - 1);
    film_now = fos_clamp(ui_roll.loaded ? ui_roll.film : fos_port_get(FS_FILM), 0, fos_nfilms - 1);
    filter = F_ALL;
    alone = arg & DIAL_ALONE;
    ended = arg & DIAL_ENDED;
    if (ui_from() == SCR_PAGE) at[TAB_SETTINGS] = 0;                    /* the look has just been changed */
    tab = TAB_FILM;
    lit_film = -1;
    all = down_at = 0;
    bake();
    go_tab(arg & 15, arg >> DIAL_ROLL);
}

void dial_leave(void) { gr_close(); }

static void swing(int d)
{
    int to = cur() + d;
    roll.runs = 0;
    if (to < 0 || to >= count) { pos.v += d * 4.0f; d_dial = 1; return; }
    at[tab] = to;
    turned();
}

/* 1 when the key has been pressed twice; the first time its button asks */
static int sure(int key)
{
    int two = armed == key;
    armed = two ? 0 : key;
    armed_t = 0;
    d_left = d_band = 1;
    return two;
}

static void finish_roll(void)
{
    int number = ui_roll.number;
    char b[64];
    fos_port_action(FA_REWIND, 0, 0);
    fos_port_roll(&ui_roll);
    snprintf(b, sizeof(b), T("Roll %d is in the darkroom"), number);
    ui_toast(b);
    turned();
}

static void pick(int i, int option)
{
    st_pick(i, option);
    if (ui_look() != LOOK_DIAL) return;                 /* another look comes up with the next page */
    count = st_count();
    if (!sm_roller.runs) sm_show(0);
    d_dial = d_left = d_band = 1;
}

static void press_set(void)
{
    char t[64], s[96];
    int kind, i = cur();
    switch (action(t, sizeof(t), s, sizeof(s), &kind))
    {
        case DO_SHOOT: ui_leave(); break;
        case DO_LOAD:
            if (ui_roll.loaded && !finished() && !sure(FK_SET)) break;
            ui_load(films[i], exp_at);
            turned();
            break;
        case DO_FINISHED:
        {
            int number = ui_roll.number, n;
            fos_port_action(FA_REWIND, 0, 0);
            fos_port_roll(&ui_roll);
            n = dk_scan();
            for (int k = 0; k < n; k++)
                if (dk_roll(k)->number == number) { dk_develop(k); return; }
            go_tab(TAB_DARK, number);
            break;
        }
        case DO_DEVELOP: dk_develop(all ? -1 : roll_of(i)); break;
        case DO_AGAIN:   if (sure(FK_SET)) dk_develop(roll_of(i)); break;
        case DO_REMOVE:  if (sure(FK_SET)) { dk_clear(roll_of(i), 1); go_tab(TAB_DARK, 0); } break;
        case DO_PRINTS:  go_tab(TAB_PRINTS, dk_roll(roll_of(i))->number); break;
        case DO_VIEW:    if (gr_print()) ui_go(SCR_PRINTS, dk_roll(roll_of(i))->number | PRINTS_FRAME(gr_at()) | (alone ? PRINTS_ALONE : 0), GO_PUSH); break;
        case DO_FILM:    filter = F_ALL; go_tab(TAB_FILM, 0); break;
        case DO_DARK:    go_tab(TAB_DARK, 0); break;
        case DO_SETTING:
            if (st_options(i)) { sm_roller.runs = 0; pick(i, (st_at(i) + 1) % st_options(i)); break; }
            st_do(i);
            d_left = d_band = d_dial = 1;
            break;
    }
}

static void press_ring(void)
{
    int i = cur();
    if (armed != FK_INFO) armed = 0;
    if (tab == TAB_FILM && count)
    {
        if (!is_loaded(i)) { exp_at = (exp_at + 1) % FOS_NEXP; d_left = d_band = 1; }
        else if (finished() || sure(FK_INFO)) finish_roll();
    }
    else if (tab == TAB_DARK && count)
    {
        if (i < waiting) { if (waiting > 1) { all = !all; d_dial = d_left = d_band = 1; } }
        else if (sure(FK_INFO))
        {
            int left = dk_clear(roll_of(i), 0);
            ui_toast(left ? T("Some files could not be deleted") : T("Prints deleted"));
            go_tab(TAB_DARK, 0);
        }
    }
}


static void up_down(int d)
{
    int i = cur();
    if (tab == TAB_FILM)
    {
        filter = (filter + d + FILTERS) % FILTERS;
        film_list();
        pos.x = cur();
        pos.v = 0;
        roll.runs = 0;
        turned();
    }
    else if (tab == TAB_PRINTS && count) { if (gr_move(d)) d_left = d_band = 1; }
    else if (tab == TAB_SETTINGS && st_options(i)) { sm_roller.runs = 0; pick(i, st_at(i) + d); }
}

static void star(void)
{
    if (!count) return;
    int film = films[cur()], r = fos_fav_toggle(film);
    if (r < 0) ui_toast(T("Five films are starred. Take a star off first"));
    nfavs = fos_fav_list(favs);
    if (filter == F_STAR) film_list();
    ui_press(KEY_STAR);
    turned();
}

void dial_released(int key)
{
    if (key != FK_DOWN) return;
    if (down_at > 0) up_down(1);
    down_at = 0;
}

void dial_key(int k)
{
    switch (k)
    {
        case FK_WHEEL_L: case FK_DIAL_L: swing(-1); break;
        case FK_WHEEL_R: case FK_DIAL_R: swing(1); break;
        case FK_LEFT:  if (tab > 0) go_tab(tab - 1, 0); break;
        case FK_RIGHT: if (tab < TABS - 1) go_tab(tab + 1, 0); break;
        case FK_UP:    up_down(-1); break;
        case FK_DOWN:
            /* on the films held it is the star, so there it waits for the finger to go */
            if (tab == TAB_FILM) { if (!down_at) down_at = ui_now ? ui_now : 1; }
            else up_down(1);
            break;
        case FK_SET:  press_set(); break;
        case FK_INFO: press_ring(); break;
        case FK_PLAY: if (tab == TAB_PRINTS) ui_leave(); else go_tab(TAB_PRINTS, 0); break;
        case FK_HOME: ui_leave(); break;
        case FK_MENU:
            if (armed) { armed = 0; d_left = d_band = 1; }
            else if (tab == TAB_FILM || alone) ui_leave();
            else go_tab(TAB_FILM, 0);
            break;
    }
}

/* ---------------------------------------------------------------- a finger */

/* where x, y is on the dial's face, in things that go round on it: 0 level with its middle, 1 the next one down */
static float around(int x, int y)
{
    float t = (float) (y - CY) / (CX - x), a = absf(t);
    a = a > 1 ? 1.5707963f - a / (a * a + 0.28f) : a / (1 + 0.28f * a * a);         /* atan */
    return (t < 0 ? -a : a) * (65536 / 6.2831853f / STEP);
}

/* the dial goes by what it had pointed at */
static void passing(void)
{
    int to = (int) (clampf(roll.runs && absf(roll.goal - pos.x) < 0.6f ? roll.goal : pos.x, 0, count - 1) + 0.5f);
    if (to != cur()) { at[tab] = to; turned(); }
}

/* which of these a finger on the page has hold of */
enum { ON_DIAL, ON_CAN, ON_PRINTS, ON_OPTIONS, ON_PAGE };
static int hold;

static int hold_of(int x, int y)
{
    if (y >= BAND) return ON_PAGE;
    if (x >= PANE - 14) return ON_DIAL;
    return tab == TAB_PRINTS ? ON_PRINTS : tab == TAB_SETTINGS ? ON_OPTIONS : ON_CAN;
}

int dial_finger(int what, const struct finger *f)
{
    float last = count > 0 ? count - 1 : 0;
    d_dial = 1;
    switch (what)
    {
        case FG_DOWN:
            hold = hold_of(f->x, f->y);
            if (hold == ON_PRINTS) return count && gr_finger(what, f);
            if (hold == ON_OPTIONS) return ui_roll_stop(&sm_roller, &sm);
            return hold != ON_PAGE && ui_roll_stop(&roll, &pos);
        case FG_TAP:
            if (hold == ON_DIAL)
            {
                float d = around(f->x, f->y);
                int n = (int) (d + (d < 0 ? -0.5f : 0.5f)), to = cur() + n;
                if (n && to >= 0 && to < count) swing(n);
            }
            break;
        case FG_DRAG:
            if (hold != ON_DIAL && f->across) break;
            if (hold == ON_DIAL) ui_roll_by(&roll, &pos, around(f->x - f->dx, f->y - f->dy) - around(f->x, f->y), 0, last);
            if (hold == ON_CAN) ui_roll_by(&roll, &pos, -f->dy / 280.0f, 0, last);          /* as far apart as canisters() has them */
            if (hold == ON_PRINTS && count) gr_finger(what, f);
            if (hold == ON_OPTIONS) ui_roll_by(&sm_roller, &sm, -f->dy / (float) ROW, 0, sm_last());
            if (hold <= ON_CAN) passing();
            break;
        case FG_DROP:
        {
            int d = hold != ON_DIAL && f->across ? ui_swipe(f->x - f->x0, f->vx) : 0;
            if (hold == ON_DIAL)
            {
                /* how fast it goes round, from where the finger was a moment ago */
                const float ms = 0.02f;
                ui_roll_off(&roll, &pos, (around((int) (f->x - f->vx * ms), (int) (f->y - f->vy * ms)) - around(f->x, f->y)) / ms, 0, last, 1);
            }
            /* one at a time, however fast */
            if (hold == ON_CAN) ui_roll_off(&roll, &pos, f->across ? 0 : clampf(-f->vy / 280, -1.5f, 1.5f), 0, last, 1);
            if (hold == ON_PRINTS && count) gr_finger(what, f);
            if (hold == ON_OPTIONS) ui_roll_off(&sm_roller, &sm, f->across ? 0 : -f->vy / ROW, 0, sm_last(), 1);
            if (d && tab - d >= 0 && tab - d < TABS) go_tab(tab - d, 0);
            break;
        }
    }
    d_left = 1;
    return 0;
}

void dial_spot(int id)
{
    int i = SPOT_AT(id);
    if (id == KEY_STAR) { star(); return; }
    switch (SPOT_KIND(id))
    {
        case SPOT_TAB: if (i != tab) go_tab(i, 0); break;
        case SPOT_FILTER: if (tab == TAB_FILM) up_down(i - filter); break;
        case SPOT_OPTION:
            if (tab != TAB_SETTINGS) break;
            /* the list stays where it is */
            if (!sm_roller.runs) sm_roller.goal = sm_first;
            sm_roller.runs = 1;
            pick(cur(), i);
            break;
        case SPOT_PRINT:
            if (tab != TAB_PRINTS || !count) break;
            d_left = d_band = 1;
            if (gr_touch(i)) press_set();
            break;
    }
}

int dial_update(int dt)
{
    int moving = ui_roll_step(&roll, &pos, cur(), dt, 4.5f, 0.82f);
    if (!moving) roll.runs = 0;
    if (roll.runs) passing();
    moving |= roll.held;
    if (tab == TAB_SETTINGS && (ui_roll_step(&sm_roller, &sm, sm_first, dt, 3.0f, 0.95f) || sm_roller.held)) moving = d_left = 1;
    if (moving) { d_dial = 1; if (tab == TAB_FILM || tab == TAB_DARK) d_left = 1; }
    if (armed && (armed_t += dt) >= ARMED_MS) { armed = 0; d_left = d_band = 1; }
    if (down_at > 0 && ui_now - down_at >= 400) { down_at = -1; star(); }
    if (tab == TAB_PRINTS && count)
    {
        if (gr_glide(dt)) moving = d_left = 1;
        else if (!moving && ui_settled() && gr_step()) moving = d_left = 1;
    }
    if (lit_t < 180) { lit_t += dt; moving = d_left = 1; }
    /* a finger that waits on a film sees its canister too */
    int waits = roll.held && ui_roll_slow(&roll);
    if ((tab == TAB_FILM || tab == TAB_DARK) && count && (!moving || waits) && ui_settled() && can_step(!moving)) moving = 1;
    if (d_dial || d_left) ui_damage(0, BAND);
    if (d_band) ui_damage(BAND, FOS_H);
    return moving || d_dial || d_left || d_band || armed || down_at;
}

void dial_draw(void)
{
    if (ui_clobbered) { ui_clobbered = 0; d_dial = d_left = d_band = 1; ui_damage_all(); }
    if (d_dial) draw_dial();
    if (d_left || d_dial)
    {
        ui_bg_restore(0, 0, PANE - 14, BAND);
        switch (tab)
        {
            case TAB_FILM:     left_film(); break;
            case TAB_DARK:     left_dark(); break;
            case TAB_PRINTS:   left_prints(); break;
            case TAB_SETTINGS: left_settings(); break;
        }
        index_mark(0, CY);
        ui_damage(0, BAND);
    }
    if (d_band) { draw_band(); ui_damage(BAND, FOS_H); }
    d_dial = d_left = d_band = 0;
}
