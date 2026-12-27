/* The touch screen, for M-Film. CHDK has none on any camera like this one.
 *
 * Canon's driver reads the screen every 20 ms while a finger is on it, and keeps what it read in the camera's
 * memory: how many fingers, and where, in 720 x 480 as M-Film draws. That is all M-Film takes, on the keyboard
 * task (mf_touch_poll); nothing of Canon's is called. Canon's own screens get their touches through a switch
 * of the driver's (TP_CANON): it is off while M-Film is open, so that a finger on M-Film moves no focus point
 * and takes no picture.
 *
 * The addresses are those of firmware 1.01a and 1.01b, found with a copy of the program and of what a finger
 * changes. Four words of the program say that it is that one; with another, M-Film has its keys only. With
 * Touch Operation off in Canon's menu the driver does not run, and it is the same. */

#include "stdlib.h"
#include "string.h"
#include "mf_core.h"
#include "fos_touch.h"

#if !defined(TP_NONE) && !defined(TP_FINGERS) && !defined(CAMERA_g7x2)
#define TP_NONE                         /* no touch screen, or no copy of the camera's program to find the addresses in */
#elif !defined(TP_FINGERS)              /* tests/core_sim_touch.h has others */
#define TP_FINGERS  (*(volatile uint8_t *)0x10a18)      /* on the screen now: 0, 1 or 2 */
#define TP_RUNS     (*(volatile int *)0x10a44)          /* 1: the driver reads the screen */
#define TP_ID       (*(volatile uint16_t *)0xf92e8)     /* the first finger: which it is, and where */
#define TP_X        (*(volatile int16_t *)0xf92ea)      /* (both are written before TP_FINGERS is) */
#define TP_Y        (*(volatile int16_t *)0xf92ec)
#define TP_CANON    (*(volatile int *)0x32880)          /* 1: Canon's screens are told */
#define TP_EVENTS   (*(volatile int *)0x43790)          /* what tells them; 0: Canon's program has stopped it */
#define TP_ROM(at)  (*(const volatile unsigned *)(at))
#endif

#ifdef TP_NONE
int mf_touch_next(struct fos_touch *t) { (void)t; return 0; }
void mf_touch_forget(void) {}
#ifndef MF_TP_CODE
void mf_touch_poll(int open, int now) { (void)open; (void)now; }
void mf_touch_log(void) {}
#else

/* This camera has a touch screen, but nobody has looked yet where its driver keeps the fingers. CHDK knows where
 * the driver is (MF_TP_CODE, mf_camera.h). The addresses of its variables stand among its instructions, and one of
 * them is handed to the function that tells Canon's screens. So M-Film looks at the first words behind each while it
 * is open, and MFILM.LOG says which of them change, and from what to what: with a finger drawn across the screen
 * once, that is enough to find the numbers for the part below. Nothing is written, and nothing of Canon's is called. */

#ifndef TP_CODE                         /* tests/core_sim_touch.h has others */
#define TP_CODE(at) (*(const volatile uint16_t *)(at))
#define TP_RAM(at)  (*(const volatile uint16_t *)(at))
#endif
#define VARS        10
#define WORDS       48                  /* of 16 bits */
static struct { unsigned at; uint16_t was[WORDS], least[WORDS], most[WORDS], times[WORDS]; } var[VARS];
static int nvars, looked;

/* the variables that the instructions between two addresses have; tells: also those of a function that is given one */
static void find(unsigned at, unsigned end, int tells) {
    for (; at < end && nvars < VARS; at += 2) {
        unsigned op = TP_CODE(at), next = TP_CODE(at + 2), p = (at + 4) & ~3u;
        if ((op & 0xF800) == 0x4800) p += (op & 0xFF) * 4;                      /* LDR Rn, [PC, #...], both sizes */
        else if (op == 0xF8DF) p += next & 0xFFF;
        else continue;
        unsigned v = TP_CODE(p) | (unsigned)TP_CODE(p + 2) << 16;
        if (v < 0x4000 || v >= 0x400000 || v & 3) continue;
        int k = 0;
        while (k < nvars && var[k].at != v) ++k;
        if (k == nvars) var[nvars++].at = v;
        unsigned lo = TP_CODE(at + 4);
        if (!tells || (op & 0xFF00) != 0x4800 || (next & 0xF800) != 0xF000 || (lo & 0xD000) != 0xD000) continue;
        /* LDR R0, and BL */
        unsigned s = next >> 10 & 1, i1 = !((lo >> 13 & 1) ^ s), i2 = !((lo >> 11 & 1) ^ s);
        unsigned to = at + 6 + ((s ? 0xFF000000u : 0) | i1 << 23 | i2 << 22 | (next & 0x3FF) << 12 | (lo & 0x7FF) << 1);
        find(to, to + 0x80, 0);
    }
}

void mf_touch_poll(int open, int now) {
    static int next;
    if (!open || now - next < 0) return;
    next = now + 20;
    if (!looked) find(MF_TP_CODE, 1);
    for (int k = 0; k < nvars; ++k)
        for (int i = 0; i < WORDS; ++i) {
            uint16_t v = TP_RAM(var[k].at + i * 2);
            if (!looked) var[k].was[i] = var[k].least[i] = var[k].most[i] = v;
            if (v == var[k].was[i]) continue;
            var[k].was[i] = v;
            if (v < var[k].least[i]) var[k].least[i] = v;
            if (v > var[k].most[i]) var[k].most[i] = v;
            if (var[k].times[i] < 9999) ++var[k].times[i];
        }
    looked = 1;
}

void mf_touch_log(void) {
    mf_log("touch: not known on this camera yet, keys only; %d variables", nvars);
    for (int k = 0; k < nvars; ++k) {
        char line[200];
        int n = mf_snprintf(line, sizeof(line), "touch: %x = %d", var[k].at, var[k].was[0]);
        for (int i = 0; i < WORDS && n < (int)sizeof(line) - 40; ++i)
            if (var[k].times[i])
                n += mf_snprintf(line + n, sizeof(line) - n, ", +%x %d..%d x%d", i * 2, var[k].least[i], var[k].most[i], var[k].times[i]);
        mf_log("%s", line);
    }
}
#endif
#else

#define QUIET_MS    60                  /* no finger for so long: Canon's screens have been told that the last one went */
#define MOVE_MS     18                  /* between two places of a finger that moves */
#define QUEUE       64                  /* power of two */

static struct fos_touch queue[QUEUE];
static volatile unsigned q_in, q_out;   /* written by the keyboard task / the screen task only */
static volatile int fingers;            /* how many came down since the log was written last */
static int known;                       /* 1: the firmware these addresses are of; -1: another one */
static volatile int kept;               /* the touches are kept from Canon's screens */

static void put(int what, int x, int y, int now) {
    /* one that moves can wait for the next; the other three must not be lost */
    if (q_in - q_out >= (what == TOUCH_MOVE ? QUEUE - 8 : QUEUE)) return;
    struct fos_touch *t = &queue[q_in % QUEUE];
    t->what = what;
    t->x = x < 0 ? 0 : x > FOS_W - 1 ? FOS_W - 1 : x;
    t->y = y < 0 ? 0 : y > FOS_H - 1 ? FOS_H - 1 : y;
    t->ms = now;
    __asm__ volatile("" ::: "memory");
    q_in = q_in + 1;
}

/* On the keyboard task, every 10 ms. open: M-Film has the screen */
void mf_touch_poll(int open, int now) {
    static int down, id, x, y, last_finger, last_put, ours;     /* down: 1 M-Film's finger, 2 one that it lets go by */
    if (!known) known = TP_ROM(0xe04637a4) == 0x10a18 && TP_ROM(0xe04637e8) == 0xf92dc && TP_ROM(0xe013f970) == 0x32880 &&
                       TP_ROM(0xe0177e20) == 0x4378c ? 1 : -1;
    if (known < 0) return;
    int n = TP_RUNS == 1 ? TP_FINGERS : 0;
    if (n) last_finger = now;
    if (TP_RUNS == 1 && now - last_finger > QUIET_MS) {
        /* only between two touches: a screen that has seen a finger come has to see it go */
        ours = open;
        if (open && TP_CANON) {         /* Canon's program turns it on again when it changes screens */
            TP_CANON = 0;
            kept = 1;
        } else if (!open && kept) {
            if (TP_EVENTS) TP_CANON = 1;            /* else it is off for Canon too, until its program starts it again */
            kept = 0;
        }
    }
    if (!n) {
        if (down == 1 && open) put(TOUCH_UP, x, y, now);
        down = 0;
        return;
    }
    if (!ours || !open) { down = 2; return; }
    int nx = TP_X, ny = TP_Y, nid = TP_ID;
    if (!down) {
        down = 1;
        id = nid;
        fingers = fingers + 1;
        put(TOUCH_DOWN, x = nx, y = ny, last_put = now);
    } else if (down == 1 && nid != id) {        /* the first has gone and another is on the screen still */
        down = 2;
        put(TOUCH_LOST, x, y, now);
    } else if (down == 1 && (nx != x || ny != y) && now - last_put >= MOVE_MS) {
        put(TOUCH_MOVE, x = nx, y = ny, last_put = now);
    }
}

int mf_touch_next(struct fos_touch *t) {
    if (q_in == q_out) return 0;
    *t = queue[q_out % QUEUE];
    __asm__ volatile("" ::: "memory");
    q_out = q_out + 1;
    return 1;
}

void mf_touch_forget(void) { q_out = q_in; }

void mf_touch_log(void) {
    if (known < 0) mf_log("touch: another firmware, keys only");
    else mf_log("touch: %d fingers, the driver %s", fingers, TP_RUNS == 1 ? "runs" : "is off (Canon's menu, Touch Operation)");
    fingers = 0;
}
#endif /* TP_NONE */
