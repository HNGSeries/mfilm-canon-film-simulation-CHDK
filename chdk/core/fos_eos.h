/* fos_eos.h: M-Film's own pages as the EOS cameras have them, for the Classic look. fos_eos_pages.c and
 * fos_eos_dark.c compile fos_pages.c and fos_dark.c a second time without what makes them Touchable
 * (FOS_EOS_PAGES, fos_ui.h), under these names. */

#ifndef _fos_eos_h_
#define _fos_eos_h_

#define FOS_EOS_PAGES

#define home_enter       eos_home_enter
#define home_key         eos_home_key
#define home_update      eos_home_update
#define home_draw        eos_home_draw
#define home_spot        eos_home_spot
#define page_enter       eos_page_enter
#define page_key         eos_page_key
#define page_update      eos_page_update
#define page_draw        eos_page_draw
#define page_spot        eos_page_spot
#define roll_enter       eos_roll_enter
#define roll_key         eos_roll_key
#define roll_update      eos_roll_update
#define roll_draw        eos_roll_draw
#define dark_first       eos_dark_first
#define dark_free        eos_dark_free
#define dark_enter       eos_dark_enter
#define dark_key         eos_dark_key
#define dark_update      eos_dark_update
#define dark_draw        eos_dark_draw
#define dark_spot        eos_dark_spot
#define dark_queue_clear eos_dark_queue_clear
#define dark_queue_add   eos_dark_queue_add
#define develop_enter    eos_develop_enter
#define develop_leave    eos_develop_leave
#define develop_key      eos_develop_key
#define develop_update   eos_develop_update
#define develop_draw     eos_develop_draw
#define prints_enter     eos_prints_enter
#define prints_leave     eos_prints_leave
#define prints_key       eos_prints_key
#define prints_update    eos_prints_update
#define prints_draw      eos_prints_draw

#include "fos_touch.h"

int eos_finger(int what, const struct finger *f);       /* fos_eos_pages.c: up and down the list it goes from row to row */

#endif
