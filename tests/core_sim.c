/* The M-Film core (chdk/core/mf_core.c, chdk/mf_cam.c and src/) running on a PC against a pretend
 * camera: a folder as the card, threads as DryOS tasks, a scripted keyboard, and CHDK's RGBA layer.
 *
 *   core_sim CARD_DIR SHOTS_DIR SAMPLE.CR2
 *
 * tests/build_core_sim.sh compiles the core against CHDK's headers and renames every CHDK function it
 * calls to ck_...; those are defined here. The run goes through a whole roll the way a person would:
 * power on, Wi-Fi, load a film, shoot, develop, look at the print, stop a develop, close with a half
 * press. It fails when a key goes to the wrong side, a file is wrong, or the core calls rename() or
 * remove() (Canon's rename crashes the G7 X Mark II) or writes into A/DCIM. */

#define _GNU_SOURCE
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "mfilm_menu.h"

static const char *card, *shots, *sample;
static int failed;

#define CHECK(c, ...) do { if (!(c)) { ++failed; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); putchar('\n'); } } while (0)

/* ---- CHDK, pretended ---- */

typedef struct { unsigned long attrib, size, ctime, mtime; } ck_stat_t;
typedef struct { char name[100]; } ck_dirent_t;
typedef struct { void *cam; int fw; ck_dirent_t dir; } ck_dir_t;
typedef struct { int start, end, total, allocated, peak, count, free, max_block, blocks; } ck_mem_t;

unsigned char ck_camera_info[65536];
unsigned int ck_mf_canon_layer[16] = { 0x11, 0x22 };
int ck_mf_canon_layer_ok = 1, ck_display_needs_refresh, ck_bm_w = 360, ck_bm_h = 240, ck_exmem_type_count;
static uint32_t layer[480 * 270];
unsigned char *ck_chdk_rgba;
static volatile int refreshes, shutdown_held, led = 1;

static const char *real_path(const char *p, char *buf) {
    if (strncmp(p, "A/", 2) != 0) { CHECK(0, "path %s", p); p = "A/x"; }
    snprintf(buf, 512, "%s/%s", card, p + 2);
    return buf;
}
static void no_dcim(const char *p, const char *what) { CHECK(strncmp(p, "A/DCIM", 6) != 0, "%s in DCIM: %s", what, p); }

long ck_get_tick_count(void) {
    static struct timespec t0;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (!t0.tv_sec) t0 = t;
    return (t.tv_sec - t0.tv_sec) * 1000 + (t.tv_nsec - t0.tv_nsec) / 1000000 + 1;
}
void ck_msleep(long ms) { usleep((useconds_t)ms * 1000); }
void ck_camera_info_init(void) {}
void ck_aram_malloc_init(void) {}
void ck_exmem_malloc_init(void) {}
void ck_debug_led(int on) { led = on; }
void ck_disable_shutdown(void) { shutdown_held = 1; }
void ck_enable_shutdown(void) { shutdown_held = 0; }
void ck_dcache_clean_all(void) {}
void ck_vid_bitmap_refresh(void) { ++refreshes; }
void ck_vid_bitmap_erase(void) { memset(layer, 0, sizeof(layer)); }
long ck_stat_get_vbatt(void) { return 3800; }
long ck_get_vbatt_min(void) { return 2980; }
long ck_get_vbatt_max(void) { return 4000; }
unsigned ck_GetFreeCardSpaceKb(void) { return 1000000; }
void ck_GetMemInfo(ck_mem_t *m) { memset(m, 0, sizeof(*m)); m->free = 1100 * 1024; m->max_block = 1000 * 1024; }
void ck_GetCombinedMemInfo(ck_mem_t *m) { memset(m, 0, sizeof(*m)); m->free = 2500 * 1024; m->max_block = 1400 * 1024; }
void *ck_exmem_alloc_uncached(unsigned t, unsigned n, void *i) { (void)t; (void)n; (void)i; return NULL; }
void ck_exmem_free_uncached(unsigned t) { (void)t; }
char *ck_get_exmem_type_name(unsigned t) { (void)t; return NULL; }
int ck_get_exmem_type_status(unsigned t, void *i) { (void)t; (void)i; return 0; }

static void *task_main(void *fn) { ((void (*)(void))fn)(); return NULL; }
int ck_CreateTask(const char *name, int prio, int stack, void *fn) {
    (void)name; (void)prio; (void)stack;
    pthread_t t;
    if (pthread_create(&t, NULL, task_main, fn)) return -1;
    pthread_detach(t);
    return 1;
}
void ck_ExitTask(void) { pthread_exit(NULL); }

void *ck_malloc(long n) { return malloc((size_t)n); }
void ck_free(void *p) { free(p); }
void *ck_umalloc(long n) { return malloc((size_t)n); }
void ck_ufree(void *p) { free(p); }
void *ck_memcpy(void *d, const void *s, long n) { return memcpy(d, s, (size_t)n); }
void *ck_memset(void *d, int c, int n) { return memset(d, c, (size_t)n); }
int ck_memcmp(const void *a, const void *b, long n) { return memcmp(a, b, (size_t)n); }
int ck_strlen(const char *s) { return (int)strlen(s); }
int ck_strcmp(const char *a, const char *b) { return strcmp(a, b); }
int ck_strncmp(const char *a, const char *b, long n) { return strncmp(a, b, (size_t)n); }
char *ck_strchr(const char *s, int c) { return strchr(s, c); }
char *ck_strrchr(const char *s, int c) { return strrchr(s, c); }
int ck_sprintf(char *b, const char *f, ...) {
    va_list a;
    va_start(a, f);
    int n = vsprintf(b, f, a);
    va_end(a);
    return n;
}
struct tm *ck_localtime(const unsigned long *t) { time_t v = (time_t)*t; return localtime(&v); }
struct tm *ck_get_localtime(void) { time_t v = time(NULL); return localtime(&v); }

FILE *ck_fopen(const char *p, const char *m) {
    char b[512];
    if (m[0] != 'r') CHECK(0, "fopen(%s, %s): only open / write / close may write", p, m);
    return fopen(real_path(p, b), m);
}
int ck_fclose(FILE *f) { return fclose(f); }
long ck_fread(void *b, long s, long n, FILE *f) { return (long)fread(b, (size_t)s, (size_t)n, f); }
long ck_fwrite(const void *b, long s, long n, FILE *f) { return (long)fwrite(b, (size_t)s, (size_t)n, f); }
long ck_fseek(FILE *f, long o, int w) { return fseek(f, o, w); }
char *ck_fgets(char *b, int n, FILE *f) { return fgets(b, n, f); }
int ck_open(const char *p, int fl, int mode) {
    char b[512];
    (void)mode;
    if (fl & 3) no_dcim(p, "open for writing");
    return open(real_path(p, b), (fl & 3) | (fl & 8 ? O_APPEND : 0) | (fl & 0x100 ? O_CREAT : 0) | (fl & 0x200 ? O_TRUNC : 0), 0644);
}
int ck_write(int fd, const void *b, long n) { return (int)write(fd, b, (size_t)n); }
int ck_close(int fd) { return close(fd); }
int ck_mkdir(const char *p) { char b[512]; no_dcim(p, "mkdir"); return mkdir(real_path(p, b), 0755); }
int ck_rename(const char *a, const char *b) { CHECK(0, "rename(%s, %s)", a, b); return -1; }
int ck_remove(const char *a) { CHECK(0, "remove(%s)", a); return -1; }
int ck_stat(const char *p, ck_stat_t *o) {
    char b[512];
    struct stat st;
    if (stat(real_path(p, b), &st)) return -1;
    if (o) { o->attrib = S_ISDIR(st.st_mode) ? 0x10 : 0x20; o->size = (unsigned long)st.st_size; o->ctime = o->mtime = (unsigned long)st.st_mtime; }
    return 0;
}
ck_dir_t *ck_opendir(const char *p) {
    char b[512];
    DIR *d = opendir(real_path(p, b));
    if (!d) return NULL;
    ck_dir_t *r = calloc(1, sizeof(*r));
    r->cam = d;
    return r;
}
ck_dirent_t *ck_readdir(ck_dir_t *d) {
    struct dirent *e = readdir(d->cam);
    if (!e) return NULL;
    snprintf(d->dir.name, sizeof(d->dir.name), "%.99s", e->d_name);
    return &d->dir;
}
int ck_closedir(ck_dir_t *d) { closedir(d->cam); free(d); return 0; }

/* ---- Keyboard ---- */

enum { UP = 1, DOWN, LEFT, RIGHT, SET, HALF, MENU = 10, WIFI = 43 };       /* CHDK keyboard.h */
static volatile int key_down[64], dial, canon_sees, released, polls;
long ck_kbd_is_key_pressed(long k) { return key_down[k]; }
long ck_kbd_get_pressed_key(void) { for (int i = 1; i < 64; ++i) if (key_down[i]) return i; return 0; }
void ck_kbd_key_release_all(void) { released = 1; }
long ck_get_jogdial_direction(void) { int d = dial; dial = 0; return d; }

extern long kbd_process(void);
extern void core_spytask(void), core_spytask_can_start(void);
extern mf_menu_state_t g_st;

static void *kbd_task(void *a) {
    (void)a;
    for (;;) {
        usleep(10000);
        released = 0;
        long r = kbd_process();
        CHECK(!r || released, "keys kept from Canon without kbd_key_release_all");
        canon_sees = !r;
        ++polls;
    }
    return NULL;
}
static void wait_polls(int n) { int p = polls; while (polls - p < n) usleep(2000); }
static void press(int k) { key_down[k] = 1; wait_polls(3); key_down[k] = 0; wait_polls(3); usleep(60000); }

/* ---- Script helpers ---- */

static int layer_used(void) { int n = 0; for (int i = 0; i < 480 * 270; ++i) n += layer[i] != 0; return n; }

static void shot(const char *name) {
    static int no;
    char p[600];
    snprintf(p, sizeof(p), "%s/%02d-%s.ppm", shots, ++no, name);
    FILE *f = fopen(p, "wb");
    if (!f) { CHECK(0, "%s", p); return; }
    fprintf(f, "P6\n%d %d\n255\n", ck_bm_w, ck_bm_h);
    for (int y = 0; y < ck_bm_h; ++y)
        for (int x = 0; x < ck_bm_w; ++x) {
            uint32_t v = layer[y * 480 + x];
            uint8_t c[3] = { (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };
            if (!(v >> 24)) c[0] = c[1] = c[2] = 90;        /* transparent: Canon's picture */
            fwrite(c, 1, 3, f);
        }
    fclose(f);
}
static int wait_screen(mf_screen_t s, int ms) {
    for (long t = ck_get_tick_count(); ck_get_tick_count() - t < ms; usleep(5000)) if (g_st.screen == s) { usleep(80000); return 1; }
    return 0;
}
static int file_has(const char *rel, const char *text) {
    char p[512], *b;
    snprintf(p, sizeof(p), "%s/%s", card, rel);
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    b = calloc(1, 1 << 20);
    size_t n = fread(b, 1, (1 << 20) - 1, f);
    fclose(f);
    int yes = text ? strstr(b, text) != NULL : n > 0;
    free(b);
    return yes;
}
static void shoot(int n) {
    char cmd[1200];
    snprintf(cmd, sizeof(cmd), "mkdir -p '%s/DCIM/100CANON' && ln -sf '%s' '%s/DCIM/100CANON/IMG_%04d.CR2'", card, sample, card, n);
    CHECK(system(cmd) == 0, "%s", cmd);
}

int main(int argc, char **argv) {
    if (argc != 4) return 2;
    card = argv[1];
    shots = argv[2];
    sample = argv[3];
    shoot(1);                                       /* older than the first roll */
    pthread_t t;
    pthread_create(&t, NULL, kbd_task, NULL);
    pthread_create(&t, NULL, task_main, (void *)core_spytask);

    usleep(100000);
    CHECK(led == 1 && !file_has("MFILM/MFILM.LOG", NULL), "the core started before the card was ready");
    core_spytask_can_start();
    for (int i = 0; i < 400 && !file_has("MFILM/MFILM.LOG", "READY"); ++i) usleep(10000);
    CHECK(led == 0, "the loader's light is still on");
    CHECK(file_has("MFILM/MFILM.LOG", "READY"), "not ready");
    usleep(200000);
    CHECK(!layer_used(), "drew before Canon's screen was up");
    ck_chdk_rgba = (unsigned char *)layer;
    usleep(200000);
    CHECK(layer_used() > 1000, "no power-on label");
    shot("toast");
    key_down[SET] = 1; wait_polls(3); CHECK(canon_sees, "SET kept from Canon while closed"); key_down[SET] = 0;
    usleep(3300000);
    CHECK(!layer_used(), "the power-on label stays");

    /* Wi-Fi opens at once */
    long t0 = ck_get_tick_count();
    key_down[WIFI] = 1;
    wait_polls(2);
    CHECK(!canon_sees, "Canon saw the Wi-Fi key");
    while (!layer_used() && ck_get_tick_count() - t0 < 2000) usleep(500);
    printf("Wi-Fi to Home: %ld ms (PC)\n", ck_get_tick_count() - t0);
    key_down[WIFI] = 0;
    CHECK(wait_screen(MF_SCR_HOME, 1000) && !g_st.roll_open, "Home");
    CHECK(shutdown_held, "auto power off is not held");
    shot("home-empty");

    /* New film */
    press(SET);
    CHECK(wait_screen(MF_SCR_LOAD, 1000), "New film");
    press(RIGHT);
    dial = 0;
    press(DOWN);
    shot("new-film");
    CHECK(g_st.load_film == 1 && g_st.load_exposures == 24, "film %d %d", g_st.load_film, g_st.load_exposures);
    press(SET);
    CHECK(wait_screen(MF_SCR_HOME, 1000) || g_st.screen == MF_SCR_SHOOT, "after load: screen %d", g_st.screen);
    CHECK(g_st.roll_open && g_st.roll_number == 1, "roll");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "gold200"), "roll log");
    if (g_st.screen != MF_SCR_HOME) press(WIFI);
    shot("home-loaded");

    /* "Shoot" closes; Canon must not see that SET */
    g_st.cursor = 0;
    key_down[SET] = 1;
    for (int i = 0; i < 20; ++i) { wait_polls(1); CHECK(!canon_sees, "Canon saw SET of \"Shoot\""); }
    key_down[SET] = 0;
    wait_polls(3);
    CHECK(canon_sees, "keys not given back");
    usleep(100000);
    CHECK(!layer_used() && !shutdown_held, "not closed");

    for (int i = 2; i <= 9; ++i) shoot(i);
    press(WIFI);
    usleep(300000);
    CHECK(g_st.shot == 8, "counted %d of 8", g_st.shot);
    shot("home-shot");

    /* Darkroom, contact sheet */
    press(DOWN); press(DOWN); press(SET);
    CHECK(wait_screen(MF_SCR_ROLLS, 1000), "Darkroom");
    shot("darkroom");
    press(SET);
    CHECK(wait_screen(MF_SCR_FRAMES, 1000) && g_st.frame_count == 8, "frames %d", g_st.frame_count);
    usleep(1200000);
    press(RIGHT); press(DOWN);
    CHECK(g_st.selected_frame == 7, "selected %d", g_st.selected_frame);
    press(LEFT);
    shot("frames");

    /* Develop: Wi-Fi and half press do nothing, the print is written once */
    press(SET);
    CHECK(g_st.screen == MF_SCR_DEV || g_st.screen == MF_SCR_DONE, "develop: screen %d", g_st.screen);
    press(WIFI); press(HALF);
    CHECK(!canon_sees || g_st.screen == MF_SCR_DONE, "closed while developing");
    for (int i = 0; i < 600 && g_st.dev_percent < 55 && g_st.dev_busy; ++i) usleep(20000);
    usleep(400000);
    shot("developing");
    CHECK(wait_screen(MF_SCR_DONE, 60000), "develop did not finish: screen %d err %d", g_st.screen, g_st.last_err);
    shot("done");
    CHECK(file_has("MFILM/PRINTS/R001/MF_0107S.JPG", NULL), "no print");
    CHECK(file_has("MFILM/MFILM.LOG", " OK "), "no OK in the log");

    /* Next frame, back to the printed one, look at it */
    press(SET);
    CHECK(g_st.screen == MF_SCR_FRAMES && g_st.selected_frame == 7, "next frame %d", g_st.selected_frame);
    press(LEFT); press(SET);
    usleep(200000);
    shot("view");
    CHECK(g_st.screen == MF_SCR_FRAMES, "viewer");
    press(MENU);

    /* Stop a develop: no file */
    press(LEFT); press(SET);
    CHECK(g_st.screen == MF_SCR_DEV, "develop 2: screen %d", g_st.screen);
    press(MENU);
    shot("stop");
    press(SET);
    CHECK(wait_screen(MF_SCR_FRAMES, 20000), "stop: screen %d", g_st.screen);
    CHECK(!file_has("MFILM/PRINTS/R001/MF_0106S.JPG", NULL), "a stopped develop left a print");

    /* Half press: closed, and Canon sees it on the same poll */
    key_down[HALF] = 1;
    wait_polls(2);
    CHECK(canon_sees, "half press kept from Canon");
    usleep(150000);
    key_down[HALF] = 0;
    CHECK(!layer_used() && !shutdown_held, "half press did not close");

    /* HDMI: 480 x 270 layer; lib.c clears it and asks for a redraw */
    press(WIFI);
    usleep(100000);
    ck_bm_w = 480; ck_bm_h = 270;
    ck_vid_bitmap_erase();
    ck_display_needs_refresh = 1;
    usleep(200000);
    CHECK(layer_used() == 360 * 240, "HDMI: %d pixels", layer_used());
    shot("hdmi");
    CHECK(layer[15 * 480 + 60] && !layer[14 * 480 + 60] && !layer[15 * 480 + 59], "HDMI: not centred");

    /* Left alone: closes itself so the camera can go to sleep */
    usleep(IDLE_CLOSE_MS * 1000 + 600000);
    CHECK(!layer_used() && canon_sees && !shutdown_held, "did not close when left alone");

    printf(failed ? "core_sim: %d checks FAILED\n" : "core_sim: all checks passed\n", failed);
    fflush(stdout);
    _exit(failed != 0);
}
