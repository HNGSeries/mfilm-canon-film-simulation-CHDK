/* The M-Film core: CHDK with everything but M-Film taken out (chdk/core/README.md).
 *
 * chdk/build_core.sh builds CHDK's boot code, firmware stubs, keyboard hook, memory and file wrappers
 * for one camera and links them to the film OS of M-Film for Canon's EOS cameras (filmos.patch): the
 * same shelf, home, darkroom, prints and settings, with the same animations. This file stands where
 * CHDK's own main task, GUI and settings were. What the film OS asks of the camera is in mf_port.c and
 * mf_screen.c, the roll in the camera in mf_rolls.c.
 *
 * On the camera:
 *   - One key opens M-Film (mf_camera.h: Wi-Fi, S or RING FUNC.). A half press of the shutter leaves it at
 *     once, for the camera.
 *   - Open, it has every key and the touch screen (mf_touch.c).
 *   - Closed, every key works as Canon made it but three: that one, SET when a frame has to be wound on
 *     or the roll is finished, and PLAYBACK while shooting (Settings > Playback).
 *   - Canon's keyboard task calls kbd_process() (keys and fingers -> queues); all the rest is core_spytask(). */

#include "platform.h"
#include "camera_info.h"
#include "clock.h"
#include "conf.h"
#include "core.h"
#include "kbd_common.h"
#include "keyboard.h"
#include "shooting.h"
#include "shutdown.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "time.h"

#include "fos.h"
#include "mf_core.h"

#ifndef IDLE_CLOSE_MS                   /* shorter in tests/core_sim.c */
#define IDLE_CLOSE_MS   (3 * 60 * 1000) /* M-Film holds off Canon's power saving, but not for ever */
#endif
#define NOTE_MS         3500
#define CANON_KEY_MS    8000            /* the viewfinder stays out of the way of Canon's own screens this long */
#define LOG_PATH        "A/MFILM/MFILM.LOG"

/* CHDK code outside its GUI reads a few settings (file access while filming, USB remote, card
 * format ...). There is no settings file here: all zero is "off" for every one that is read. */
Conf conf;
int forced_usb_port;                    /* usb_remote.c: 0, the USB plug is reported as it is */

/* gui_batt.c's average of 100 readings needs its settings; one reading is enough here. */
unsigned long get_batt_perc(void) {
    extern long stat_get_vbatt(void), get_vbatt_min(void), get_vbatt_max(void);
    long v = stat_get_vbatt(), lo = get_vbatt_min(), hi = get_vbatt_max();
    if (v > hi) v = hi;
    if (v < lo) v = lo;
    return (unsigned long)((v - lo) * 100 / (hi - lo));
}

/* -------------------------------------------------------------------------
 * The log
 * ------------------------------------------------------------------------- */

int mf_log_on = 1;

void mf_time_text(char *buf, int size, unsigned long t) {
    struct tm *m = t ? localtime(&t) : get_localtime();
    mf_snprintf(buf, size, "%04d-%02d-%02d %02d:%02d:%02d", m->tm_year + 1900, m->tm_mon + 1, m->tm_mday, m->tm_hour, m->tm_min,
                m->tm_sec);
}

void mf_log(const char *fmt, ...) {
    char line[320];
    va_list ap;
    if (!mf_log_on) return;
    mf_time_text(line, sizeof(line), 0);
    line[19] = ' ';
    va_start(ap, fmt);
    int n = 20 + mf_vsnprintf(line + 20, sizeof(line) - 21, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof(line) - 2) n = sizeof(line) - 2;
    line[n++] = '\n';
    int fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0777);
    if (fd < 0) return;
    write(fd, line, n);
    close(fd);
}

#if !MF_PALETTE
/* What Canon's own screen layer looks like (lib.c, chdk.patch), for the sharp screen */
extern unsigned int mf_canon_layer[16];
extern volatile int mf_canon_layer_ok;

static void log_canon_layer(void) {
    static int done;
    if (done || !mf_canon_layer_ok) return;
    done = 1;
    for (int i = 0; i < 16; i += 4)
        mf_log("SCREEN %d %x %x %x %x", i, mf_canon_layer[i], mf_canon_layer[i + 1], mf_canon_layer[i + 2], mf_canon_layer[i + 3]);
}
#endif

/* -------------------------------------------------------------------------
 * Keyboard task: which keys are M-Film's, and the key queue
 * ------------------------------------------------------------------------- */

#define KEY_QUEUE       64              /* power of two */
#define RING_MS         120             /* the lens ring turns freely when it is set to: one step at most this often */

static volatile int k_open;             /* the film OS has the keys. Set by the keyboard task as a key opens it,
                                         * cleared there by the shutter button, and by the screen task as it ends */
static volatile int k_screen;           /* what it opens on (FOS_OPEN_) */
static volatile int k_swallow;          /* closed, but the key that closed it is still down */
static volatile int k_menu;             /* polls left of a MENU press made for Canon */
static volatile int k_dead = 1;         /* not ready yet, or no memory or no files for M-Film: every key is Canon's */
static volatile int k_prints;           /* PLAYBACK shows the prints now */
static volatile enum { SET_CANON, SET_WIND, SET_END } k_set;    /* what SET does now */
static volatile int k_wound;            /* SET has wound on */
static volatile int k_half;             /* the shutter button is half down */
static volatile int k_canon_ms;         /* when a button of Canon's screens was last used; 0: not since the last half press */
static volatile uint16_t k_queue[KEY_QUEUE];
static volatile unsigned k_in, k_out;   /* written by the keyboard task / the screen task only */

static void key_push(int key) {
    if (k_in - k_out >= KEY_QUEUE) return;
    k_queue[k_in % KEY_QUEUE] = (uint16_t)key;
    k_in = k_in + 1;
}

/* arrows: the film OS is told when they are let go (it repeats, and holds, by itself) */
static const struct { short key; uint8_t to, arrow; } KEYS[] = {
    { KEY_UP, FK_UP, 1 },       { KEY_DOWN, FK_DOWN, 1 }, { KEY_LEFT, FK_LEFT, 1 },     { KEY_RIGHT, FK_RIGHT, 1 },
    { KEY_SET, FK_SET, 0 },     { KEY_MENU, FK_MENU, 0 }, { MF_KEY_INFO, FK_INFO, 0 },  { MF_KEY_PLAY, FK_PLAY, 0 },
    { MF_KEY_OPEN, FK_HOME, 0 },
};
#define ONE_FOR_BOTH    (MF_KEY_OPEN == MF_KEY_INFO)    /* closed it opens M-Film, open it is the second button */
#define NKEYS ((int)(sizeof(KEYS) / sizeof(KEYS[0])))

static void open_on(int screen) {
    k_screen = screen;
    k_open = 1;
}

/* Called by the keyboard hook (core/kbd_common.c) about every 10 ms. Returns 0: Canon sees the real
 * keys. Not 0: Canon sees none of the keys in KEYS_MASK (all but the power button). */
long kbd_process(void) {
    static uint8_t was[NKEYS];
    static int started, ring_ms;
    int now = (int)get_tick_count(), pressed = 0, let_go = 0;
    for (int i = 0; i < NKEYS; ++i) {
        int down = kbd_is_key_pressed(KEYS[i].key) != 0;
        if (down && !was[i]) pressed |= 1 << i;
        if (!down && was[i]) let_go |= 1 << i;
        was[i] = (uint8_t)down;
    }
    if (!started) pressed = 0;          /* a key held down at power-on is not a press */
    started = 1;
    int half = kbd_is_key_pressed(KEY_SHOOT_HALF) != 0;
    k_half = half;
    if (k_dead) return 0;
    mf_touch_poll(k_open && !half, now);

    if (!k_open && !k_swallow && !k_menu) {
        for (int i = 0; i < NKEYS; ++i) {
            if (!(pressed & 1 << i)) continue;
            int to = KEYS[i].to;
            if (ONE_FOR_BOTH && to == FK_INFO) continue;
            if (to == FK_HOME && (!MF_OPEN_REC_ONLY || camera_info.state.mode_rec)) open_on(FOS_OPEN_HOME);
            else if (to == FK_PLAY && k_prints) open_on(FOS_OPEN_PRINTS);
            else if (to == FK_SET && k_set == SET_END) open_on(FOS_OPEN_END);
            else if (to == FK_SET && k_set == SET_WIND) k_wound = k_swallow = 1;
            else k_canon_ms = now ? now : 1;
        }
        if (half) k_canon_ms = 0;
        if (!k_open && !k_swallow) return 0;
        pressed = let_go = 0;
    }
    if (k_open) {
        if (half || kbd_is_key_pressed(KEY_VIDEO)) {    /* to the camera, which sees this press */
            k_open = 0;
            return 0;
        }
        for (int i = 0; i < NKEYS; ++i) {
            if (ONE_FOR_BOTH && KEYS[i].to == FK_HOME) continue;
            if (pressed & 1 << i) key_push(KEYS[i].to);
            if (KEYS[i].arrow && let_go & 1 << i) key_push(FK_RELEASE | KEYS[i].to);
        }
        long dial = get_jogdial_direction();
        if (dial == JOGDIAL_LEFT) key_push(FK_WHEEL_L);
        else if (dial == JOGDIAL_RIGHT) key_push(FK_WHEEL_R);
        else if (dial && now - ring_ms >= RING_MS) {
            ring_ms = now;
            key_push(dial == FRONTDIAL_LEFT ? FK_DIAL_L : FK_DIAL_R);
        }
    } else if (k_swallow) {
        if (half) {                     /* the shutter button is always Canon's */
            k_swallow = 0;
            return 0;
        }
        if (kbd_get_pressed_key() == 0) k_swallow = 0;
    }
    kbd_key_release_all();
    if (!k_open && !k_swallow && k_menu) {
        k_menu = k_menu - 1;
        if (k_menu > 4) kbd_key_press(KEY_MENU);
    }
    return 1;
}

/* -------------------------------------------------------------------------
 * The film OS
 * ------------------------------------------------------------------------- */

volatile int mf_busy;
static int last_key;
static int want_menu, want_iso;
static int open_rec;                    /* the camera was shooting as M-Film opened, not playing pictures */

int mf_next_key(void) {
    if (k_in == k_out) return FK_NONE;
    int key = k_queue[k_out % KEY_QUEUE];
    k_out = k_out + 1;
    last_key = (int)get_tick_count();
    return key;
}

int mf_next_touch(struct fos_touch *t) {
    if (!mf_touch_next(t)) return 0;
    last_key = (int)get_tick_count();
    return 1;
}

int mf_must_leave(void) {
    static int next;
    int now = (int)get_tick_count();
    if (mf_busy) last_key = now;
    if (now - next >= 0) {
        next = now + 200;
        mode_get();                     /* a key that is always Canon's, or a hand on the lens: it is Canon's screen now */
        if (camera_info.state.mode_rec != open_rec || mf_mem_hurt()) k_open = 0;
    }
    return !k_open || now - last_key > IDLE_CLOSE_MS;
}

void mf_after_canon_menu(void) { want_menu = 1; }
void mf_after_apply(void) { want_iso = 1; }

static void run_film_os(void) {
    static int booted;
    int screen = k_screen, t = (int)get_tick_count();
    mode_get();
    open_rec = camera_info.state.mode_rec;
    disable_shutdown();
#if MF_BORROW
    mf_lab_borrow();
#endif
    mf_screen_film_os(1);
    mf_rolls_sync();
    if (screen == FOS_OPEN_HOME && !booted && fos_port_get(FS_BOOTANIM)) screen = FOS_OPEN_BOOT;        /* and then home */
    booted = 1;
    want_menu = want_iso = 0;
    last_key = t;
    mf_touch_forget();
    fos_ui_run(screen);

    int by_shutter = !k_open;
    k_out = k_in;
    if (want_menu) k_menu = 10;
    if (!by_shutter) {
        k_swallow = 1;                  /* before k_open: Canon must not see the key that ended it */
        k_open = 0;
    }
    mf_busy = 0;
    mf_screen_film_os(0);
    enable_shutdown();
    mf_settings_save();
#if MF_BORROW
    mf_lab_return();
#endif
    mf_try_ok(NULL);
    mf_log("film os: closed after %d ms, %s", (int)get_tick_count() - t, by_shutter ? "for the camera" : "by itself");
    mf_stat_log();
    mf_touch_log();
#if !MF_PALETTE
    log_canon_layer();
#endif
}

/* -------------------------------------------------------------------------
 * The viewfinder
 * ------------------------------------------------------------------------- */

static struct fos_hud_palette hud_pal;
static struct fos_canvas on_screen;     /* mf_shadow, to draw on */
static int hud_shown;                   /* 1: the viewfinder is on the screen; 2: the note is */
static int hud_style;                   /* the one that is */
static int flash_until;                 /* lit for a moment: a frame, a dial, the wind */
static const char *note, *note_key;
static int note_until;

int mf_av96(void) { return shooting_get_av96(); }

static void hud_init(void) {
    fos_canvas_init(&on_screen, mf_shadow, FOS_W, FOS_W, FOS_H);
    hud_pal.clear = IX_CLEAR;
    hud_pal.black = fos_ix(FC(RAMP_GRAY, 0));
    hud_pal.white = fos_ix(FC(RAMP_GRAY, 255));
    hud_pal.red = fos_ix(FC(RAMP_RED, 190));
    hud_pal.dark_red = fos_ix(FC(RAMP_RED, 80));
    for (int i = 0; i <= 100; ++i) hud_pal.gray[i] = fos_ix(FC(RAMP_GRAY, i * 255 / 100));
}

/* Canon's shutter speeds, 1/96 stop as the camera counts them, as the LEDs show them: 125, 0.5", 2" */
static void shutter_text(char *buf, int size, int tv96) {
    static const char *const slow[] = { "30", "25", "20", "15", "13", "10", "8", "6", "5", "4", "3.2", "2.5", "2", "1.6", "1.3", "1", "0.8",
                                        "0.6", "0.5", "0.4", "0.3" };
    static const short fast[] = { 4, 5, 6, 8, 10, 13, 15, 20, 25, 30, 40, 50, 60, 80, 100, 125, 160, 200, 250, 320, 400, 500, 640, 800,
                                  1000, 1250, 1600, 2000 };
    int i = tv96 < -496 ? 0 : (tv96 + 480 + 16) / 32, n = sizeof(slow) / sizeof(slow[0]);
    if (i < n) mf_snprintf(buf, size, "%s\"", slow[i]);
    else mf_snprintf(buf, size, "%d", fast[i - n >= 28 ? 27 : i - n]);
}

/* the camera gave too little memory to develop with (mf_mem_short): said instead of the greeting and of the roll's
 * end, which are not opened by themselves, and after the film OS */
static int mem_short;
#define LOW_MEMORY "Low memory: turn camera off/on"

static void say(const char *text, const char *key) {
    note = text;
    note_key = key;
    note_until = (int)get_tick_count() + NOTE_MS;
}

static void draw_note(void) {
    int w = fos_text_w(&fos_font_md, note, 0), kw = note_key ? fos_text_w(&fos_font_sm, note_key, 16) + 20 : 0;
    int x = 24, y = 24, all = 20 + w + (kw ? 14 + kw : 0) + 20;
    fos_rrect(&on_screen, x, y, all, 48, 12, FC(RAMP_GRAY, 14), OPAQUE);
    fos_text(&on_screen, &fos_font_md, x + 20, y + 32, note, FC(RAMP_GRAY, 240), OPAQUE, 0);
    if (kw) {
        fos_rrect(&on_screen, x + 34 + w, y + 11, kw, 26, 6, FC(RAMP_AMBER, 200), OPAQUE);
        fos_text(&on_screen, &fos_font_sm, x + 44 + w, y + 30, note_key, FC(RAMP_GRAY, 0), OPAQUE, 16);
    }
    mf_screen_dirty(y, y + 48);
}

static int in_canon_menu(void) {
    extern int canon_menu_active;
    return canon_menu_active != (int)&canon_menu_active - 4;
}

/* the camera shows its LiveView and nothing of Canon's over it: ours may be on it */
static int viewfinder_free(void) {
    if (!camera_info.state.mode_rec || camera_info.state.mode_video || is_video_recording() || in_canon_menu()) return 0;
    return !k_canon_ms || (int)get_tick_count() - k_canon_ms > CANON_KEY_MS;
}

static void hud_wipe(void) {
    if (!hud_shown) return;
    hud_shown = 0;
    mf_screen_clear();
}

/* Every 100 ms while the film OS is closed */
static void hud_step(void) {
    static int seen_tv = 1, seen_av, seen_ev, last_sig;
    int now = (int)get_tick_count(), free_now = viewfinder_free();
    int finished = mf_roll.loaded && mf_roll.shot >= mf_roll.exposures;
    k_prints = camera_info.state.mode_rec && fos_port_get(FS_PLAYLOCK) == 1;
    k_set = !free_now || !mf_roll.loaded ? SET_CANON : finished ? SET_END : mf_roll.need_wind ? SET_WIND : SET_CANON;
    if (k_wound) {
        k_wound = 0;
        mf_roll.need_wind = 0;
        flash_until = now + 1500;
    }
    if (!mf_screen_ready()) return;

    if (note) {
        if (now - note_until > 0) {
            note = NULL;
            hud_wipe();
        } else {
            if (hud_shown != 2) {
                hud_wipe();
                draw_note();
                hud_shown = 2;
            }
            mf_screen_flush();
            return;
        }
    }

    int style = fos_port_get(FS_HUD_STYLE);
    if (!mf_roll.loaded || !fos_port_get(FS_HUD) || !free_now) {
        hud_wipe();
        return;
    }
    int tv = shooting_get_tv96(), av = shooting_get_av96(), ev = shooting_get_ev_correction1();
    int manual = camera_info.state.mode_shooting == MODE_M;
    /* a dial turned: lit for a moment. The camera's own metering changes the other two all the time. */
    if (seen_tv != 1 && ((manual && (tv != seen_tv || av != seen_av)) || ev != seen_ev)) flash_until = now + 2000;
    seen_tv = tv;
    seen_av = av;
    seen_ev = ev;

    struct fos_hud h;
    memset(&h, 0, sizeof(h));
    int flash = now - flash_until < 0;
    h.lit = !fos_port_get(FS_LEDS) || k_half || flash;
    h.need_wind = mf_roll.need_wind;
    h.finished = finished;
    h.blink = h.lit || h.need_wind || finished ? now / 400 % 2 : 0;
    h.fstop = fos_port_get(FS_FSTOP);
    if (h.lit) {
        /* + is too bright: in M what the meter says of the exposure set, else what the exposure dial asks for */
        int off = manual ? shooting_get_bv96() + shooting_get_sv96_real() - tv - av : ev;
        h.meter = 1;
        h.want = h.fstop + (off + (off >= 0 ? 16 : -16)) / 32;
    }
    shutter_text(h.shutter, sizeof(h.shutter), tv);
    h.frame = mf_roll.shot + 1;
    h.exposures = mf_roll.exposures;
    h.focus_screen = fos_port_get(FS_FOCUS);
    h.film = fos_films[mf_roll.film].name;
    h.iso = fos_films[mf_roll.film].box_iso;
    h.style = style;
    h.flash = flash;
    h.batt = fos_port_get(FS_HUD_BATT) ? fos_port_battery(&h.batt_exact) : -1;

    int sig = h.lit | h.blink << 1 | h.need_wind << 2 | flash << 3 | (h.frame & 63) << 4 | (h.want & 63) << 10 | (h.fstop & 31) << 16 |
              ((tv + 512) / 32 & 63) << 21 | (h.batt > 50) << 27 | style << 28;
    if (hud_shown == 1 && (style != hud_style || sig == last_sig)) {
        if (style != hud_style) hud_wipe();
        mf_screen_flush();              /* the screen may have asked for all of it again */
        if (sig == last_sig) return;
    }
    if (!hud_shown) fos_port_palette();
    fos_hud_draw(mf_shadow, FOS_W, &h, &hud_pal);
    int y0 = FOS_H, y1 = 0, x[4];
    for (int y = 0; y < FOS_H; ++y)
        if (fos_hud_spans(style, y, x)) {
            if (y < y0) y0 = y;
            y1 = y + 1;
        }
    mf_screen_dirty(y0, y1);
    mf_screen_flush();
    last_sig = sig;
    hud_style = style;
    hud_shown = 1;
}

/* -------------------------------------------------------------------------
 * The film's ISO (Settings > Film ISO: Locked; Film settings again). CHDK's own way of setting it, only
 * when asked for: it has not been tried on this camera.
 * ------------------------------------------------------------------------- */

static void iso_step(void) {
    static int next, times;
    int now = (int)get_tick_count(), locked = fos_port_get(FS_ISO_LOCK) == 1;
    if (!mf_roll.loaded || (!want_iso && !locked)) return;
    if (!viewfinder_free() || k_half || shooting_in_progress() || now - next < 0) return;
    int want = fos_films[mf_roll.film].iso, is = shooting_get_iso_mode();
    if (want < MF_ISO_MIN) want = MF_ISO_MIN;
    next = now + 1000;
    if (is != want || want_iso) {
        if (times++ < 20) mf_log("iso: %d, to the film's %d", is, want);
        shooting_set_iso_mode(want);
        flash_until = now + 2000;
    }
    want_iso = 0;
}

/* -------------------------------------------------------------------------
 * Screen task
 * ------------------------------------------------------------------------- */

/* The files the film OS draws with, from A/MFILM/DATA. Kept for good: fonts and films point into them. */
static int load_data(void) {
    int size;
    uint8_t *p = mf_read_whole("A/MFILM/DATA/" FOS_FONT_FILE, &size);
    if (!p || !fos_fonts_load(p, size)) {
        mf_log("no usable A/MFILM/DATA/" FOS_FONT_FILE ": M-Film stays off. Copy the whole MFILM folder.");
        return 0;
    }
    fos_port_palette();
    fos_ui_lang();
    p = mf_read_whole("A/MFILM/DATA/" FOS_FILM_FILE, &size);
    if (!p || !fos_films_load(p, size)) {
        mf_log("no usable A/MFILM/DATA/" FOS_FILM_FILE ": the built-in films only");
        if (p) free(p);
    }
    return 1;
}

static int core_init(void) {
    mf_lab_init();                      /* before anything else has memory */
    mf_card_init();
    mf_log("START M-Film %s, core %s, %s %s, CHDK %s-%s", fos_port_version(), MF_GIT_HASH, camera_info.platform, camera_info.platformsub,
           camera_info.build_number, camera_info.build_svnrev);
#if MF_TEST_LOG
    int lasted = mf_try_start();
    if (!lasted) mf_log("the last time M-Film did not run for 15 seconds");
    mf_save_romlog(!lasted);
    mf_exmem_log();
    mf_mem_log("before M-Film's");
#endif
    mem_short = mf_mem_short();
    mf_settings_load();
    if (!mf_screen_init()) {
        mf_log("no memory for the screen");
        return 0;
    }
    mf_sharp_restore();
    fos_ui_init();
    if (!load_data()) return 0;
    hud_init();
    mf_rolls_init();
    mf_mem_log("at start");
    return 1;
}

static volatile int spytask_can_start;

/* boot.c: Canon's file system is up */
void core_spytask_can_start(void) { spytask_can_start = 1; }

/* lib.c: the screen changed (LCD / HDMI). display_needs_refresh says the same to mf_screen_flush. */
void gui_set_need_redraw(void) {}

void core_spytask(void) {
    extern void aram_malloc_init(void);
    extern void exmem_malloc_init(void);
    camera_info_init();
    aram_malloc_init();
    exmem_malloc_init();
    for (int i = 0; i < 1000 && !spytask_can_start; ++i) msleep(10);
    debug_led(0);                       /* the loader turned the green light on */
    if (!core_init()) {
        for (int i = 0; i < 10; ++i) {  /* nothing can be said on the screen */
            debug_led(i & 1);
            msleep(250);
        }
        debug_led(0);
        for (;;) msleep(1000);
    }
    k_dead = 0;
    mf_log("READY after %d ms", (int)get_tick_count());

    int greeted = 0, end_due = 0;
    for (;;) {
        msleep(k_open ? 1 : 20);
        if (k_open) {
            hud_shown = 0;
            note = NULL;
            greeted = 1;
            end_due = 0;
            run_film_os();
            /* easy to miss, and then a whole roll cannot be developed */
            if (!MF_FRAME_JPEG && mf_roll.loaded && !k_open && shooting_get_canon_image_format() == SHOOTING_CANON_FMT_JPG)
                say("Set Canon's image quality to RAW", NULL);
            if (mem_short && !k_open) say(LOW_MEMORY, NULL);
            continue;
        }
        static int next;
        int now = (int)get_tick_count();
        if (now - next < 0) continue;
        next = now + 100;
        mode_get();                     /* camera_info.state */
#if MF_TEST_LOG
        {
            static const uint8_t at[] = { 1, 2, 4, 6, 10, 15, 30, 60 };
            static unsigned nth;
            static int from;
            if (!from) from = now | 1;
            if (nth < sizeof(at) && now - from >= at[nth] * 1000) {
                mf_log("%d s: %s, screen %s, note %d", at[nth], camera_info.state.mode_rec ? "shooting" : "playing",
                       mf_screen_ready() ? "up" : "not up", hud_shown);
                mf_mem_log("now");
                if (at[nth++] == 15) mf_try_ok("START");
            }
        }
#endif
        if (mf_mem_hurt()) {            /* Canon's program has written where M-Film keeps its things: nothing of it is safe */
            k_dead = 1;
            k_prints = 0;
            k_set = SET_CANON;
            mf_screen_clear();
            for (;;) msleep(1000);
        }

        if (!greeted && mf_screen_ready()) {
            greeted = 1;
            /* the film OS as the camera's start screen, where Settings has it so; not where it cannot work */
            int start = fos_port_get(FS_STARTUP);
            if (mem_short) say(LOW_MEMORY, NULL);
            else if (camera_info.state.mode_rec && (start == 2 || (start == 1 && !mf_roll.loaded))) {
                open_on(FOS_OPEN_HOME);
                continue;
            }
            else say(FOS_NAME, FOS_KEY_TRASH);
        }
        int n = mf_rolls_poll();
        if (n) {
            flash_until = now + 2500;
            if (mf_roll.loaded && mf_roll.shot >= mf_roll.exposures) end_due = now + 1500;
        }
        /* the roll has just been finished: once the camera is quiet, ask what to do with it */
        if (end_due && now - end_due > 0 && !k_half && viewfinder_free() && !shooting_in_progress()) {
            end_due = 0;
            if (mem_short) say(LOW_MEMORY, NULL);
            else {
                open_on(FOS_OPEN_END);
                continue;
            }
        }
        iso_step();
        hud_step();
    }
}
