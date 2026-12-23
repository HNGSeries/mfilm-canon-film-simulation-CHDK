/* fos_home.inc: Home, the roll and the settings of the Touchable look on a PowerShot, at the end of
 * fos_pages.c, whose keys, springs and settings they are drawn for (fos_touch.h). Then the settings as the
 * dial has them. */

/* ---------------------------------------------------------------- home */

/* The roll in the camera on the left, a button to its page; on the right a button for each place to go, the
 * thing to do next on top. */
enum { HA_SHOOT, HA_LOAD, HA_END, HA_FILM, HA_DARK, HA_SETTINGS };
#define H_MAX   4
#define CARD_X  16
#define CARD_Y  68
#define CARD_W  268
#define CARD_H  396
#define CAN_FLOOR (CARD_Y + 226)
#define CAN_SCALE 236
#define LIST_X  300
#define LIST_W  404
#define LIST_GAP 8

static int home_rows[H_MAX], home_n;
static int home_sel;
static struct spring home_hl;
static int home_t, home_spun;
enum { HD_CAN = 1, HD_LIST = 2, HD_ALL = 4 };
static int home_dirty;
static char home_dark[48];              /* what waits in the darkroom */

static int home_h() { return (CARD_H + LIST_GAP) / home_n - LIST_GAP; }
static float home_y(float i) { return CARD_Y + i * (home_h() + LIST_GAP); }
#define SPOT_ROW 1                      /* a row, here and in the settings */

static void home_layout(int want)
{
    static const uint8_t rows[3][H_MAX] = { { HA_LOAD, HA_DARK, HA_SETTINGS }, { HA_SHOOT, HA_FILM, HA_DARK, HA_SETTINGS },
                                            { HA_END, HA_FILM, HA_DARK, HA_SETTINGS } };
    const uint8_t *r = rows[!ui_roll.loaded ? 0 : roll_done() ? 2 : 1];
    home_n = ui_roll.loaded ? 4 : 3;
    home_sel = 0;
    for (int i = 0; i < home_n; i++)
    {
        home_rows[i] = r[i];
        if ((want == HOME_FILM && r[i] == HA_FILM) || (want == HOME_DARK && r[i] == HA_DARK) || (want == HOME_SETTINGS && r[i] == HA_SETTINGS))
            home_sel = i;
    }
}

static void card_canister()
{
    if (!ui_roll.loaded) return;
    struct fos_can_pose p = { (CARD_X + CARD_W / 2 - 20) * 256, CAN_FLOOR, CAN_SCALE, 0, 256, 256, 60, 0, 0 };
    p.rot = (int) ((int64_t) home_t * 65536 / 24000);   /* a turn in 24 s */
    fos_can_draw(cv, ui_can(ui_roll.film), &p);
}

static void home_card()
{
    int cx = CARD_X + CARD_W / 2, y = CARD_Y + 272;
    char b[96];
    fos_rrect(cv, CARD_X, CARD_Y, CARD_W, CARD_H, 16, FC(RAMP_GRAY, 16), OPAQUE);
    ui_spot(CARD_X, CARD_Y, CARD_W, CARD_H, ui_roll.loaded ? FK_LEFT : SPOT(SPOT_ROW, 0));      /* 0: load a film */
    if (!ui_roll.loaded)
    {
        fos_rrect_line(cv, cx - 44, CARD_Y + 72, 88, 146, 14, 2, FC(RAMP_GRAY, 70), OPAQUE);
        fos_text_cfit(cv, &fos_font_lg, cx, y, T("No film"), C_TEXT, OPAQUE, 0, CARD_W - 24);
        ui_text_wrap(&fos_font_md, CARD_X + 20, y + 34, 25, CARD_W - 40, 2, T("Load a roll to start shooting"), FC(RAMP_GRAY, 190));
        return;
    }
    ui_key(CARD_X + 12, CARD_Y + 26, FK_LEFT, C_TEXT2);
    snprintf(b, sizeof(b), T("ROLL %03d"), ui_roll.number);
    fos_text_c(cv, &fos_font_mdb, cx, y, b, C_ACCENT, OPAQUE, 40);
    ui_text_cin(cx, y + 34, fos_films[ui_roll.film].name, C_TEXT, CARD_W - 20);
    int n = ui_roll.exposures, shot = ui_roll.shot, w = CARD_W - 40, x = CARD_X + 20;
    fos_rrect(cv, x - 4, y + 48, w + 8, 24, 4, FC(RAMP_GRAY, 5), OPAQUE);
    for (int i = 0; i < n; i++)
    {
        int xa = x + i * w / n, xb = x + (i + 1) * w / n - (n > 24 ? 1 : 2);
        fos_fill(cv, xa, y + 53, xb - xa, 14, i < shot ? C_ACCENT : FC(RAMP_GRAY, 46));
    }
    if (shot < n) snprintf(b, sizeof(b), T("%d shot, %d left"), shot, n - shot);
    else snprintf(b, sizeof(b), "%s", T("All shot"));
    fos_text_cfit(cv, &fos_font_md, cx, y + 102, b, FC(RAMP_GRAY, 200), OPAQUE, 0, CARD_W - 24);
}

static void home_bake()
{
    ui_bg_plain();
    ui_to_bg(1);
    ui_brand();
    ui_clock(37, C_TEXT);
    home_card();
    ui_to_bg(0);
}

void home_enter(int arg)
{
    fos_port_roll(&ui_roll);
    home_layout(arg);
    home_hl.x = home_sel; home_hl.v = 0;
    home_t = home_spun = 0;
    int waiting, prints;
    dk_count(&waiting, &prints);
    if (waiting) snprintf(home_dark, sizeof(home_dark), T(waiting > 1 ? "%d rolls to develop" : "%d roll to develop"), waiting);
    else snprintf(home_dark, sizeof(home_dark), prints ? T(prints > 1 ? "Prints of %d rolls" : "Prints of %d roll") : T("Develop your rolls"), prints);
    if (ui_roll.loaded) ui_can(ui_roll.film);
    home_dirty = HD_ALL;
    home_bake();
}

static void home_open(int action)
{
    switch (action)
    {
        case HA_SHOOT:    ui_leave(); break;
        case HA_LOAD:
        case HA_FILM:     ui_go(SCR_SHELF, 1, GO_PUSH); break;
        case HA_END:      ui_go(SCR_ROLL, 1, GO_PUSH); break;      /* with its question up */
        case HA_DARK:     ui_go(SCR_DARK, 0, GO_PUSH); break;
        case HA_SETTINGS: ui_go(SCR_PAGE, PAGE_SETTINGS, GO_PUSH); break;
    }
}

void home_key(int k)
{
    switch (k)
    {
        case FK_UP: case FK_WHEEL_L:   home_sel = (home_sel + home_n - 1) % home_n; break;
        case FK_DOWN: case FK_WHEEL_R: home_sel = (home_sel + 1) % home_n; break;
        case FK_SET: case FK_RIGHT:    home_open(home_rows[home_sel]); break;
        case FK_LEFT: if (ui_roll.loaded) ui_go(SCR_ROLL, 0, GO_PUSH); break;
        case FK_INFO: home_open(HA_SETTINGS); break;
        case FK_PLAY: ui_go(SCR_PRINTS, 0, GO_FADE); break;
        case FK_MENU: case FK_HOME: ui_leave(); break;
    }
}

void home_spot(int id)
{
    if (SPOT_KIND(id) != SPOT_ROW) return;
    home_sel = SPOT_AT(id);
    home_dirty |= HD_LIST;
    home_open(home_rows[home_sel]);
}

int home_update(int dt)
{
    home_t += dt;
    if (home_hl.x != home_sel && (spring_step(&home_hl, home_sel, dt, 3.4f, 0.86f), 1)) home_dirty |= HD_LIST;
    /* it turns slowly: a dozen frames a second look smooth */
    if (ui_roll.loaded && home_t - home_spun >= 80) { home_spun = home_t; home_dirty |= HD_CAN; }
    return home_dirty != 0;
}

static void home_row(int i, int lit)
{
    const char *title = "", *sub = "";
    char sb[160], tb[64];
    int y = (int) home_y(i), h = home_h(), icon = ICON_FILM, x = LIST_X + 24;
    switch (home_rows[i])
    {
        case HA_SHOOT:
            icon = -1;
            title = T("Shoot");
            snprintf(sb, sizeof(sb), T("%s, frame %d"), fos_films[ui_roll.film].name, ui_roll.shot + 1);
            sub = sb;
            break;
        case HA_LOAD: title = T("Load film"); sub = T("Choose a film"); break;
        case HA_END:
            icon = ICON_ROLL;
            snprintf(tb, sizeof(tb), ui_realistic() ? T("Rewind roll %03d") : T("Develop roll %03d"), ui_roll.number);
            title = tb;
            sub = T("All frames are shot");
            break;
        case HA_FILM:
            title = roll_done() ? T("Load a new film") : T("Change film");
            sub = roll_done() ? T("This roll waits in the darkroom") : ui_realistic() ? T("Rewinds this roll first") : T("Finishes this roll first");
            break;
        case HA_DARK: icon = ICON_PRINTS; title = T("Darkroom"); sub = home_dark; break;
        case HA_SETTINGS: icon = ICON_SYSTEM; title = T("Settings"); sub = T("Look, viewfinder, prints"); break;
    }
    fcol ink = lit ? FC(RAMP_GRAY, 12) : C_TEXT, soft = lit ? ink : FC(RAMP_GRAY, 190);
    if (icon < 0) ui_camera(x + 14, y + h / 2, ink);
    else ui_icon(icon, x + 14, y + h / 2, ink, OPAQUE);
    int kw = ui_key_w(FK_SET), room = LIST_W - 24 - 52 - 24;
    fos_text_fit(cv, &fos_font_lg, x + 52, y + h / 2 - 3, title, ink, OPAQUE, 0, room - kw - 12);
    fos_text_fit(cv, &fos_font_md, x + 52, y + h / 2 + 25, sub, soft, OPAQUE, 0, room - kw - 12);
    if (lit) ui_key(LIST_X + LIST_W - 20 - kw, y + h / 2, FK_SET, ink);
    else ui_chevron(LIST_X + LIST_W - 30, y + h / 2, 0, 10, FC(RAMP_GRAY, 150), OPAQUE);
}

static void home_list()
{
    int h = home_h(), y = (int) (home_y(home_hl.x) + 0.5f);
    for (int i = 0; i < home_n; i++)
    {
        int id = SPOT(SPOT_ROW, i);
        fos_rrect(cv, LIST_X, (int) home_y(i), LIST_W, h, 14, FC(RAMP_GRAY, ui_pressed(id) ? 58 : 28), OPAQUE);
        ui_spot(LIST_X, (int) home_y(i), LIST_W, h, id);
        home_row(i, 0);
    }
    /* the one chosen: amber, gliding from row to row, and what it is over is written dark on it */
    ui_button_face(LIST_X, y, LIST_W, h, 14, BTN_AMBER, FK_SET);
    struct fos_canvas save = *cv;
    fos_clip(cv, LIST_X, y, LIST_X + LIST_W, y + h);
    for (int i = 0; i < home_n; i++) home_row(i, 1);
    *cv = save;
}

void home_draw()
{
    int what = ui_clobbered ? HD_ALL : home_dirty;
    home_dirty = 0;
    struct fos_canvas save = *cv;
    if (what & HD_ALL)
    {
        ui_clobbered = 0;
        ui_bg_restore(0, 0, FOS_W, FOS_H);
        ui_damage_all();
        what = HD_CAN | HD_LIST;
        if (ui_pressed(FK_LEFT)) fos_rrect_line(cv, CARD_X, CARD_Y, CARD_W, CARD_H, 16, 3, C_ACCENT, OPAQUE);
    }
    if (what & HD_CAN)
    {
        int y0 = CARD_Y + 44;
        ui_bg_restore(CARD_X, y0, CARD_W, CARD_Y + 254 - y0);
        fos_clip(cv, CARD_X, CARD_Y, CARD_X + CARD_W, CARD_Y + 254);
        card_canister();
        *cv = save;
        ui_damage(y0 - 24, CARD_Y + 254);
    }
    if (what & HD_LIST)
    {
        ui_bg_restore(LIST_X, CARD_Y, LIST_W, CARD_H);
        fos_clip(cv, LIST_X, CARD_Y, LIST_X + LIST_W, CARD_Y + CARD_H);
        home_list();
        *cv = save;
        ui_damage(CARD_Y, CARD_Y + CARD_H);
    }
}

/* ---------------------------------------------------------------- settings */

static int opt_count(const struct item *it);
static int opt_at(const struct item *it);
static const char *opt_text(const struct item *it, int k, char *b, int size);
static const char *opt_note(const struct item *it, int k);
static void opt_pick(const struct item *it, int k);

static int rows_n() { return picking ? opt_count(&pages[page].items[page_sel]) : pages[page].n; }
static int rows_at() { return picking ? opt_at(&pages[page].items[page_sel]) : page_sel; }

static void page_bake()
{
    ui_bg_plain();
    ui_to_bg(1);
    ui_top(T(picking ? pages[page].items[page_sel].label : pages[page].title));
    fos_rrect(cv, PV_X, PV_Y, PV_W, PV_H, 16, FC(RAMP_GRAY, 16), OPAQUE);
    ui_to_bg(0);
}

static void value_text(const struct item *it, char *v, int size)
{
    int k = item_value(it);
    v[0] = 0;
    if (it->setting == FS_LANG) snprintf(v, size, "%s", k > 0 && k <= FOS_NLANG ? fos_lang_name(k - 1) : T("Auto"));
    else if (it->kind == IT_CHOICE) snprintf(v, size, "%s", T(it->choices[fos_clamp(k, 0, it->n - 1)]));
    else if (it->kind == IT_TOGGLE) snprintf(v, size, "%s", k ? T("On") : T("Off"));
    else if (it->kind == IT_LEVEL) snprintf(v, size, "%s%d", k > 0 ? "+" : k < 0 ? T_NDASH : "", k < 0 ? -k : k);
    else if (it->kind == IT_INFO && it->setting == -2) snprintf(v, size, "%s", fos_port_version());
}

static void toggle(int rx, int cy, float k)
{
    int w = 68, h = 38, x = rx - w;
    fos_rrect(cv, x, cy - h / 2, w, h, h / 2, k > 0.5f ? C_ACCENT : FC(RAMP_GRAY, 78), OPAQUE);
    fos_disc(cv, (x + h / 2) * 256 + (int) (k * (w - h) * 256), cy * 256, 15 * 256, FC(RAMP_GRAY, 250), OPAQUE);
}

static void page_row(const struct item *it, int i, int y, int sel)
{
    static const struct fos_font *const f[] = { &fos_font_s23, &fos_font_mdb, &fos_font_sm, 0 };
    int base = y + P_ROW_H / 2 + 8, rx = P_X + P_W - 20, room = P_W - 44;
    fcol soft = sel ? C_TEXT : FC(RAMP_GRAY, 210);
    char v[96], b[96];
    value_text(it, v, sizeof(v));
    if (it->kind == IT_TOGGLE) { toggle(rx, y + P_ROW_H / 2, knob[i].x); room -= 80; }
    else if (it->kind == IT_ACTION || it->kind == IT_PAGE) { ui_chevron(rx - 8, y + P_ROW_H / 2, 0, 10, sel ? C_ACCENT : C_TEXT2, OPAQUE); room -= 32; }
    else if (v[0])
    {
        int more = sel && (it->kind == IT_CHOICE || it->kind == IT_LEVEL) ? 22 : 0;
        if (more) ui_chevron(rx - 6, y + P_ROW_H / 2, 0, 8, C_ACCENT, OPAQUE);
        rx -= more;
        int w = fos_text_r(cv, &fos_font_s23, rx, base, v, it->kind == IT_INFO ? C_TEXT2 : C_ACCENT, OPAQUE, 0);
        if (more) ui_chevron(rx - w - 16, y + P_ROW_H / 2, 2, 8, C_ACCENT, OPAQUE);
        room -= w + 2 * more + 12;
    }
    /* the language's row says what it is in English as well, for whoever cannot read the language set */
    if (it->setting == FS_LANG && it->kind == IT_CHOICE && fos_lang_now() != FOS_LANG_EN) snprintf(b, sizeof(b), "%s / Language", T(it->label));
    else snprintf(b, sizeof(b), "%s", T(it->label));
    ui_text_in(f, P_X + 22, base, b, soft, OPAQUE, room);
}

/* A setting with more than two options, once its row is touched: they are the rows, the panel beside them
 * shows what the one picked does, and < is back to the settings. */
static void option_row(const struct item *it, int k, int y, int on)
{
    char b[96];
    const char *note = opt_note(it, k);
    int cy = y + P_ROW_H / 2, room = P_W - 22 - 64;
    fos_text_fit(cv, &fos_font_s23, P_X + 22, note ? cy - 4 : cy + 8, opt_text(it, k, b, sizeof(b)), on ? C_ACCENT : C_TEXT, OPAQUE, 0, room);
    if (note) fos_text_fit(cv, &fos_font_md, P_X + 22, cy + 22, note, FC(RAMP_GRAY, 196), OPAQUE, 0, room);
    if (on) ui_tick(P_X + P_W - 34, cy, 12, C_ACCENT);
}

static void pick_open(int on)
{
    static int top;                     /* of the settings, meanwhile */
    if (on) top = page_top;
    picking = on;
    page_top = on ? fos_clamp(rows_at() - P_ROWS / 2, 0, rows_n() > P_ROWS ? rows_n() - P_ROWS : 0) : top;
    page_hl.x = rows_at(); page_hl.v = 0;
    page_scroll.x = page_top; page_scroll.v = 0;
    roll.runs = 0;
    page_bake();
    page_damage(D_ALL);
}

static void pick_option(int k)
{
    const struct item *it = &pages[page].items[page_sel];
    opt_pick(it, fos_clamp(k, 0, opt_count(it) - 1));
    if (page_settled()) page_bake();
    page_damage(D_ALL);
}

static void pick_key(int k)
{
    switch (k)
    {
        case FK_UP: case FK_LEFT: case FK_WHEEL_L:    pick_option(rows_at() - 1); break;
        case FK_DOWN: case FK_RIGHT: case FK_WHEEL_R: pick_option(rows_at() + 1); break;
        case FK_HOME: case FK_PLAY: ui_leave(); return;
        default: pick_open(0); return;
    }
    if (rows_at() < page_top) page_top = rows_at();
    if (rows_at() >= page_top + P_ROWS) page_top = rows_at() - P_ROWS + 1;
}

void page_spot(int id)
{
    if (SPOT_KIND(id) != SPOT_ROW) return;
    if (picking) { pick_option(SPOT_AT(id)); return; }
    page_sel = SPOT_AT(id);
    if (opt_count(&pages[page].items[page_sel]) > 2) pick_open(1);
    else { page_key(FK_SET); page_damage(D_LIST | D_PREV); }
}

int page_finger(int what, const struct finger *f)
{
    float last = rows_n() > P_ROWS ? rows_n() - P_ROWS : 0;
    switch (what)
    {
        case FG_DOWN: return ui_roll_stop(&roll, &page_scroll);
        case FG_DRAG: if (!f->across) ui_roll_by(&roll, &page_scroll, -f->dy / (float) P_ROW_H, 0, last); break;
        case FG_DROP: ui_roll_off(&roll, &page_scroll, f->across ? 0 : -f->vy / P_ROW_H, 0, last, 1); page_top = (int) roll.goal; break;
    }
    page_damage(D_LIST);
    return 0;
}

/* the picture of a setting, at the top of the panel, and how high it is (0: it has none) */
static int preview(const struct item *it)
{
    int st = it->kind == IT_ACTION || it->kind == IT_PAGE || it->kind == IT_INFO ? -100 : it->setting;
    int h = page == PAGE_SCREEN || (it->kind == IT_PAGE && it->setting == PAGE_SCREEN) ? 216
          : it->kind == IT_INFO && it->setting == -3 ? PV_H
          : st == FS_STAMP ? 172
          : st == VS_FINDER || st == FS_LEDS || st == FS_FOCUS || st == FS_WIND || st == FS_HUD_BATT ? 170 : 0;
    struct fos_canvas save = *cv;
    fos_clip(cv, PV_X, PV_Y, PV_X + PV_W, PV_Y + h);
    if (h == 216) preview_chart();
    else if (h == PV_H) preview_support();
    else if (h == 172) preview_stamp();
    else if (h) preview_finder();
    *cv = save;
    return h;
}

static void page_panel(const struct item *it)
{
    char hb[280], v[96], t[160];
    int y = PV_Y + preview(it), x = PV_X + 16, w = PV_W - 32;
    if (y == PV_Y + PV_H) return;
    value_text(it, v, sizeof(v));
    snprintf(t, sizeof(t), v[0] && it->kind != IT_INFO ? "%s: %s" : "%s", T(it->label), v);
    y += 38;
    y += 30 * ui_text_wrap(&fos_font_lg, x, y, 30, w, 2, t, C_TEXT) + 2;
    if (it->kind == IT_CHOICE && it->setting == FS_SIZE) y += 25 * ui_text_wrap(&fos_font_md, x, y, 25, w, 2, opt_note(it, opt_at(it)), C_ACCENT) + 6;
    ui_text_wrap(&fos_font_md, x, y, 25, w, (PV_Y + PV_H - 10 - y) / 25 + 1, help_of(it, hb, sizeof(hb)), FC(RAMP_GRAY, 196));
}

void page_draw()
{
    const struct item *items = pages[page].items;
    int n = rows_n(), at = rows_at(), what = ui_clobbered ? D_ALL : pg_dirty;
    pg_dirty = 0;
    if (what & D_ALL)
    {
        ui_clobbered = 0;
        ui_damage_all();
        ui_bg_restore(0, 0, FOS_W, FOS_H);
        what = D_LIST | D_PREV;
    }
    else
    {
        if (what & D_LIST) ui_bg_restore(0, P_LIST_Y, PV_X, P_ROWS * P_ROW_H);
        if (what & D_PREV) ui_bg_restore(PV_X, PV_Y, PV_W, PV_H);
    }
    if (what & D_PREV) page_panel(&items[page_sel]);
    if (!(what & D_LIST)) return;
    struct fos_canvas save = *cv;
    fos_clip(cv, 0, P_LIST_Y, PV_X, P_LIST_Y + P_ROWS * P_ROW_H);
    float top = page_scroll.x;
    int hy = P_LIST_Y + (int) ((page_hl.x - top) * P_ROW_H + 0.5f);
    fos_rrect(cv, P_X, hy, P_W, P_ROW_H, 12, FC(RAMP_GRAY, 40), OPAQUE);
    fos_rrect(cv, P_X, hy + 14, 4, P_ROW_H - 28, 2, C_ACCENT, OPAQUE);
    for (int i = 0; i < n; i++)
    {
        int y = P_LIST_Y + (int) ((i - top) * P_ROW_H + 0.5f);
        if (y <= P_LIST_Y - P_ROW_H || y >= P_LIST_Y + P_ROWS * P_ROW_H) continue;
        ui_spot(P_X, y, P_W, P_ROW_H, SPOT(SPOT_ROW, i));
        if (ui_pressed(SPOT(SPOT_ROW, i))) fos_rrect(cv, P_X, y, P_W, P_ROW_H, 12, FC(RAMP_GRAY, 58), OPAQUE);
        if (picking) option_row(&items[page_sel], i, y, i == at);
        else page_row(&items[i], i, y, i == at);
        if (i < n - 1 && i != at && i + 1 != at) fos_fill(cv, P_X + 22, y + P_ROW_H, P_W - 44, 1, FC(RAMP_GRAY, 38));
    }
    *cv = save;
    /* how far down the list is */
    if (n > P_ROWS)
    {
        int h = P_ROWS * P_ROW_H, bh = h * P_ROWS / n;
        fos_rrect(cv, 446, P_LIST_Y, 4, h, 2, FC(RAMP_GRAY, 34), OPAQUE);
        fos_rrect(cv, 446, P_LIST_Y + (int) (clampf(top, 0, n - P_ROWS) * h / n), 4, bh, 2, FC(RAMP_GRAY, 130), OPAQUE);
    }
}

/* ---------------------------------------------------------------- the roll */

#define R_X 376
#define R_W 328
static void roll_bake()
{
    ui_bg_plain();
    ui_to_bg(1);
    ui_top(T("Roll"));
    ui_to_bg(0);
}

void roll_draw()
{
    char b[200];
    if (!ui_clobbered && sheet.x <= 0 && !roll_sheet_drawn && !rewinding)
    {
        /* only the dial turns */
        struct fos_canvas save = *cv;
        ui_bg_restore(DIAL_BOX_X0, DIAL_BOX_Y0, DIAL_BOX_X1 - DIAL_BOX_X0, DIAL_BOX_Y1 - DIAL_BOX_Y0);
        fos_clip(cv, DIAL_BOX_X0, DIAL_BOX_Y0, DIAL_BOX_X1, DIAL_BOX_Y1);
        counter_dial(dial.x);
        *cv = save;
        return;
    }
    ui_clobbered = 0;
    ui_damage_all();
    roll_sheet_drawn = sheet.x > 0;
    ui_bg_restore(0, 0, FOS_W, FOS_H);
    counter_dial(dial.x);
    if (!ui_roll.loaded)
    {
        fos_text_fit(cv, &fos_font_b32, R_X, 130, T("No film"), C_TEXT, OPAQUE, 0, R_W);
        ui_text_wrap(&fos_font_md, R_X, 164, 26, R_W, 3, T("Load a roll to start shooting"), FC(RAMP_GRAY, 196));
        ui_button(R_X, 386, R_W, 80, 12, BTN_AMBER, T("Load film"), 0, FK_SET);
        return;
    }
    const struct fos_film *f = &fos_films[ui_roll.film];
    snprintf(b, sizeof(b), T("ROLL %03d"), ui_roll.number);
    fos_text(cv, &fos_font_mdb, R_X, 98, b, C_ACCENT, OPAQUE, 40);
    static const struct fos_font *const nf[] = { &fos_font_b32, &fos_font_lg, 0 };
    ui_text_in(nf, R_X, 134, f->name, C_TEXT, OPAQUE, R_W);
    snprintf(b, sizeof(b), "%s, ISO %d", f->process, f->box_iso);
    fos_text_fit(cv, &fos_font_md, R_X, 164, b, FC(RAMP_GRAY, 200), OPAQUE, 0, R_W);

    /* the last frames, newest first */
    int y = 212, n = ui_roll.nrecent < 4 ? ui_roll.nrecent : 4;
    fos_text(cv, &fos_font_mdb, R_X, y, n ? T("Last frames") : T("No frame yet"), FC(RAMP_GRAY, 170), OPAQUE, 0);
    fos_fill(cv, R_X, y + 12, R_W, 1, FC(RAMP_GRAY, 50));
    for (int i = 0; i < n; i++)
    {
        y += i ? 32 : 42;
        snprintf(b, sizeof(b), "%d", ui_roll.recent[i].no);
        fos_text(cv, &fos_font_s23, R_X, y, b, C_TEXT, OPAQUE, 0);
        fos_text(cv, &fos_font_md, R_X + 72, y, ui_roll.recent[i].time, FC(RAMP_GRAY, 200), OPAQUE, 0);
        snprintf(b, sizeof(b), "f/%s", ui_roll.recent[i].fstop);
        fos_text(cv, &fos_font_md, R_X + 188, y, b, FC(RAMP_GRAY, 200), OPAQUE, 0);
    }
    int left = ui_roll.exposures - ui_roll.shot, bw = (R_W - 14) / 2;
    const char *finish = ui_realistic() ? T("Rewind roll") : T("Finish roll");
    if (left > 0)
    {
        ui_button(R_X, 386, bw, 80, 12, BTN_PANEL, finish, 0, FK_INFO);
        ui_button(R_X + bw + 14, 386, bw, 80, 12, BTN_AMBER, T("Shoot"), 0, FK_SET);
    }
    else ui_button(R_X, 386, R_W, 80, 12, BTN_AMBER, finish, 0, FK_SET);

    char body[320];
    if (left > 0)
    {
        snprintf(b, sizeof(b), ui_realistic() ? T("Rewind roll %03d?") : T("Finish roll %03d?"), ui_roll.number);
        snprintf(body, sizeof(body), T(left > 1 ? "%d frames stay unexposed." : "%d frame stays unexposed."), left);
    }
    else
    {
        snprintf(b, sizeof(b), T("Roll %03d is finished"), ui_roll.number);
        snprintf(body, sizeof(body), "%s", T("Develop it now, or load a new roll first."));
    }
    ui_ask(sheet.x, b, body, T("Develop now"), T("New roll"), left > 0 ? T("Cancel") : T("Not now"), BTN_AMBER);
}

/* ---------------------------------------------------------------- the settings as the dial has them */

/* every page's rows one after another, without those that only lead to a page */
#define ST_MAX 40
static const struct item *st_items[ST_MAX];
static int st_n;

int st_count(void)
{
    pages_fit();
    st_n = 0;
    for (int p = 0; p < PAGE_COUNT; p++)
    {
        if (p == PAGE_LENS) continue;
        for (int i = 0; i < pages[p].n && st_n < ST_MAX; i++)
        {
            const struct item *it = &pages[p].items[i];
            if (it->kind == IT_PAGE) continue;
            if (ui_lite() && it->kind == IT_TOGGLE && (it->setting == FS_FADE || it->setting == FS_BOOTANIM)) continue;    /* it has neither */
            st_items[st_n++] = it;
        }
    }
    return st_n;
}

const char *st_label(int i) { return T(st_items[i]->label); }

const char *st_help(int i)
{
    static char b[280];
    return help_of(st_items[i], b, sizeof(b));
}

/* what an item can be set to, from the top of a list down */
static int opt_count(const struct item *it)
{
    return it->kind == IT_TOGGLE ? 2 : it->kind == IT_CHOICE ? it->n : it->kind == IT_LEVEL ? 2 * FOS_SCR_STEPS + 1 : 0;
}

static const char *opt_text(const struct item *it, int k, char *b, int size)
{
    if (it->kind == IT_TOGGLE) return k ? T("Off") : T("On");
    if (it->kind == IT_LEVEL)
    {
        int v = FOS_SCR_STEPS - k;
        snprintf(b, size, "%s%d", v > 0 ? "+" : v < 0 ? T_NDASH : "", v < 0 ? -v : v);
        return b;
    }
    if (it->setting == FS_LANG) return k ? fos_lang_name(k - 1) : T("Auto");
    return T(it->choices[k]);
}

static const char *opt_note(const struct item *it, int k)
{
    static const char *const finder[] = { N_("LEDs and a needle, like an SLR"), N_("A small readout in the corner"),
                                          N_("Bright frame lines"), N_("Only the picture and the frame"), N_("Canon's own screen") };
    static const char *const mode[] = { N_("A finished roll can be developed"), N_("A finished roll is rewound first") };
    static const char *const iso[] = { N_("Turn it as you like"), N_("It stays at the film's") };
    static char sizes[FOS_SIZES][64];
    if (it->kind != IT_CHOICE) return 0;
    switch (it->setting)
    {
        case VS_FINDER:   return T(finder[k]);
        case FS_LOOK:     return T(ui_look_note(ui_look_at(k)));
        case FS_MODE:     return T(mode[k]);
        case FS_ISO_LOCK: return T(iso[k]);
        case FS_SIZE:     dk_size_note(sizes[k], sizeof(sizes[k]), k); return sizes[k];
    }
    return 0;
}

static int opt_at(const struct item *it)
{
    int v = item_value(it);
    return it->kind == IT_TOGGLE ? !v : it->kind == IT_LEVEL ? FOS_SCR_STEPS - v : v;
}

static void opt_pick(const struct item *it, int k)
{
    if (k < 0 || k >= opt_count(it) || k == opt_at(it)) return;
    pg_set(it->setting, it->kind == IT_TOGGLE ? !k : it->kind == IT_LEVEL ? FOS_SCR_STEPS - k : k);
    if (it->setting == FS_SHARP && !k && !pg_get(FS_SHARP)) ui_toast(T("Not enough memory now"));
}

int st_options(int i) { return opt_count(st_items[i]); }
const char *st_option(int i, int k, char *b, int size) { return opt_text(st_items[i], k, b, size); }
const char *st_note(int i, int k) { return opt_note(st_items[i], k); }
int st_at(int i) { return opt_at(st_items[i]); }

/* what an item without options says beside its name: the version */
const char *st_value(int i, char *b, int size)
{
    b[0] = 0;
    if (st_items[i]->kind == IT_INFO) value_text(st_items[i], b, size);
    return b;
}

void st_pick(int i, int k) { opt_pick(st_items[i], k); page_settled(); }

const char *st_action(int i)
{
    const struct item *it = st_items[i];
    return it->kind == IT_ACTION ? T(it->label) : 0;
}

void st_do(int i) { page_action(st_items[i]); }

/* the codes of the page that asks for a coffee, or which M-Film this is, across w from (x, y) down; how high that is,
 * 0: another setting, or none */
int st_codes(int i, int x, int y, int w)
{
    if (st_items[i]->kind == IT_INFO && st_items[i]->setting == -2)
    {
        char b[64];
        snprintf(b, sizeof(b), FOS_NAME " %s", fos_port_version());
        fos_text_fit(cv, &fos_font_b32, x, y + 34, b, C_TEXT, OPAQUE, 0, w);
        fos_text_fit(cv, &fos_font_s23, x, y + 66, fos_port_model(), C_ACCENT, OPAQUE, 0, w);
        return 76;
    }
    if (st_items[i]->kind != IT_INFO || st_items[i]->setting != -3) return 0;
    if (nqr < 0) qr_load();
    if (nqr <= 0) return 0;
    int each = w / nqr, side = each < 236 ? each - 16 : 220;
    for (int k = 0; k < nqr; k++) draw_qr(&qrs[k], x + each * k + each / 2, y + side / 2, side / (qrs[k].n + 4), y + side + 26);
    return side + 40;
}
