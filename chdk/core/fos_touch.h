/* fos_touch.h: the looks of M-Film on a PowerShot, and what they share.
 *
 *   Touchable  big buttons and rows for a finger (fos_home.inc, fos_room.inc, and the film shelf where it
 *              isn't ui_eos())
 *   Classic    M-Film as it is on Canon's EOS cameras: fos_pages.c and fos_dark.c as they are, compiled a
 *              second time (fos_eos_pages.c, fos_eos_dark.c), and the film shelf where it is ui_eos()
 *   Dial       a new layout: one big dial under the right thumb turns through the films, the rolls, the
 *              prints and the settings (fos_dial.c)
 *   MLite      the lightest, for cameras with very little memory: plain black, one film's label at a time
 *              in the middle of it, and next to nothing that moves (fos_lite.c)
 *
 * Touchable and Dial are made for a finger: buttons about 8 mm high (a screen of 720 x 480 on 3 inches has
 * 11 pixels to the millimetre), 14 pixels between them, nothing to read under 20 pixels. Whatever a finger
 * does a key does too, and its name is on the button: with gloves on, or with Canon's Touch Operation off,
 * nothing is out of reach. */

#ifndef _fos_touch_h_
#define _fos_touch_h_

#include "mf_camera.h"
#include "fos_ui.h"

/* FS_LOOK, as the card keeps it: 0 is the camera's own first one, and the numbers never change */
enum { LOOK_FIRST, LOOK_TOUCHABLE, LOOK_DIAL, LOOK_CLASSIC, LOOK_LITE, LOOKS };
/* mf_port.c: the kind of camera says which looks there are, in the order they are offered; the first is the
 * one it starts with. With a touch screen: all four. Without one: Classic and MLite, and which of the two comes
 * first is whether the camera is an old and slow one (CAMERA_LOW_RAM) */
enum { CAMERA_TOUCH, CAMERA_LOW_RAM, CAMERA_KEYS };
int  fos_port_kind(void);
int  ui_look_at(int k);                                 /* the k-th look, 0 after the last */
int  ui_look(void);                                     /* the one set */
const char *ui_look_name(int look);
const char *ui_look_note(int look);
extern int ui_look_now;                                 /* the one on the screen: it changes with the next page */
#define ui_eos()        (ui_look_now == LOOK_CLASSIC)
#if MF_TOUCH
#define ui_dial_look()  (ui_look_now == LOOK_DIAL)
#define ui_lite()       (ui_look_now == LOOK_LITE)
#else                                                   /* so that the two others are not even in the program */
#define ui_dial_look()  0
#define ui_lite()       (!ui_eos())
#endif

/* fos_tfont.c: Barlow Condensed 42, 35, 28 and 118 (digits), Barlow Bold 32 and SemiBold 23 */
extern const struct fos_font fos_font_c42, fos_font_c35, fos_font_c28, fos_font_n118, fos_font_b32, fos_font_s23;

/* ---- a finger ----
 *
 * mf_touch.c says where it is (fos_port_touch) and fos_ui_run hands it to ui_touch. What can be touched is a
 * spot: a button makes one of itself as it is drawn, with its key for a name, and touching it is that key;
 * a page makes its own (SPOT) and is told which was touched (its _spot function). A spot is gone with what is
 * drawn over it or with ui_bg_restore, so what shows and what can be touched are the same. What is no spot,
 * and every finger that moves, is the page's as well (its _finger function): dials, shelves and lists go with
 * the finger and run on when it lets go (struct roller). */

struct fos_touch { int what, x, y, ms; };
enum { TOUCH_DOWN, TOUCH_MOVE, TOUCH_UP, TOUCH_LOST };  /* LOST: no telling where it went */
int  fos_port_touch(struct fos_touch *t);               /* 1: what it did next */
void ui_touch(const struct fos_touch *t);
int  ui_finger_on(void);

#define SPOT(kind, i)   ((kind) << 10 | (i))            /* kind from 1, i to 1023 */
#define SPOT_KIND(id)   ((id) >> 10)
#define SPOT_AT(id)     ((id) & 1023)
void ui_spot(int x, int y, int w, int h, int id);       /* only what of it the canvas's clip leaves */
/* what follows covers all there is, up to the next whole ui_bg_restore: a question, a photograph */
void ui_spots_over(void);
void ui_spots_wiped(int x, int y, int w, int h);        /* fos_ui.c: ui_bg_restore */
void ui_spots_baked_off(void);                          /* those made while drawing into ui_bg stay until this */

struct finger
{
    int x0, y0, x, y;                                   /* where it came down, where it is */
    int dx, dy;                                         /* moved by, since the page was told last */
    int across;                                         /* it set out sideways */
    float vx, vy;                                       /* let go at so many pixels a second */
};
/* FG_DOWN: to be answered with 1 when it has stopped something that moved, then it is no tap */
enum { FG_DOWN, FG_TAP, FG_DRAG, FG_DROP };
/* fos_ui.c: the page that shows */
int  ui_page_finger(int what, const struct finger *f);
void ui_page_spot(int id);
void ui_page_key(int key);
/* and the pages */
int  shelf_finger(int what, const struct finger *f);
int  page_finger(int what, const struct finger *f);
int  dark_finger(int what, const struct finger *f);
int  develop_finger(int what, const struct finger *f);
int  prints_finger(int what, const struct finger *f);
int  dial_finger(int what, const struct finger *f);
void shelf_spot(int id);
void home_spot(int id);
void page_spot(int id);
void dark_spot(int id);
void prints_spot(int id);
void dial_spot(int id);
/* what one screen of a look is made of: fos_ui.c has Touchable's and the dial. released: a key was let go.
 * leave, spot, finger and released may be 0 */
struct fos_page
{
    void (*enter)(int arg);
    void (*leave)();
    void (*key)(int key);
    int  (*update)(int dt);
    void (*draw)();
    void (*spot)(int id);
    int  (*finger)(int what, const struct finger *f);
    void (*released)(int key);
};
extern const struct fos_page fos_eos_pages[SCR_DIAL];   /* fos_eos_dark.c, by SCR_*; without enter: Touchable's does */
extern const struct fos_page fos_lite_pages[SCR_DIAL];  /* fos_lite.c */
/* FG_DROP: a swipe. -1 to the left or up, 1 to the right or down, 0 none */
int  ui_swipe(int moved, float speed);

/* what a finger moves, s in things: it goes with the finger, a third as far past either end (lo, hi), and let
 * go it runs on for as long as it was fast. runs: it is on its way to goal, or stays where a finger has left
 * it, until the page clears it (a key moved something) */
struct roller { float goal; int held, runs; float was, pace; };
int  ui_roll_stop(struct roller *r, struct spring *s);  /* FG_DOWN: 1 when it moved */
void ui_roll_by(struct roller *r, struct spring *s, float d, float lo, float hi);
void ui_roll_off(struct roller *r, struct spring *s, float v, float lo, float hi, int whole);   /* whole: ends at one */
/* a frame of it, towards rest when no finger has a say. 1 while it moves */
int  ui_roll_step(struct roller *r, struct spring *s, float rest, int dt, float hz, float zeta);
int  ui_roll_slow(const struct roller *r);              /* a pause of a frame or two would not be seen */

/* ---- buttons ---- */

enum { BTN_AMBER, BTN_DARK, BTN_PANEL, BTN_LIGHT, BTN_RED, BTN_LAMP, BTN_ROOM };
/* a button: its label, a line under it (or 0), and the key that does the same (FK_*, KEY_STAR, or 0),
 * drawn on it as a small key; lit under a finger, and for a moment when that key is pressed */
#define KEY_STAR 0x200                                  /* DOWN held */
void ui_button(int x, int y, int w, int h, int r, int kind, const char *label, const char *sub, int key);
fcol ui_button_ink(int kind);
/* only the button's face, for what draws its own middle; its colours are those of the kind */
void ui_button_face(int x, int y, int w, int h, int r, int kind, int key);
int  ui_key(int x, int cy, int key, fcol c);            /* a key's name in its outline, x its left; its width */
int  ui_key_w(int key);
const char *ui_key_name(int key);
/* fos_ui.c: a key went down (0: another screen). ui_pressed: this key or spot has to be drawn lit */
void ui_press(int key);
int  ui_pressed(int id);
int  ui_press_change(void);                             /* 1 when a button has to be drawn lit, or no longer */

void ui_back(int x, int cy, fcol c);                    /* < */
void ui_chevron(int x, int cy, int dir, int size, fcol c, int alpha);       /* dir as fos_tri's */
void ui_tick(int cx, int cy, int size, fcol c);
void ui_star(int cx, int cy, int r, fcol c, int filled);
void ui_clock(int y, fcol text);                        /* the time and the battery, top right */
void ui_brand(void);                                    /* the name, top left */
void ui_camera(int cx, int cy, fcol c);
/* text over a photograph in one of its fixed colours (PX_*, fos_dev.h), centred at cx */
void ui_photo_ink(const struct fos_font *f, int cx, int y, const char *s, int px);
void ui_top(const char *title);                         /* Touchable's top line: back, the page's name, the clock */
/* s in the first of the fonts it fits w in, cut short in the last */
int  ui_text_in(const struct fos_font *const *fonts, int x, int y, const char *s, fcol c, int alpha, int w);
/* the same for a name on its own, centred at cx */
void ui_text_cin(int cx, int y, const char *s, fcol c, int w);
/* s from (x, y) on as many lines as it needs, at most n, dy apart; returns how many */
int  ui_text_wrap(const struct fos_font *f, int x, int y, int dy, int w, int n, const char *s, fcol c);

/* a question over the page: SET says yes, INFO is the other answer (or 0), MENU is no. yes is drawn as
 * kind: BTN_AMBER, or BTN_RED for what can't be undone. s: how far it is up, 0..1 */
void ui_ask(float s, const char *title, const char *body, const char *yes, const char *alt, const char *no, int kind);

/* ---- canisters, kept as sprites ----
 *
 * As they stand on ui_bg at (cx, floor), scale and light in 1/256. ui_can_make: one step towards film's
 * sprite (its label is read from the card), for a moment of rest: 1 when it is there, 0 when a step was
 * taken, -1 when there is no memory. ui_can_put: 1 when it was there to be drawn, dy below its place */
int  ui_can_make(int film, int exposures, int cx, int floor, int scale);
int  ui_can_put(int film, int exposures, int cx, int floor, int scale, int dy, int light);
void ui_can_sprites_free(void);                         /* ui_cans_free calls it */
void ui_can_done(int film);                             /* fos_shelf.c: the label can go */
void ui_can_shadow(int cx, int y, int rx, int ry, int strength);        /* fos_shelf.c: under one, on cv */

/* mf_screen.c: its copy of the screen, FOS_W x FOS_H, to be drawn on in place of a canvas */
uint8_t *fos_port_screen(void);

/* ---- pictures in their own colours ----
 *
 * The film OS draws in 254 colours. A tile is a picture in 65,536 of them that shows wherever the canvas
 * under it has IX_TILE; what is drawn over it stays over it. */
/* what a frame is, for the texts: the IXUS 185 writes no RAW */
#ifdef FOS_JSRC
#define FILES_NOT_HERE "Its photos are not on the card"
#define FILES_GONE_ALL "All prints? The photos are gone"
#else
#define FILES_NOT_HERE "Its RAW files are not on the card"
#define FILES_GONE_ALL "All prints? RAW files are gone"
#endif
#define IX_TILE   255
#define FOS_TILES 16
struct fos_tile { int16_t x, y, w, h; const uint16_t *px; };
/* mf_screen.c: these from now on (0 of them: none). The rows they were in and are in have to be presented */
void fos_port_tiles(const struct fos_tile *t, int n);
struct fos_print;
void ui_tile_make(uint16_t *px, int w, int h, const struct fos_print *p);   /* the print, all of it, w x h */

/* ---- the rolls (fos_room.inc, in fos_dark.c) ---- */

struct fos_lab_roll;
void dk_count(int *waiting, int *prints);               /* rolls to develop, rolls with prints */
int  dk_scan(void);                                     /* reads the card; how many rolls, newest first */
const struct fos_lab_roll *dk_roll(int i);
int  dk_waiting(int i);                                 /* to be developed */
int  dk_again(int i);                                   /* developed, and its RAW files are there still */
int  dk_prints(int i);                                  /* has prints */
int  dk_due(int i);                                     /* frames to develop */
int  dk_raws(int i);                                    /* its RAW files on the card */
const char *dk_name(int i);
const char *dk_date(int i);
void dk_time(char *buf, int size, int frames);          /* "about 7 min" */
void dk_size_note(char *buf, int size, int k);          /* "1824 x 1216, about 42 s a frame" */
void dk_develop(int i);                                 /* roll i, or with -1 all that wait: leaves for the darkroom */
void dk_develop_these(const uint8_t *these);            /* those of them that wait and have these[i] */
int  dk_clear(int i, int whole);                        /* its prints, or the roll; what could not be deleted */
const char *dk_worry(void);                             /* what could go wrong before developing: battery, focus; or 0 */

/* a roll's prints as a grid, at the left of the dial or on the whole width of Touchable's page */
void gr_open(int i);                                    /* roll i; the same one again keeps the print chosen */
void gr_close(void);
int  gr_move(int d);                                    /* the print chosen; 1 when it moved */
int  gr_at(void);                                       /* its frame */
int  gr_print(void);                                    /* there is a print of it */
int  gr_glide(int dt);                                  /* 1 while the grid moves */
int  gr_step(void);                                     /* reads one picture that is missing; 1 when it did */
void gr_draw(void);
#define SPOT_PRINT 9                                    /* one picture of it: its frame */
int  gr_touch(int no);                                  /* that one is chosen; 1 when there is a print of it */
int  gr_finger(int what, const struct finger *f);       /* scrolls it; as a page's _finger */
/* prints_enter: the print of one frame, from the Prints page of the dial */
#define PRINTS_FRAME(no) ((no) << 20)

/* ---- the settings (fos_home.inc, in fos_pages.c) ---- */

int  st_count(void);
const char *st_label(int i);
const char *st_help(int i);
int  st_options(int i);                                 /* how many there are to pick from, 0: SET does it */
const char *st_option(int i, int k, char *b, int size);
const char *st_note(int i, int k);                      /* what an option means, or 0 */
int  st_at(int i);                                      /* the option now */
void st_pick(int i, int k);
const char *st_value(int i, char *b, int size);         /* what one without options says: the version, or nothing */
int  st_codes(int i, int x, int y, int w);              /* the codes to scan or M-Film's version, and how high that is */
const char *st_action(int i);                           /* what SET does on one without options, or 0 */
void st_do(int i);

/* ---- the dial (fos_dial.c) ---- */

enum { TAB_FILM, TAB_DARK, TAB_PRINTS, TAB_SETTINGS, TABS };
#define DIAL_ALONE 0x100                                /* opened by PLAY from the camera */
#define DIAL_ENDED 0x200                                /* opened by the end of a roll */
#define DIAL_ROLL  12
void dial_enter(int arg);                               /* a tab, or-ed with these; a roll's number << DIAL_ROLL */
void dial_leave(void);
void dial_key(int key);
void dial_released(int key);
int  dial_update(int dt);
void dial_draw(void);
/* the dial alone, for the darkroom and for winding on: numbers 0 .. n under the red light or not, x its
 * left edge on the screen, down to row y1. baked: only what moves, over what dial_face put in ui_bg */
void dial_face(int safelight, int cy, int y1);
void dial_numbers(int safelight, float at, int n, int cy, int y1);

/* ---- MLite (fos_lite.c) ---- */

/* what the keys do, along the bottom: LITE_FOOT high, on plain black */
#define LITE_FOOT 80
struct lite_key { int key; const char *label; fcol c; };
void lite_keys(const struct lite_key *k, int n);
/* a bar over the foot of a photograph, in its fixed colours: whose it is, more about it, and keys at the
 * right (c: 0 white, 1 amber, 2 red) */
#define LITE_BAR 56
void lite_photo_bar(const char *name, const char *info, const struct lite_key *k, int n);

#endif
