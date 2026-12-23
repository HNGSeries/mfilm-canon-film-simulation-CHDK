/* The M-Film core (chdk/core, src/ and the film OS) running on a PC against a pretend G7 X Mark II: a
 * folder as the card, threads as the camera's tasks, a scripted keyboard, CHDK's RGBA layer, and the
 * camera's memory, handed out by CHDK's own allocator.
 *
 *   core_sim CARD_DIR SHOTS_DIR A.CR2 B.CR2 [again | sharp | dial | touch | keys "W .40 !films ..."]
 *
 * tests/build_core_sim.sh compiles the core against CHDK's headers and renames every CHDK function it
 * calls to ck_...; those are defined here and in core_sim_ck.c. The run goes through a whole roll the
 * way a person would: power on, Wi-Fi, load a film, shoot, wind on, rewind, develop, look at the prints,
 * delete them, change settings. "again" is the camera turned on once more with the same card, "sharp" a
 * new card, the sharp screen off and on after the shelf, and a roll developed with a language's file in
 * memory. Those three are in the Classic look. "dial" is a roll of 12 in the look with the dial, from
 * the film to its prints. "touch", in a build for it, is the touch test, and "keys" presses what it is
 * given, to look at a page. It fails when a key goes to the wrong side, the wrong screen shows (every
 * text drawn is listed), a text is too small or cut short, a file is wrong, memory runs out, or the core
 * calls rename() or remove() (Canon's rename crashes the G7 X Mark II) or writes into A/DCIM. */

#define _GNU_SOURCE
#include <dirent.h>
#include <execinfo.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "fos.h"

static const char *card, *shots, *sample[2];
static int failed;

#define CHECK(c, ...) do { if (!(c)) { ++failed; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); putchar('\n'); fflush(stdout); } } while (0)

/* ---- CHDK, pretended ---- */

typedef struct { unsigned long attrib, size, ctime, mtime; } ck_stat_t;
typedef struct { char name[100]; } ck_dirent_t;
typedef struct { void *cam; int fw; ck_dirent_t dir; } ck_dir_t;
typedef struct { int start, end, total, allocated, peak, count, free, max_block, blocks; } ck_mem_t;

unsigned int ck_mf_canon_layer[16] = { 0x11, 0x22 };
int ck_mf_canon_layer_ok = 1, ck_display_needs_refresh, ck_bm_w = 360, ck_bm_h = 240, ck_mf_sharp_layer;
static uint32_t layer[480 * 270];
unsigned char *ck_chdk_rgba;
static volatile int refreshes, shutdown_held, led = 1;
static volatile int counter = 100, tv96 = 672, av96 = 256, bv96 = 500, sv96 = 400, ev96, format = 2, iso = 0, iso_sets;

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
void ck_vid_bitmap_erase(void) { memset(layer, 0, sizeof(layer)); }
long ck_stat_get_vbatt(void) { return 3800; }
long ck_get_vbatt_min(void) { return 2980; }
long ck_get_vbatt_max(void) { return 4000; }
int ck_mf_on_lcd(void) { return ck_bm_w == 360; }
long ck_get_exposure_counter(void) { return counter; }
int ck_is_video_recording(void) { return 0; }
int ck_shooting_in_progress(void) { return 0; }
short ck_shooting_get_tv96(void) { return (short)tv96; }
short ck_shooting_get_av96(void) { return (short)av96; }
short ck_shooting_get_bv96(void) { return (short)bv96; }
short ck_shooting_get_sv96_real(void) { return (short)sv96; }
short ck_shooting_get_ev_correction1(void) { return (short)ev96; }
int ck_shooting_get_canon_image_format(void) { return format; }
int ck_shooting_get_iso_mode(void) { return iso; }
void ck_shooting_set_iso_mode(int v) { iso = v; ++iso_sets; }
extern void sim_set_mode(int rec, int video, int manual), sim_canon_menu(int open);
extern void sim_heap(int i, void *mem, int size), *sim_heap_alloc(int size), sim_heap_info(int i, int *used, int *peak, int *free, int *largest);
extern int sim_heap_free(void *p);

/* for CHDK's core/suba.c, always called with mem_lock held */
int ck_CreateBinarySemaphore(char *name, int start) { (void)name; (void)start; return 1; }
int ck_TakeSemaphore(int s, int ms) { (void)s; (void)ms; return 0; }
void ck_GiveSemaphore(int s) { (void)s; }
void ck_DebugAssert(char *file, int line) { CHECK(0, "the heap is damaged: %s:%d", file, line); abort(); }
long ck_sprintf(char *o, const char *f, ...) { *o = 0; puts(f); return 0; }

/* Memory: ARAM, then EXMEM, then Canon's. SIM_HEAP=pc: a malloc of the PC's for each piece, so that a
 * sanitizer sees a write past the end of one; else CHDK's allocator in two blocks of the camera's size.
 * SIM_EXMEM=4096: the camera gives only 4 MB of the 5 that are asked for. */
#define ARAM (136 * 1024)
#define EXMEM_MAX (5120 * 1024)
#define CANON (1200 * 1024)
static int exmem_size = EXMEM_MAX, lab_size;
static int on_pc, canon_used, canon_peak, pc_used, pc_peak;
static pthread_mutex_t mem_lock = PTHREAD_MUTEX_INITIALIZER;
struct head { long size, canon; };

/* SIM_BLOCKS=1: print the blocks in use, and who asked for them, each time memory() is called */
static struct { void *p; long n; void *who[8]; } block[2000];
static void block_add(void *p, long n) {
    if (!getenv("SIM_BLOCKS") || !p) return;
    int i = 0;
    while (block[i].p) ++i;
    void *who[10];
    backtrace(who, 10);
    memcpy(block[i].who, who + 2, sizeof(block[i].who));
    block[i].n = n;
    block[i].p = p;
}
static void blocks(const char *what) {
    static int no;
    extern const char __executable_start;
    ++no;
    printf("(%s is list %d)\n", what, no);
    for (int i = 0; i < 2000; ++i) {
        if (!block[i].p || block[i].n < 8000) continue;
        printf("BLOCK %d %ld", no, block[i].n);
        for (int k = 0; k < 6; ++k) printf(" %#lx", (long)((const char *)block[i].who[k] - &__executable_start) - 1);
        printf("\n");
    }
}

void *ck_malloc(long n) {
    if (on_pc && n > 720 * 480 * 6) return lab_size = (int)n, NULL;        /* not the lab's heap: each piece of it from the PC, for AddressSanitizer */
    pthread_mutex_lock(&mem_lock);
    void *p = on_pc ? NULL : sim_heap_alloc((int)n);
    if (!p) {
        int canon = !on_pc || pc_used + n > ARAM + exmem_size;
        if (!canon || canon_used + n <= CANON) {
            struct head *h = malloc(sizeof(*h) + (size_t)n);
            h->size = n;
            h->canon = canon;
            if (canon) canon_used += n; else pc_used += n;
            if (canon_used > canon_peak) canon_peak = canon_used;
            if (pc_used > pc_peak) pc_peak = pc_used;
            p = h + 1;
        }
    }
    block_add(p, n);
    pthread_mutex_unlock(&mem_lock);
    if (p) memset(p, 0xA5, (size_t)n);
    return p;
}
void ck_free(void *p) {
    if (!p) return;
    pthread_mutex_lock(&mem_lock);
    for (int i = 0; i < 2000; ++i) if (block[i].p == p) block[i].p = NULL;
    if (on_pc || !sim_heap_free(p)) {
        struct head *h = (struct head *)p - 1;
        if (h->canon) canon_used -= h->size; else pc_used -= h->size;
        free(h);
    }
    pthread_mutex_unlock(&mem_lock);
}
/* memory without the cache is always Canon's */
void *ck_umalloc(long n) {
    pthread_mutex_lock(&mem_lock);
    struct head *h = canon_used + n <= CANON ? malloc(sizeof(*h) + (size_t)n) : NULL;
    if (h) {
        h->size = n;
        h->canon = 1;
        canon_used += n;
        if (canon_used > canon_peak) canon_peak = canon_used;
    }
    pthread_mutex_unlock(&mem_lock);
    return h ? h + 1 : NULL;
}
void ck_ufree(void *p) {
    struct head *h = (struct head *)p - 1;
    pthread_mutex_lock(&mem_lock);
    canon_used -= h->size;
    pthread_mutex_unlock(&mem_lock);
    free(h);
}
static const uint32_t *sharp_px;        /* the core's sharp layer */
uint32_t *ck_sim_uncached(void *p) {
    CHECK(((unsigned long)p & 255) == 0, "the camera would show the sharp layer from %d bytes before it", (int)((unsigned long)p & 255));
    return (uint32_t *)(sharp_px = p);
}
void ck_GetMemInfo(ck_mem_t *m) { memset(m, 0, sizeof(*m)); m->free = m->max_block = CANON - canon_used; }
int ck_GetExMemInfo(ck_mem_t *m) {
    int used, peak;
    memset(m, 0, sizeof(*m));
    if (on_pc) {
        m->free = m->max_block = exmem_size - lab_size - pc_used;
        lab_size = 0;                   /* the core has just asked for the lab: from now on each piece of it counts */
    }
    else sim_heap_info(1, &used, &peak, &m->free, &m->max_block);
    return 1;
}
void ck_GetCombinedMemInfo(ck_mem_t *m) {
    int used, peak, largest;
    ck_GetMemInfo(m);
    if (on_pc) { m->free += ARAM + exmem_size - pc_used; m->max_block = m->free; return; }
    for (int i = 0; i < 2; ++i) {
        int left;
        sim_heap_info(i, &used, &peak, &left, &largest);
        m->free += left;
        if (largest > m->max_block) m->max_block = largest;
    }
}

void *ck_memcpy(void *d, const void *s, long n) { if (!s && !n) return d; return memcpy(d, s, (size_t)n); }
void *ck_memset(void *d, int c, int n) { return memset(d, c, (size_t)n); }
int ck_memcmp(const void *a, const void *b, long n) { return memcmp(a, b, (size_t)n); }
long ck_strlen(const char *s) { return (long)strlen(s); }
int ck_strcmp(const char *a, const char *b) { return strcmp(a, b); }
int ck_strncmp(const char *a, const char *b, long n) { return strncmp(a, b, (size_t)n); }
char *ck_strchr(const char *s, int c) { return strchr(s, c); }
long ck_strtol(const char *s, char **e, int b) { return strtol(s, e, b); }
struct tm *ck_localtime(const unsigned long *t) { time_t v = (time_t)*t; return localtime(&v); }
struct tm *ck_get_localtime(void) { time_t v = time(NULL); return localtime(&v); }

static volatile int open_files;
FILE *ck_fopen(const char *p, const char *m) {
    char b[512];
    if (m[0] != 'r') CHECK(0, "fopen(%s, %s): only open / write / close may write", p, m);
    FILE *f = fopen(real_path(p, b), m);
    if (f) ++open_files;
    return f;
}
long ck_fclose(FILE *f) { --open_files; return fclose(f); }
long ck_fread(void *b, long s, long n, FILE *f) { return (long)fread(b, (size_t)s, (size_t)n, f); }
long ck_fseek(FILE *f, long o, long w) { return fseek(f, o, (int)w); }
char *ck_fgets(char *b, int n, FILE *f) { return fgets(b, n, f); }
int ck_open(const char *p, int fl, int mode) {
    char b[512];
    (void)mode;
    if (fl & 3) no_dcim(p, "open for writing");
    int fd = open(real_path(p, b), (fl & 3) | (fl & 8 ? O_APPEND : 0) | (fl & 0x100 ? O_CREAT : 0) | (fl & 0x200 ? O_TRUNC : 0), 0644);
    if (fd >= 0) ++open_files;
    return fd;
}
int ck_write(int fd, const void *b, long n) { return (int)write(fd, b, (size_t)n); }
int ck_close(int fd) { --open_files; return close(fd); }
long ck_mkdir(const char *p) { char b[512]; no_dcim(p, "mkdir"); return mkdir(real_path(p, b), 0755); }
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
    ++open_files;
    return r;
}
ck_dirent_t *ck_readdir(ck_dir_t *d) {
    struct dirent *e = readdir(d->cam);
    if (!e) return NULL;
    snprintf(d->dir.name, sizeof(d->dir.name), "%.99s", e->d_name);
    return &d->dir;
}
int ck_closedir(ck_dir_t *d) { --open_files; closedir(d->cam); free(d); return 0; }

/* ---- The screen, as it comes out: the layer over a made-up LiveView ---- */

static uint32_t live(int x, int y) {
    int r = 230 - 120 * y / 480, g = 150 - 70 * y / 480, b = 120 + 40 * y / 480, dx = x - 250, dy = y - 200;
    if (dx * dx + dy * dy < 1600) { r = 255; g = 230; b = 190; }
    if (y > 290 + (x / 90 % 2) * 50 + x % 37 / 6) { r = 44; g = 38; b = 42; }
    return (uint32_t)(r << 16 | g << 8 | b);
}

static void shown(uint8_t *rgb) {       /* 720 x 480 */
    int left = (ck_bm_w - 360) / 2, top = (ck_bm_h - 240) / 2;
    for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 720; ++x, rgb += 3) {
            uint32_t v = ck_mf_sharp_layer && sharp_px && ck_bm_w == 360 ? sharp_px[y * 720 + x] : layer[(top + y / 2) * 480 + left + x / 2], l = live(x, y);
            uint32_t a = v >> 24;
            a += a >> 7;
            for (int c = 0; c < 3; ++c) rgb[c] = (uint8_t)(((v >> (16 - 8 * c) & 255) * a + (l >> (16 - 8 * c) & 255) * (256 - a)) >> 8);
        }
}
static void shot(const char *name) {
    static int no;
    static uint8_t rgb[720 * 480 * 3];
    char p[600];
    snprintf(p, sizeof(p), "%s/%02d-%s.ppm", shots, ++no, name);
    FILE *f = fopen(p, "wb");
    if (!f) { CHECK(0, "%s", p); return; }
    shown(rgb);
    fprintf(f, "P6\n720 480\n255\n");
    fwrite(rgb, 1, sizeof(rgb), f);
    fclose(f);
}
/* SIM_FILM=dir: every picture sent to the screen while filming, as dir/ms-in-6-digits.ppm */
static volatile int filming;
void ck_vid_bitmap_refresh(void) {
    static uint8_t rgb[720 * 480 * 3];
    ++refreshes;
    const char *dir = getenv("SIM_FILM");
    if (!filming || !dir) return;
    char p[600];
    snprintf(p, sizeof(p), "%s/%06ld.ppm", dir, ck_get_tick_count());
    FILE *f = fopen(p, "wb");
    if (!f) return;
    shown(rgb);
    fprintf(f, "P6\n720 480\n255\n");
    fwrite(rgb, 1, sizeof(rgb), f);
    fclose(f);
}
static int on_sharp(void) { return ck_mf_sharp_layer && sharp_px && ck_bm_w == 360; }
/* what is drawn on the screen, in CHDK's pixels, each of them four of the sharp layer's */
static int layer_used(void) {
    int n = 0;
    if (on_sharp()) {
        for (int i = 0; i < 720 * 480; ++i) n += sharp_px[i] != 0;
        return (n + 3) / 4;
    }
    for (int i = 0; i < 480 * 270; ++i) n += layer[i] != 0;
    return n;
}

/* ---- Every text the film OS draws ---- */

static char said[1 << 16];
static int said_n;
static pthread_mutex_t said_lock = PTHREAD_MUTEX_INITIALIZER;
/* Both looks are read at arm's length and touched: no text under 20 pixels, and in English none cut short but
 * the names above and below the one the dial is at. Said once each, at the end (done) */
static int plain = 1;                   /* English, and none of the pictures of a viewfinder: this is checked */
static char wrong[4096];
extern const struct fos_font fos_font_c28;
/* on pictures: the viewfinder's, a canister's (its film), and the label at power-on */
static int pictured(const char *s) {
    static const char *const t[] = { "WIND", "FILM", "f", "/36", "/12", "0", "125   f4   12", "35 MM FILM SYSTEM", "Portra 400  1/36",
                                     FOS_NAME, "WI-FI" };
    for (int i = 0; i < (int)(sizeof(t) / sizeof(*t)); ++i) if (!strcmp(s, t[i])) return 1;
    for (int i = 0; i < fos_nfilms; ++i) if (!strcmp(s, fos_films[i].name)) return 1;
    return 0;
}
static void traced(const struct fos_font *f, int x, int y, int w, const uint8_t *px, const int *room, const char *s, int full, int maxw) {
    (void)x; (void)y; (void)w; (void)px; (void)room;
    if (!f || !s) return;
    if (plain && *s && !pictured(s) && ((full && f != &fos_font_c28) || f == &fos_font_xs || f == &fos_font_sm || f == &fos_font_xs_fine || f == &fos_font_sm_fine)) {
        char b[300];
        snprintf(b, sizeof(b), "  %s [%s] %d of %d\n", full ? "cut short:" : "too small:", s, maxw, full);
        if (!strstr(wrong, b) && strlen(wrong) + strlen(b) < sizeof(wrong)) strcat(wrong, b);
    }
    int n = (int)strlen(s) + 1;
    pthread_mutex_lock(&said_lock);
    if (said_n + n < (int)sizeof(said)) { memcpy(said + said_n, s, (size_t)n); said_n += n; }
    pthread_mutex_unlock(&said_lock);
}
static void hush(void) { pthread_mutex_lock(&said_lock); said_n = 0; pthread_mutex_unlock(&said_lock); }
static int heard(const char *t) {
    int yes = 0;
    pthread_mutex_lock(&said_lock);
    for (int i = 0; i < said_n && !yes; i += (int)strlen(said + i) + 1) yes = strstr(said + i, t) != NULL;
    pthread_mutex_unlock(&said_lock);
    return yes;
}
static int wait_for(const char *t, int ms) {
    for (long t0 = ck_get_tick_count(); ck_get_tick_count() - t0 < ms; usleep(5000)) if (heard(t)) { usleep(450000); return 1; }
    printf("  not [%s] but:", t);
    for (int i = 0, k; i < said_n; i += (int)strlen(said + i) + 1) {
        for (k = 0; k < i && strcmp(said + k, said + i); ) k += (int)strlen(said + k) + 1;
        if (k == i) printf(" [%s]", said + i);
    }
    printf("\n");
    return 0;
}

/* a text only that page has: Home and developing in the Classic look, the films with the dial */
#define HOME "Look, viewfinder, prints"
#define DEVELOPING "DEVELOPING"
#define DIAL "Cine"

/* ---- Keyboard ---- */

enum { UP = 1, DOWN, LEFT, RIGHT, SET, HALF, MENU = 10, RING = 11, VIDEO = 18, PLAYBACK = 33, WIFI = 43 };      /* CHDK keyboard.h */
static volatile int key_down[64], dial, canon_sees, released, menu_made, polls;
long ck_kbd_is_key_pressed(long k) { return key_down[k]; }
long ck_kbd_get_pressed_key(void) { for (int i = 1; i < 64; ++i) if (key_down[i]) return i; return 0; }
void ck_kbd_key_release_all(void) { released = 1; }
void ck_kbd_key_press(long k) { CHECK(k == MENU, "made key %ld", k); ++menu_made; }
long ck_get_jogdial_direction(void) { int d = dial; dial = 0; return d; }

extern long kbd_process(void);
extern void core_spytask(void), core_spytask_can_start(void);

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
static void press(int k) { key_down[k] = 1; wait_polls(3); key_down[k] = 0; wait_polls(3); usleep(120000); }
static void turn(int way) { dial = way; wait_polls(3); usleep(120000); }        /* 100 / 101 the rear dial, 102 / 103 the lens ring */
/* a press Canon must not see any part of */
static void press_ours(int k) {
    key_down[k] = 1;
    for (int i = 0; i < 12; ++i) { wait_polls(1); CHECK(i == 0 || !canon_sees, "Canon saw key %d", k); }
    key_down[k] = 0;
    wait_polls(3);
}
static void press_canons(int k) {
    key_down[k] = 1;
    wait_polls(3);
    CHECK(canon_sees, "key %d kept from Canon", k);
    key_down[k] = 0;
    wait_polls(3);
}

/* ---- Script helpers ---- */

static char *file_text(const char *rel, size_t *n) {
    char p[512];
    snprintf(p, sizeof(p), "%s/%s", card, rel);
    FILE *f = fopen(p, "rb");
    if (!f) return NULL;
    char *b = calloc(1, 1 << 22);
    *n = fread(b, 1, (1 << 22) - 1, f);
    fclose(f);
    return b;
}
static int file_has(const char *rel, const char *text) {
    size_t n = 0;
    char *b = file_text(rel, &n);
    int yes = b && (text ? strstr(b, text) != NULL : n > 0);
    free(b);
    return yes;
}
static int is_jpeg(const char *rel) {
    size_t n = 0;
    uint8_t *b = (uint8_t *)file_text(rel, &n);
    int yes = b && n > 20000 && b[0] == 0xFF && b[1] == 0xD8 && b[n - 2] == 0xFF && b[n - 1] == 0xD9;
    free(b);
    return yes;
}
static const char *folder = "762___01";
static void put_picture(int n, const char *ext) {
    char cmd[1600];
    snprintf(cmd, sizeof(cmd), "mkdir -p '%s/DCIM/%s' && ln -sf '%s' '%s/DCIM/%s/IMG_%04d.%s'", card, folder, sample[n & 1], card, folder, n, ext);
    CHECK(system(cmd) == 0, "%s", cmd);
}
/* the shutter button: half down, a picture, Canon's counter first and the file a moment later */
static void shoot(int n) {
    key_down[HALF] = 1;
    usleep(250000);
    CHECK(canon_sees, "half press kept from Canon");
    counter = n;
    key_down[HALF] = 0;
    usleep(400000);
    put_picture(n, "CR2");
    usleep(700000);
}
static void check_screen_gone(const char *when) {
    usleep(700000);
    CHECK(!shutdown_held, "%s: auto power off is still held", when);
    CHECK(canon_sees, "%s: keys not given back", when);
}
static char stack[4 << 20] __attribute__((aligned(4096)));
static int stack_used(void) {
    int i = 0;
    while (i < (int)sizeof(stack) && stack[i] == (char)0xA5) ++i;
    return (int)sizeof(stack) - i;
}
static void start(void) {
    pthread_t t;
    extern void fos_gfx_init(void);
    static char aram[ARAM] __attribute__((aligned(16))), exmem[EXMEM_MAX] __attribute__((aligned(16)));
    fos_text_trace = traced;
    sim_heap(0, aram, ARAM);
    sim_heap(1, exmem, exmem_size);
    sim_canon_menu(0);
    pthread_create(&t, NULL, kbd_task, NULL);
    pthread_attr_t a;
    pthread_attr_init(&a);
    memset(stack, 0xA5, sizeof(stack));
    pthread_attr_setstack(&a, stack, sizeof(stack));
    pthread_create(&t, &a, (void *(*)(void *))(void *)core_spytask, NULL);
}
static void memory(const char *what) {
    if (getenv("SIM_BLOCKS")) blocks(what);
    int used, peak, left, largest;
    if (on_pc) { printf("memory, %s: %d KB of M-Film's at most, %d of Canon's\n", what, pc_peak / 1024, canon_peak / 1024); return; }
    printf("memory, %s:", what);
    for (int i = 0; i < 2; ++i) {
        sim_heap_info(i, &used, &peak, &left, &largest);
        printf(" %s %d KB used, %d at most, largest free %d;", i ? "EXMEM" : "ARAM", used / 1024, peak / 1024, largest / 1024);
    }
    printf(" Canon's %d KB, %d at most\n", canon_used / 1024, canon_peak / 1024);
}
static int allowed_oom;                 /* the sharp screen leaves less: the shelf then keeps fewer canisters */
static int done(void) {
    printf("stack of the screen task: %d bytes at most, the C library's here included\n", stack_used());
    size_t n = 0;
    char *log = file_text("MFILM/MFILM.LOG", &n);
    CHECK(log, "no log");
    if (!allowed_oom) CHECK(!strstr(log, "memory: no "), "memory ran out");
    free(log);
    CHECK(open_files == 0, "%d files left open", open_files);
    CHECK(!wrong[0], "texts:\n%s", wrong);
    printf(failed ? "core_sim: %d checks FAILED\n" : "core_sim: all checks passed\n", failed);
    fflush(stdout);
    _exit(failed != 0);
}

/* how often the log says that developing ended */
static int developed_times(void) {
    size_t len = 0;
    int n = 0;
    char *b = file_text("MFILM/MFILM.LOG", &len);
    for (const char *p = b; p && (p = strstr(p, "after developing")); ++p) ++n;
    free(b);
    return n;
}
static int developed(int before) {
    int coarse = 0;
    for (int i = 0; i < 900 && developed_times() == before; ++i) {
        coarse |= !ck_mf_sharp_layer;
        usleep(100000);
    }
    CHECK(coarse == (exmem_size < EXMEM_MAX), "the darkroom is %s with %d KB", coarse ? "not sharp" : "sharp", exmem_size / 1024);
    return developed_times() == before + 1;
}
/* from the films on the dial to the Classic look's Home */
static void to_classic(void) {
    for (int i = 0; i < 3; ++i) press(RIGHT);
    CHECK(wait_for("One big dial", 3000), "the dial's settings");
    hush();
    press(DOWN);
    CHECK(wait_for("Look: Classic", 3000), "the other look's settings");
    press(MENU);
    CHECK(wait_for(HOME, 3000), "home");
    usleep(300000);
    press(DOWN);                                    /* from Settings, where it was, to the first */
    usleep(300000);
}

/* the camera turned on again: what it has to remember */
static int again(void) {
    int before = developed_times();
    allowed_oom = 1;
    start();
    core_spytask_can_start();
    ck_chdk_rgba = (unsigned char *)layer;
    CHECK(wait_for(FOS_NAME, 5000), "no power-on label");
    press(WIFI);
    CHECK(wait_for(HOME, 6000), "home after the boot animation");
    CHECK(ck_mf_sharp_layer, "the sharp screen was not remembered");
    CHECK(heard("2 shot, 34 left"), "the roll in the camera");
    shot("again-home");
    /* all over the shelf, a photograph of a film, and then the darkroom: 2 MB in one piece all the same */
    hush();
    press(DOWN);
    press(SET);
    CHECK(wait_for("COLOUR", 3000), "the shelf");
    for (int i = 0; i < 14; ++i) { press(RIGHT); if (i % 5 == 4) turn(103); }
    usleep(500000);
    if (file_has("MFILM/SAMPLES/F001.BMP", NULL)) {
        press(PLAYBACK);
        usleep(1500000);
        shot("again-sample");
        CHECK(!heard("No sample"), "no sample");
        press(RIGHT);
        usleep(1200000);
        shot("again-sample-2");
        press(MENU);
    }
    usleep(900000);
    press(MENU);
    usleep(500000);
    memory("after the shelf");
    hush();
    press(DOWN);
    press(SET);
    CHECK(wait_for("Develop 1 roll", 3000), "the darkroom");
    usleep(400000);
    press(UP);
    press(SET);                                     /* finish the roll in the camera */
    usleep(500000);
    press(SET);
    usleep(1500000);
    CHECK(file_has("MFILM/ROLLS/ROLL_002.TXT", "# rewound"), "not rewound from the darkroom");
    shot("again-darkroom");
    hush();
    press(SET);
    usleep(600000);
    shot("again-ask");
    press(SET);
    CHECK(developed(before), "not developed");
    CHECK(ck_mf_sharp_layer, "the sharp screen is not back after developing");
    usleep(1500000);
    shot("again-developed");
    memory("developed again");
    CHECK(file_has("MFILM/DARKROOM/R002/F02.BMP", NULL), "no print");
    press(WIFI);
    check_screen_gone("developed");
    hush();
    press(WIFI);
    CHECK(wait_for(HOME, 3000), "home");
    press(RING);
    CHECK(wait_for("Date stamp", 3000), "settings");
    shot("again-settings");
    press(WIFI);
    check_screen_gone("again");
    return done();
}

/* what the core has of its own instead of a C library (mf_libc.c) */
extern void *t_memmove(void *d, const void *s, unsigned long n);
extern int t_atoi(const char *s);
static void libc_parts(void) {
    static const char *const number[] = { "0", "42", " -17x", "+8", "x", "" };
    for (int i = 0; i < 6; ++i) CHECK(t_atoi(number[i]) == atoi(number[i]), "atoi(%s)", number[i]);
    char a[80], b[80];
    for (int from = 0; from < 20; ++from)
        for (int to = 0; to < 20; ++to)
            for (int n = 0; n < 60; n += 7) {
                for (int i = 0; i < 80; ++i) a[i] = b[i] = (char)i;
                CHECK(t_memmove(a + to, a + from, (unsigned long)n) == a + to, "memmove");
                memmove(b + to, b + from, (size_t)n);
                CHECK(!memcmp(a, b, 80), "memmove %d to %d, %d bytes", from, to, n);
            }
}

/* home, with or without a roll -> Settings > Advanced > Screen colour > Sharp screen, SET; and home again */
static void set_sharp(int on) {
    hush();
    press(RING);
    CHECK(wait_for("Date stamp", 3000), "settings");
    for (int i = 0; i < 12 && !heard("Advanced"); ++i) { press(DOWN); usleep(100000); }
    for (int i = 0; i < 12 && !heard("LEDs, wind"); ++i) { press(DOWN); usleep(100000); }
    press(SET);
    CHECK(wait_for("LEDs on half-press", 3000), "advanced settings");
    for (int i = 0; i < 12 && !heard("Match these"); ++i) { press(DOWN); usleep(100000); }
    press(SET);
    CHECK(wait_for("Sharp screen", 3000), "screen settings");
    press(SET);
    usleep(400000);
    CHECK(!ck_mf_sharp_layer == !on, "SET does not turn the sharp screen %s", on ? "on" : "off");
    shot(on ? "sharp-on" : "sharp-off");
    for (int i = 0; i < 3; ++i) press(MENU);
    usleep(600000);
}

/* the sharp screen, off, and on again after a look along the shelf, whose canisters fill the memory */
static int sharp_after_shelf(void) {
    start();
    core_spytask_can_start();
    ck_chdk_rgba = (unsigned char *)layer;
    CHECK(wait_for(FOS_NAME, 5000), "no power-on label");
    press(WIFI);
    CHECK(wait_for(DIAL, 6000), "the films after the boot animation");
    usleep(900000);
    CHECK(ck_mf_sharp_layer, "the sharp screen is not on by itself");
    to_classic();
    set_sharp(0);
    hush();
    press(UP);
    press(UP);
    press(SET);
    CHECK(wait_for("COLOUR", 3000), "the shelf");
    for (int i = 0; i < 10; ++i) press(RIGHT);
    usleep(500000);
    press(MENU);
    usleep(900000);
    memory("after the shelf");
    set_sharp(1);
    memory("sharp after the shelf");
    shot("sharp-home");

    /* As on the first real camera: a roll loaded, a look along the shelf, a language's file (it stays in
     * memory) taken while the canisters and the sharp screen have theirs, the roll finished and developed.
     * The 2 MB have to be there in one piece. */
    hush();
    press(UP);
    press(UP);
    press(SET);
    CHECK(wait_for("COLOUR", 3000), "the shelf");
    press(SET);
    for (int i = 0; i < 800 && shutdown_held; ++i) usleep(10000);
    check_screen_gone("loaded");
    shoot(101);
    hush();
    press(WIFI);
    CHECK(wait_for(HOME, 3000), "home");
    press(DOWN);
    press(SET);
    CHECK(wait_for("COLOUR", 3000), "the shelf");
    for (int i = 0; i < 6; ++i) press(RIGHT);
    usleep(500000);
    press(MENU);
    usleep(900000);
    press(RING);
    CHECK(wait_for("Date stamp", 3000), "settings");
    for (int i = 0; i < 14 && !heard("Auto: the"); ++i) { press(DOWN); usleep(100000); }
    plain = 0;
    for (int i = 0; i < 40 && !file_has("MFILM/MFILM.LOG", "language: th"); ++i) press(RIGHT);
    CHECK(file_has("MFILM/MFILM.LOG", "language: th"), "the language does not change");
    usleep(400000);
    shot("thai");
    memory("in Thai");
    shoot(102);
    check_screen_gone("half press");
    shoot(103);
    press(WIFI);
    usleep(1500000);
    memory("home, before developing");
    int before = developed_times();
    press(LEFT);
    usleep(1200000);
    press(RING);
    usleep(600000);
    press(SET);
    CHECK(developed(before), "not developed");
    CHECK(ck_mf_sharp_layer, "the sharp screen is not back after developing");
    usleep(1500000);
    shot("thai-developed");
    memory("developed");
    for (int i = 1; i <= 3; ++i) {
        char p[60];
        snprintf(p, sizeof(p), "MFILM/DARKROOM/R001/F%02d.BMP", i);
        CHECK(file_has(p, NULL), "no print %d", i);
    }
    press(WIFI);
    check_screen_gone("sharp");
    return done();
}

#ifdef MF_TOUCH_TEST
char ck_sim_rom[SIM_ROM_BYTES];
unsigned ck_sim_data[SIM_DATA_WORDS];

/* what a finger on square i changes: a word in the first piece that is compared, and the last word of all */
static void finger(int i) {
    ck_sim_data[77] = i ? 1000 + i : 0;
    ck_sim_data[SIM_DATA_WORDS - 1] = i;
}

static int touch(void) {
    for (int i = 0; i < SIM_ROM_BYTES; ++i) ck_sim_rom[i] = (char)(i * 7 + i / 4096);
    for (int i = 0; i < SIM_DATA_WORDS - 1; ++i) ck_sim_data[i] = i == 77 ? 0 : i * 3;
    start();
    core_spytask_can_start();
    ck_chdk_rgba = (unsigned char *)layer;
    CHECK(wait_for(FOS_NAME, 5000), "no power-on label");
    press(WIFI);
    CHECK(wait_for("Touch test", 4000), "the touch test does not begin");
    usleep(300000);
    shot("touch-ask");
    press(MENU);
    CHECK(wait_for(DIAL, 6000), "MENU does not go past it to the films");
    CHECK(!file_has("MFILM/TOUCH/ROM.BIN", NULL), "written without being asked");
    press(WIFI);
    check_screen_gone("touch test not wanted");
    hush();
    press(WIFI);
    CHECK(wait_for("Touch test", 4000), "the touch test is not asked again");
    press(SET);
    CHECK(wait_for("Take your fingers off", 20000), "the camera's program is not copied");
    press(SET);
    CHECK(wait_for("Hold a finger on the square", 8000), "no first square");
    for (int i = 1; i <= 5; ++i) {
        usleep(300000);
        if (i < 3) shot(i == 1 ? "touch-1" : "touch-2");
        finger(i);
        hush();
        press(SET);
        CHECK(wait_for(i < 5 ? "The next square" : "Take your fingers off", 8000), "nothing after square %d", i);
    }
    finger(0);
    press(SET);
    CHECK(wait_for("Done", 8000), "not done");
    shot("touch-done");
    hush();
    press(SET);
    CHECK(wait_for(DIAL, 6000), "the films after the touch test");
    size_t n;
    char *b = file_text("MFILM/TOUCH/ROM.BIN", &n);
    CHECK(b && n == SIM_ROM_BYTES && !memcmp(b, ck_sim_rom, n), "ROM.BIN");
    free(b);
    b = file_text("MFILM/TOUCH/RAM.BIN", &n);
    CHECK(b && n == sizeof(ck_sim_data) && !memcmp(b, ck_sim_data, n), "RAM.BIN");
    free(b);
    for (int i = 0; i <= 6; ++i) {
        char name[40];
        unsigned at[2] = { (unsigned)(unsigned long)&ck_sim_data[77], (unsigned)(unsigned long)&ck_sim_data[SIM_DATA_WORDS - 1] };
        snprintf(name, sizeof(name), "MFILM/TOUCH/DIFF_%d.BIN", i);
        b = file_text(name, &n);
        unsigned *d = (unsigned *)b, v = (unsigned)i;
        if (i == 0 || i == 6) CHECK(b && n == 0, "DIFF_%d with no finger: %d bytes", i, (int)n);
        else CHECK(b && n == 16 && d[0] == at[0] && d[1] == 1000 + v && d[2] == at[1] && d[3] == v, "DIFF_%d: %d bytes", i, (int)n);
        free(b);
    }
    CHECK(file_has("MFILM/TOUCH/DONE.TXT", "DIFF_5 640,400"), "DONE.TXT");
    press(WIFI);
    check_screen_gone("touch");
    hush();
    press(WIFI);
    CHECK(wait_for(DIAL, 4000) && !heard("Touch test"), "the touch test comes back");
    press(WIFI);
    check_screen_gone("touch");
    return done();
}
#endif

/* keys from the command line, to look at any page: "W .40 !home R R S"
 *   L R U D  S(ET) M(ENU) P(LAYBACK) W(i-Fi) I (RING FUNC.)   H: DOWN held   T t: the wheel   G g: the lens ring
 *   .n: wait n tenths of a second   !name: a screenshot   Xn: a picture n   J: developed   m: memory */
static int keys_from(const char *s) {
    static const struct { char c; int key; } names[] = { { 'L', LEFT }, { 'R', RIGHT }, { 'U', UP }, { 'D', DOWN }, { 'S', SET }, { 'M', MENU },
                                                         { 'P', PLAYBACK }, { 'W', WIFI }, { 'I', RING } };
    char *all = strdup(s);
    start();
    core_spytask_can_start();
    ck_chdk_rgba = (unsigned char *)layer;
    CHECK(wait_for(FOS_NAME, 5000), "no power-on label");
    allowed_oom = 1;
    for (char *t = strtok(all, " "); t; t = strtok(NULL, " ")) {
        for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
            if (*t == names[i].c && !t[1]) press(names[i].key);
        if (*t == '.') usleep((unsigned)atoi(t + 1) * 100000);
        if (*t == '!') shot(t + 1);
        if (*t == 'X') shoot(atoi(t + 1));
        if (*t == 'H') { key_down[DOWN] = 1; usleep(700000); key_down[DOWN] = 0; wait_polls(3); }
        if (*t == 'T' || *t == 't') turn(*t == 'T' ? 101 : 100);
        if (*t == 'G' || *t == 'g') turn(*t == 'G' ? 103 : 102);
        if (*t == 'J') CHECK(developed(0), "not developed");
        if (*t == 'm') memory("keys");
    }
    free(all);
    return done();
}

/* the look with the dial, from the first film to its prints, with a roll of 12 shot to its end */
static int dial_look(void) {
    put_picture(100, "CR2");
    start();
    core_spytask_can_start();
    ck_chdk_rgba = (unsigned char *)layer;
    CHECK(wait_for(FOS_NAME, 5000), "no power-on label");
    press_ours(WIFI);
    CHECK(wait_for(DIAL, 6000), "the films after the boot animation");
    CHECK(heard("Load") && heard("36 frames"), "nothing to load");
    shot("dial-films");
    for (int i = 0; i < 4; ++i) turn(101);
    turn(103);
    turn(102);
    turn(100);
    usleep(900000);
    shot("dial-turned");
    memory("the films");

    /* the filters, and a star: DOWN is the next filter, held it is the star */
    hush();
    press(DOWN);
    press(DOWN);
    usleep(500000);
    shot("dial-slide");
    key_down[DOWN] = 1;
    usleep(900000);
    key_down[DOWN] = 0;
    wait_polls(3);
    CHECK(!file_has("MFILM/ROLLS/ROLL_001.TXT", NULL), "a roll before any was loaded");
    press(UP);
    press(UP);
    press(UP);
    usleep(700000);
    shot("dial-starred");
    CHECK(!heard("No starred films"), "DOWN held is no star");
    press(DOWN);
    usleep(300000);

    /* a roll of 12, shot to its end: the film OS opens on it by itself */
    hush();
    press(RING);
    press(RING);
    CHECK(wait_for("12 frames", 2000), "RING FUNC. does not change the length");
    hush();
    press(SET);
    CHECK(wait_for("of 12", 3000), "SET does not load");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "exposures"), "roll log");
    shot("dial-loaded");
    hush();
    press(RING);
    CHECK(wait_for("Press again", 2000), "RING FUNC. does not ask before it finishes the roll");
    shot("dial-sure");
    usleep(3300000);
    CHECK(!file_has("MFILM/ROLLS/ROLL_001.TXT", "# rewound"), "finished without being asked twice");
    press_ours(SET);
    check_screen_gone("Shoot");
    for (int i = 1; i < 12; ++i) {
        shoot(100 + i);
        int bad = failed;
        press_ours(SET);                            /* the wind */
        CHECK(failed == bad, "the wind after frame %d", i);
    }
    hush();
    shoot(112);
    CHECK(wait_for("Develop", 5000), "the end of the roll does not open the film OS");
    usleep(500000);
    shot("dial-end");
    hush();
    press(SET);
    CHECK(wait_for("Frame ", 8000), "SET does not develop it");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "# rewound"), "not finished");
    usleep(900000);
    shot("dial-developing");
    CHECK(developed(0), "not developed");
    usleep(1500000);
    CHECK(heard("Lights on"), "the light stays off");
    shot("dial-done");
    memory("developed");
    for (int i = 1; i <= 12; ++i) {
        char p[60];
        snprintf(p, sizeof(p), "MFILM/DARKROOM/R001/F%02d.BMP", i);
        CHECK(file_has(p, NULL), "no print %d", i);
    }

    /* its prints beside the dial, one of them, and back */
    hush();
    press(SET);
    CHECK(wait_for("Roll 1, 12 prints", 3000), "the prints");
    for (int i = 0; i < 9; ++i) press(DOWN);
    usleep(2500000);
    shot("dial-prints");
    CHECK(heard("Print 10 of 12"), "DOWN is not the next print");
    hush();
    press(SET);
    usleep(1500000);
    CHECK(heard("of 12"), "no print to look at");
    shot("dial-print");
    press(RIGHT);
    usleep(900000);
    press(MENU);
    CHECK(wait_for("Print 11 of 12", 3000), "not back beside the dial");
    memory("the prints");

    /* a second roll of another film, over the first: asked twice */
    press(PLAYBACK);
    check_screen_gone("PLAYBACK");
    press(WIFI);
    usleep(900000);
    press(SET);
    usleep(400000);
    turn(101);
    hush();
    press(SET);
    CHECK(wait_for("Swap now", 2000), "another film goes in without a question");
    shot("dial-swap");
    press(SET);
    usleep(500000);
    CHECK(file_has("MFILM/ROLLS/ROLL_003.TXT", NULL), "not swapped");
    press(SET);
    check_screen_gone("Shoot");
    shoot(113);
    press(WIFI);
    usleep(900000);
    hush();
    press(RING);
    press(RING);
    CHECK(wait_for("is in the darkroom", 3000), "RING FUNC. twice does not finish the roll");
    hush();
    press(RIGHT);
    CHECK(wait_for("1 roll to develop", 3000), "the darkroom");
    shot("dial-darkroom");
    turn(101);
    usleep(900000);
    shot("dial-developed-roll");
    hush();
    press(RING);
    CHECK(wait_for("Delete?", 2000), "prints go without a question");
    press(RING);
    CHECK(wait_for("Prints deleted", 5000), "not deleted");
    CHECK(!file_has("MFILM/DARKROOM/R001/F01.BMP", NULL), "a print is left");
    CHECK(file_has("DCIM/762___01/IMG_0101.CR2", NULL), "a RAW file was touched");
    usleep(500000);
    CHECK(heard("2 rolls to develop"), "the roll does not wait again");
    hush();
    press(RING);
    CHECK(wait_for("Develop 2 rolls", 2000), "RING FUNC. is not all of them");
    shot("dial-all");

    /* the settings: up and down is the option, and it is kept */
    press(RIGHT);
    press(RIGHT);
    CHECK(wait_for("One big dial", 2000), "the settings");
    shot("dial-settings");
    hush();
    turn(101);
    turn(101);
    CHECK(wait_for("Date stamp", 2000), "the dial does not turn the settings");
    int stamp = fos_port_get(FS_STAMP);
    press(SET);
    CHECK(fos_port_get(FS_STAMP) == !stamp, "SET does not change it");
    press(SET);
    CHECK(fos_port_get(FS_STAMP) == stamp, "SET does not change it back");
    press(UP);
    usleep(400000);
    shot("dial-stamp");
    for (int i = 0; i < 30; ++i) turn(101);
    usleep(800000);
    shot("dial-settings-end");
    press(MENU);
    usleep(500000);
    press(MENU);
    check_screen_gone("MENU");
    hush();
    press(WIFI);
    CHECK(wait_for(DIAL, 3000), "Wi-Fi");
    press(WIFI);
    check_screen_gone("Wi-Fi");
    CHECK(file_has("MFILM/SET_A.BIN", NULL) || file_has("MFILM/SET_B.BIN", NULL), "settings not saved");
    memory("at the end");
    return done();
}

int main(int argc, char **argv) {
    if (argc < 5) return 2;
    card = realpath(argv[1], NULL);
    shots = realpath(argv[2], NULL);
    sample[0] = realpath(argv[3], NULL);
    sample[1] = realpath(argv[4], NULL);
    if (!card || !shots || !sample[0] || !sample[1]) { fprintf(stderr, "no such file or folder\n"); return 2; }
    if (getenv("SIM_EXMEM")) exmem_size = atoi(getenv("SIM_EXMEM")) * 1024;
    on_pc = getenv("SIM_HEAP") && !strcmp(getenv("SIM_HEAP"), "pc");
#ifdef MF_TOUCH_TEST
    if (argc > 5 && !strcmp(argv[5], "touch")) return touch();
#endif
    if (argc > 6 && !strcmp(argv[5], "keys")) return keys_from(argv[6]);
    if (argc > 5 && !strcmp(argv[5], "dial")) return dial_look();
    if (argc > 5) return !strcmp(argv[5], "sharp") ? sharp_after_shelf() : again();
    libc_parts();

    put_picture(100, "CR2");                        /* older than the first roll */
    start();
    usleep(100000);
    CHECK(led == 1 && !file_has("MFILM/MFILM.LOG", NULL), "the core started before the card was ready");
    core_spytask_can_start();
    for (int i = 0; i < 400 && !file_has("MFILM/MFILM.LOG", "READY"); ++i) usleep(10000);
    CHECK(led == 0, "the loader's light is still on");
    CHECK(file_has("MFILM/MFILM.LOG", "READY"), "not ready");
    if (failed) return done();
    memory("at start");
    usleep(200000);
    CHECK(!layer_used(), "drew before Canon's screen was up");
    ck_chdk_rgba = (unsigned char *)layer;
    usleep(400000);
    CHECK(layer_used() > 1000, "no power-on label");
    shot("label");
    press_canons(SET);
    usleep(3700000);
    CHECK(!layer_used(), "the power-on label stays");

    /* Wi-Fi: the boot animation, then home, and SET opens the shelf: there is no film in the camera */
    hush();
    filming = 1;
    press_ours(WIFI);
    CHECK(shutdown_held, "auto power off is not held");
    usleep(500000);
    shot("boot");
    CHECK(wait_for(DIAL, 6000), "the films");
    to_classic();
    shot("home-empty");
    hush();
    press(SET);
    CHECK(wait_for("COLOUR", 3000), "the shelf");
    usleep(900000);
    shot("shelf");
    for (int i = 0; i < 3; ++i) turn(101);
    usleep(300000);
    press(RIGHT);
    usleep(900000);
    turn(103);
    usleep(1200000);
    shot("shelf-slide");
    turn(102);
    usleep(1000000);
    shot("shelf-again");
    filming = 0;
    memory("the shelf");

    /* SET loads the film in the middle, and M-Film closes for the camera */
    hush();
    filming = 1;
    press_ours(SET);
    for (int i = 0; i < 800 && shutdown_held; ++i) {
        usleep(10000);
        if (i == 120) shot("loading");
        if (i == 700) { press(MENU); }
    }
    filming = 0;
    check_screen_gone("loaded");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "# shots after 762___01/IMG_0100.CR2"), "roll log");
    usleep(300000);
    CHECK(layer_used() > 4000, "no viewfinder");
    shot("finder");

    /* two frames, with the wind between them */
    shoot(101);
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "1  IMG_0101.CR2"), "frame 1 not logged");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "f/2.5"), "aperture not logged");
    shot("finder-wind");
    press_ours(SET);
    usleep(300000);
    press_canons(SET);                              /* wound on: SET is Canon's */
    usleep(300000);
    CHECK(!layer_used(), "the viewfinder stays over Canon's own menu");
    key_down[HALF] = 1;
    usleep(400000);
    CHECK(layer_used() > 4000 && canon_sees, "the viewfinder is not back at a half press");
    shot("finder-lit");
    key_down[HALF] = 0;
    shoot(103);                                     /* 102 was a movie */
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "2  IMG_0103.CR2"), "frame 2 not logged");
    sim_canon_menu(1);
    usleep(300000);
    CHECK(!layer_used(), "the viewfinder is over Canon's menu");
    sim_canon_menu(0);

    /* PLAYBACK: the prints; none yet. Then home, by Wi-Fi */
    hush();
    press_ours(PLAYBACK);
    CHECK(wait_for("No prints", 3000) || heard("prints"), "the prints");
    shot("no-prints");
    press(WIFI);
    usleep(800000);
    check_screen_gone("prints");
    hush();
    press_ours(WIFI);
    CHECK(wait_for(HOME, 3000), "home");
    shot("home");

    /* the roll, rewound and developed at once */
    press(LEFT);
    usleep(1200000);
    shot("roll");
    hush();
    press(RING);
    usleep(600000);
    shot("rewind-sheet");
    press(SET);
    filming = 1;
    CHECK(wait_for(DEVELOPING, 8000), "developing");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "# rewound"), "not rewound");
    usleep(2500000);
    memory("developing");
    shot("developing");
    filming = 0;
    press(RING);                                    /* dims */
    usleep(200000);
    shot("developing-dim");
    press(RING);
    CHECK(developed(0), "not developed");
    usleep(1500000);
    shot("developed");
    memory("developed");
    char find[1200];
    snprintf(find, sizeof(find), "cd '%s' && find MFILM -name '*.JPG' | sort > '%s/jpegs.txt'", card, shots);
    CHECK(system(find) == 0, "find");
    snprintf(find, sizeof(find), "%s/jpegs.txt", shots);
    FILE *f = fopen(find, "r");
    int jpegs = 0;
    char jpeg[3][200] = { "", "", "" };
    while (f && jpegs < 3 && fgets(jpeg[jpegs], 200, f)) jpeg[jpegs][strcspn(jpeg[jpegs], "\n")] = 0, ++jpegs;
    if (f) fclose(f);
    CHECK(jpegs == 2, "%d JPEGs, not two prints", jpegs);
    for (int i = 0; i < jpegs; ++i) CHECK(is_jpeg(jpeg[i]), "%s is no whole JPEG", jpeg[i]);

    /* look at them */
    hush();
    press(SET);
    usleep(1800000);
    shot("prints");
    filming = 1;
    press(SET);
    usleep(1500000);
    shot("print-1");
    press(RIGHT);
    usleep(1500000);
    shot("print-2");
    filming = 0;
    press(MENU);
    usleep(900000);
    press(MENU);
    usleep(900000);
    shot("darkroom");

    /* delete the prints: emptied, not removed; its pictures are left to Canon */
    hush();
    press(LEFT);
    usleep(700000);
    shot("delete");
    press(SET);
    CHECK(wait_for("Deleted", 3000), "not deleted");
    CHECK(!file_has(jpeg[0], NULL) && !file_has(jpeg[1], NULL), "prints left");
    usleep(2500000);
    hush();
    press(LEFT);
    CHECK(wait_for("Canon's playback", 2000), "the RAW files are offered to be deleted");
    CHECK(file_has("DCIM/762___01/IMG_0101.CR2", NULL), "a RAW file was touched");
    shot("darkroom-raws");

    /* settings: a new roll first, then the date stamp */
    press(WIFI);
    usleep(900000);
    hush();
    press(WIFI);
    CHECK(wait_for(HOME, 3000), "home with no roll in");
    hush();
    press(SET);
    CHECK(wait_for("COLOUR", 3000), "the shelf");
    press(SET);
    for (int i = 0; i < 800 && shutdown_held; ++i) usleep(10000);
    check_screen_gone("loaded 2");
    CHECK(file_has("MFILM/ROLLS/ROLL_002.TXT", "# shots after 762___01/IMG_0103.CR2"), "roll 2 log");
    shoot(104);
    folder = "763___02";                            /* a new month */
    shoot(105);
    usleep(800000);
    CHECK(file_has("MFILM/ROLLS/ROLL_002.TXT", "# in 763___02") && file_has("MFILM/ROLLS/ROLL_002.TXT", "2  IMG_0105.CR2"), "a picture in a new folder");
    press(WIFI);
    usleep(700000);
    press(RING);
    CHECK(wait_for("Date stamp", 3000), "settings");
    CHECK(ck_mf_sharp_layer, "the sharp screen is not on by itself, or not back after developing");
    CHECK(!heard("Print size") && !heard("Flash") && !heard("Manual lens") && !heard("Exposure simulation"), "a setting this camera has not");
    shot("settings");
    press(DOWN);
    press(DOWN);
    press(RIGHT);
    usleep(300000);
    shot("settings-stamp");
    memory("settings");

    /* a half press: closed at once, and Canon sees it on the same poll */
    key_down[HALF] = 1;
    wait_polls(2);
    CHECK(canon_sees, "half press kept from Canon");
    usleep(500000);
    key_down[HALF] = 0;
    check_screen_gone("half press");
    CHECK(file_has("MFILM/SET_A.BIN", NULL) || file_has("MFILM/SET_B.BIN", NULL), "settings not saved");

    /* HDMI: 480 x 270 layer; lib.c clears it and asks for a redraw */
    press(WIFI);
    usleep(900000);
    ck_bm_w = 480; ck_bm_h = 270;
    ck_vid_bitmap_erase();
    ck_display_needs_refresh = 1;
    usleep(300000);
    CHECK(layer_used() == 360 * 240, "HDMI: %d pixels", layer_used());
    CHECK(layer[15 * 480 + 60] && !layer[14 * 480 + 60] && !layer[15 * 480 + 59], "HDMI: not centred");
    shot("hdmi");
    ck_bm_w = 360; ck_bm_h = 240;
    ck_vid_bitmap_erase();
    ck_display_needs_refresh = 1;

    /* Canon's menu from ours */
    /* Left alone: closes itself so the camera can go to sleep */
    usleep(IDLE_CLOSE_MS * 1000 + 1500000);
    check_screen_gone("left alone");
    memory("at the end");
    return done();
}
