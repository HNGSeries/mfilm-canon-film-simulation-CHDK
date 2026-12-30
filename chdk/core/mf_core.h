/* The M-Film core's own parts, all on the screen task unless said otherwise (chdk/core/README.md). */
#ifndef MF_CORE_H
#define MF_CORE_H

#include "mfilm_config.h"
#include "mfilm_fmt.h"
#include "mf_camera.h"

struct fos_roll;
struct fos_touch;

/* ---- mf_core.c: keys, the camera's state, the log ---- */

/* The film OS is up: its next key (FK_*), and whether it has to leave now (the shutter button, or
 * nothing pressed or touched for a while). */
int mf_next_key(void);
int mf_next_touch(struct fos_touch *t); /* and what a finger did; 0: nothing */
int mf_must_leave(void);

/* 1 while a roll develops: no closing by itself, and the camera's own tasks get their time */
extern volatile int mf_busy;

/* Once the film OS has closed: open Canon's menu / set the loaded film's ISO */
void mf_after_canon_menu(void);
void mf_after_apply(void);

unsigned long get_batt_perc(void);

/* One line in A/MFILM/MFILM.LOG, dated. mf_log_on: Settings > Debug log. */
void mf_log(const char *fmt, ...);
extern int mf_log_on;

void mf_time_text(char *buf, int size, unsigned long t);        /* "2026-12-23 09:15:15"; t 0: now */
int mf_av96(void);                      /* the aperture now, in 1/96 stop */
int mf_fstop(int av96);                 /* the nearest of fos_fstops */

/* ---- mf_screen.c ---- */

/* What is on the screen, a palette index a pixel (720 x 480, 0 = Canon's picture shows through). Draw
 * into it, then mf_screen_dirty for the rows, and mf_screen_flush. NULL: no memory. */
extern unsigned char *mf_shadow;

int mf_screen_init(void);
void mf_screen_dirty(int y0, int y1);
void mf_screen_flush(void);             /* what changed goes to the screen */
void mf_screen_clear(void);             /* all of it Canon's again, at once */
void mf_screen_film_os(int on);         /* it opens / has closed: the screen is empty */
int mf_screen_ready(void);              /* Canon's screen has started: something can be drawn */
void mf_screen_dim(int on);
int mf_screen_sharp(int on);            /* 720 x 480 instead of 360 x 240; what it is now (MF_PALETTE 0) */
int mf_screen_is_sharp(void);
#define MF_SHARP_ALIGN 256              /* mf_screen.c */
#define MF_SHARP_BYTES (720 * 480 * 4 + 2 * MF_SHARP_ALIGN)
extern void *mf_sharp_home;             /* so many for it alone, NULL: not that much memory (mf_port.c) */
void mf_screen_log(void);               /* how long the flushes took since the last call */

/* ---- mf_port.c ---- */

void mf_settings_load(void);
void mf_settings_save(void);            /* if they changed */
void mf_sharp_restore(void);            /* the sharp screen, if it was kept */
void mf_card_init(void);                /* the folders of A/MFILM */
void *mf_read_whole(const char *path, int *size);       /* a file in malloc'ed memory, NULL: none */
void mf_lab_init(void);                 /* the lab's memory and the sharp screen's, first of all */
#if MF_BORROW
void mf_lab_borrow(void);               /* as M-Film opens: the lab's memory, from the camera */
void mf_lab_return(void);               /* closed: back, if nothing of it is wanted any more */
void *mf_start_alloc(int size);         /* for good */
#else
#define mf_start_alloc malloc
#endif
#if MF_TEST_LOG
int mf_try(const char *name);           /* 0: this build began it before and the camera stopped */
int mf_try_start(void);                 /* first of all; 0: the last start did not last */
void mf_try_ok(const char *name);
void mf_save_romlog(int stopped);
void mf_exmem_log(void);
#else
#define mf_try(name) 1
#define mf_try_ok(name) ((void)0)
#endif
void mf_mem_log(const char *when);
int mf_mem_hurt(void);                  /* the camera has written into M-Film's own memory */
int mf_mem_short(void);                 /* the camera gave M-Film too little memory to develop with (logged) */
void mf_stat_log(void);                 /* how the film OS's animations ran, since the last call */
extern int mf_last_roll;                /* the highest roll number ever given out, kept with the settings */

/* ---- mf_rolls.c ---- */

struct mf_roll_now { int loaded, number, film, exposures, shot, need_wind; };
extern struct mf_roll_now mf_roll;      /* the roll in the camera */

void mf_rolls_init(void);               /* the roll in the camera, from its log; the frames shot since */
int mf_rolls_poll(void);                /* often: frames just shot are logged; how many */
void mf_rolls_sync(void);               /* before the film OS opens: any frame that poll missed */
void mf_rolls_load(int film, int exposures);
void mf_rolls_rewind(void);
void mf_rolls_get(struct fos_roll *r);

/* ---- mf_touch.c ---- */

void mf_touch_poll(int open, int now);  /* the keyboard task, every 10 ms; open: M-Film has the screen */
int  mf_touch_next(struct fos_touch *t);        /* 1: what a finger did next */
void mf_touch_forget(void);             /* what it did up to now */
void mf_touch_log(void);

#endif /* MF_CORE_H */
