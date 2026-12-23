/* The M-Film core: CHDK with everything but M-Film taken out (chdk/core/README.md).
 *
 * chdk/build_core.sh builds CHDK's boot code, firmware stubs, keyboard hook, memory and file
 * wrappers for one camera, and links this file and src/ to them instead of CHDK's own main task, GUI,
 * menus, settings, scripts, modules, OSD, RAW and shooting overrides, remote and PTP.
 *
 * On the camera:
 *   - Wi-Fi opens M-Film at once and closes it again. A half press of the shutter also closes it
 *     and goes straight to the camera. Every other key works as Canon made it while M-Film is closed.
 *   - Two tasks: Canon's keyboard task calls kbd_process() (keys -> queue), and core_spytask() draws
 *     and touches the card. The develop runs in a third (chdk/mf_cam.c).
 *   - The screen is drawn on a 720 x 480 canvas (src/mfilm_ui.c) and halved into the 360 x 240 RGBA
 *     layer CHDK adds to Canon's screen (platform/<camera>/lib.c). */

#include "platform.h"
#include "camera_info.h"
#include "conf.h"
#include "core.h"
#include "keyboard.h"
#include "kbd_common.h"
#include "battery.h"
#include "clock.h"
#include "shutdown.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"

#include "mf_cam.h"
#include "mfilm_art.h"
#include "mfilm_cr2.h"
#include "mfilm_dev_s.h"
#include "mfilm_jpgdec.h"
#include "mfilm_ui.h"

#define ART_PATH        "A/MFILM/ART.BIN"
#define FILE_BUF_BYTES  (160u * 1024u)  /* a CR2 thumbnail or a size S print, as JPEG */
#define TOAST_MS        3000
#ifndef IDLE_CLOSE_MS                   /* shorter in tests/core_sim.c */
#define IDLE_CLOSE_MS   (3 * 60 * 1000) /* M-Film holds off Canon's power saving, but not for ever */
#endif
#define THUMB_DRAW_MS   200             /* redraw the contact sheet at most this often while it fills */

/* CHDK code outside its GUI reads a few settings (file access while filming, USB remote, card
 * format ...). There is no settings file here: all zero is "off" for every one that is read. */
Conf conf;
int forced_usb_port;                    /* usb_remote.c: 0, the USB plug is reported as it is */

/* gui_batt.c's average of 100 readings needs its settings; one reading is enough for a percentage. */
unsigned long get_batt_perc(void) {
    long v = stat_get_vbatt(), lo = get_vbatt_min(), hi = get_vbatt_max();
    if (v > hi) v = hi;
    if (v < lo) v = lo;
    return (unsigned long)((v - lo) * 100 / (hi - lo));
}

/* -------------------------------------------------------------------------
 * Keyboard task: which keys are M-Film's, and the key queue
 * ------------------------------------------------------------------------- */

#define KEY_QUEUE       16              /* power of two */
#define REPEAT_FIRST_MS 400
#define REPEAT_NEXT_MS  120

static volatile int k_open;             /* M-Film has the keys. Set and cleared by the keyboard task on
                                         * Wi-Fi / half press, cleared by the screen task on "Shoot" */
static volatile int k_swallow;          /* closed, but the key that closed it is still down */
static volatile int k_locked;           /* a develop runs: Wi-Fi and half press do not close */
static volatile int k_dead;             /* no memory for M-Film: every key is Canon's */
static volatile uint8_t k_queue[KEY_QUEUE];
static volatile unsigned k_in, k_out;   /* written by the keyboard task / the screen task only */

static void key_push(mf_key_t key) {
    if (k_in - k_out >= KEY_QUEUE) return;
    k_queue[k_in % KEY_QUEUE] = (uint8_t)key;
    k_in = k_in + 1;
}

static mf_key_t key_pop(void) {
    if (k_in == k_out) return MF_KEY_NONE;
    mf_key_t key = (mf_key_t)k_queue[k_out % KEY_QUEUE];
    k_out = k_out + 1;
    return key;
}

static const struct { short key; uint8_t to, repeats; } KEYS[] = {
    { KEY_UP, MF_KEY_UP, 1 },       { KEY_DOWN, MF_KEY_DOWN, 1 }, { KEY_LEFT, MF_KEY_LEFT, 1 },
    { KEY_RIGHT, MF_KEY_RIGHT, 1 }, { KEY_SET, MF_KEY_SET, 0 },   { KEY_MENU, MF_KEY_MENU, 0 },
};

static void queue_keys(void) {
    static int held = -1;
    static long next_ms;
    long now = get_tick_count();
    int down = -1;
    for (int i = 0; i < (int)(sizeof(KEYS) / sizeof(KEYS[0])); ++i)
        if (kbd_is_key_pressed(KEYS[i].key)) { down = i; break; }
    if (down != held) {
        held = down;
        if (down >= 0) key_push((mf_key_t)KEYS[down].to);
        next_ms = now + REPEAT_FIRST_MS;
    } else if (down >= 0 && KEYS[down].repeats && now - next_ms >= 0) {
        key_push((mf_key_t)KEYS[down].to);
        next_ms = now + REPEAT_NEXT_MS;
    }
    long dial = get_jogdial_direction();    /* the dial on the back; the lens ring is left alone */
    if (dial == JOGDIAL_LEFT) key_push(MF_KEY_WHEEL_UP);
    else if (dial == JOGDIAL_RIGHT) key_push(MF_KEY_WHEEL_DOWN);
}

/* Called by the keyboard hook (core/kbd_common.c) about every 10 ms. Returns 0: Canon sees the real
 * keys. Not 0: Canon sees none of the keys in KEYS_MASK (all but the power button). */
long kbd_process(void) {
    static int wifi_was = 1;            /* a Wi-Fi key held down at power-on is not a press */
    if (k_dead) return 0;
    int wifi = kbd_is_key_pressed(KEY_WIFI);
    int press = wifi && !wifi_was;
    wifi_was = wifi;
    if (press && !k_open) {
        k_open = 1;
    } else if (k_open && !k_locked && press) {
        k_open = 0;
        k_swallow = 1;
    } else if (k_open && !k_locked && kbd_is_key_pressed(KEY_SHOOT_HALF)) {
        k_open = 0;
        k_swallow = 0;
    }
    if (k_open) {
        queue_keys();
    } else if (k_swallow) {
        if (kbd_get_pressed_key() == 0) k_swallow = 0;
    } else {
        return 0;
    }
    kbd_key_release_all();
    return 1;
}

/* -------------------------------------------------------------------------
 * Screen
 * ------------------------------------------------------------------------- */

/* platform/<camera>/lib.c: the RGBA layer CHDK adds on top of Canon's screen */
extern unsigned char *chdk_rgba;
extern int bm_w, bm_h, display_needs_refresh;
extern void vid_bitmap_refresh(void);
extern void vid_bitmap_erase(void);
#define LAYER_STRIDE    480             /* CB_W in lib.c */

static mf_ui_t g_ui;
static mf_art_t g_art;
static mf_jpgdec_t g_jpg;
static uint8_t *g_file;                 /* FILE_BUF_BYTES */
static uint16_t *g_small;               /* one decoded 160 x 120 thumbnail */

/* The top left w x h of the canvas on the screen at half size, its corner at (x0, y0) of the 360 x 240
 * layer. Each pixel is the average of 2 x 2, so anti-aliased text stays smooth. */
static void show(int w, int h, int x0, int y0) {
    if (!chdk_rgba) return;
    x0 += (bm_w - MF_UI_W / 2) / 2;     /* HDMI: 480 x 270 */
    y0 += (bm_h - MF_UI_H / 2) / 2;
    for (int y = 0; y < h / 2; ++y) {
        const uint16_t *a = g_ui.px + 2 * y * MF_UI_W, *b = a + MF_UI_W;
        uint32_t *d = (uint32_t *)(void *)chdk_rgba + (y0 + y) * LAYER_STRIDE + x0;
        for (int x = 0; x < w / 2; ++x, a += 2, b += 2) {
            /* G in the top half, R and B in the bottom half: four pixels add up without overflow */
            uint32_t s = ((a[0] | (uint32_t)a[0] << 16) & 0x07E0F81Fu) + ((a[1] | (uint32_t)a[1] << 16) & 0x07E0F81Fu)
                       + ((b[0] | (uint32_t)b[0] << 16) & 0x07E0F81Fu) + ((b[1] | (uint32_t)b[1] << 16) & 0x07E0F81Fu);
            uint32_t rr = s >> 11 & 0x7F, gg = s >> 21 & 0xFF, bb = s & 0x7F;
            *d++ = 0xFF000000u | (rr << 1 | rr >> 6) << 16 | (gg + (gg >> 6)) << 8 | (bb << 1 | bb >> 6);
        }
    }
    vid_bitmap_refresh();
}

static void clear_screen(void) {
    if (!chdk_rgba) return;
    vid_bitmap_erase();
    vid_bitmap_refresh();
}

/* What Canon's own screen layer looks like, once, for a later sharper (720 x 480) M-Film screen:
 * "SCREEN n a b": word n and n + 1 of the layer record (lib.c, filled by chdk/core/chdk.patch). */
extern unsigned int mf_canon_layer[16];
extern volatile int mf_canon_layer_ok;

static void log_screen(void) {
    static int done;
    if (done || !mf_canon_layer_ok) return;
    done = 1;
    for (int i = 0; i < 16; i += 2) {
        char n[8];
        sprintf(n, "%d", i);
        mf_cam_log("SCREEN", n, (int)mf_canon_layer[i], (int)mf_canon_layer[i + 1]);
    }
}

/* -------------------------------------------------------------------------
 * Contact sheet and prints
 * ------------------------------------------------------------------------- */

static int t_roll;                      /* roll whose thumbnails are in g_ui.thumbs, 0: none */
static int t_next;                      /* next frame to look at; g_st.frame_count: all done */
static long t_drawn;

static void thumbs_start(void) {
    int roll = g_st.roll_count > 0 ? g_st.rolls[g_st.roll_sel].number : 0;
    if (roll != t_roll) {
        memset(g_ui.thumb_ok, 0, sizeof(g_ui.thumb_ok));
        t_roll = roll;
    }
    t_next = 0;
}

/* Load the thumbnail of one frame that has none yet. Returns 0 when there is nothing left to do. */
static int thumbs_step(void) {
    while (t_next < g_st.frame_count && (g_ui.thumb_ok[t_next] || g_st.frames[t_next].print == MF_PRINT_NORAW))
        ++t_next;
    if (t_next >= g_st.frame_count) return 0;
    int i = t_next++, w, h;
    char path[64];
    if (!mf_cam_find_cr2(g_st.frames[i].file, path, sizeof(path))) return 1;
    size_t n = mf_cr2_thumb(path, g_file, FILE_BUF_BYTES);
    if (!n || !mf_jpg_info(&g_jpg, g_file, n, &w, &h) || w > 160 || h > 120) return 1;
    if (!mf_jpg_decode(&g_jpg, g_file, n, g_small, 160, w, h, 0)) return 1;
    /* Canon's thumbnail is 4:3 with black bars above and below a 3:2 picture */
    int ph = w * 2 / 3 < h ? w * 2 / 3 : h;
    mf_shrink565(g_small, 160, 0, (h - ph) / 2, w, ph, g_ui.thumbs + i * MF_THUMB_PX, MF_THUMB_W, MF_THUMB_W, MF_THUMB_H);
    g_ui.thumb_ok[i] = 1;
    return 1;
}

/* The selected frame's print into g_ui.print. A print that cannot be read leaves the viewer. */
static void view_print(void) {
    const mf_frame_item_t *f = &g_st.frames[g_st.selected_frame];
    char path[64];
    int w = 0, h = 0;
    g_ui.print_w = g_ui.print_h = g_ui.print_rows = 0;
    mf_cam_print_path(path, sizeof(path), g_st.rolls[g_st.roll_sel].number, f->number);
    FILE *fp = fopen(path, "rb");
    size_t n = 0;
    if (fp) {
        n = (size_t)fread(g_file, 1, FILE_BUF_BYTES, fp);
        fclose(fp);
    }
    if (n && mf_jpg_info(&g_jpg, g_file, n, &w, &h) && w <= MF_UI_W && h <= MF_UI_H &&
        mf_jpg_decode(&g_jpg, g_file, n, g_ui.print, w, w, h, 1)) {
        g_ui.print_w = w;
        g_ui.print_h = g_ui.print_rows = h;
        return;
    }
    mf_cam_log("E-VIEW", path, (int)n, 0);
    g_ui.viewer = 0;
}

/* -------------------------------------------------------------------------
 * Screen task
 * ------------------------------------------------------------------------- */

static mf_action_t core_key(mf_key_t key) { return mf_ui_key(&g_ui, &g_st, key); }

static void on_key(mf_key_t key) {
    mf_action_t act = mf_cam_key(key);
    if (act == MF_ACT_ENTER_SIZE) {         /* only size S exists: no size screen, develop now */
        g_ui.print_w = g_st.s_width;
        g_ui.print_h = g_st.s_height;
        g_ui.print_rows = 0;
        act = mf_cam_key(MF_KEY_SET);
    }
    if (act == MF_ACT_LIST_FRAMES) thumbs_start();
    if (act == MF_ACT_VIEW_PRINT) view_print();
    if (act == MF_ACT_CLOSE) {
        k_swallow = 1;                      /* before k_open: Canon must not see this key */
        k_open = 0;
    }
}

static void draw(void) {
    g_ui.battery_pct = (int)get_batt_perc();
    mf_ui_render(&g_ui, &g_st);
    show(MF_UI_W, MF_UI_H, 0, 0);
    mf_menu_drawn(&g_st, (uint32_t)get_tick_count());
}

/* M-Film opens: Home at once from what is known, then count the frames shot since the last time. */
static void open_mfilm(void) {
    disable_shutdown();
    g_ui.viewer = 0;
    mf_menu_key(&g_st, MF_KEY_ALT);
    draw();
    int number = g_st.roll_number, shot = g_st.shot, open = g_st.roll_open;
    mf_cam_sync_roll();
    mf_cam_restore_roll();
    if (number != g_st.roll_number || shot != g_st.shot || open != g_st.roll_open) g_st.dirty = 1;
    log_screen();
}

static void close_mfilm(void) {
    if (g_st.screen != MF_SCR_SHOOT) mf_menu_key(&g_st, MF_KEY_ALT);
    k_out = k_in;
    clear_screen();
    enable_shutdown();
}

static void *grab(size_t bytes) {
    void *p = malloc((long)bytes);
    if (p) memset(p, 0, (long)bytes);
    else mf_cam_log("E-MEM", "core", (int)(bytes / 1024u), 0);
    return p;
}

static int core_init(void) {
    g_ui.px = grab(MF_UI_W * MF_UI_H * 2);
    g_ui.print = grab(MF_UI_W * MF_UI_H * 2);
    g_ui.thumbs = grab(MF_MENU_MAX_FRAMES * MF_THUMB_PX * 2);
    g_file = grab(FILE_BUF_BYTES);
    g_small = grab(160 * 120 * 2);
    if (!g_ui.px || !g_ui.print || !g_ui.thumbs || !g_file || !g_small) return 0;
    uint8_t *art = grab(MF_ART_RAM_BYTES);
    if (art && mf_art_open(&g_art, ART_PATH, art)) {
        g_ui.art = mf_art_get;
        g_ui.art_ctx = &g_art;
    } else {
        mf_cam_log("E-ART", ART_PATH, 0, 0);    /* M-Film works without the pictures */
    }
    mf_cam_key_fn = core_key;
    mf_dev_set_band_hook(mf_ui_band, &g_ui);
    mf_menu_init(&g_st);
    g_st.frame_cols = MF_UI_COLS;
    mf_cam_sync_roll();
    mf_cam_restore_roll();
    if (g_ui.art && g_st.roll_open) mf_art_get(&g_art, g_st.film, MF_ART_BIG);   /* ready before Wi-Fi */
    return 1;
}

static volatile int spytask_can_start;

/* boot.c: Canon's file system is up */
void core_spytask_can_start(void) { spytask_can_start = 1; }

/* lib.c: the screen changed (LCD / HDMI). display_needs_refresh says the same to the loop below. */
void gui_set_need_redraw(void) {}

void core_spytask(void) {
    extern void aram_malloc_init(void);
    extern void exmem_malloc_init(void);
    camera_info_init();
    aram_malloc_init();
    exmem_malloc_init();
    for (int i = 0; i < 1000 && !spytask_can_start; ++i) msleep(10);
    debug_led(0);                           /* the loader turned the green light on */

    mf_cam_log_start();
    if (!core_init()) {
        k_dead = 1;
        for (;;) msleep(1000);
    }
    mf_cam_log("READY", "ms", (int)get_tick_count(), 0);

    int is_open = 0, toast = 1;
    long toast_ms = 0, last_key = 0;
    for (;;) {
        msleep(10);
        long now = get_tick_count();
        if (display_needs_refresh) {        /* lib.c has just cleared the layer */
            display_needs_refresh = 0;
            g_st.dirty = 1;
            if (toast == 2) toast = 1;
        }

        if (toast && !is_open) {            /* "M-Film is on", for a moment after power-on */
            if (toast == 1 && chdk_rgba) {
                int w, h;
                mf_ui_render_toast(&g_ui, &g_st, &w, &h);
                show(w, h, 12, 12);
                if (!toast_ms) toast_ms = now;
                toast = 2;
            } else if (toast == 2 && now - toast_ms > TOAST_MS) {
                toast = 0;
                if (!k_open) clear_screen();
            }
        }

        if (k_open && !is_open) {
            is_open = 1;
            toast = 0;
            last_key = now;
            open_mfilm();
        }
        if (!is_open) continue;

        mf_key_t key;
        while (k_open && (key = key_pop()) != MF_KEY_NONE) {
            last_key = now;
            on_key(key);
            k_locked = g_st.dev_busy;
            if (g_st.dirty) break;          /* show every step of a held key */
        }
        mf_cam_poll();
        k_locked = g_st.dev_busy;
        if (g_st.dev_busy) last_key = now;
        if (now - last_key > IDLE_CLOSE_MS) k_open = 0;
        if (!k_open && !k_locked) {
            is_open = 0;
            close_mfilm();
            continue;
        }

        if (g_st.screen == MF_SCR_FRAMES && !g_ui.viewer && k_in == k_out && !g_st.dirty && thumbs_step() &&
            (now - t_drawn > THUMB_DRAW_MS || t_next >= g_st.frame_count)) {
            t_drawn = now;
            g_st.dirty = 1;
        }
        if (mf_menu_need_redraw(&g_st, (uint32_t)now)) draw();
    }
}
