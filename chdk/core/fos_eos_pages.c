/* fos_eos_pages.c: Home, the settings and the roll in the Classic look (fos_eos.h) */

#include "fos_eos.h"
#include "fos_pages.c"

void home_spot(int id)
{
    home_sel = SPOT_AT(id);
    home_key(FK_SET);
}

void page_spot(int id)
{
    const struct item *it = &pages[page].items[SPOT_AT(id)];
    int same = page_sel == SPOT_AT(id);
    page_sel = SPOT_AT(id);
    /* a row with more than two values is chosen first, then each touch is the next value, the first after the last */
    int turns = it->kind == IT_CHOICE && it->n > 2;
    if (turns && same && pg_get(it->setting) == it->n - 1) { pg_set(it->setting, 0); page_key(FK_NONE); }
    else if (!turns) page_key(FK_SET);
    else page_key(same ? FK_RIGHT : FK_NONE);
}

int eos_finger(int what, const struct finger *f)
{
    static int gone;                    /* rows, in this touch */
    switch (what)
    {
        case FG_DOWN: gone = 0; break;
        case FG_DRAG:
        {
            int rows = f->across ? 0 : (f->y0 - f->y) / 46;
            for (; gone < rows; gone++) ui_page_key(FK_DOWN);
            for (; gone > rows; gone--) ui_page_key(FK_UP);
            break;
        }
    }
    return 0;
}
