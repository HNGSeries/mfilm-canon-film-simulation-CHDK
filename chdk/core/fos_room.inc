/* fos_room.inc: the darkroom, the prints and the developing on a PowerShot, at the end of fos_dark.c,
 * whose lists, keys and work they are drawn for: the Touchable look's pages, and what the dial asks of the
 * rolls (fos_touch.h). */

/* ---------------------------------------------------------------- the rolls, for the dial and for Home */

int dk_scan(void)
{
    dark_mem();
    rescan();
    return nrolls;
}

void dk_count(int *waiting, int *prints)
{
    dk_scan();
    *waiting = count_waiting(0);
    *prints = 0;
    for (int i = 0; i < nrolls; i++) *prints += has_prints(&rolls[i]);
}

const struct fos_lab_roll *dk_roll(int i) { return &rolls[i]; }
int dk_waiting(int i) { return is_waiting(&rolls[i]); }
int dk_again(int i)   { return can_again(&rolls[i]) && !again_loses(i); }
int dk_prints(int i)  { return has_prints(&rolls[i]); }
int dk_due(int i)     { return rolls[i].shot - rolls[i].developed; }
const char *dk_name(int i) { return rolls[i].gone[0] ? rolls[i].gone : fos_films[rolls[i].film].name; }
const char *dk_date(int i) { return short_date(rolls[i].last[0] ? rolls[i].last : rolls[i].loaded); }
void dk_time(char *buf, int size, int frames) { format_eta(buf, size, frames, ms_per_frame[cur_size()], 0); }

/* a print size in numbers: what a 20 MP sensor gives, and how long a frame takes */
void dk_size_note(char *buf, int size, int k)
{
    static const char *const px[FOS_SIZES] = { "720 " T_TIMES " 480", "1824 " T_TIMES " 1216", "2736 " T_TIMES " 1824" };
    snprintf(buf, size, T("%s, about %d s a frame"), px[k], (ms_per_frame[k] + 500) / 1000);
}

int dk_raws(int i)
{
    /* the card is read for it, once for each roll */
    fos_lab_look(&rolls[i], dm->frames);
    return rolls[i].left;
}

int dk_clear(int i, int whole)
{
    int left = fos_lab_delete(rolls[i].number, whole, dm->frames);
    rescan();
    return left;
}

static void queue_roll(int k)
{
    if (finished_in_camera(&rolls[k])) fos_port_action(FA_REWIND, 0, 0);
    dark_queue_add(rolls[k].number);
}

void dk_develop(int i)
{
    if (i >= 0 && can_again(&rolls[i]))
    {
        /* developed already: its prints go first, or there would be nothing left to do */
        int number = rolls[i].number;
        if (again_loses(i)) { ui_toast(T(AGAIN_NOT)); return; }
        if (dk_clear(i, 0)) { ui_toast(T("Its prints could not all be cleared")); return; }
        i = roll_index(number);
        if (i < 0) return;
    }
    dark_queue_clear();
    for (int k = nrolls - 1; k >= 0; k--)
        if (i >= 0 ? k == i : is_waiting(&rolls[k])) queue_roll(k);
    ui_go(SCR_DEVELOP, 0, GO_FADE);
}

void dk_develop_these(const uint8_t *these)
{
    dark_queue_clear();
    for (int k = nrolls - 1; k >= 0; k--)
        if (these[k] && is_waiting(&rolls[k])) queue_roll(k);
    ui_go(SCR_DEVELOP, 0, GO_FADE);
}

const char *dk_worry(void)
{
    int exact, pct = fos_port_battery(&exact);
    return pct >= 0 && pct <= DEV_LOW_BATTERY ? T("The battery is low") : fos_port_get(FS_CAF) == 1 ? T("Continuous AF is on: the lens may hunt") : 0;
}

/* ---------------------------------------------------------------- the list */

#define ROW_H  88
#define CAN_S  80                       /* the little canister of a row, 1/256 */
#define SOFT   FC(RAMP_GRAY, 196)

static void dark_bake()
{
    ui_bg_plain();
    ui_to_bg(1);
    ui_top(T("Darkroom"));
    ui_to_bg(0);
}

#define SPOT_ROLL 1
#define SPOT_MARK 2

/* a roll touched is the one chosen, and once more shows its prints; its mark is a touch of its own */
void dark_spot(int id)
{
    int i = SPOT_AT(id);
    if (dk_ask || dk_doing || i >= nrolls) return;
    if (SPOT_KIND(id) == SPOT_MARK) marked[i] ^= 1;
    else if (i == dk_sel && !is_waiting(&rolls[i]) && !rolls[i].in_camera && has_prints(&rolls[i])) { dark_key(FK_SET); return; }
    dk_sel = i;
    /* the list stays where it is, as far as all of this one shows */
    int top = dk_roller.runs ? (int) dk_roller.goal : (int) (dk_scroll.x + 0.5f);
    dk_roller.runs = 1;
    dk_roller.goal = fos_clamp(top, i - DK_ROWS + 1, i);
    ui_damage(DK_Y - 4, FOS_H);
}

int dark_finger(int what, const struct finger *f)
{
    float last = nrolls > DK_ROWS ? nrolls - DK_ROWS : 0;
    if (dk_ask || dk_doing || !nrolls) return 0;
    switch (what)
    {
        case FG_DOWN: return ui_roll_stop(&dk_roller, &dk_scroll);
        case FG_DRAG: if (!f->across) ui_roll_by(&dk_roller, &dk_scroll, -f->dy / (float) DK_ROW, 0, last); break;
        case FG_DROP: ui_roll_off(&dk_roller, &dk_scroll, f->across ? 0 : -f->vy / DK_ROW, 0, last, 1); break;
    }
    ui_damage(DK_Y - 4, DK_Y1 + 4);
    return 0;
}

/* which rolls the list shows, wholly or in part */
static int row_shown(int i, float top) { return i > top - 1 && i < top + (DK_Y1 - DK_Y) / (float) DK_ROW; }

/* at rest: the next little canister that is missing. 1 when there was one to make */
static int row_cans()
{
    for (int i = 0; i < nrolls; i++)
    {
        if (!row_shown(i, dk_scroll.x) || rolls[i].gone[0]) continue;
        int r = ui_can_make(rolls[i].film, rolls[i].exposures, 60, 200, CAN_S);
        if (r > 0) continue;
        return !r;
    }
    return 0;
}

static void dark_row(int i, int y)
{
    const struct fos_lab_roll *r = &rolls[i];
    int sel = i == dk_sel, cy = y + ROW_H / 2, rx = DK_X + DK_W - 24, waiting = is_waiting(r);
    char b[200];
    fos_rrect(cv, DK_X, y, DK_W, ROW_H, 12, FC(RAMP_GRAY, ui_pressed(SPOT(SPOT_ROLL, i)) ? 58 : sel ? 40 : 24), OPAQUE);
    ui_spot(DK_X, y, DK_W, ROW_H, SPOT(SPOT_ROLL, i));
    if (sel) fos_rrect_line(cv, DK_X, y, DK_W, ROW_H, 12, 3, C_ACCENT, OPAQUE);
    if (r->gone[0] || !ui_can_put(r->film, r->exposures, DK_X + 44, y + 77, CAN_S, 0, 256))
        fos_rrect_line(cv, DK_X + 28, y + 16, 32, 56, 5, 2, FC(RAMP_GRAY, 90), OPAQUE);
    /* what can be done with it, at the right */
    int x = DK_X + 88, room = rx - x;
    if (waiting && count_waiting(0) > 1)
    {
        int cx = rx - 20;
        if (marked[i]) { fos_disc(cv, cx * 256, cy * 256, 21 * 256, C_ACCENT, OPAQUE); ui_tick(cx, cy, 10, FC(RAMP_GRAY, 12)); }
        else fos_ring(cv, cx * 256, cy * 256, 21 * 256, 3 * 256, FC(RAMP_GRAY, 130), OPAQUE);
        ui_spot(cx - 54, y, DK_X + DK_W - cx + 54, ROW_H, SPOT(SPOT_MARK, i));
        room -= 60;
    }
    else if (!waiting)
    {
        if (r->in_camera) snprintf(b, sizeof(b), "%s", T("In the camera"));
        else snprintf(b, sizeof(b), T(r->developed == 1 ? "%d print" : "%d prints"), r->developed);
        ui_chevron(rx - 6, cy, 0, 9, C_TEXT2, OPAQUE);
        room -= 40 + fos_text_r(cv, &fos_font_md, rx - 28, cy + 7, b, SOFT, OPAQUE, 0);
    }
    fos_text_fit(cv, &fos_font_lg, x, cy - 3, dk_name(i), C_TEXT, OPAQUE, 0, room);
    if (r->developed && waiting) snprintf(b, sizeof(b), T("Roll %d, %d of %d developed"), r->number, r->developed, r->shot);
    else snprintf(b, sizeof(b), T(r->shot == 1 ? "Roll %d, %d frame, %s" : "Roll %d, %d frames, %s"), r->number, r->shot, dk_date(i));
    fos_text_fit(cv, &fos_font_md, x, cy + 25, b, SOFT, OPAQUE, 0, room);
}

/* waits to be developed, but its pictures are gone: all that can be done is take it off the list */
static int roll_lost(int i)
{
    const struct fos_lab_roll *r = &rolls[i];
    return is_waiting(r) && !r->in_camera && !has_prints(r) && !dk_raws(i);
}

/* the buttons under the list: what the roll chosen can have done to it */
static void dark_buttons()
{
    const int y = 386, h = 80, x = DK_X, gap = 14;
    const struct fos_lab_roll *r = &rolls[dk_sel];
    char t[64], b[96], e[64];
    if (roll_lost(dk_sel))
    {
        ui_button(x, y, DK_W, h, 12, BTN_PANEL, T("Remove roll"), T("Its RAW files are not on the card"), FK_SET);
        return;
    }
    if (is_waiting(r))
    {
        int nm = count_marked(), n = 0, frames = 0, w = 196, one = count_waiting(0) == 1;
        for (int i = 0; i < nrolls; i++)
            if (is_waiting(&rolls[i]) && (!nm || marked[i])) { n++; frames += dk_due(i); }
        dk_time(e, sizeof(e), frames);
        snprintf(t, sizeof(t), T(n > 1 ? "Develop %d rolls" : "Develop %d roll"), n);
        snprintf(b, sizeof(b), T(frames > 1 ? "%d frames, %s" : "%d frame, %s"), frames, e);
        if (one) w = -gap;
        else ui_button(x, y, w, h, 12, BTN_PANEL, marked[dk_sel] ? T("Unmark") : T("Mark"), 0, FK_INFO);
        ui_button(x + w + gap, y, DK_W - w - gap, h, 12, BTN_AMBER, t, b, FK_SET);
        return;
    }
    if (r->in_camera)
    {
        ui_button(x, y, DK_W, h, 12, BTN_PANEL, ui_realistic() ? T("Rewind roll") : T("Finish roll"),
                  r->shot ? T("Then it can be developed") : T("No frame yet"), FK_SET);
        return;
    }
    int again = can_again(r), w = (DK_W - (again ? 2 : 1) * gap) / (again ? 3 : 2);
    ui_button(x, y, w, h, 12, BTN_PANEL, T("Delete"), 0, FK_LEFT);
    if (again) ui_button(x + w + gap, y, w, h, 12, BTN_PANEL, T("Redo"), 0, FK_RIGHT);
    ui_button(x + DK_W - w, y, w, h, 12, BTN_AMBER, T("Prints"), 0, FK_SET);
}

void dark_draw()
{
    int sheet = dk_sheet.x > 0.002f;
    if (ui_clobbered || sheet || dk_sheet_drawn)
    {
        ui_clobbered = 0;
        ui_bg_restore(0, 0, FOS_W, FOS_H);
        ui_damage_all();
        dk_hints_for = -1;
    }
    dk_sheet_drawn = sheet;
    if (!nrolls)
    {
        fos_text_c(cv, &fos_font_b32, 360, 200, T("No rolls yet"), C_TEXT, OPAQUE, 0);
        fos_text_cfit(cv, &fos_font_md, 360, 236, dm ? T("Shoot a roll and it waits here to be developed.") : T("Not enough memory for the darkroom."),
                      SOFT, OPAQUE, 0, FOS_W - 80);
        ui_button(210, 386, 300, 80, 12, BTN_AMBER, T("Back"), 0, FK_MENU);
        return;
    }
    if (dk_hints_for != dk_sel * 2 + marked[dk_sel])
    {
        dk_hints_for = dk_sel * 2 + marked[dk_sel];
        ui_bg_restore(0, DK_Y1, FOS_W, FOS_H - DK_Y1);
        dark_buttons();
        ui_damage(DK_Y1, FOS_H);
    }
    struct fos_canvas save = *cv;
    ui_bg_restore(0, DK_Y - 2, FOS_W, DK_Y1 - DK_Y + 2);
    fos_clip(cv, 0, DK_Y - 2, FOS_W, DK_Y1);
    for (int i = 0; i < nrolls; i++)
        if (row_shown(i, dk_scroll.x)) dark_row(i, DK_Y + (int) ((i - dk_scroll.x) * DK_ROW + 0.5f));
    *cv = save;
    if (nrolls > DK_ROWS)
    {
        int h = DK_Y1 - DK_Y;
        fos_rrect(cv, 710, DK_Y, 4, h, 2, FC(RAMP_GRAY, 34), OPAQUE);
        fos_rrect(cv, 710, DK_Y + (int) (clampf(dk_scroll.x, 0, nrolls - DK_ROWS) * h / nrolls), 4, h * DK_ROWS / nrolls, 2, FC(RAMP_GRAY, 130), OPAQUE);
    }
    ui_damage(DK_Y - 2, DK_Y1);
    if (sheet) dark_sheet();
}

/* ---------------------------------------------------------------- developing */

/* The Touchable look has the tray as it was, larger; with the dial the paper fills the left of the screen and
 * the dial counts the frames under the red light. */
#define LOOK_X(touchable, dial) (dv_look == LOOK_DIAL ? (dial) : (touchable))
#define PANE_X  424                     /* the dial's */
#define PNL_X   476                     /* the Touchable look's panel */
#define PNL_W   228
#define PNL_CX  (PNL_X + PNL_W / 2)
#define BARR_Y  262
#define STRIP_X(i) LOOK_X(16 + (i) * 162, 12 + (i) * 136)
#define STRIP_Y LOOK_X(386, 396)

static uint16_t *lit;                   /* the last print in its colours, once the light is on (the dial) */

static void develop_bake()
{
    if (dv_look == LOOK_LITE) return;
    ui_to_bg(1);
    if (dv_look == LOOK_DIAL)
    {
        int on = finished && !failed_frames && nqueue;
        fos_fill(cv, 0, 0, FOS_W, FOS_H, on ? C_BG : SL(16));
        dial_face(!on, 214, 392);
    }
    else
    {
        fos_vgrad(cv, 0, 0, FOS_W, FOS_H, RAMP_RED, LV12(32), LV12(10));
        fos_text(cv, &fos_font_mdb, 20, 37, T("Darkroom"), SL_TEXT, OPAQUE, 32);
        fos_rrect(cv, 16, 56, 444, 312, 14, SL(24), OPAQUE);
        fos_rrect_line(cv, 16, 56, 444, 312, 14, 2, SL(60), OPAQUE);
    }
    for (int i = 0; i < DRY_N; i++) fos_rrect_line(cv, STRIP_X(i), STRIP_Y, DRY_W, DRY_H, 2, 2, dv_look == LOOK_DIAL && finished ? C_LINE : SL(48), OPAQUE);
    ui_to_bg(0);
}

static void draw_tray()
{
    int x = LOOK_X(40, 0), y = LOOK_X(80, 0);
    if (finished && !tray_print) return;        /* nothing left to develop */
    ui_damage(y - 12, y + IMG_H + 12);
    if (lit) { fos_fill_ix(cv, x, y, IMG_W, IMG_H, IX_TILE); return; }
    if (dv_look != LOOK_DIAL) fos_fill(cv, x - 12, y - 12, IMG_W + 24, IMG_H + 24, SL(PAPER_LV));
    int16_t pos[256];
    density_table(pos, tray_print ? 256 : 90);
    if (tray_print) room_image(img, IMG_W, 0, x, y, IMG_W, IMG_H, pos);
    else room_image(ghost, GHOST_W, 1, x, y, IMG_W, IMG_H, pos);
}

static void draw_row()
{
    int16_t pos[256];
    density_table(pos, 256);
    for (int i = 0; i < ndry; i++)
        if (lit) fos_fill_ix(cv, STRIP_X(i), STRIP_Y, DRY_W, DRY_H, IX_TILE);
        else room_image(dry + i * DRY_W * DRY_H, DRY_W, 0, STRIP_X(i), STRIP_Y, DRY_W, DRY_H, pos);
    ui_damage(STRIP_Y, STRIP_Y + DRY_H);
}

static void draw_bar()
{
    if (dv_look == LOOK_DIAL) { bar_drawn = bar_now(); return; }        /* the dial counts */
    fos_rrect(cv, PNL_X, BARR_Y, PNL_W, 10, 5, SL(40), OPAQUE);
    bar_drawn = bar_now();
    int w = bar_drawn * PNL_W / (PANEL_W - 24);
    if (w > 5) fos_rrect(cv, PNL_X, BARR_Y, w, 10, 5, SL_ACCENT, OPAQUE);
    ui_damage(BARR_Y, BARR_Y + 10);
}

/* why frames failed, in words that fit a panel */
static void draw_panel()
{
    char b[200], title[64], sub[200];
    int made = done_frames - failed_frames;
    fcol strong = SL_TEXT, soft = SL(190);
    if (finished)
    {
        snprintf(title, sizeof(title), T(made == 1 ? "%d print" : "%d prints"), made);
        if (failed_frames) snprintf(sub, sizeof(sub), T(failed_frames == 1 ? "%d frame could not be developed" : "%d frames could not be developed"), failed_frames);
        else snprintf(sub, sizeof(sub), "%s", rolls_done > 1 ? T("All rolls are done") : fos_films[cur_film].name);
    }
    else
    {
        develop_eta(eta_drawn, sizeof(eta_drawn));
        snprintf(title, sizeof(title), T("%d of %d"), fos_clamp(done_frames + (dev != 0), 1, total_frames), total_frames);
        snprintf(sub, sizeof(sub), "%s, %s", fos_films[cur_film].name, eta_drawn);
    }
    if (dv_look == LOOK_DIAL)
    {
        if (finished && !failed_frames) { strong = C_TEXT; soft = SOFT; }
        ui_bg_restore(0, IMG_H, PANE_X, STRIP_Y - IMG_H);
        if (finished) snprintf(b, sizeof(b), "%s", failed_frames ? title : T("Lights on. All done"));
        else snprintf(b, sizeof(b), T("Frame %s"), title);
        fos_text_fit(cv, &fos_font_lg, 20, 322, b, strong, OPAQUE, 0, PANE_X - 40);
        if (finished && failed_frames) ui_text_wrap(&fos_font_md, 20, 352, 25, PANE_X - 40, 2, last_error, soft);
        else ui_text_wrap(&fos_font_md, 20, 352, 25, PANE_X - 40, 2, sub, soft);
        ui_bg_restore(PANE_X, 0, FOS_W - PANE_X, 392);
        dial_numbers(!finished || failed_frames, finished ? made : fos_clamp(done_frames + (dev != 0), 1, total_frames), total_frames, 214, 392);
        dv_dirty |= DV_BATT;
        ui_damage(0, 392);
        return;
    }
    ui_bg_restore(PNL_X - 8, 60, PNL_W + 16, BARR_Y - 64);
    ui_bg_restore(PNL_X - 8, BARR_Y + 14, PNL_W + 16, 380 - BARR_Y - 14);
    fos_text_c(cv, &fos_font_mdb, PNL_CX, 112, finished ? T("DONE") : T("DEVELOPING"), SL_ACCENT, OPAQUE, 40);
    fos_text_c(cv, &fos_font_c42, PNL_CX, 162, title, strong, OPAQUE, 0);
    if (finished && failed_frames)
    {
        ui_text_wrap(&fos_font_md, PNL_X, 196, 25, PNL_W, 2, sub, soft);
        ui_text_wrap(&fos_font_md, PNL_X, BARR_Y + 40, 25, PNL_W, 3, last_error, soft);
    }
    else if (finished) ui_text_cin(PNL_CX, 200, sub, soft, PNL_W);
    else
    {
        ui_text_cin(PNL_CX, 200, fos_films[cur_film].name, strong, PNL_W);
        fos_text_cfit(cv, &fos_font_md, PNL_CX, 234, eta_drawn, soft, OPAQUE, 0, PNL_W);
        fos_text_cfit(cv, &fos_font_md, PNL_CX, BARR_Y + 40, dev ? stage_name() : "", soft, OPAQUE, 0, PNL_W);
    }
    ui_damage(60, 380);
}

static void develop_hints()
{
    int x = LOOK_X(PNL_X, PANE_X), y = LOOK_X(386, 392), w = LOOK_X(PNL_W, FOS_W - PANE_X), h = LOOK_X(80, 88), r = LOOK_X(12, 0);
    int lamp = dv_look == LOOK_DIAL ? BTN_AMBER : BTN_LAMP;
    ui_bg_restore(x, y - LOOK_X(56, 0), w, LOOK_X(56, 0));
    if (!finished)
    {
        /* the light of the screen, which nobody needs while it works */
        ui_button(x, y, w, h, r, BTN_ROOM, T("Stop"), dv_look == LOOK_DIAL ? T("Finished prints are kept") : 0, FK_MENU);
        if (dv_look != LOOK_DIAL)
        {
            int kw = ui_key(PNL_X, y - 30, FK_INFO, SL(190));
            ui_spot(PNL_X, y - 56, PNL_W, 54, FK_INFO);
            fos_text_fit(cv, &fos_font_md, PNL_X + kw + 10, y - 23, dv_dimmed ? T("Light the screen") : T("Dim the screen"), SL(190), OPAQUE, 0, PNL_W - kw - 10);
        }
    }
    else if (done_frames > failed_frames) ui_button(x, y, w, h, r, lamp, dv_look == LOOK_DIAL ? T("See the prints") : T("Prints"), 0, FK_SET);
    else ui_button(x, y, w, h, r, BTN_ROOM, T("Back"), 0, FK_MENU);
    ui_damage(y - 56, y + h);
}

/* MLite's darkroom: the film, the frame it is at as large as it goes, and how far along it all is. */
#define LAMP SL(192)
static void lite_room(int what)
{
    static const struct fos_font *const f[] = { &fos_font_b32, &fos_font_lg, &fos_font_s23, 0 };
    char b[200];
    struct lite_key k[2];
    int n = 0, made = done_frames - failed_frames;
    if (what & (DV_PANEL | DV_HINTS))
    {
        ui_bg_restore(0, 0, FOS_W, 284);
        fos_text(cv, &fos_font_mdb, 24, 37, T("Darkroom"), LAMP, OPAQUE, 32);
        ui_clock(37, LAMP);
        ui_text_in(f, 24, 112, finished && rolls_done > 1 ? T("All rolls are done") : fos_films[cur_film].name, LAMP, OPAQUE, FOS_W - 48);
        snprintf(b, sizeof(b), "%d", finished ? made : fos_clamp(done_frames + (dev != 0), 1, total_frames));
        int x = 20 + fos_text(cv, &fos_font_n118, 20, 244, b, LAMP, OPAQUE, 0);
        if (finished) snprintf(b, sizeof(b), "%s", T(made == 1 ? "print" : "prints"));
        else snprintf(b, sizeof(b), T("of %d"), total_frames);
        fos_text(cv, &fos_font_c42, x + 16, 244, b, LAMP, OPAQUE, 0);
        ui_bg_restore(0, 304, FOS_W, 96);
        if (asking_stop)
        {
            fos_text_fit(cv, &fos_font_lg, 24, 344, T("Stop developing?"), SL_ACCENT, OPAQUE, 0, FOS_W - 48);
            fos_text_fit(cv, &fos_font_md, 24, 374, T("The prints made so far are kept."), LAMP, OPAQUE, 0, FOS_W - 48);
        }
        else if (finished && failed_frames)
        {
            snprintf(b, sizeof(b), T(failed_frames == 1 ? "%d frame could not be developed" : "%d frames could not be developed"), failed_frames);
            fos_text_fit(cv, &fos_font_s23, 24, 338, b, SL_ACCENT, OPAQUE, 0, FOS_W - 48);
            ui_text_wrap(&fos_font_md, 24, 366, 26, FOS_W - 48, 2, last_error, LAMP);
        }
        else if (!finished)
        {
            develop_eta(eta_drawn, sizeof(eta_drawn));
            int w = fos_text_r(cv, &fos_font_md, FOS_W - 24, 338, eta_drawn, LAMP, OPAQUE, 0);
            fos_text_fit(cv, &fos_font_md, 24, 338, dev ? stage_name() : "", LAMP, OPAQUE, 0, FOS_W - 72 - w);
        }
        ui_damage(0, FOS_H - LITE_FOOT);
    }
    if (what & (DV_PANEL | DV_BAR))
    {
        const int w = FOS_W - 48;
        bar_drawn = bar_now();
        fos_fill(cv, 24, 288, w, 10, SL(56));
        fos_fill(cv, 24, 288, fos_clamp(bar_drawn * w / (PANEL_W - 24), 0, w), 10, LAMP);
        ui_damage(288, 298);
    }
    if (what & DV_HINTS)
    {
        if (asking_stop)
        {
            k[n++] = (struct lite_key) { FK_SET, T("Stop"), SL_ACCENT };
            k[n++] = (struct lite_key) { FK_MENU, T("Keep going"), LAMP };
        }
        else if (!finished)
        {
            k[n++] = (struct lite_key) { FK_MENU, T("Stop"), LAMP };
            k[n++] = (struct lite_key) { FK_INFO, dv_dimmed ? T("Light the screen") : T("Dim the screen"), LAMP };
        }
        else
        {
            if (made > 0) k[n++] = (struct lite_key) { FK_SET, T("See the prints"), SL_ACCENT };
            k[n++] = (struct lite_key) { FK_MENU, T("Darkroom"), LAMP };
        }
        lite_keys(k, n);
        ui_damage(FOS_H - LITE_FOOT, FOS_H);
    }
}

/* a dimmed screen lights up wherever it is touched */
int develop_finger(int what, const struct finger *f)
{
    if (what == FG_TAP && dv_dimmed) develop_key(FK_INFO);
    return 0;
}

static void room_battery()
{
    int light = dv_look == LOOK_DIAL && finished && !failed_frames;
    if (dv_look != LOOK_DIAL) ui_bg_restore(FOS_W - 170, 10, 170, 40);
    ui_clock(37, light ? C_TEXT : SL_TEXT);
    ui_damage(0, 50);
}

/* The dial's last scene: the white light goes on, and the prints are in their own colours. */
static struct fos_tile lit_tiles[1 + DRY_N];
static void lights_on()
{
    char path[64];
    struct fos_print p;
    if (dv_look != LOOK_DIAL || failed_frames || !done_frames) return;
    int want = IMG_W * IMG_H + ndry * DRY_W * DRY_H, at = IMG_W * IMG_H, no = nframes;
    uint16_t *t = fos_port_alloc(want * 2);
    if (!t) return;
    memset(t, 0, want * 2);
    for (int i = 0; i < ndry || !i; i++, at += DRY_W * DRY_H)
    {
        /* the last ones made, from the end of the last roll back */
        for (; no > 0; no--)
        {
            fos_lab_print_path(path, sizeof(path), cur_roll, no);
            if (fos_print_load(path, &p)) break;
        }
        if (no-- <= 0) { ndry = i; break; }
        if (!i) { ui_tile_make(t, IMG_W, IMG_H, &p); lit_tiles[0] = (struct fos_tile) { 0, 0, IMG_W, IMG_H, t }; }
        ui_tile_make(t + at, DRY_W, DRY_H, &p);
        lit_tiles[1 + i] = (struct fos_tile) { STRIP_X(i), STRIP_Y, DRY_W, DRY_H, t + at };
        fos_print_free(&p);
    }
    if (!lit_tiles[0].px) { fos_port_free(t); return; }
    lit = t;
    fos_port_tiles(lit_tiles, 1 + ndry);
    tray_print = 1;
}

static void lights_off()
{
    fos_port_tiles(0, 0);
    fos_port_free(lit);
    lit = 0;
    lit_tiles[0].px = 0;
}

/* ================================================================ the prints */

/* A roll's prints as a grid of small pictures in their own colours (fos_tile), read from the card one at a
 * time while nothing moves. Each look has its own size of them; the dial's are beside the dial. */
#define GR_MAX 9
static struct { int no; uint16_t *px; unsigned used; } gr[GR_MAX];
static struct fos_tile gr_tiles[GR_MAX];
static int gr_roll = -1;                /* the roll's number */
static int gr_n, gr_cur = 1;            /* its frames; the one chosen, from 1 */
static uint8_t gr_none[FOS_MAX_FRAMES + 1];     /* has no print */
static struct spring gr_top;            /* rows gone off the top */
static unsigned gr_clock;
static int gr_cols, gr_w, gr_h, gr_gap, gr_view;

static struct roller gr_roller;         /* gr_top, with a finger on it */

/* the first and the last place of gr_top; the same, half way, when all the rows fit */
static float gr_most()
{
    int rows = (gr_n + gr_cols - 1) / gr_cols;
    return rows - (float) (gr_view + gr_gap) / (gr_h + gr_gap);
}

static float gr_goal()
{
    /* the row of the one chosen in the middle, as far as there are rows */
    float most = gr_most(), fit = (float) (gr_view + gr_gap) / (gr_h + gr_gap);
    return clampf((gr_cur - 1) / gr_cols + 0.5f - fit / 2, most < 0 ? most / 2 : 0, most < 0 ? most / 2 : most);
}

int gr_finger(int what, const struct finger *f)
{
    float most = gr_most(), lo = most < 0 ? most / 2 : 0, hi = most < 0 ? most / 2 : most, row = gr_h + gr_gap;
    switch (what)
    {
        case FG_DOWN: return ui_roll_stop(&gr_roller, &gr_top);
        case FG_DRAG: if (!f->across) ui_roll_by(&gr_roller, &gr_top, -f->dy / row, lo, hi); break;
        case FG_DROP: ui_roll_off(&gr_roller, &gr_top, f->across ? 0 : -f->vy / row, lo, hi, 0); break;
    }
    return 0;
}

void gr_close(void)
{
    fos_port_tiles(0, 0);
    for (int i = 0; i < GR_MAX; i++) { fos_port_free(gr[i].px); gr[i].px = 0; gr[i].no = 0; }
}

void gr_open(int i)
{
    int d = ui_dial_look(), n = rolls[i].number;
    gr_cols = d ? 2 : 3; gr_w = d ? 211 : 236; gr_h = d ? 141 : 157; gr_gap = d ? 2 : 6; gr_view = d ? 392 : 400;
    if (n != gr_roll) { gr_cur = 1; memset(gr_none, 0, sizeof(gr_none)); }
    gr_roll = n;
    gr_n = fos_clamp(rolls[i].shot, 0, FOS_MAX_FRAMES);
    gr_cur = fos_clamp(gr_cur, 1, gr_n > 0 ? gr_n : 1);
    for (int k = 0; k < GR_MAX; k++) gr[k].no = 0;
    gr_top.x = gr_goal(); gr_top.v = 0;
    gr_roller.runs = 0;
}

int gr_at(void) { return gr_cur; }
int gr_print(void) { return gr_n && !gr_none[gr_cur]; }

/* the one chosen moves by d: 1 when it could */
int gr_move(int d)
{
    int to = gr_cur + d;
    gr_roller.runs = 0;
    if (to < 1 || to > gr_n) return 0;
    gr_cur = to;
    return 1;
}

int gr_touch(int no)
{
    gr_cur = fos_clamp(no, 1, gr_n);
    gr_roller.goal = gr_roller.runs ? gr_roller.goal : gr_top.x;        /* it stays where it is */
    gr_roller.runs = 1;
    return gr_print();
}

static int gr_y(int no) { return (int) (((no - 1) / gr_cols - gr_top.x) * (gr_h + gr_gap) + 0.5f); }
static int gr_seen(int no) { int y = gr_y(no); return y > -gr_h && y < gr_view; }

static int gr_slot(int no)
{
    for (int i = 0; i < GR_MAX; i++)
        if (gr[i].no == no) return i;
    return -1;
}

/* 1 while the grid moves */
int gr_glide(int dt) { return ui_roll_step(&gr_roller, &gr_top, gr_goal(), dt, 3.0f, 0.95f) | gr_roller.held; }

/* reads the next picture that is missing of those that show; 1 when there was one */
int gr_step(void)
{
    char path[64];
    for (int no = 1; no <= gr_n; no++)
    {
        if (!gr_seen(no) || gr_none[no] || gr_slot(no) >= 0) continue;
        int k = 0;
        for (int i = 1; i < GR_MAX; i++)
            if (gr[k].no && (!gr[i].no || (!gr_seen(gr[i].no) && gr_seen(gr[k].no)) || (gr_seen(gr[i].no) == gr_seen(gr[k].no) && gr[i].used < gr[k].used))) k = i;
        struct fos_print p;
        if (!gr[k].px && !(gr[k].px = fos_port_alloc(gr_w * gr_h * 2))) return 0;
        fos_lab_print_path(path, sizeof(path), gr_roll, no);
        if (!fos_print_load(path, &p)) { gr_none[no] = 1; return 1; }
        ui_tile_make(gr[k].px, gr_w, gr_h, &p);
        fos_print_free(&p);
        gr[k].no = no;
        gr[k].used = ++gr_clock;
        return 1;
    }
    return 0;
}

void gr_draw(void)
{
    struct fos_canvas save = *cv;
    int nt = 0;
    fos_clip(cv, 0, 0, gr_cols * (gr_w + gr_gap) - gr_gap, gr_view);
    fos_fill(cv, 0, 0, FOS_W, gr_view, FC(RAMP_GRAY, 0));
    for (int no = 1; no <= gr_n; no++)
    {
        if (!gr_seen(no)) continue;
        int x = (no - 1) % gr_cols * (gr_w + gr_gap), y = gr_y(no), k = gr_slot(no);
        if (k >= 0)
        {
            fos_fill_ix(cv, x, y, gr_w, gr_h, IX_TILE);
            gr[k].used = ++gr_clock;
            if (nt < GR_MAX) gr_tiles[nt++] = (struct fos_tile) { x, y, gr_w, gr_h, gr[k].px };
        }
        else
        {
            char b[16];
            snprintf(b, sizeof(b), "%d", no);
            fos_fill(cv, x, y, gr_w, gr_h, FC(RAMP_GRAY, 20));
            fos_text_c(cv, &fos_font_c42, x + gr_w / 2, y + gr_h / 2 + (gr_none[no] ? 0 : 14), b, FC(RAMP_GRAY, 90), OPAQUE, 0);
            if (gr_none[no]) fos_text_c(cv, &fos_font_md, x + gr_w / 2, y + gr_h / 2 + 32, T("Not developed"), FC(RAMP_GRAY, 170), OPAQUE, 0);
        }
        ui_spot(x, y, gr_w, gr_h, SPOT(SPOT_PRINT, no));
        if (ui_pressed(SPOT(SPOT_PRINT, no))) fos_rrect_line(cv, x, y, gr_w, gr_h, 1, 8, C_ACCENT, OPAQUE);
        else if (no == gr_cur)
        {
            fos_rrect_line(cv, x + 4, y + 4, gr_w - 8, gr_h - 8, 1, 2, FC(RAMP_GRAY, 0), OPAQUE);
            fos_rrect_line(cv, x, y, gr_w, gr_h, 1, 4, C_ACCENT, OPAQUE);
        }
    }
    *cv = save;
    fos_port_tiles(gr_tiles, nt);
}

/* the page: the grid (the Touchable look's; with the dial it is on the dial's page), or one print, which has
 * the screen's 240 colours to itself and comes up out of black */
enum { PV_GRID, PV_IN, PV_SHOW, PV_OUT, PV_NONE };
static int pv_state, pv_t, pv_to;       /* PV_OUT: 0 to the grid, or the frame that comes next */
static int pv_roll, pv_alone, pv_left;  /* leaving the film OS once it is black */
static int pv_bar, pv_bar_t, pv_have, pv_dirty;
static struct spring pv_x;              /* the print goes sideways with the finger */
#define BAR_H (ui_dial_look() ? 88 : 80)
#define BAR_MS 3000
/* MLite has no grid: a roll opens on its first print, and goes back to the darkroom. Its prints change at once,
 * through one black picture */
static int pv_sure;                     /* its RING: the roll's prints go when it is pressed once more */
#define PV_MS(ms) (ui_lite() ? 1 : (ms))

static int prints_roll_at(int from, int dir)
{
    for (int i = from; i >= 0 && i < nrolls; i += dir)
        if (has_prints(&rolls[i])) return i;
    return -1;
}

static void pv_load(int no)
{
    char path[64];
    if (pv_have) fos_print_free(&pv_print);
    fos_lab_print_path(path, sizeof(path), rolls[pv_roll].number, no);
    pv_have = fos_print_load(path, &pv_print);
    if (!pv_have)
    {
        char msg[96];
        snprintf(msg, sizeof(msg), "prints: can't load %s", path);
        fos_port_log(msg);
    }
    gr_cur = no;
    pv_x.x = pv_x.v = 0;
    pv_state = PV_IN;
    pv_t = 0;
    pv_dirty = 1;
    pv_bar_t = 0;
}

static void pv_palette(int k)
{
    static const uint8_t black[1][3] = { { 0, 0, 0 } };
    fos_port_photo(pv_have ? (const uint8_t (*)[3]) pv_print.pal : black, pv_have ? FOS_PRINT_COLOURS : 1, k);
}

/* the first frame from no on, in steps of d, that has a print; 0: there is none */
static int print_from(int no, int d)
{
    char path[64];
    for (; no >= 1 && no <= gr_n; no += d)
    {
        fos_lab_print_path(path, sizeof(path), rolls[pv_roll].number, no);
        if (!gr_none[no] && file_exists(path)) return no;
        gr_none[no] = 1;
    }
    return 0;
}

/* one print from the grid, or straight from the dial's */
static void pv_open(int no)
{
    gr_close();
    pv_sure = 0;
    ui_toast_off();
    memset(cv->px, fos_ix(FC(RAMP_GRAY, 0)), FOS_W * FOS_H);
    fos_port_present(cv->px, FOS_W, 0, FOS_H);
    pv_bar = 1;
    fos_lab_frames(rolls[pv_roll].number, pv_meta, FOS_MAX_FRAMES);
    pv_load(no);
    pv_palette(0);
}

void prints_enter(int arg)
{
    int no = arg >> 20 & 0xFF, number = arg & 0xFFFF;
    pv_alone = (arg & PRINTS_ALONE) != 0;
    pv_have = pv_left = 0;
    dk_scan();
    int i = number ? roll_index(number) : -1;
    if (i < 0 || !has_prints(&rolls[i])) i = prints_roll_at(0, 1);
    pv_roll = i;
    if (i < 0)
    {
        pv_state = PV_NONE;
        if (ui_lite()) return;
        ui_bg_plain();
        ui_to_bg(1);
        ui_top(T("Prints"));
        ui_to_bg(0);
        return;
    }
    gr_open(i);
    pv_state = PV_GRID;
    if (ui_lite())
    {
        gr_cur = 1;
        no = print_from(1, 1);
        pv_open(no ? no : 1);
        return;
    }
    memset(ui_bg, fos_ix(FC(RAMP_GRAY, 0)), FOS_W * FOS_H);
    if (no) pv_open(no);
}

void prints_leave()
{
    gr_close();
    if (pv_have) fos_print_free(&pv_print);
    if (pv_state != PV_GRID && pv_state != PV_NONE) fos_port_palette();
    pv_have = 0;
}

static void pv_out(int to, int leave)
{
    pv_to = to;
    pv_left = leave;
    pv_state = PV_OUT;
    pv_t = 0;
}

static void pv_back()
{
    if (pv_alone) ui_leave();
    else if (ui_from() == SCR_DARK || ui_from() == SCR_DEVELOP) ui_go(SCR_DARK, pv_roll >= 0 ? rolls[pv_roll].number : 0, GO_FADE);
    else ui_go(SCR_HOME, HOME_DARK, GO_FADE);
}

/* the next roll that has prints, round and round */
static int next_roll(int dir)
{
    int i = prints_roll_at(pv_roll + dir, dir);
    return i >= 0 ? i : prints_roll_at(dir > 0 ? 0 : nrolls - 1, dir);
}

/* the frame beside the one that shows, 0: there is none */
static int pv_beside(int d)
{
    int to = gr_cur + d;
    if (ui_lite()) return print_from(to, d);
    while (to >= 1 && to <= gr_n && gr_none[to]) to += d;
    return to >= 1 && to <= gr_n ? to : 0;
}

void prints_key(int k)
{
    if (k == FK_HOME && (pv_state == PV_GRID || pv_state == PV_NONE)) { ui_leave(); return; }
    switch (pv_state)
    {
        case PV_NONE:
            if (k == FK_SET && !pv_alone) ui_go(SCR_DARK, 0, GO_FADE);
            else if (k == FK_SET || k == FK_MENU || k == FK_PLAY) pv_back();
            break;
        case PV_GRID:
            switch (k)
            {
                case FK_LEFT:  gr_move(-1); break;
                case FK_RIGHT: gr_move(1); break;
                case FK_UP:    gr_move(-gr_cols); break;
                case FK_DOWN:  gr_move(gr_cols); break;
                case FK_WHEEL_L: case FK_WHEEL_R: case FK_INFO:
                {
                    int to = next_roll(k == FK_WHEEL_L ? -1 : 1);
                    if (to != pv_roll) gr_open(pv_roll = to);
                    break;
                }
                case FK_SET: if (gr_print()) pv_open(gr_cur); break;
                case FK_MENU: case FK_PLAY: pv_back(); return;
            }
            ui_clobbered = 1;
            break;
        case PV_SHOW:
        {
            if (ui_lite() && k == FK_INFO)
            {
                pv_bar_t = 0;
                pv_dirty = 1;
                if (!pv_bar) { pv_bar = 1; break; }                 /* it says first what it does */
                if (!pv_sure) { pv_sure = 1; break; }
                if (dk_clear(pv_roll, 0)) fos_port_log("prints: some could not be deleted");
                pv_out(0, 0);
                break;
            }
            if (pv_sure) { pv_sure = 0; pv_dirty = 1; if (k == FK_MENU) break; }
            int d = k == FK_LEFT || k == FK_WHEEL_L || k == FK_UP ? -1 : k == FK_RIGHT || k == FK_WHEEL_R || k == FK_DOWN ? 1 : 0;
            if (d && pv_beside(d)) pv_out(pv_beside(d), 0);
            else if (k == FK_SET || k == FK_INFO) { pv_bar = !pv_bar; pv_bar_t = 0; pv_dirty = 1; }
            else if (k == FK_MENU) pv_out(0, 0);
            else if (k == FK_PLAY || k == FK_HOME) pv_out(0, 1);
            break;
        }
    }
}

void prints_spot(int id)
{
    if (pv_state != PV_GRID || SPOT_KIND(id) != SPOT_PRINT) return;
    if (gr_touch(SPOT_AT(id))) pv_open(gr_cur);
    else ui_clobbered = 1;
}

/* the grid: up and down it scrolls, sideways the other rolls. A print: sideways the next one, down back to the
 * grid, and a touch takes the bar away or brings it */
int prints_finger(int what, const struct finger *f)
{
    static int dragged;                 /* sideways, on a print */
    int d = what != FG_DROP ? 0 : f->across ? ui_swipe(f->x - f->x0, f->vx) : ui_swipe(f->y - f->y0, f->vy);
    if (pv_state == PV_GRID)
    {
        int stopped = gr_finger(what, f);
        if (d && f->across) prints_key(d < 0 ? FK_WHEEL_R : FK_WHEEL_L);
        ui_clobbered |= what != FG_DOWN;
        return stopped;
    }
    if (what == FG_DOWN) dragged = 0;
    if (pv_state != PV_SHOW) return 0;
    switch (what)
    {
        case FG_TAP: prints_key(FK_SET); break;
        case FG_DRAG:
            if (!f->across) break;
            dragged = 1;
            if (ui_lite()) break;
            pv_x.x += pv_beside(pv_x.x + f->dx < 0 ? 1 : -1) ? f->dx : f->dx / 3.0f;
            pv_x.v = 0;
            pv_dirty = 1;
            break;
        case FG_DROP:
            if (d && dragged) prints_key(d < 0 ? FK_RIGHT : FK_LEFT);
            else if (d > 0 && !f->across) prints_key(FK_MENU);
            break;
    }
    return 0;
}

int prints_update(int dt)
{
    pv_t += dt;
    switch (pv_state)
    {
        case PV_GRID:
            if (gr_glide(dt)) { ui_clobbered = 1; return 1; }
            if (ui_settled() && gr_step()) { ui_clobbered = 1; return 1; }
            return 0;
        case PV_IN:
            pv_palette(fos_clamp(pv_t * 256 / PV_MS(160), 0, 256));
            if (pv_t >= PV_MS(160)) pv_state = PV_SHOW;
            return 1;
        case PV_OUT:
            pv_palette(fos_clamp(256 - pv_t * 256 / PV_MS(120), 0, 256));
            if (pv_t < PV_MS(120)) return 1;
            if (pv_to) { pv_load(pv_to); return 1; }
            fos_print_free(&pv_print);
            pv_have = 0;
            memset(cv->px, fos_ix(FC(RAMP_GRAY, 0)), FOS_W * FOS_H);
            fos_port_present(cv->px, FOS_W, 0, FOS_H);
            fos_port_palette();
            pv_state = PV_GRID;
            if (pv_left) ui_leave();
            else if (ui_lite()) pv_back();
            else if (ui_dial_look()) ui_go(SCR_PRINTS, rolls[pv_roll].number | (pv_alone ? PRINTS_ALONE : 0), GO_PUSH);
            else { gr_open(pv_roll); ui_clobbered = 1; }
            return 1;
        case PV_SHOW:
            if (pv_x.x && !ui_finger_on()) { spring_step(&pv_x, 0, dt, 4.0f, 1); pv_dirty = 1; }
            /* the bar goes after a while on its own */
            if (pv_bar && (pv_bar_t += dt) >= BAR_MS) { pv_bar = pv_sure = 0; pv_dirty = 1; return 1; }
            return pv_dirty;
    }
    return 0;
}

static void grid_bar()
{
    const struct fos_lab_roll *r = &rolls[pv_roll];
    int y = FOS_H - BAR_H, x = 104, w = 0;
    char b[96];
    ui_button_face(0, y, 88, BAR_H, 0, BTN_PANEL, FK_MENU);
    ui_back(44, y + BAR_H / 2, C_TEXT);
    fos_fill(cv, 88, y, FOS_W - 88, BAR_H, FC(RAMP_GRAY, 20));
    if (next_roll(1) != pv_roll) { w = 176; ui_button(FOS_W - w, y, w, BAR_H, 0, BTN_PANEL, T("Next roll"), 0, FK_INFO); }
    fos_text_fit(cv, &fos_font_lg, x, y + 36, dk_name(pv_roll), C_TEXT, OPAQUE, 0, FOS_W - x - w - 170);
    snprintf(b, sizeof(b), T(r->developed == 1 ? "Roll %d, %d print, %s" : "Roll %d, %d prints, %s"), r->number, r->developed, dk_date(pv_roll));
    fos_text_fit(cv, &fos_font_md, x, y + 64, b, SOFT, OPAQUE, 0, FOS_W - x - w - 20);
    if (gr_print())
    {
        int kw = ui_key_w(FK_SET), tw = fos_text_w(&fos_font_mdb, T("Open"), 0), rx = FOS_W - w - 20;
        fos_text_r(cv, &fos_font_mdb, rx, y + 35, T("Open"), C_ACCENT, OPAQUE, 0);
        ui_key(rx - tw - 10 - kw, y + 28, FK_SET, C_ACCENT);
    }
}

/* over a print only its own colours and 14 fixed ones are there */
static void print_bar()
{
    int y = FOS_H - BAR_H, no = gr_cur, x = 104;
    char b[96];
    if (ui_lite())
    {
        const struct lite_key k[] = { { FK_INFO, pv_sure ? T("Yes, delete") : T("Delete"), pv_sure ? 2 : 0 }, { FK_MENU, pv_sure ? T("Keep") : T("Back"), 0 } };
        if (pv_sure) snprintf(b, sizeof(b), "%s", again_loses(pv_roll) ? T("All prints? RAW files are gone") : T("All prints of this roll?"));
        else snprintf(b, sizeof(b), T("Roll %d, %d of %d"), rolls[pv_roll].number, no, gr_n);
        lite_photo_bar(pv_sure ? b : dk_name(pv_roll), pv_sure ? "" : b, k, 2);
        return;
    }
    ui_spot(0, y, 88, BAR_H, FK_MENU);
    for (int j = y; j < FOS_H; j++)
    {
        memset(&cv->px[j * cv->pitch], ui_pressed(FK_MENU) ? PX_G1 : PX_LINE, 88);
        memset(&cv->px[j * cv->pitch + 88], PX_PANEL, FOS_W - 88);
    }
    for (int i = 0; i < 14; i++)                                       /* < */
        for (int s = -1; s <= 1; s += 2) memset(&cv->px[(y + BAR_H / 2 + s * i) * cv->pitch + 38 + i], PX_WHITE, 4);
    const struct fos_lab_frame *m = no <= FOS_MAX_FRAMES ? &pv_meta[no - 1] : 0;
    ui_photo_text(&fos_font_lg, x, y + 36, dk_name(pv_roll), 0, 0);
    if (m && m->when[0])
    {
        snprintf(b, sizeof(b), "%s, %s%s%s", short_date(m->when), m->when + 11, m->fstop[0] ? ", f/" : "", m->fstop);
        ui_photo_text(&fos_font_md, x, y + 64, b, 0, 0);
    }
    snprintf(b, sizeof(b), T("of %d"), gr_n);
    int w = ui_photo_text(&fos_font_md, FOS_W - 24, y + BAR_H / 2 + 10, b, 0, 2);
    snprintf(b, sizeof(b), "%d", no);
    ui_photo_text(&fos_font_c42, FOS_W - 34 - w, y + BAR_H / 2 + 12, b, 1, 2);
}

void prints_draw()
{
    if (pv_state == PV_OUT) return;             /* what is fading out stays as it was */
    if (pv_state == PV_GRID || pv_state == PV_NONE)
    {
        if (!ui_clobbered) return;
        ui_clobbered = 0;
        ui_damage_all();
        ui_bg_restore(0, 0, FOS_W, FOS_H);
        if (pv_state == PV_GRID) { gr_draw(); grid_bar(); return; }
        if (ui_lite())
        {
            const struct lite_key k[] = { { FK_SET, pv_alone ? T("Back") : T("Darkroom"), C_ACCENT } };
            fos_text_c(cv, &fos_font_b32, 360, 210, T("No prints yet"), C_TEXT, OPAQUE, 0);
            fos_text_cfit(cv, &fos_font_md, 360, 246, T("Develop a roll and its prints show here."), SOFT, OPAQUE, 0, FOS_W - 80);
            lite_keys(k, 1);
            return;
        }
        fos_text_c(cv, &fos_font_b32, 360, 200, T("No prints yet"), C_TEXT, OPAQUE, 0);
        fos_text_cfit(cv, &fos_font_md, 360, 236, T("Develop a roll and its prints show here."), SOFT, OPAQUE, 0, FOS_W - 80);
        ui_button(210, 386, 300, 80, 12, BTN_AMBER, pv_alone ? T("Back") : T("Darkroom"), 0, FK_SET);
        return;
    }
    if (!pv_dirty && !ui_clobbered) return;
    pv_dirty = ui_clobbered = 0;
    ui_damage_all();
    ui_spots_over();
    int dx = fos_clamp((int) pv_x.x, -FOS_W, FOS_W), w = FOS_W - (dx < 0 ? -dx : dx);
    if (dx) memset(cv->px, PX_BLACK, FOS_W * FOS_H);
    if (pv_have && !dx) memcpy(cv->px, pv_print.px, FOS_W * FOS_H);
    else if (pv_have)
        for (int y = 0; y < FOS_H; y++) memcpy(&cv->px[y * FOS_W + (dx > 0 ? dx : 0)], &pv_print.px[y * FOS_W + (dx < 0 ? -dx : 0)], w);
    else
    {
        memset(cv->px, PX_BLACK, FOS_W * FOS_H);
        ui_photo_text(&fos_font_lg, 360, 220, T("Not developed"), 0, 1);
    }
    if (pv_bar) print_bar();
}
