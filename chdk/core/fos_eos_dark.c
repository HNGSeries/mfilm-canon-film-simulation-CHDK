/* fos_eos_dark.c: the darkroom and the prints in the Classic look (fos_eos.h), and the list of its pages */

#include "fos_eos.h"
#include "fos_dark.c"

void dark_spot(int id)
{
    int same = dk_sel == SPOT_AT(id);
    dk_sel = SPOT_AT(id);
    dark_key(same || is_waiting(&rolls[dk_sel]) ? FK_SET : FK_NONE);
}

/* a dimmed screen lights up wherever it is touched */
static int developing_finger(int what, const struct finger *f)
{
    if (what == FG_TAP && dv_dimmed) develop_key(FK_INFO);
    return 0;
}

/* a swipe is the next one, or the one before; down it is back; a touch goes into the sheet's print and out again */
static int print_finger(int what, const struct finger *f)
{
    if (what == FG_DROP && !f->across && ui_swipe(f->y - f->y0, f->vy) > 0) { prints_key(FK_MENU); return 0; }
    int d = what == FG_DROP && f->across ? ui_swipe(f->x - f->x0, f->vx) : 0;
    if (what == FG_TAP) prints_key(FK_SET);
    else if (d) prints_key(d < 0 ? FK_RIGHT : FK_LEFT);
    return 0;
}

const struct fos_page fos_eos_pages[SCR_DIAL] =
{
    [SCR_HOME]    = { home_enter, 0, home_key, home_update, home_draw, home_spot, eos_finger, 0 },
    [SCR_PAGE]    = { page_enter, 0, page_key, page_update, page_draw, page_spot, eos_finger, 0 },
    [SCR_ROLL]    = { roll_enter, 0, roll_key, roll_update, roll_draw, 0, 0, 0 },
    [SCR_DARK]    = { dark_enter, 0, dark_key, dark_update, dark_draw, dark_spot, eos_finger, 0 },
    [SCR_DEVELOP] = { develop_enter, develop_leave, develop_key, develop_update, develop_draw, 0, developing_finger, 0 },
    [SCR_PRINTS]  = { prints_enter, prints_leave, prints_key, prints_update, prints_draw, 0, print_finger, 0 },
};
