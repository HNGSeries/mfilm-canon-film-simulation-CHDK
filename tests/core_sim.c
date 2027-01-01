/* The M-Film core (chdk/core, src/ and the film OS) running on a PC against a pretend PowerShot, the one it
 * was compiled for (a G7 X Mark II, or CAMERA_g15 ...): a folder as the card, threads as the camera's tasks, a
 * scripted keyboard, CHDK's RGBA layer or Canon's screen of 8 bits a pixel, and the camera's memory, handed out by
 * CHDK's own allocator.
 *
 *   core_sim CARD_DIR SHOTS_DIR A.CR2 B.CR2 [again | sharp | dial | touch | touch2 | other | plain | quick | keys "W .40 !films ..."]
 *
 * tests/build_core_sim.sh compiles the core against CHDK's headers and renames every CHDK function it
 * calls to ck_...; those are defined here and in core_sim_ck.c. The run goes through a whole roll the
 * way a person would: power on, Wi-Fi, load a film, shoot, wind on, rewind, develop, look at the prints,
 * delete them, change settings. "again" is the camera turned on once more with the same card, "sharp" a
 * new card, the sharp screen off and on after the shelf, and a roll developed with a language's file in
 * memory. Those three are in the Classic look. "dial" is a roll of 12 in the look with the dial, from
 * the film to its prints. "touch" is a roll by finger alone in the look with the dial and "touch2" in the
 * Classic look, "other" a firmware M-Film does not know the touch screen of, "plain" the first day of a camera
 * without a touch screen, in its own first look, "quick" a run along the shelf faster than its canisters can be
 * drawn, and "keys" presses and touches what it is given, to look at a page. It fails when a key goes to the wrong side, the wrong screen shows (every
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
#include "fos_touch.h"
#include "../src/mfilm_config.h"             /* the version */

static const char *card, *shots, *sample[2];
static int failed;

/* what a frame is on the card: its RAW, or, on a camera that writes none, its JPEG (MF_FRAME_EXT) */
#if defined(CAMERA_ixus185_elph185)
#define FX "JPG"
#else
#define FX "CR2"
#endif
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
static volatile int exmem_hurt;         /* words of M-Film's memory that Canon's program has written over */
enum { KEY_DISPLAY = 11, KEY_PRINT = 12, KEY_ERASE = 13, KEY_AE_LOCK = 31, KEY_PLAYBACK = 33, KEY_WIFI = 43 };       /* CHDK keyboard.h */
#define SHARP (MF_PALETTE || ck_mf_sharp_layer)         /* as sharp as this camera's screen can be */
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
int ck_mf_exmem_hurt(void) { return exmem_hurt; }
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
void ck_DebugAssert(char *file, int line) {
    CHECK(0, "the heap is damaged: %s:%d", file, line);
    void *who[16];
    fflush(stdout);
    backtrace_symbols_fd(who, backtrace(who, 16), 1);      /* for addr2line */
    abort();
}
long ck_sprintf(char *o, const char *f, ...) { *o = 0; puts(f); return 0; }

/* Memory: ARAM, then EXMEM, then Canon's. SIM_HEAP=pc: a malloc of the PC's for each piece, so that a
 * sanitizer sees a write past the end of one; else CHDK's allocator in two blocks of the camera's size.
 * SIM_EXMEM=4096: the camera gives only 4 MB of the 5 that are asked for. SIM_CANON=600: Canon's own has 600 KB
 * free, not what it has below (CHDK #10: the S110 had too little to develop with). SIM_EAT=22: 22 KB of M-Film's
 * own taken at the start and kept, as a bigger language file does (Spanish's is 22 KB more than English's, CHDK #11). */
#define EXMEM_MAX (5120 * 1024)
#if defined(CAMERA_g12) || defined(CAMERA_s95)
#define ARAM 1024                       /* none */
static int canon_size = 400 * 1024;     /* the S95 had 378 KB with CHDK in it (issue 2) */
static int exmem_size = (4096 - 440) * 1024;            /* the core is in there, too */
#elif defined(CAMERA_ixus185_elph185)
#define ARAM 1024                       /* none; and of EXMEM only what it borrows */
static int canon_size = 1500 * 1024;    /* not known. 4.0 MB with nothing in it, less the core's 0.45 and Canon's own */
static int exmem_size = 1024;
#elif MF_PALETTE
#define ARAM 1024
static int canon_size = 900 * 1024;     /* the G15 had 2.4 MB with CHDK in it (issue 5); the others are not known */
static int exmem_size = 3072 * 1024;
#else
#define ARAM (136 * 1024)
static int canon_size = 1100 * 1024;    /* 1206 KB on the camera with a DISKBOOT.BIN of 307 KB (1ef7419): what that grows by comes off it */
static int exmem_size = EXMEM_MAX;
#endif
#define CANON canon_size
#if MF_BORROW
/* EXMEM by its kinds, as CHDK's include/exmem.h has it. Every byte of a block that has gone back is another */
typedef struct { char *addr; unsigned len; } ck_exmem_t;
static char borrowed[4 << 20] __attribute__((aligned(16)));
static ck_exmem_t exmem_of[3];
static int borrows;
unsigned ck_exmem_type_count = 3;
char *ck_get_exmem_type_name(unsigned t) { static char *const n[] = { "EXMEM_FIRMUP_INFLATE ", "EXMEM_FAMODE         ", "EXMEM_FIRMUP         " }; return t == 2 && getenv("SIM_NOFIRMUP") ? "EXMEM_USB" : n[t]; }
int ck_get_exmem_type_status(unsigned t, ck_exmem_t *a) { *a = exmem_of[t]; return 1; }
void *ck_exmem_alloc_uncached(unsigned t, unsigned size, ck_exmem_t *a) {
    CHECK(t == 2 || (t == 1 && getenv("SIM_NOFIRMUP")), "borrows EXMEM of kind %u", t);
    CHECK(!exmem_of[t].len, "EXMEM of kind %u asked for twice", t);
    CHECK(size <= sizeof(borrowed), "%u bytes of EXMEM", size);
    if (getenv("SIM_NOEXMEM")) return NULL;
    memset(borrowed, 0x5A, sizeof(borrowed));
    ++borrows;
    exmem_of[t] = *a = (ck_exmem_t){ borrowed, size };
    return borrowed;
}
#ifdef __SANITIZE_ADDRESS__
extern void __asan_unpoison_memory_region(const volatile void *p, unsigned long size);
#else
#define __asan_unpoison_memory_region(p, n) ((void)0)
#endif
void ck_exmem_free_uncached(unsigned t) {
    CHECK(exmem_of[t].len, "EXMEM of kind %u given back, not held", t);
    __asan_unpoison_memory_region(borrowed, sizeof(borrowed));
    memset(borrowed, 0xEE, sizeof(borrowed));
    exmem_of[t].addr = NULL;
    exmem_of[t].len = 0;
}
/* gone back, and nobody wrote into it since */
static int back_whole(void) {
    __asan_unpoison_memory_region(borrowed, sizeof(borrowed));
    if (exmem_of[1].len || exmem_of[2].len) return 0;
    for (unsigned i = 0; borrows && i < sizeof(borrowed); ++i) if ((unsigned char)borrowed[i] != 0xEE) return 0;
    return 1;
}
void ck_dcache_clean_all(void) {}
unsigned ck__ExecuteEventProcedure(const char *name, ...) { (void)name; return 0; }
unsigned ck_call_func_ptr(void *f, const unsigned *a, unsigned n) { (void)f; (void)a; return n == 3 ? 0 : (unsigned)-2; }
#endif
static int exmem_asked;                 /* what the core asked for: exmem_size, before SIM_EXMEM */
int ck_mf_exmem_kb(int *asked) { *asked = exmem_asked / 1024; return exmem_size / 1024; }
static int lab_size;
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
    if (on_pc && n > 720 * 480 * 6) {       /* not the lab's heap: each piece of it from the PC, for AddressSanitizer */
        lab_size = MF_PALETTE ? 0 : (int)n; /* what the core then asks is if the sharp screen fits beside it, where there is one */
        return NULL;
    }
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
char *ck_strchr(const char *s, int c) { return (char *)strchr(s, c); }      /* strchr of a const is const in newer C libraries */
long ck_strtol(const char *s, char **e, int b) { return strtol(s, e, b); }
struct tm *ck_localtime(const unsigned long *t) { time_t v = (time_t)*t; return localtime(&v); }
struct tm *ck_get_localtime(void) { time_t v = time(NULL); return localtime(&v); }

static volatile int open_files;
static volatile int no_last_bytes;      /* a card that is full when the last bytes of a file come */
FILE *ck_fopen(const char *p, const char *m) {
    char b[512];
    if (m[0] != 'r') CHECK(0, "fopen(%s, %s): only open / write / close may write", p, m);
    FILE *f = fopen(real_path(p, b), m);
    if (f) ++open_files;
    return f;
}
long ck_fclose(FILE *f) { --open_files; return fclose(f); }
static volatile int card_ms;            /* how much longer a piece of a RAW file takes: a PC has a small camera's frame done before a key is pressed */
long ck_fread(void *b, long s, long n, FILE *f) {
    if (card_ms && s * n >= 16384) usleep((unsigned)card_ms * 1000);
    return (long)fread(b, (size_t)s, (size_t)n, f);
}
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
int ck_write(int fd, const void *b, long n) {
    if (no_last_bytes && n < 16384 && !(fcntl(fd, F_GETFL) & O_APPEND)) return 0;
    return (int)write(fd, b, (size_t)n);
}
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
/* A card gives the names in the order the files were made; nearly all of them are numbered, so: by name */
struct listing { struct dirent **e; int n, at; };
ck_dir_t *ck_opendir(const char *p) {
    char b[512];
    struct listing l = { NULL, 0, 0 };
    if ((l.n = scandir(real_path(p, b), &l.e, NULL, alphasort)) < 0) return NULL;
    ck_dir_t *r = calloc(1, sizeof(*r));
    struct listing *own = malloc(sizeof(*own));
    *own = l;
    r->cam = (void *)own;
    ++open_files;
    return r;
}
ck_dirent_t *ck_readdir(ck_dir_t *d) {
    struct listing *l = (void *)d->cam;
    if (l->at >= l->n) return NULL;
    snprintf(d->dir.name, sizeof(d->dir.name), "%.99s", l->e[l->at++]->d_name);
    return &d->dir;
}
int ck_closedir(ck_dir_t *d) {
    struct listing *l = (void *)d->cam;
    for (int i = 0; i < l->n; ++i) free(l->e[i]);
    free(l->e);
    free(l);
    free(d);
    --open_files;
    return 0;
}

/* ---- The screen, as it comes out: the layer over a made-up LiveView ---- */

static uint32_t live(int x, int y) {
    int r = 230 - 120 * y / 480, g = 150 - 70 * y / 480, b = 120 + 40 * y / 480, dx = x - 250, dy = y - 200;
    if (dx * dx + dy * dy < 1600) { r = 255; g = 230; b = 190; }
    if (y > 290 + (x / 90 % 2) * 50 + x % 37 / 6) { r = 44; g = 38; b = 42; }
    return (uint32_t)(r << 16 | g << 8 | b);
}

#if MF_PALETTE
#if defined(CAMERA_ixus185_elph185)
#define BSTRIDE 720                     /* CAM_BITMAP_WIDTH: 720 x 360 bytes */
#define SOLID (getenv("SIM_SOLID") ? (uint32_t)atoi(getenv("SIM_SOLID")) : 0x3Fu)   /* not what CHDK's port says */
#else
#define BSTRIDE 960
#define SOLID MF_PALETTE
#endif
/* Canon's screen: two buffers of 8 bits a pixel, 240 rows, of which it shows one, and palettes, of which it uses one.
 * What it uses is a copy: it is made when Canon draws its screen and palette_control is set. Canon draws when it is
 * told to, a moment later, into the buffer that does not show, and then shows that; and a sign now and then. */
static char buffer[2][960 * 270];
char *ck_bitmap_buffer[2] = { NULL, NULL };
int ck_active_bitmap_buffer, ck_active_palette_buffer;
char ck_palette_control;
void *ck_vid_get_bitmap_fb(void);
static uint32_t palette[7][256], palette_canon[7][256], in_use[256];
static uint8_t canons[240][720];        /* what Canon has on its screen */
static volatile int asked;
#ifdef MF_PALETTE_CANON                 /* one place for all of them, and the screen does not take what is put there */
#define PAL 0
#else
#define PAL ck_active_palette_buffer
#endif
void *ck_vid_get_bitmap_active_palette(void) { return ck_bitmap_buffer[0] ? palette[PAL] : NULL; }
void *ck_vid_get_bitmap_fb(void) { return buffer[0]; }
void ck_vid_bitmap_refresh(void) { ++asked; }
static void canon_draws(void) {
    int b = !ck_active_bitmap_buffer;
    for (int y = 0; y < 240; ++y) memcpy(buffer[b] + y * BSTRIDE, canons[y], 720);
    ck_active_bitmap_buffer = b;
#ifdef MF_PALETTE_CANON
    memcpy(in_use, palette_canon[ck_active_palette_buffer], sizeof(in_use));
#else
    if (ck_palette_control) memcpy(in_use, palette[ck_active_palette_buffer], sizeof(in_use));
#endif
    ck_palette_control = 0;
    ++refreshes;
}
static void *canon_task(void *a) {
    (void)a;
    for (int n = 0;; ++n) {
        usleep(5000);
        if (asked) { asked = 0; usleep(15000); canon_draws(); }
        if (n % 400 == 0)               /* the battery's sign blinks */
            for (int y = 10; y < 22; ++y) memset(buffer[ck_active_bitmap_buffer] + y * BSTRIDE + 660, canons[y][660], 40);
    }
    return NULL;
}
/* it has come up: signs along two edges in its own colours, all numbers of them but those CHDK's ports call free */
static void canon_on(void) {
    pthread_t t;
    for (int k = 0; k < 7; ++k)
        for (int i = 1; i < 256; ++i)
            palette[k][i] = palette_canon[k][i] = i == 255 ? SOLID << 24 : (i % 9 ? SOLID : SOLID / 3) << 24 |
                (uint32_t)(i * 37 % 256) << 16 | (uint32_t)(i * 11 % 64 & 63) << 8 | (uint32_t)(-(i * 7 % 64) & 255);
#ifdef MF_PALETTE_CANON                 /* those that the camera's log has (2026-12-30) */
    static const struct { uint8_t at; uint32_t is; } known[] = { { 1, 0xFF0000 }, { 2, 0xF60000 }, { 15, 0x8B0000 }, { 128, 0x80B84F } };
    for (int k = 0; k < 7; ++k) for (int i = 0; i < 4; ++i) palette[k][known[i].at] = palette_canon[k][known[i].at] = SOLID << 24 | known[i].is;
#endif
    memcpy(in_use, palette[0], sizeof(in_use));
    for (int i = 0; i < 14; ++i)
        for (int y = 0; y < 12; ++y) {
            memset(&canons[10 + y][30 + 45 * i], 1 + i * 12, 40);
            memset(&canons[216 + y][30 + 45 * i], y < 2 ? 255 : 5 + i * 11, 40);
        }
    for (int b = 0; b < 2; ++b) for (int y = 0; y < 240; ++y) memcpy(buffer[b] + y * BSTRIDE, canons[y], 720);
    pthread_create(&t, NULL, canon_task, NULL);
    ck_bitmap_buffer[1] = buffer[1];
    ck_bitmap_buffer[0] = buffer[0];
}
/* Canon goes to its menu, or back: another palette, all of the screen drawn */
static void canon_goes(int menu) {
    ck_active_palette_buffer = menu ? 2 : 0;
#ifdef MF_PALETTE_CANON
    memcpy(palette[0], palette_canon[ck_active_palette_buffer], sizeof(palette[0]));
#else
    ck_palette_control = 1;
#endif
    ck_vid_bitmap_refresh();
}
/* the screen as Canon had it: its own signs, in its own colours */
static int canon_whole(void) {
    int bad = memcmp(palette[PAL], palette_canon[ck_active_palette_buffer], 1024) != 0;
#ifdef SIM_FREE                         /* those that are free may have ours */
    bad = 0;
    for (int i = 0; i < 256; ++i) bad += (i < SIM_FREE || i >= SIM_FREE + 14) && palette[PAL][i] != palette_canon[ck_active_palette_buffer][i];
#endif
    for (int y = 0; y < 240; ++y) bad += memcmp(buffer[ck_active_bitmap_buffer] + y * BSTRIDE, canons[y], 720) != 0;
    return !bad && !memcmp(in_use, palette[PAL], sizeof(in_use));
}
static uint32_t colour(int i) {         /* as the screen shows a number: how solid << 24 | RGB */
    uint32_t e = in_use[i];
    int y = e >> 16 & 255, u = (signed char)(e >> 8), v = (signed char)e, c[3] = { y + 359 * v / 256, y - (88 * u + 183 * v) / 256, y + 454 * u / 256 };
    for (int k = 0; k < 3; ++k) c[k] = c[k] < 0 ? 0 : c[k] > 255 ? 255 : c[k];
    return (uint32_t)((e >> 24) * 255 / SOLID) << 24 | (uint32_t)(c[0] << 16 | c[1] << 8 | c[2]);
}
#else
static void canon_on(void) { ck_chdk_rgba = (unsigned char *)layer; }
static void canon_goes(int menu) { (void)menu; }
static int canon_whole(void) { return 1; }
#endif

static void shown(uint8_t *rgb) {       /* 720 x 480 */
    int left = (ck_bm_w - 360) / 2, top = (ck_bm_h - 240) / 2;
    for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 720; ++x, rgb += 3) {
#if MF_PALETTE
            (void)left; (void)top;
            uint32_t v = colour((uint8_t)buffer[ck_active_bitmap_buffer][y / 2 * BSTRIDE + x]), l = live(x, y);
#else
            uint32_t v = ck_mf_sharp_layer && sharp_px && ck_bm_w == 360 ? sharp_px[y * 720 + x] : layer[(top + y / 2) * 480 + left + x / 2], l = live(x, y);
#endif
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
/* The last print lies in the tray, in Touchable and Classic: not white paper, which is one colour all over. The place
 * is the middle of the paper, as a portrait picture has it, too. */
static void tray_has_a_print(void) {
    static uint8_t rgb[720 * 480 * 3];
    int low = 255, high = 0;
    shown(rgb);
    for (int y = 130; y < 270; ++y)
        for (int x = 190; x < 260; ++x) {
            int r = rgb[3 * (y * 720 + x)];
            if (r < low) low = r;
            if (r > high) high = r;
        }
    CHECK(high - low > 60, "white paper in the tray, not the print: red from %d to %d", low, high);
}
static volatile int filming;
#if !MF_PALETTE
/* SIM_FILM=dir: every picture sent to the screen while filming, as dir/ms-in-6-digits.ppm */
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
#endif
static int on_sharp(void) { return ck_mf_sharp_layer && sharp_px && ck_bm_w == 360; }
/* what is drawn on the screen, in CHDK's pixels, each of them four of the sharp layer's */
static int layer_used(void) {
    int n = 0;
#if MF_PALETTE
    for (int i = 0; i < 720 * 240; ++i) n += (uint8_t)buffer[ck_active_bitmap_buffer][i / 720 * BSTRIDE + i % 720] != canons[i / 720][i % 720];
    return (n + 1) / 2;
#endif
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
/* The looks made for a finger are read at arm's length: no text under 20 pixels, and in English none cut short but
 * the names above and below the one the dial is at. Said once each, at the end (done). Classic is the EOS
 * cameras' pages, which have smaller ones */
static int plain = 1;                   /* English, and none of the pictures of a viewfinder: this is checked */
static char wrong[4096];
extern const struct fos_font fos_font_c28;
/* on pictures: the viewfinder's, a canister's (its film), and the label at power-on */
static int pictured(const char *s) {
    static const char *const t[] = { "WIND", "FILM", "f", "/36", "/24", "/12", "0", "125   f4   12", "f4   12/36", "125  f4", "12/36", "35 MM FILM SYSTEM", "Portra 400  1/36",
                                     FOS_NAME, FOS_KEY_TRASH };
    for (int i = 0; i < (int)(sizeof(t) / sizeof(*t)); ++i) if (!strcmp(s, t[i])) return 1;
    for (int i = 0; i < fos_nfilms; ++i) if (!strcmp(s, fos_films[i].name)) return 1;
    return 0;
}
static void traced(const struct fos_font *f, int x, int y, int w, const uint8_t *px, const int *room, const char *s, int full, int maxw) {
    (void)x; (void)y; (void)w; (void)px; (void)room;
    if (!f || !s) return;
    if (plain && !ui_eos() && *s && !pictured(s) && ((full && f != &fos_font_c28) || f == &fos_font_xs || f == &fos_font_sm || f == &fos_font_xs_fine || f == &fos_font_sm_fine)) {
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
/* as soon as it is drawn */
static int soon(const char *t, int ms) {
    for (long t0 = ck_get_tick_count(); ck_get_tick_count() - t0 < ms; usleep(5000)) if (heard(t)) return 1;
    printf("  not [%s] but:", t);
    for (int i = 0, k; i < said_n; i += (int)strlen(said + i) + 1) {
        for (k = 0; k < i && strcmp(said + k, said + i); ) k += (int)strlen(said + k) + 1;
        if (k == i) printf(" [%s]", said + i);
    }
    printf("\n");
    return 0;
}

/* and what moves with it has come to rest */
static int wait_for(const char *t, int ms) {
    if (!soon(t, ms)) return 0;
    usleep(450000);
    return 1;
}

/* a text only that page has: Home and developing in the Touchable look, the films with the dial */
#define HOME "Look, viewfinder, prints"
#define DEVELOPING "DEVELOPING"
#define DIAL "Cine"

/* ---- Keyboard ---- */

/* CHDK keyboard.h; and this camera's for the three that differ: the names are the G7 X Mark II's */
enum { UP = 1, DOWN, LEFT, RIGHT, SET, HALF, MENU = 10, VIDEO = 18, RING = MF_KEY_INFO, PLAYBACK = MF_KEY_PLAY, WIFI = MF_KEY_OPEN };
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

/* ---- The touch screen, as Canon's driver has it ---- */

struct sim_tp ck_sim_tp = { .runs = 1, .canon = 1, .events = 0x477708, .rom = { 0x10a18, 0xf92dc, 0x32880, 0x4378c } };
static volatile int canon_felt;         /* Canon's screens were told of a finger */

/* G7 X and G5 X: the driver's place is known, its variables are not (MF_TP_CODE). Its program here has two of them:
 *   LDR R4, =0x10a18   LDR R0, =0xf92dc   BL told   ...   told: LDR.W R1, =0x32880 */
unsigned short ck_sim_code[4096];
volatile unsigned short ck_sim_ram[2048];
#ifdef MF_TP_CODE
static void tp_program(void) {
    static const unsigned from[] = { MF_TP_CODE };
#define CODE(at) ck_sim_code[(at) >> 1 & 4095]
    unsigned at = (from[0] + 0x103) & ~3u;
    CODE(at) = 0x4C01; CODE(at + 2) = 0x4802;                   /* [at + 8], [at + 12] */
    CODE(at + 4) = 0xF000; CODE(at + 6) = 0xF800 | 0x10;        /* at + 40 */
    CODE(at + 8) = 0x0a18; CODE(at + 10) = 1; CODE(at + 12) = 0x92dc; CODE(at + 14) = 0xf;
    CODE(at + 40) = 0xF8DF; CODE(at + 42) = 0x1004; CODE(at + 48) = 0x2880; CODE(at + 50) = 3;
#undef CODE
    ck_sim_ram[0x880 / 2] = 1;
}
static void tp_finger(int on, int x, int y) {
    if (on) { ck_sim_ram[0x2ea / 2] = (unsigned short)x; ck_sim_ram[0x2ec / 2] = (unsigned short)y; }
    ck_sim_ram[0xa18 / 2] = (unsigned short)on;
    usleep(40000);
}
#endif

static void tp(int fingers, int x, int y) {
    if (fingers) { ck_sim_tp.id = 1; ck_sim_tp.x = (short)x; ck_sim_tp.y = (short)y; }
    ck_sim_tp.fingers = (unsigned char)fingers;
    if (ck_sim_tp.canon) canon_felt = 1;
    usleep(20000);                      /* it reads the screen fifty times a second */
}
static void touch_at(int x, int y) {
    for (int i = 0; i < 4; ++i) tp(1, x + i % 2, y);        /* no finger is still */
    tp(0, 0, 0);
    usleep(200000);
}
/* from one place to another in ms; still: it stops there before it lets go */
static void drag(int x0, int y0, int x1, int y1, int ms, int still) {
    int n = ms / 20;
    tp(1, x0, y0);
    for (int i = 1; i <= n; ++i) tp(1, x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n);
    for (int i = 0; i < (still ? 10 : 0); ++i) tp(1, x1, y1);
    tp(0, 0, 0);
    usleep(200000);
}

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

/* out of M-Film: the key that opened it; or MENU as often as it takes, where that is the second button, too */
static void leave(void) {
    if (WIFI != RING) { press(WIFI); return; }
    for (int i = 0; i < 8 && shutdown_held; ++i) { press(MENU); usleep(900000); }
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
    put_picture(n, FX);
    usleep(700000);
}
static void check_screen_gone(const char *when) {
    usleep(700000);
    CHECK(!shutdown_held, "%s: auto power off is still held", when);
    CHECK(canon_sees, "%s: keys not given back", when);
#if MF_BORROW
    if (!getenv("SIM_CANON")) CHECK(back_whole(), "%s: the borrowed memory is not back", when);
#endif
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
    static void *eaten;
    if (getenv("SIM_EAT") && atoi(getenv("SIM_EAT")) > 0 && !on_pc) {
        eaten = sim_heap_alloc(atoi(getenv("SIM_EAT")) * 1024);
        CHECK(eaten, "no %s KB to take at the start", getenv("SIM_EAT"));
    }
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
/* "out of memory (128 KB)" in the log: a piece that the log says could not be had, not a sum of several (CHDK #11) */
static void oom_sizes(const char *log) {
    for (const char *p = log; (p = strstr(p, "out of memory (")) != NULL; ++p) {
        char least[40], most[40];
        int kb = atoi(p + 15);
        snprintf(most, sizeof(most), "memory: no %d KB", kb);
        snprintf(least, sizeof(least), "memory: no %d KB", kb - 1);         /* that line rounds down, this one up */
        CHECK(strstr(log, most) || strstr(log, least), "it says %d KB could not be had, and nothing of that size was asked for", kb);
    }
}
static int allowed_oom;                 /* the sharp screen leaves less: the shelf then keeps fewer canisters */
static int expect_short;                /* the run is one with too little memory to develop */
static int done(void) {
    printf("stack of the screen task: %d bytes at most, the C library's here included\n", stack_used());
    size_t n = 0;
    char *log = file_text("MFILM/MFILM.LOG", &n);
    CHECK(log, "no log");
    if (!allowed_oom) CHECK(!strstr(log, "memory: no "), "memory ran out");
    oom_sizes(log);
    /* the same answer puts "Low memory" on Canon's screen: 4 MB of 5, or all a small camera asks for, is enough */
    if (!expect_short) CHECK(!strstr(log, "too little to develop"), "it says the memory is too little, and it is not");
    free(log);
    CHECK(open_files == 0, "%d files left open", open_files);
    CHECK(!wrong[0], "texts:\n%s", wrong);
    printf(failed ? "core_sim: %d checks FAILED\n" : "core_sim: all checks passed\n", failed);
    fflush(stdout);
    _exit(failed != 0);
}

/* a card on which this look has been set, and nothing else */
static void set_look(int look) {
    struct { uint32_t magic, count; int32_t seq, last_roll, v[40]; uint32_t sum; } s = { .magic = 0x3153464D, .count = FS_COUNT, .seq = 1 };
    static const int on[] = { FS_HUD, FS_LEDS, FS_FOCUS, FS_WIND, FS_PLAYLOCK, FS_BOOTANIM, FS_DEBUG, FS_HUD_BATT, FS_FADE, FS_SHARP };
    for (unsigned i = 0; i < sizeof(on) / sizeof(on[0]); ++i) s.v[on[i]] = 1;
    s.v[FS_LOOK] = look;
    if (getenv("SIM_LANG")) { s.v[FS_LANG] = atoi(getenv("SIM_LANG")); plain = 0; }     /* FOS_LANG_ + 1, for the keys mode */
    const uint32_t *p = (const uint32_t *)&s;
    s.sum = 0x4D46;
    for (unsigned i = 0; i < sizeof(s) / 4 - 1; ++i) s.sum = (s.sum << 5 | s.sum >> 27) ^ p[i];
    char path[512];
    snprintf(path, sizeof(path), "%s/MFILM/SET_A.BIN", card);
    FILE *f = fopen(path, "wb");
    CHECK(f && fwrite(&s, sizeof(s), 1, f) == 1, "%s", path);
    if (f) fclose(f);
}

/* a setting as the card has it: what the camera starts with if it is switched off now */
static int saved_setting(int which) {
    int seq = 0, v = -1;
    for (int i = 0; i < 2; ++i) {
        size_t n = 0;
        int32_t *s = (int32_t *)file_text(i ? "MFILM/SET_B.BIN" : "MFILM/SET_A.BIN", &n);
        if (s && n >= 176 && s[2] > seq) { seq = s[2]; v = s[4 + which]; }
        free(s);
    }
    return v;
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
/* how many prints of a roll the film OS keeps to show */
static int prints_of(int roll) {
    char p[60];
    int n = 0;
    for (int i = 1; i <= 36; ++i) {
        snprintf(p, sizeof(p), "MFILM/DARKROOM/R%03d/F%02d.BMP", roll, i);
        n += file_has(p, NULL) != 0;
    }
    return n;
}
static int developed(int before) {
    int coarse = 0;
    for (int i = 0; i < 900 && developed_times() == before; ++i) {
        coarse |= !SHARP;
        usleep(100000);
    }
    CHECK(coarse == (!MF_PALETTE && exmem_size < EXMEM_MAX), "the darkroom is %s with %d KB", coarse ? "not sharp" : "sharp", exmem_size / 1024);
    return developed_times() == before + 1;
}
static void power_on(void) {
    start();
    core_spytask_can_start();
    canon_on();
    CHECK(wait_for(FOS_NAME, 5000), "no power-on label");
    allowed_oom = 1;
}
/* one of the looks set on the card, the camera turned on, Wi-Fi */
static void open_look(int look, const char *first) {
    set_look(look);
    power_on();
    press_ours(WIFI);
    CHECK(wait_for(first, 6000), "the first page of look %d", look);
}

/* the camera turned on again: what it has to remember */
static int again(void) {
    int before = developed_times();
    allowed_oom = 1;
    start();
    core_spytask_can_start();
    canon_on();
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
    leave();
    check_screen_gone("developed");
    hush();
    press(WIFI);
    CHECK(wait_for(HOME, 3000), "home");
    press(RING);
    CHECK(wait_for("Date stamp", 3000), "settings");
    shot("again-settings");
    leave();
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
    canon_on();
    CHECK(wait_for(FOS_NAME, 5000), "no power-on label");
    press(WIFI);
    CHECK(wait_for(HOME, 6000), "home after the boot animation");
    usleep(900000);
    CHECK(ck_mf_sharp_layer, "the sharp screen is not on by itself");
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
    leave();
    check_screen_gone("sharp");
    return done();
}


/* one finger more: another on the screen when the first has gone */
static void tp_other(int x, int y) {
    ck_sim_tp.id = 2; ck_sim_tp.x = (short)x; ck_sim_tp.y = (short)y;
    usleep(20000);
}
/* the film in the middle, by its line of text; the button that says how many frames has it drawn again */
static int film_now(int x, int y) {
    hush();
    touch_at(x, y);
    usleep(200000);
    for (int i = 0; i < fos_nfilms; ++i) if (heard(fos_films[i].desc)) return i;
    return -1;
}
/* a finger does it all, from the first film to the prints, in the look with the dial; Canon's screens hear
 * nothing of it, and hear every finger there is while M-Film is closed */
static int touch_dial(void) {
    put_picture(100, FX);
    set_look(LOOK_DIAL);
    power_on();
    tp(1, 300, 200);
    CHECK(canon_felt, "a finger before M-Film opens is not Canon's");
    press_ours(WIFI);                               /* it is there still when M-Film opens */
    CHECK(wait_for(DIAL, 6000), "the films after the boot animation");
    CHECK(ck_sim_tp.canon == 1, "Canon's screens saw a finger come, and not go");
    tp(1, 570, 440);
    tp(0, 0, 0);
    usleep(150000);
    CHECK(!heard("of 36"), "a finger from before M-Film opened loads a film");
    CHECK(ck_sim_tp.canon == 0, "Canon's screens are not kept out");
    canon_felt = 0;

    /* the dial: a name, its face, a fling, and a touch that stops it */
    int first = film_now(334, 230);
    touch_at(600, 288);
    usleep(700000);
    CHECK(film_now(334, 230) == first + 1, "a name touched is not in the middle");
    drag(600, 274, 600, 154, 300, 1);
    usleep(700000);
    CHECK(film_now(334, 230) == first + 3, "the dial does not follow a finger");
    CHECK(heard("36 frames"), "three touches of the length are not once round");
    drag(600, 340, 600, 200, 120, 0);
    usleep(1500000);
    int flung = film_now(334, 230);
    CHECK(flung > first + 6, "the dial does not go on by itself: %d", flung);
    shot("touch-flung");
    drag(600, 200, 600, 340, 100, 0);
    usleep(100000);
    touch_at(600, 214);
    usleep(500000);
    int stopped = film_now(334, 230);
    usleep(900000);
    CHECK(stopped > first && stopped < flung && film_now(334, 230) == stopped, "a touch does not stop the dial: %d", stopped);
    drag(80, 260, 80, 90, 160, 0);
    usleep(800000);
    CHECK(film_now(334, 230) == stopped + 1, "the canister pushed up is not the next film");
    for (int i = 0; i < 8; ++i) drag(600, 120, 600, 360, 100, 0);
    usleep(1500000);
    CHECK(film_now(334, 230) == first, "the dial does not end at its first film");

    /* a button lets go of a finger that slides off it, and of one that isn't the same any more */
    hush();
    drag(570, 440, 570, 200, 200, 1);
    tp(1, 570, 440);
    tp(1, 571, 440);
    tp_other(560, 440);
    tp_other(560, 441);
    tp(0, 0, 0);
    usleep(700000);
    CHECK(!heard("of 36") && !file_has("MFILM/ROLLS/ROLL_001.TXT", NULL), "a button pressed by a finger that left it");

    /* the filters, a star and its page */
    hush();
    touch_at(188, 38);
    CHECK(wait_for("Velvia 50", 1000), "the kinds of film");
    touch_at(334, 130);
    usleep(300000);
    hush();
    touch_at(355, 30);
    usleep(600000);
    CHECK(!heard("No starred films"), "the star");
    shot("touch-starred");
    touch_at(30, 38);
    usleep(600000);

    /* a roll of 12, finished after five */
    for (int i = 0; i < 3 && !heard("12 frames"); ++i) { hush(); touch_at(334, 230); usleep(200000); }
    hush();
    touch_at(570, 440);
    CHECK(wait_for("of 12", 3000), "the amber button does not load");
    touch_at(570, 440);
    check_screen_gone("Shoot");
    usleep(150000);
    CHECK(ck_sim_tp.canon == 1, "Canon's screens hear nothing after M-Film has closed");
    CHECK(!canon_felt, "Canon's screens felt a finger that was M-Film's");
    tp(1, 300, 200);
    tp(0, 0, 0);
    CHECK(canon_felt, "a finger while shooting is not Canon's");
    CHECK(!shutdown_held, "a finger on the viewfinder opens M-Film");
    for (int i = 1; i <= 5; ++i) { shoot(100 + i); if (i < 5) press_ours(SET); }
    press_ours(WIFI);
    usleep(900000);
    canon_felt = 0;
    hush();
    touch_at(334, 270);
    CHECK(wait_for("Press again", 2000), "the roll is finished without a question");
    hush();
    touch_at(334, 270);
    CHECK(wait_for("is in the darkroom", 3000), "not finished");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "# rewound"), "not finished on the card");

    /* the darkroom, the question before it stops, and the prints */
    hush();
    touch_at(146, 435);
    CHECK(wait_for("1 roll to develop", 3000), "the darkroom's tab");
    hush();
    touch_at(570, 440);
    CHECK(wait_for("Frame 1 of 5", 8000), "it does not develop");
    hush();
    touch_at(570, 440);
    CHECK(wait_for("Stop developing?", 3000), "it stops without a question");
    shot("touch-stop");
    touch_at(360, 60);                              /* beside the question: no */
    CHECK(developed(0), "not developed");
    usleep(1500000);
    CHECK(heard("Lights on"), "the light stays off");
    CHECK(file_has("MFILM/DARKROOM/R001/F05.BMP", NULL), "no fifth print");
    hush();
    touch_at(570, 440);
    CHECK(wait_for("Print 1 of 5", 3000), "the prints");
    usleep(900000);
    hush();
    drag(100, 330, 100, 60, 200, 1);                /* there is no more: it comes back */
    usleep(900000);
    CHECK(!heard("Print 2 of 5"), "a finger that scrolls has touched a print");
    shot("touch-prints");
    touch_at(100, 214);                             /* the first of the second row */
    usleep(900000);
    CHECK(heard("3"), "not the print that was touched");
    shot("touch-print");
    hush();
    drag(560, 200, 260, 200, 200, 0);
    usleep(900000);
    CHECK(heard("4"), "sideways is not the next print");
    shot("touch-next");
    hush();
    drag(360, 100, 360, 330, 200, 0);
    CHECK(wait_for("Print 4 of 5", 3000), "down is not back to the prints");
    hush();
    drag(300, 200, 120, 200, 160, 0);
    CHECK(wait_for("One big dial", 2000), "sideways is not the next page");
    drag(560, 330, 560, 180, 160, 0);
    usleep(1400000);
    shot("touch-settings");
    touch_at(30, 435);
    CHECK(wait_for("Load", 2000), "the films' tab");
    CHECK(!canon_felt, "Canon's screens felt a finger that was M-Film's");

    /* closed by a key with a finger down: Canon's screens hear of the next one only */
    tp(1, 300, 340);
    leave();
    check_screen_gone("Wi-Fi with a finger down");
    tp(1, 301, 340);
    CHECK(ck_sim_tp.canon == 0 && !canon_felt, "Canon's screens see half a touch");
    tp(0, 0, 0);
    usleep(150000);
    CHECK(ck_sim_tp.canon == 1, "Canon's screens hear nothing afterwards");

    /* Canon's program turns its touches on while M-Film is open, and off: that is how they stay */
    press_ours(WIFI);
    usleep(300000);
    ck_sim_tp.canon = 1;
    usleep(150000);
    CHECK(ck_sim_tp.canon == 0, "Canon's screens are not kept out for long");
    ck_sim_tp.events = 0;
    press_ours(WIFI);
    check_screen_gone("Wi-Fi once more");
    usleep(150000);
    CHECK(ck_sim_tp.canon == 0, "touches turned on that Canon's program had turned off");
    return done();
}

/* the same in the Touchable look, the one a camera with a touch screen starts in */
static int touch_buttons(void) {
    put_picture(100, FX);
    power_on();
    press_ours(WIFI);
    CHECK(wait_for(HOME, 6000), "home after the boot animation");
    canon_felt = 0;

    /* the shelf: along it, a canister beside, the kinds of film, the sample */
    hush();
    touch_at(550, 130);
    CHECK(wait_for("COLOUR", 3000), "the shelf");
    usleep(900000);
    int first = film_now(200, 430);
    drag(460, 200, 310, 200, 300, 1);
    usleep(800000);
    CHECK(!strcmp(fos_films[film_now(200, 430)].name, "Ektar 100"), "the shelf does not follow a finger");
    drag(600, 200, 300, 200, 120, 0);
    usleep(1500000);
    int flung = film_now(200, 430);
    CHECK(flung > first + 3, "the shelf does not go on by itself: %d", flung);
    touch_at(530, 200);
    usleep(900000);
    CHECK(film_now(200, 430) == flung + 1, "the canister beside is not in the middle");
    shot("touch-shelf");
    hush();
    touch_at(250, 430);
    usleep(400000);
    CHECK(!heard("Sample.") , "the length is the sample");
    touch_at(350, 430);
    CHECK(wait_for("Sample.", 3000), "the sample");
    hush();
    drag(560, 200, 260, 200, 200, 0);
    CHECK(wait_for("Sample.", 3000), "sideways is not the next sample");
    shot("touch-sample");
    touch_at(40, 435);
    usleep(900000);
    hush();
    drag(360, 330, 360, 140, 160, 0);
    usleep(900000);
    CHECK(heard("Slide") || heard("Velvia 50"), "up is not the next shelf");
    touch_at(550, 430);
    for (int i = 0; i < 800 && shutdown_held; ++i) usleep(10000);
    check_screen_gone("loaded");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "exposures"), "roll log");
    CHECK(!canon_felt, "Canon's screens felt a finger that was M-Film's");
    shoot(101);
    press_ours(SET);
    shoot(102);

    /* the roll, rewound with a no first, and developed */
    press_ours(WIFI);
    usleep(900000);
    canon_felt = 0;
    hush();
    touch_at(150, 200);
    usleep(1200000);
    shot("touch-roll");
    hush();
    press(RING);
    usleep(700000);
    CHECK(heard("unexposed"), "no question before a roll is finished");
    hush();
    touch_at(360, 40);                              /* beside it: no */
    usleep(700000);
    CHECK(!file_has("MFILM/ROLLS/ROLL_001.TXT", "# rewound"), "a touch beside the question is a yes");
    press(RING);
    usleep(700000);
    hush();
    touch_at(130, 415);
    CHECK(wait_for(DEVELOPING, 8000), "not developed at once");
    CHECK(developed(0), "not developed");
    usleep(1500000);
    CHECK(file_has("MFILM/DARKROOM/R001/F02.BMP", NULL), "no second print");
    shot("touch-developed");
    hush();
    touch_at(590, 420);
    usleep(1800000);
    CHECK(heard("Roll 1, 2 prints"), "the prints");
    touch_at(360, 200);                             /* the second */
    usleep(1200000);
    CHECK(heard("of 2"), "no print to look at");
    drag(260, 200, 560, 200, 200, 0);
    usleep(900000);
    shot("touch-print-1");
    drag(360, 100, 360, 330, 200, 0);
    usleep(900000);
    touch_at(40, 440);
    usleep(900000);
    shot("touch-darkroom");
    hush();
    touch_at(100, 430);
    usleep(700000);
    CHECK(heard("Delete the prints"), "no question before prints are deleted");
    touch_at(360, 100);
    usleep(700000);
    CHECK(file_has("MFILM/DARKROOM/R001/F02.BMP", NULL), "a touch beside the question deletes");
    touch_at(60, 30);
    usleep(900000);

    /* the settings: one with two, one with a page of its own */
    hush();
    touch_at(550, 410);
    CHECK(wait_for("Date stamp", 3000), "the settings");
    hush();
    touch_at(200, 340);                             /* the one with a switch */
    CHECK(wait_for("Date stamp: On", 2000), "a switch");
    touch_at(200, 160);
    CHECK(wait_for("Rangefinder", 2000), "the choices of the viewfinder");
    hush();
    touch_at(200, 165);
    CHECK(wait_for("f4   12/36", 2000), "a choice of the viewfinder");
    touch_at(200, 380);
    shot("touch-options");
    hush();
    touch_at(60, 30);
    CHECK(wait_for("Date stamp", 2000), "< is not back to the settings");
    drag(200, 400, 200, 120, 200, 0);
    usleep(1200000);
    shot("touch-settings-end");
    CHECK(heard(MF_VERSION_CORE), "the version is not in the settings");
    CHECK(!canon_felt, "Canon's screens felt a finger that was M-Film's");

    /* Touch Operation off in Canon's menu: the driver stands still with what it read last, the keys go on */
    ck_sim_tp.runs = 0;
    hush();
    touch_at(60, 30);
    usleep(300000);
    CHECK(!heard("Load film"), "a finger with the driver off");
    press(MENU);
    CHECK(wait_for(HOME, 3000), "MENU");
    leave();
    check_screen_gone("Wi-Fi");
    CHECK(file_has("MFILM/MFILM.LOG", "Touch Operation"), "the log does not say so");
    return done();
}

/* another firmware than the one the addresses are of: nothing of it is read or written, the keys work */
static int other_firmware(void) {
    ck_sim_tp.rom[1] += 4;
    set_look(LOOK_DIAL);
    power_on();
    press_ours(WIFI);
    CHECK(wait_for(DIAL, 6000), "the films after the boot animation");
    usleep(200000);
    CHECK(ck_sim_tp.canon == 1, "the switch of another firmware");
    hush();
    touch_at(570, 440);
    usleep(500000);
    CHECK(!heard("of 36") && !file_has("MFILM/ROLLS/ROLL_001.TXT", NULL), "a finger with another firmware");
    press(SET);
    CHECK(wait_for("of 36", 3000), "SET");
    press(SET);
    check_screen_gone("Shoot");
    CHECK(ck_sim_tp.canon == 1, "the switch of another firmware, at the end");
    CHECK(file_has("MFILM/MFILM.LOG", "another firmware"), "the log does not say so");
    return done();
}

/* keys from the command line, to look at any page: "W .40 !home R R S"
 *   L R U D  S(ET) M(ENU) P(LAYBACK) W(i-Fi) I (RING FUNC.)   H: DOWN held   T t: the wheel   G g: the lens ring
 *   .n: wait n tenths of a second   !name: a screenshot   Xn: a picture n   J: developed   m: memory
 *   @x,y: a touch   @x,y>x,y/ms: a finger moves and lets go   @x,y=x,y/ms: it stops first   _x,y: a finger down   ^: up */
static int keys_from(const char *s) {
    static const struct { char c; int key; } names[] = { { 'L', LEFT }, { 'R', RIGHT }, { 'U', UP }, { 'D', DOWN }, { 'S', SET }, { 'M', MENU },
                                                         { 'P', PLAYBACK }, { 'W', WIFI }, { 'I', RING } };
    char *all = strdup(s);
    if (getenv("SIM_LOOK")) set_look(atoi(getenv("SIM_LOOK")));
    power_on();
    for (char *t = strtok(all, " "); t; t = strtok(NULL, " ")) {
        for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
            if (*t == names[i].c && !t[1]) press(names[i].key);
        if (*t == '.') usleep((unsigned)atoi(t + 1) * 100000);
        if (*t == '!') shot(t + 1);
        if (*t == 'X') shoot(atoi(t + 1));
        if (*t == 'H') { key_down[DOWN] = 1; usleep(700000); key_down[DOWN] = 0; wait_polls(3); }
        if (*t == 'T' || *t == 't') turn(*t == 'T' ? 101 : 100);
        if (*t == 'G' || *t == 'g') turn(*t == 'G' ? 103 : 102);
        int a, b, c, d, ms;
        if (sscanf(t, "@%d,%d>%d,%d/%d", &a, &b, &c, &d, &ms) == 5) drag(a, b, c, d, ms, 0);
        else if (sscanf(t, "@%d,%d=%d,%d/%d", &a, &b, &c, &d, &ms) == 5) drag(a, b, c, d, ms, 1);
        else if (sscanf(t, "@%d,%d", &a, &b) == 2) touch_at(a, b);
        if (sscanf(t, "_%d,%d", &a, &b) == 2) tp(1, a, b);
        if (*t == '^') tp(0, 0, 0);
        if (*t == 'J') CHECK(developed(0), "not developed");
        if (*t == 'm') memory("keys");
    }
    free(all);
    return done();
}

/* the look with the dial, from the first film to its prints, with a roll of 12 shot to its end */
static int dial_look(void) {
    put_picture(100, FX);
    open_look(LOOK_DIAL, DIAL);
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
    press(SET);
    CHECK(wait_for("Press again", 2000), "developed again without a question");
    press(SET);
    CHECK(developed(1), "not developed again");
    usleep(900000);
    CHECK(prints_of(1) == 12, "%d prints after it was developed again", prints_of(1));
    shot("dial-again");
    press(MENU);
    usleep(900000);
    turn(101);
    usleep(900000);
    hush();
    press(RING);
    CHECK(wait_for("Delete?", 2000), "prints go without a question");
    press(RING);
    CHECK(wait_for("Prints deleted", 5000), "not deleted");
    CHECK(!file_has("MFILM/DARKROOM/R001/F01.BMP", NULL), "a print is left");
    CHECK(file_has("DCIM/762___01/IMG_0101." FX, NULL), "a RAW file was touched");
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
    for (int i = 0; i < 3; ++i) turn(101);
    CHECK(wait_for("Date stamp", 2000), "the dial does not turn the settings");
    int stamp = fos_port_get(FS_STAMP);
    press(SET);
    CHECK(fos_port_get(FS_STAMP) == !stamp, "SET does not change it");
    usleep(1800000);
    CHECK(shutdown_held && saved_setting(FS_STAMP) == !stamp, "lost if the camera is switched off now");
    press(SET);
    CHECK(fos_port_get(FS_STAMP) == stamp, "SET does not change it back");
    press(UP);
    usleep(400000);
    shot("dial-stamp");
    for (int i = 0; i < 30; ++i) turn(101);
    usleep(800000);
    shot("dial-settings-end");
    hush();
    for (int i = 0; i < 20 && !heard(FOS_NAME " " MF_VERSION_CORE); ++i) { turn(100); usleep(400000); }
    CHECK(heard(FOS_NAME " " MF_VERSION_CORE), "the version is not in About");
    usleep(500000);
    shot("dial-about");
    press(MENU);
    usleep(500000);
    press(MENU);
    check_screen_gone("MENU");
    hush();
    press(WIFI);
    CHECK(wait_for(DIAL, 3000), "Wi-Fi");
    leave();
    check_screen_gone("Wi-Fi");
    CHECK(file_has("MFILM/SET_A.BIN", NULL) || file_has("MFILM/SET_B.BIN", NULL), "settings not saved");
    memory("at the end");
    return done();
}

/* DOWN held: the star */
static void hold_down(void) {
    key_down[DOWN] = 1;
    usleep(900000);
    key_down[DOWN] = 0;
    wait_polls(3);
    usleep(300000);
}

/* MLite: with the keys, from the first film to its prints */
static int lite_look(void) {
    put_picture(100, FX);
    open_look(LOOK_LITE, HOME);
    CHECK(heard("Load film") && heard("Choose a film"), "no film to choose");
    shot("lite-home-empty");
    memory("MLite's home");

    /* one film at a time, by the arrows, the wheel, and the kinds of film */
    hush();
    press(SET);
    CHECK(wait_for("EXP", 3000), "the films");
    shot("lite-film");
    hush();
    press(RIGHT);
    press(RIGHT);
    turn(101);
    CHECK(wait_for("4/", 2000), "the arrows and the wheel are not the next film");
    hush();
    press(LEFT);
    CHECK(wait_for("3/", 2000), "LEFT is not the film before");
    hush();
    turn(103);
    CHECK(wait_for("1/", 2000), "the lens ring is not the next kind of film");
    shot("lite-kind");
    memory("MLite's films");
    hold_down();
    hush();
    press(UP);
    press(UP);
    CHECK(wait_for("1/1", 2000), "DOWN held is no star");
    shot("lite-starred");
    hold_down();
    CHECK(wait_for("No starred films", 2000), "DOWN held once more leaves the star");
    shot("lite-no-stars");
    hush();
    press(DOWN);
    CHECK(wait_for("3/", 2000), "DOWN is not the next kind of film, at the one it was at");

    /* its sample, and the next one's */
    if (file_has("MFILM/SAMPLES/F001.BMP", NULL)) {
        hush();
        press(PLAYBACK);
        CHECK(wait_for("ISO", 4000), "no sample");
        usleep(400000);
        shot("lite-sample");
        hush();
        press(RIGHT);
        CHECK(wait_for("ISO", 4000), "no second sample");
        CHECK(!heard("No sample"), "a film without its sample");
        usleep(400000);
        shot("lite-sample-2");
        hush();
        press(MENU);
        CHECK(wait_for("4/", 2000), "MENU is not back to the film");
    }

    /* loaded: said on the label, and closed for the camera */
    press(RING);
    usleep(200000);
    hush();
    press(SET);
    for (int i = 0; i < 4; i++) { usleep(300000); shot("lite-loading"); }
    CHECK(wait_for("is in the camera", 2000), "SET does not load");
    usleep(200000);
    shot("lite-loaded");
    check_screen_gone("loaded");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "exposures = 24"), "not a roll of 24");
    shoot(101);
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "1  IMG_0101." FX), "frame 1 not logged");
    for (int i = 102; i <= 105; ++i) { press_ours(SET); shoot(i); }

    /* another film over it: asked twice, and no */
    hush();
    press_ours(WIFI);
    CHECK(wait_for("Change film", 3000), "home with a film in the camera");
    shot("lite-home");
    press(DOWN);
    hush();
    press(SET);
    CHECK(wait_for("In the camera", 3000), "not the film in the camera first");
    press(RIGHT);
    hush();
    press(SET);
    CHECK(wait_for("Yes, load", 2000), "another film goes in without a question");
    shot("lite-swap");
    press(MENU);
    CHECK(!file_has("MFILM/ROLLS/ROLL_002.TXT", NULL), "MENU loads it");
    press(MENU);
    usleep(300000);

    /* the roll, finished and developed at once; the question before it stops */
    hush();
    press(LEFT);
    CHECK(wait_for("Finish roll", 2000), "LEFT is not the roll");
    shot("lite-roll");
    hush();
    press(SET);
    CHECK(wait_for("Finish this roll?", 2000), "no question");
    press(MENU);
    CHECK(!file_has("MFILM/ROLLS/ROLL_001.TXT", "# rewound"), "MENU finishes it");
    press(SET);
    usleep(200000);
    hush();
    press(SET);
    CHECK(soon("Dim the screen", 8000), "it does not develop");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "# rewound"), "not finished");
    hush();
    press(MENU);
    CHECK(soon("Stop developing?", 3000), "it stops without a question");
    shot("lite-stop");
    press(MENU);
    memory("MLite develops");
    CHECK(developed(0), "not developed");
    CHECK(wait_for("See the prints", 3000), "no way to the prints");
    shot("lite-developed");
    CHECK(prints_of(1) == 5, "%d prints, not 5", prints_of(1));

    /* the prints: the next, without the bar, and deleted with two presses only */
    hush();
    press(SET);
    CHECK(wait_for("1 of 5", 4000), "the first print");
    shot("lite-print");
    hush();
    press(RIGHT);
    CHECK(wait_for("2 of 5", 4000), "RIGHT is not the next print");
    press(SET);
    usleep(300000);
    shot("lite-print-bare");
    hush();
    press(RING);
    CHECK(wait_for("Delete", 2000), "the bar is not back");
    CHECK(!heard("All prints of this roll?"), "RING FUNC. asks before it has said what it is");
    press(RING);
    CHECK(wait_for("All prints of this roll?", 2000), "prints go without a question");
    shot("lite-print-delete");
    press(MENU);
    usleep(300000);
    CHECK(prints_of(1) == 5, "MENU deletes them");
    hush();
    press(MENU);
    CHECK(wait_for("Develop again", 3000), "MENU is not back to the darkroom");
    shot("lite-darkroom");
    memory("MLite's darkroom");

    /* developed again: asked twice, and there are as many prints as before */
    int before = developed_times();
    hush();
    press(RING);
    CHECK(wait_for("Press again", 2000), "developed again without a question");
    shot("lite-again");
    press(RING);
    CHECK(developed(before), "not developed again");
    usleep(700000);
    CHECK(prints_of(1) == 5, "%d prints after it was developed again", prints_of(1));
    CHECK(heard("prints") && !heard("could not be developed"), "a frame failed");
    press(SET);
    usleep(1200000);
    press(RING);
    usleep(300000);
    hush();
    press(RING);
    CHECK(wait_for("Develop", 4000), "not back to the darkroom");
    CHECK(prints_of(1) == 0, "not deleted");
    CHECK(file_has("DCIM/762___01/IMG_0101." FX, NULL), "a RAW file was touched");
    shot("lite-deleted");
    leave();
    check_screen_gone("the darkroom");
    memory("at the end");
    return done();
}

/* and with a finger: a film flung on, loaded, two rolls developed together; the settings */
static int touch_lite(void) {
    put_picture(100, FX);
    open_look(LOOK_LITE, HOME);
    canon_felt = 0;
    hush();
    touch_at(500, 130);
    CHECK(wait_for("EXP", 3000), "a line of Home touched does not open");
    press(RIGHT);
    press(RIGHT);
    press(RIGHT);
    CHECK(wait_for("4/", 2000), "the films");
    hush();
    drag(500, 240, 250, 240, 160, 0);
    CHECK(wait_for("5/", 2000), "a film pushed to the left is not the next");
    hush();
    drag(250, 240, 500, 240, 160, 0);
    CHECK(wait_for("4/", 2000), "to the right is not the one before");
    hush();
    drag(360, 240, 330, 240, 300, 1);
    usleep(400000);
    CHECK(!heard("5/"), "a finger that stops too early takes the next film");
    hush();
    touch_at(660, 240);
    CHECK(wait_for("5/", 2000), "beside the label is not the next film");
    touch_at(110, 440);
    CHECK(wait_for("is in the camera", 2000), "Load film");
    check_screen_gone("loaded");
    CHECK(!canon_felt, "Canon's screens felt a finger that was M-Film's");
    for (int i = 101; i <= 105; ++i) { shoot(i); press_ours(SET); }
    press_ours(WIFI);
    usleep(700000);
    canon_felt = 0;
    hush();
    touch_at(500, 210);
    CHECK(wait_for("EXP", 3000), "Change film");
    touch_at(660, 240);
    usleep(300000);
    hush();
    touch_at(110, 440);
    CHECK(wait_for("Yes, load", 2000), "no question before the roll is finished");
    touch_at(110, 440);
    CHECK(wait_for("is in the camera", 4000), "the second film");
    check_screen_gone("loaded again");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "# rewound") && file_has("MFILM/ROLLS/ROLL_002.TXT", NULL), "not swapped");
    shoot(106);
    press_ours(WIFI);
    usleep(700000);
    canon_felt = 0;
    hush();
    touch_at(500, 130);
    CHECK(wait_for("Finish roll", 3000), "the roll");
    touch_at(110, 440);
    CHECK(wait_for("Finish this roll?", 2000), "no question");
    shot("lite-finish");
    hush();
    press(MENU);
    press(MENU);
    CHECK(wait_for(HOME, 2000), "MENU twice is not Home");
    fos_port_action(FA_REWIND, 0, 0);
    leave();
    check_screen_gone("Wi-Fi");
    hush();
    press_ours(WIFI);
    CHECK(wait_for("2 rolls to develop", 3000), "two rolls do not wait");
    canon_felt = 0;
    hush();
    touch_at(500, 210);
    CHECK(wait_for("Develop 1 roll", 3000), "the darkroom");
    shot("lite-two");
    hush();
    touch_at(300, 210);
    CHECK(wait_for("Develop 2 rolls", 2000), "a roll touched is not marked");
    shot("lite-two-marked");
    int before = developed_times();
    touch_at(260, 440);
    CHECK(developed(before), "the two are not developed");
    usleep(900000);
    CHECK(prints_of(1) == 5 && prints_of(2) == 1, "%d and %d prints", prints_of(1), prints_of(2));
    CHECK(heard("All rolls are done"), "it does not say so");
    shot("lite-two-developed");
    press(MENU);
    usleep(500000);
    press(MENU);
    usleep(500000);

    /* the settings: one with two, one with a page of its own, a text */
    hush();
    press(RING);
    CHECK(wait_for("Date stamp", 3000), "the settings");
    shot("lite-settings");
    CHECK(!heard("Fade") && !heard("Boot"), "a setting of what this look has not");
    for (int i = 0; i < 3; ++i) press(DOWN);
    press(SET);
    usleep(300000);
    CHECK(fos_port_get(FS_STAMP) == 1, "SET does not turn the date stamp on");
    shot("lite-settings-stamp");
    for (int i = 0; i < 30; ++i) press(DOWN);
    usleep(300000);
    shot("lite-settings-end");
    hush();
    press(SET);
    usleep(500000);
    shot("lite-settings-page");
    for (int i = 0; i < 3; ++i) press(UP);
    hush();
    press(SET);
    CHECK(wait_for(FOS_NAME " " MF_VERSION_CORE, 2000), "the version is not in About");
    shot("lite-about");
    leave();
    check_screen_gone("the settings");
    CHECK(file_has("MFILM/SET_A.BIN", NULL) && file_has("MFILM/SET_B.BIN", NULL), "settings not saved");
    CHECK(!canon_felt, "Canon's screens felt a finger that was M-Film's");
    memory("at the end");
    return done();
}

/* Classic: the pages of the EOS cameras, with the keys, and a finger on their lines */
static int classic_look(void) {
    put_picture(100, FX);
    open_look(LOOK_CLASSIC, "Load film");
    usleep(500000);
    shot("classic-home-empty");
    memory("Classic's home");
    hush();
    press(SET);
    CHECK(wait_for("COLOUR", 3000), "the shelf");
    usleep(700000);
    for (int i = 0; i < 5; ++i) { press(RIGHT); usleep(150000); }
    turn(103);
    usleep(1200000);
    shot("classic-shelf");
    memory("Classic's shelf");
    press_ours(SET);
    for (int i = 0; i < 800 && shutdown_held; ++i) usleep(10000);
    check_screen_gone("loaded");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "exposures"), "roll log");
    shoot(101);
    press_ours(SET);
    shoot(102);
    press_ours(WIFI);
    usleep(1200000);
    shot("classic-home");

    /* the roll, its question with a no first, developed at once */
    press(SET);
    usleep(1200000);
    shot("classic-roll");
    press(SET);
    usleep(700000);
    shot("classic-rewind");
    press(MENU);
    usleep(400000);
    CHECK(!file_has("MFILM/ROLLS/ROLL_001.TXT", "# rewound"), "MENU finishes the roll");
    press(SET);
    usleep(500000);
    hush();
    press(SET);
    CHECK(soon("DARKROOM", 8000), "not developed at once");
    usleep(300000);
    shot("classic-developing");
    CHECK(developed(0), "not developed");
    usleep(1500000);
    shot("classic-developed");
    tray_has_a_print();
    CHECK(prints_of(1) == 2, "%d prints, not 2", prints_of(1));
    memory("Classic developed");
    press(SET);
    usleep(1800000);
    shot("classic-prints");
    press(SET);
    usleep(1300000);
    shot("classic-print");
    press(RIGHT);
    usleep(1300000);
    press(MENU);
    usleep(800000);
    press(MENU);
    usleep(900000);
    shot("classic-darkroom");

    /* developed again: that has to give the same two prints, and deleting asks first */
    int before = developed_times();
    hush();
    press(RIGHT);
    usleep(700000);
    CHECK(heard("again?"), "developed again without a question");
    shot("classic-again");
    press(SET);
    CHECK(developed(before), "not developed again");
    usleep(1500000);
    CHECK(prints_of(1) == 2, "%d prints after it was developed again", prints_of(1));
    press(MENU);
    usleep(900000);
    hush();
    press(LEFT);
    usleep(700000);
    CHECK(heard("Delete"), "prints go without a question");
    shot("classic-delete");
    press(MENU);
    usleep(500000);
    CHECK(prints_of(1) == 2, "MENU deletes them");
    press(MENU);
    usleep(700000);

    /* a line of the settings, touched */
    canon_felt = 0;
    press(RING);
    usleep(900000);
    shot("classic-settings");
    int stamp = fos_port_get(FS_STAMP);
    if (MF_TOUCH) touch_at(200, 279);
    else { for (int i = 0; i < 3 - MF_FRAME_JPEG; ++i) press(DOWN); press(RIGHT); }
    usleep(400000);
    CHECK(fos_port_get(FS_STAMP) == !stamp, "the date stamp does not change");
    shot("classic-stamp");
    leave();
    check_screen_gone("Classic");
    CHECK(!canon_felt, "Canon's screens felt a finger that was M-Film's");
    memory("at the end");
    return done();
}

/* Settings > Look: from each to the next, twice round, with a look along the films of each; then developed in the
 * first. The camera's own first look is the one on a new card. After the last it is the first again in MLite,
 * whose looks are a list, and the one before in the Dial, which goes from one to the next only */
static void next_look(void) {
    static const char *const its_settings[LOOKS] = { [LOOK_TOUCHABLE] = "Look: Touchable", [LOOK_CLASSIC] = "SETTINGS", [LOOK_DIAL] = "Change" };
    static int way = 1;
    int look = ui_look(), at = 0, last;
    while (ui_look_at(at) != look) ++at;
    last = !ui_look_at(at + 1);
    if (!at) way = 1;
    if (last && look != LOOK_LITE) way = -1;
    int to = ui_look_at(last && look == LOOK_LITE ? 0 : at + way);
    if (look == LOOK_LITE) {
        press(SET);
        CHECK(wait_for("The lightest", 2000), "MLite's looks");
        shot("looks");
        if (last) for (int i = 0; i < at; ++i) press(UP);
        else press(DOWN);
    }
    hush();
    press(look == LOOK_LITE ? SET : look == LOOK_DIAL ? way > 0 ? DOWN : UP : way > 0 ? RIGHT : LEFT);
    for (int i = 0; i < 300 && ui_look_now != to; ++i) usleep(10000);
    CHECK(ui_look_now == to, "look %d and not %d after look %d", ui_look_now, to, look);
    CHECK(!heard("Not enough memory"), "no memory for look %d", to);
    if (to != LOOK_LITE) CHECK(wait_for(its_settings[to], 3000), "the settings of look %d", to);
    usleep(500000);
}
static int all_looks(void) {
    put_picture(100, FX);
    power_on();
    press_ours(WIFI);
    int looks = 0;
    while (ui_look_at(looks)) ++looks;
    CHECK(looks == (MF_TOUCH ? 4 : 2), "%d looks", looks);
    CHECK(ui_look_at(0) == (MF_TOUCH ? LOOK_TOUCHABLE : MF_KIND == CAMERA_LOW_RAM ? LOOK_LITE : LOOK_CLASSIC), "the first look");
    CHECK(ui_look() == ui_look_at(0), "not the camera's first look");
    CHECK(wait_for(ui_look() == LOOK_CLASSIC ? "Load film" : HOME, 6000), "home");
    shot("first");
    int steps = 2 * (ui_look_at(looks - 1) == LOOK_LITE ? looks : looks - 1);       /* back at the first */
    for (int i = 0; i <= steps; ++i) {
        int look = ui_look_now, dials = look == LOOK_DIAL;
        char what[40];
        if (!dials) {
            if (i) { press(UP); press(UP); }
            press(SET);
            usleep(1200000);
        }
        for (int k = 0; k < 9; ++k) { turn(101); usleep(60000); }
        usleep(900000);
        snprintf(what, sizeof(what), "look %d", look);
        memory(what);
        if (i < looks) shot(what);
        CHECK(!heard("Not enough memory"), "no memory in look %d", look);
        CHECK(SHARP, "not sharp in look %d", look);
        if (i == steps) break;
        if (dials) for (int k = 0; k < 3; ++k) { press(RIGHT); usleep(200000); }
        else { press(MENU); usleep(900000); press(RING); }
        usleep(900000);
        next_look();
        press(MENU);
        usleep(1200000);
    }
    CHECK(ui_look_now == ui_look_at(0), "not back at the first look");
    /* and the darkroom's 2 MB are there after all of it */
    press_ours(SET);
    for (int i = 0; i < 1000 && shutdown_held; ++i) usleep(10000);
    check_screen_gone("loaded");
    shoot(101);
    press_ours(WIFI);
    usleep(1500000);
    press(ui_look() == LOOK_CLASSIC ? SET : LEFT);
    usleep(900000);
    press(ui_look() == LOOK_TOUCHABLE ? RING : SET);
    usleep(700000);
    press(SET);
    CHECK(developed(0), "not developed");
    usleep(900000);
    CHECK(prints_of(1) == 1, "no print");
    leave();
    check_screen_gone("Wi-Fi");
    CHECK(file_has("MFILM/SET_A.BIN", NULL) || file_has("MFILM/SET_B.BIN", NULL), "settings not saved");
    memory("at the end");
    return done();
}

/* the JPEGs of the prints on the card, three at most */
static int list_jpegs(char jpeg[3][200]) {
    char find[1200];
    snprintf(find, sizeof(find), "cd '%s' && find MFILM -name '*.JPG' | sort > '%s/jpegs.txt'", card, shots);
    CHECK(system(find) == 0, "find");
    snprintf(find, sizeof(find), "%s/jpegs.txt", shots);
    FILE *f = fopen(find, "r");
    int n = 0;
    memset(jpeg, 0, 3 * 200);
    while (f && n < 3 && fgets(jpeg[n], 200, f)) jpeg[n][strcspn(jpeg[n], "\n")] = 0, ++n;
    if (f) fclose(f);
    return n;
}

/* ---- A card with a past: rolls of before, pictures and prints that have been taken off it ---- */

static void put_file(const char *rel, const void *data, size_t n) {
    char p[512];
    snprintf(p, sizeof(p), "%s/%s", card, rel);
    for (char *s = p + strlen(card) + 1; (s = strchr(s, '/')) != NULL; *s++ = '/') { *s = 0; mkdir(p, 0755); }
    FILE *f = fopen(p, "wb");
    CHECK(f && fwrite(data, 1, n, f) == n, "%s", p);
    if (f) fclose(f);
}
/* a roll of before: its log; the RAW files and the prints of the frames whose bit is set, each print with its JPEG */
static void old_roll(int no, int first, int shot, unsigned raws, unsigned prints, int sheet) {
    static const char *const months[] = { "JAN", "FEB", "MAR" };
    static char *print;
    static size_t print_n;
    char log[4000], p[120], day[40], jpegs[60];
    int n = 0, m = no / 28, d = 1 + no % 28;
    if (!print) print = file_text("MFILM/SAMPLES/F001.BMP", &print_n);
    CHECK(print && m < 3, "roll %d", no);
    snprintf(day, sizeof(day), "2026-%02d-%02d", m + 1, d);
    snprintf(jpegs, sizeof(jpegs), "MFILM/PRINTS/%s%02d%02d", months[m], m + 1, d);
    n += snprintf(log + n, sizeof(log) - (size_t)n, "# M-Film CHDK roll log\nroll = %03d\nfilm = portra400\nexposures = 36\n"
                  "loaded = %s 09:00:00\n# shots after 762___01/IMG_%04d." FX "\n\n", no, day, first - 1);
    for (int i = 0; i < shot; ++i) {
        n += snprintf(log + n, sizeof(log) - (size_t)n, "%d  IMG_%04d." FX "  %s 10:%02d:00  f/2.8\n", i + 1, first + i, day, i);
        if (raws >> i & 1) put_picture(first + i, FX);
        if (!(prints >> i & 1)) continue;
        snprintf(p, sizeof(p), "MFILM/DARKROOM/R%03d/F%02d.BMP", no, i + 1);
        put_file(p, print, print_n);
        snprintf(p, sizeof(p), "%s/IMG_%04d.JPG", jpegs, first + i);
        put_file(p, "\xFF\xD8\xFF\xD9", 4);
    }
    n += snprintf(log + n, sizeof(log) - (size_t)n, "\n# rewound %s 18:00:00 after %d of 36 frames\n", day, shot);
    snprintf(p, sizeof(p), "MFILM/ROLLS/ROLL_%03d.TXT", no);
    put_file(p, log, (size_t)n);
    if (!prints) return;
    snprintf(p, sizeof(p), "%s/ROLL%03d.TXT", jpegs, no);
    put_file(p, "roll\n", 5);
    snprintf(p, sizeof(p), "MFILM/DARKROOM/R%03d/SHEET.BMP", no);
    if (sheet) put_file(p, print, print_n);
}

/* a press that would throw prints away, and the answer it asks for if there is a question: neither may do it.
 * offer: the Dial's amber button, which is pressed only if that is what it does */
static void try_twice(int first, int second, const char *offer, const char *question) {
    int before = developed_times();
    if (offer && !heard(offer)) return;
    hush();
    press(first);
    usleep(700000);
    if (!heard(question)) return;
    printf("asked: %s\n", question);
    press(second);
    usleep(2500000);
    if (developed_times() == before && heard("Dim the")) developed(before);
    usleep(1500000);
}

/* Roll 1 has its three prints, and the RAW file of the second was deleted since. Roll 2 has one print of two, and
 * no RAW file any more. Of roll 3 one picture was deleted before it was developed. No look may throw away a print
 * that cannot be made again, and once developed, roll 3 is developed */
static int gone_files(int look) {
    static const char *const first[] = { [LOOK_TOUCHABLE] = HOME, [LOOK_DIAL] = DIAL, [LOOK_CLASSIC] = "Load film", [LOOK_LITE] = HOME };
    old_roll(1, 101, 3, 5, 7, 1);
    old_roll(2, 104, 2, 0, 1, 0);
    old_roll(3, 106, 3, 5, 0, 0);
    open_look(look, first[look]);
    usleep(700000);
    shot("gone-home");

    /* the darkroom: 3 and 2 wait, 1 is developed */
    if (look == LOOK_DIAL) press(RIGHT);
    else { press(DOWN); press(SET); }
    usleep(1500000);
    shot("gone-darkroom");
    int down = look == LOOK_DIAL ? 101 : 0;
    hush();
    if (down) turn(down); else press(DOWN);
    usleep(900000);
    if (look == LOOK_DIAL) try_twice(SET, SET, "Remove roll", "Remove?");
    shot("gone-roll-2");
    CHECK(prints_of(2) == 1 && file_has("MFILM/ROLLS/ROLL_002.TXT", "IMG_0104"), "the print of roll 2 was thrown away");
    hush();
    if (down) turn(down); else press(DOWN);
    usleep(900000);
    if (look == LOOK_DIAL) try_twice(SET, SET, "Develop again", "Press again");
    else if (look == LOOK_LITE) try_twice(RING, RING, NULL, "Press again");
    else try_twice(RIGHT, SET, NULL, "again?");
    shot("gone-roll-1");
    CHECK(prints_of(1) == 3, "%d prints of roll 1, not 3: the one without a RAW file was thrown away", prints_of(1));

    /* and the question before they are deleted says that they are the only ones */
    hush();
    if (look == LOOK_DIAL) press(RING);
    else if (look == LOOK_LITE) { press(SET); usleep(1200000); press(RING); }
    else press(LEFT);
    usleep(700000);
    shot("gone-delete");
    CHECK(heard(look == LOOK_DIAL ? "The only prints" : look == LOOK_LITE ? MF_FRAME_JPEG ? "photos are gone" : "RAW files are gone" : "can't be made again"),
          "it does not say that these prints are the only ones");
    press(MENU);
    usleep(400000);
    CHECK(prints_of(1) == 3, "MENU deletes them");

    /* back to the first, and all of them developed */
    press_ours(WIFI);
    check_screen_gone("the darkroom");
    press_ours(WIFI);
    CHECK(wait_for(first[look], 4000), "Wi-Fi");
    usleep(700000);
    if (look == LOOK_DIAL) press(RIGHT);
    else { press(DOWN); press(SET); }
    usleep(1500000);
    int before = developed_times();
    if (look == LOOK_DIAL) { press(RING); usleep(400000); press(SET); }
    else if (look == LOOK_LITE) { press(DOWN); usleep(300000); press(SET); usleep(300000); press(RING); }
    else if (look == LOOK_CLASSIC) { press(RING); usleep(700000); press(SET); }
    else { press(SET); usleep(700000); press(SET); }
    CHECK(developed(before), "not developed");
    usleep(1500000);
    shot("gone-developed");
    CHECK(prints_of(3) == 2 && prints_of(2) == 1 && prints_of(1) == 3, "prints: %d %d %d, not 3 1 2", prints_of(1), prints_of(2), prints_of(3));

    /* nothing waits any more, there and after Wi-Fi */
    press_ours(WIFI);
    check_screen_gone("developed");
    hush();
    press_ours(WIFI);
    CHECK(wait_for(first[look], 4000), "Wi-Fi");
    usleep(700000);
    if (look == LOOK_DIAL) press(RIGHT);
    if (look == LOOK_CLASSIC) { press(DOWN); press(SET); }
    usleep(1500000);
    shot("gone-home-2");
    CHECK(!heard("to develop") && !heard("ready for the developer") && !heard("TO DEVELOP") && !heard("OF 3 DEVELOPED")
          && !heard("OF 2 DEVELOPED"), "a roll waits for a picture that is gone");
    if (look == LOOK_TOUCHABLE || look == LOOK_LITE) CHECK(heard("Prints of 3 rolls"), "no prints");
    press_ours(WIFI);
    check_screen_gone("at the end");
    return done();
}

/* More rolls than there is room for in the list: the oldest are left out, not the newest, and those that were taken
 * out before their first frame take no room */
static int many_rolls(void) {
    for (int i = 1; i <= 70; ++i) old_roll(i, 100 + i, i % 7 != 0, 1, 0, 0);
    open_look(MF_TOUCH ? LOOK_TOUCHABLE : LOOK_LITE, HOME);
    usleep(700000);
    CHECK(heard("48 rolls to develop"), "not 48 rolls");
    shot("many-home");
    hush();
    press(DOWN);
    press(SET);
    CHECK(wait_for("Roll 69, ", 4000), "the newest roll is not in the darkroom");
    shot("many-darkroom");
    leave();
    check_screen_gone("many");
    return done();
}

/* the canister in the middle of the shelf is there: nothing else in that place is brighter than the stage */
static int canister(void) {
    static uint8_t rgb[720 * 480 * 3];
    int n = 0;
    shown(rgb);
    for (int y = 90; y < 230; ++y)
        for (int x = 310; x < 410; ++x) {
            const uint8_t *p = &rgb[(y * 720 + x) * 3];
            n += p[0] > 90 || p[1] > 90 || p[2] > 90;
        }
    return n > 1000;
}

/* Quickly along the shelf, in Thai, with what Canon had left on a customer's camera (1023 KB, MFILM.LOG of
 * 2026-12-28). The labels of the films gone by took all the memory there was, and no canister was seen again until
 * M-Film was closed. Fewer may be kept now, but the one in the middle is always there */
static int quick_shelf(void) {
    setenv("SIM_LANG", "21", 1);
    allowed_oom = 1;
    if (!MF_PALETTE) canon_used = CANON - 1023 * 1024;
    set_look(MF_TOUCH ? LOOK_TOUCHABLE : LOOK_CLASSIC);
    power_on();
    press_ours(WIFI);
    usleep(2500000);
    press(SET);
    usleep(1500000);
    CHECK(canister(), "no canister on the shelf");
    for (int round = 0; round < 3; ++round) {
        for (int i = 0; i < 26; ++i) press(round == 1 ? LEFT : RIGHT);
        usleep(2000000);
        shot("quick");
        CHECK(canister(), "no canister after a quick run along the shelf, %d", round);
        press(RIGHT);
        usleep(1500000);
        CHECK(canister(), "no canister one film on, %d", round);
    }
    memory("the shelf");
    return done();
}

/* A roll over two days, with Canon's File Numbering on Auto Reset: the second day's folder begins at IMG_0001 again.
 * Then a card that is full for the last bytes of each file */
static int two_days(void) {
    char jpeg[3][200], cmd[600];
    folder = "801_1223";
    snprintf(cmd, sizeof(cmd), "mkdir -p '%s/DCIM/%s'", card, folder);
    CHECK(system(cmd) == 0, "%s", cmd);
    open_look(LOOK_LITE, HOME);
    press(SET);
    usleep(1500000);
    hush();
    press(SET);
    usleep(900000);
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "# shots after 801_1223/-"), "roll log");
    if (shutdown_held) leave();
    check_screen_gone("loaded");
    shoot(1);
    press_ours(SET);
    shoot(2);
    press_ours(SET);
    folder = "802_1224";
    shoot(1);
    usleep(1500000);
    press_ours(SET);
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "# in 802_1224\n3  IMG_0001." FX), "the first picture of the second day is not on the roll");

    fos_port_action(FA_REWIND, 0, 0);
    no_last_bytes = 1;
    press_ours(WIFI);
    CHECK(wait_for(HOME, 4000), "home");
    usleep(500000);
    press(DOWN);
    press(SET);
    usleep(1200000);
    hush();
    press(SET);
    CHECK(developed(0), "not ended");
    usleep(900000);
    shot("days-full");
    CHECK(heard("could not be developed"), "a card that is full says nothing");
    CHECK(!heard("See the prints"), "prints that are not there");
    no_last_bytes = 0;
    press(MENU);
    usleep(1200000);
    hush();
    press(SET);
    CHECK(developed(1), "not developed");
    usleep(900000);
    shot("days-developed");
    CHECK(prints_of(1) == 3, "%d prints, not 3", prints_of(1));
    CHECK(list_jpegs(jpeg) == 3 && is_jpeg(jpeg[0]) && is_jpeg(jpeg[1]) && is_jpeg(jpeg[2]), "JPEGs: %s %s %s", jpeg[0], jpeg[1], jpeg[2]);
    leave();
    check_screen_gone("the days");
    return done();
}

/* A camera without a touch screen, from its first power-on: its own first look, the label and the viewfinder among
 * Canon's signs, which are whole again whenever M-Film is not there */
static int plain_camera(void) {
    int classic = MF_KIND != CAMERA_LOW_RAM;
    /* with SIM_CANON, so little of Canon's that the RAW's buffer is had only smaller: it is asked for at its full size first */
    allowed_oom = getenv("SIM_CANON") != NULL;
    put_picture(100, FX);
#ifdef MF_TP_CODE
    tp_program();
#endif
    start();
    core_spytask_can_start();
    for (int i = 0; i < 400 && !file_has("MFILM/MFILM.LOG", "READY"); ++i) usleep(10000);
    CHECK(led == 0 && file_has("MFILM/MFILM.LOG", "READY"), "not ready");
    if (failed) return done();
    memory("at start");
    canon_on();
    CHECK(!layer_used(), "drew before Canon's screen was up");
    usleep(500000);
    CHECK(layer_used() > 1000, "no power-on label");
    shot("label");
    press_canons(SET);
    usleep(3700000);
    CHECK(!layer_used() && canon_whole(), "the power-on label stays");

    /* the first film; at home at once in a camera that is short of memory, or after the start of the film OS */
    hush();
    press(WIFI);
    CHECK(shutdown_held, "auto power off is not held");
    CHECK(wait_for(classic ? "Load film" : HOME, 6000), "home");
    shot("home-empty");
#ifdef MF_TP_CODE
    for (int i = 0; i < 12; ++i) tp_finger(1, 100 + i * 50, 80 + i * 30);
    tp_finger(0, 0, 0);
#endif
    hush();
    press(SET);
    CHECK(wait_for(classic ? "COLOUR" : "EXP", 3000), "the films");
    usleep(900000);
    press(RIGHT);
    usleep(900000);
    shot("films");
    memory("the films");
    press_ours(SET);
    for (int i = 0; i < 800 && shutdown_held; ++i) usleep(10000);
    check_screen_gone("loaded");
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "# shots after 762___01/IMG_0100." FX), "roll log");
    usleep(300000);
    CHECK(layer_used() > 4000, "no viewfinder");
    shot("finder");
#ifdef MF_TP_CODE
    CHECK(file_has("MFILM/MFILM.LOG", "touch: 10a18 = 0, +0 0..1 x2"), "where the fingers are counted is not in the log");
    CHECK(file_has("MFILM/MFILM.LOG", "touch: f92dc = 0, +e 0..650 x12, +10 0..410 x12"), "where they are is not in the log");
    CHECK(file_has("MFILM/MFILM.LOG", "touch: 32880 = 1"), "nor what Canon is told by");
#endif

    /* two frames, with the wind between them; Canon's menu, without anything of ours */
    shoot(101);
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "1  IMG_0101." FX), "frame 1 not logged");
    shot("finder-wind");
    press_ours(SET);
    usleep(300000);
    press_canons(SET);
    usleep(300000);
    CHECK(!layer_used() && canon_whole(), "the viewfinder stays over Canon's own menu");
    key_down[HALF] = 1;
    usleep(400000);
    CHECK(layer_used() > 4000 && canon_sees, "the viewfinder is not back at a half press");
    shot("finder-lit");
    key_down[HALF] = 0;
    shoot(102);
    sim_canon_menu(1);
    canon_goes(1);
    usleep(400000);
    CHECK(!layer_used() && canon_whole(), "the viewfinder is over Canon's menu");
    sim_canon_menu(0);
    canon_goes(0);
    usleep(400000);
    CHECK(layer_used() > 4000, "the viewfinder is not back after Canon's menu");

    /* Canon plays pictures: then the key that opens M-Film may be Canon's */
    hush();
    if (MF_PLAY_CLOSED) press_ours(PLAYBACK);
    else {                              /* another button is for the prints: while shooting it is Canon's */
        press_canons(PLAYBACK);
        press_ours(WIFI);
        usleep(900000);
        press_ours(PLAYBACK);
    }
    CHECK(wait_for("No prints", 3000) || heard("prints"), "the prints");
    shot("no-prints");
    leave();
    check_screen_gone("prints");
    CHECK(canon_whole() || layer_used() > 4000, "Canon's screen");
    sim_set_mode(0, 0, 0);
    usleep(400000);
    CHECK(!layer_used() && canon_whole(), "the viewfinder is over Canon's pictures");
    hush();
    press(WIFI);
    usleep(900000);
    CHECK(shutdown_held == !MF_OPEN_REC_ONLY, "%s while Canon plays pictures", shutdown_held ? "opened" : "not opened");
    shot("home-playback");
    sim_set_mode(1, 0, 0);                          /* the lens comes out: back to Canon's screen */
    usleep(1500000);
    CHECK(!shutdown_held, "still open after the camera has gone from playback to shooting");

    /* the roll, finished and developed at once; its two prints */
    press_ours(WIFI);
    usleep(1200000);
    shot("home");
    press(classic ? SET : LEFT);
    usleep(1200000);
    press(SET);
    usleep(700000);
    shot("finish");
    press(SET);
    CHECK(developed(0), "not developed");
    usleep(1500000);
    shot("developed");
    memory("developed");
    CHECK(file_has("MFILM/MFILM.LOG", "camera at developing: ready to shoot, battery 3800 mV (2980 empty, 4000 full)"),
          "the log does not say what the camera was at, and its battery");
    CHECK(prints_of(1) == 2, "%d prints, not 2", prints_of(1));
    char jpeg[3][200];
    CHECK(list_jpegs(jpeg) == 2 && is_jpeg(jpeg[0]) && is_jpeg(jpeg[1]), "JPEGs: %s %s", jpeg[0], jpeg[1]);
    if (getenv("SIM_CANON") && canon_size < 700 * 1024)
        CHECK(file_has("MFILM/MFILM.LOG", "dev: the RAW is read"),
              "the log does not say that the RAW was read in smaller pieces");
    press(SET);
    usleep(1800000);
    if (classic) { shot("prints"); press(SET); usleep(1300000); }
    shot("print-1");
    press(RIGHT);
    usleep(1300000);
    shot("print-2");
    if (classic) { press(MENU); usleep(800000); }
    press(MENU);
    usleep(900000);
    shot("darkroom");
    leave();
    check_screen_gone("the darkroom");
    CHECK(canon_whole(), "Canon's screen after the darkroom");

    /* the settings, by the second button; a half press leaves them at once */
    hush();
    press(WIFI);
    usleep(1200000);
    press(RING);
    CHECK(wait_for("Date stamp", 3000), "settings");
    CHECK(!heard("Sharp screen") && !heard("Flash") && !heard("Exposure simulation"), "a setting this camera has not");
    CHECK(heard("Print size") == !MF_FRAME_JPEG, "the size of the prints");     /* a JPEG has the small one only */
    shot("settings");
    int stamp = fos_port_get(FS_STAMP);
    for (int i = 0; i < 3 - MF_FRAME_JPEG; ++i) press(DOWN);
    press(classic ? RIGHT : SET);
    usleep(300000);
    CHECK(fos_port_get(FS_STAMP) == !stamp, "the date stamp does not change");
    shot("settings-stamp");
    key_down[HALF] = 1;
    wait_polls(2);
    CHECK(canon_sees, "half press kept from Canon");
    usleep(500000);
    key_down[HALF] = 0;
    check_screen_gone("half press");
    CHECK(file_has("MFILM/SET_A.BIN", NULL) || file_has("MFILM/SET_B.BIN", NULL), "settings not saved");

    /* left alone: it closes itself so that the camera can go to sleep */
    press(WIFI);
    usleep(IDLE_CLOSE_MS * 1000 + 1500000);
    check_screen_gone("left alone");
    CHECK(canon_whole(), "Canon's screen at the end");
    memory("at the end");

    /* Canon's program writes where M-Film has its memory: it stops, and every key is Canon's */
    exmem_hurt = 3;
    usleep(900000);
    press_canons(WIFI);
    CHECK(!shutdown_held && file_has("MFILM/MFILM.LOG", "wrote 3 words"), "it goes on with memory that is not its own");
    return done();
}

/* A camera that gives a megabyte less than M-Film asks for (SIM_EXMEM=2048 on the S110, CHDK #10): too little to
 * develop with, and before this nothing said so. The log and Canon's screen do, and M-Film does not open by itself */
#define LOW_MEMORY_NOTE "Low memory: turn camera off/on"
static int short_memory(void) {
    allowed_oom = expect_short = 1;
    put_picture(100, FX);
    start();
    core_spytask_can_start();
    for (int i = 0; i < 400 && !file_has("MFILM/MFILM.LOG", "READY"); ++i) usleep(10000);
    CHECK(file_has("MFILM/MFILM.LOG", "READY"), "not ready");
    if (failed) return done();
    CHECK(file_has("MFILM/MFILM.LOG", "too little to develop"), "the log does not say the memory is too little");
    hush();
    canon_on();
    CHECK(soon(LOW_MEMORY_NOTE, 3000), "Canon's screen does not say the memory is too little");
    shot("short");
    CHECK(!shutdown_held, "it opened by itself");
    usleep(IDLE_CLOSE_MS * 1000);       /* the note goes, and comes back after M-Film was opened and has closed */
    hush();
    press(WIFI);
    usleep(IDLE_CLOSE_MS * 1000 + 1500000);
    if (shutdown_held) leave();
    CHECK(soon(LOW_MEMORY_NOTE, 3000), "not said again after M-Film was opened");
    return done();
}

/* So little of Canon's memory (SIM_CANON=590 on the S110) that Classic develops nothing: the log says how big the piece
 * was that could not be had. It used to say 498 KB, the sum of all that is asked for at that step (CHDK #11) */
static int too_little_to_develop(void) {
    old_roll(1, 101, 2, 3, 0, 0);
    open_look(LOOK_CLASSIC, "Load film");
    usleep(700000);
    press(DOWN);
    press(SET);
    usleep(1500000);
    press(RING);
    usleep(700000);
    press(SET);
    CHECK(developed(0), "not ended");
    usleep(900000);
    shot("oom");
    CHECK(prints_of(1) == 0, "%d prints: this run is to have too little memory for any", prints_of(1));
    CHECK(file_has("MFILM/MFILM.LOG", "out of memory ("), "the log does not say why");
    return done();
}

/* a JPEG's size and which way is up in it (EXIF, 1: as it lies); 0 if it is not whole */
static int jpeg_shape(const char *rel, int *w, int *h, int *turn) {
    size_t n = 0;
    if (!is_jpeg(rel)) return 0;
    uint8_t *b = (uint8_t *)file_text(rel, &n), *exif = memmem(b, 4096, "\x12\x01\x03\x00\x01\x00\x00\x00", 8);
    *w = *h = 0;
    for (size_t i = 2; i + 9 < n && b[i] == 0xFF; i += 2 + (size_t)(b[i + 2] << 8 | b[i + 3])) {
        if (b[i + 1] != 0xC0) continue;
        *h = b[i + 5] << 8 | b[i + 6];
        *w = b[i + 7] << 8 | b[i + 8];
        break;
    }
    *turn = exif ? exif[8] : 1;
    free(b);
    return 1;
}
static void two_jpegs(int w, int h) {
    char jpeg[3][200];
    int jw = 0, jh = 0, turn = 0;
    CHECK(list_jpegs(jpeg) == 2, "%d JPEGs, not two", list_jpegs(jpeg));
    for (int i = 0; i < 2; ++i) {
        CHECK(jpeg_shape(jpeg[i], &jw, &jh, &turn), "%s is no whole JPEG", jpeg[i]);
        CHECK(jw == w && jh == h, "%s is %d x %d, not %d x %d", jpeg[i], jw, jh, w, h);
        CHECK(turn == (i ? 6 : 1), "%s: which way is up: %d", jpeg[i], turn);
    }
}

/* Settings > Print size, then a landscape and a portrait picture developed at it, developed again and stopped in the
 * middle of the bigger print, and developed after all */
static int bigger_prints(int look) {
    static const char *const first[] = { [LOOK_TOUCHABLE] = HOME, [LOOK_DIAL] = DIAL, [LOOK_CLASSIC] = "Load film", [LOOK_LITE] = HOME };
    int large = look == LOOK_CLASSIC || look == LOOK_LITE, w = 0, h = 0;
    char time[20];
    CHECK(sscanf(large ? MF_PRINT_L : MF_PRINT_M, "%d " T_TIMES " %d", &w, &h) == 2, "the size");
    snprintf(time, sizeof(time), "about %d min", ((large ? MF_MS_L : MF_MS_M) * 2 / 1000 + 30) / 60);
    char jpeg[3][200];
    size_t n = 0;
    old_roll(1, 101, 2, 3, 0, 0);
    if (look == LOOK_DIAL) sim_set_mode(0, 0, 0);       /* one of them is developed while Canon plays pictures */
    open_look(look, first[look]);
    usleep(700000);
    if (look == LOOK_DIAL) { for (int i = 0; i < 3; ++i) press(RIGHT); usleep(700000); turn(101); turn(101); }
    else { press(RING); usleep(700000); press(DOWN); press(DOWN); }
    usleep(700000);
    CHECK(heard("Print size") && fos_port_get(FS_SIZE) == FOS_SIZE_S, "the size of the prints is not in the settings, or not small");
    if (look == LOOK_LITE) { press(SET); usleep(500000); press(DOWN); press(DOWN); shot("size-pick"); press(SET); }
    else if (look == LOOK_DIAL) press(DOWN);
    else if (look == LOOK_CLASSIC) { press(RIGHT); press(RIGHT); }
    else press(SET);
    usleep(1700000);
    shot("size-settings");
    CHECK(saved_setting(FS_SIZE) == (large ? FOS_SIZE_L : FOS_SIZE_M), "not kept: %d", saved_setting(FS_SIZE));

    /* the darkroom says how long it takes at that size */
    leave();
    check_screen_gone("the settings");
    hush();
    press_ours(WIFI);
    CHECK(wait_for(first[look], 4000), "Wi-Fi");
    usleep(700000);
    hush();
    if (look == LOOK_DIAL) press(RIGHT);
    else { press(DOWN); press(SET); }
    usleep(1500000);
    if (look == LOOK_TOUCHABLE || look == LOOK_CLASSIC) { press(look == LOOK_CLASSIC ? RING : SET); usleep(700000); }
    shot("size-ask");
    if (look == LOOK_TOUCHABLE) CHECK(heard("Print size: Medium"), "the size is not in the question");
    CHECK(heard(time), "the time of two frames: %s", time);
    press(SET);
    CHECK(developed(0), "not developed");
    usleep(1500000);
    shot("size-developed");
    if (look == LOOK_CLASSIC || look == LOOK_TOUCHABLE) tray_has_a_print();
    memory("bigger prints");
    CHECK(file_has("MFILM/MFILM.LOG", look == LOOK_DIAL ? "camera at developing: playing pictures, battery" :
                   "camera at developing: ready to shoot, battery"), "the log does not say what the camera was at");
    CHECK(prints_of(1) == 2, "%d prints, not 2", prints_of(1));
    two_jpegs(w, h);
    CHECK(file_has("MFILM/MFILM.LOG", "put right"), "the lens is not put right");
    CHECK(!file_has("MFILM/MFILM.LOG", "no memory"), "no memory for it");

    /* again, and stopped once the file of the first is begun */
    list_jpegs(jpeg);
    int before = developed_times();
    press(MENU);
    usleep(1500000);
    hush();
    card_ms = 10;
    if (look == LOOK_DIAL) { press(SET); usleep(400000); CHECK(heard("Press again"), "no question"); press(SET); }
    else if (look == LOOK_LITE) { press(RING); usleep(400000); CHECK(heard("Press again"), "no question"); press(RING); }
    else { press(RIGHT); usleep(700000); CHECK(heard("again?"), "no question"); shot("size-again"); press(SET); }
    for (int i = 0; i < 2000 && file_has(jpeg[0], NULL); ++i) usleep(5000);
    for (int i = 0; i < 6000 && !file_has(jpeg[0], NULL); ++i) usleep(5000);
    press(MENU);
    shot("size-stop");
    press(SET);
    usleep(1500000);
    card_ms = 0;
    CHECK(developed_times() == before + 1, "not stopped");
    char *b = file_text(jpeg[0], &n);
    CHECK(b && !n, "%d bytes of a print that was stopped", (int)n);
    free(b);
    shot("size-stopped");
    memory("stopped");
    if (look == LOOK_TOUCHABLE || look == LOOK_CLASSIC) { press(look == LOOK_CLASSIC ? RING : SET); usleep(700000); }
    press(SET);
    CHECK(developed(before + 1), "not developed after all");
    usleep(1500000);
    CHECK(prints_of(1) == 2, "%d prints, not 2", prints_of(1));
    two_jpegs(w, h);
    press(SET);
    usleep(1800000);
    if (look == LOOK_CLASSIC || look == LOOK_TOUCHABLE) { press(SET); usleep(1300000); }
    if (look != LOOK_DIAL) press(RIGHT);
    usleep(1300000);
    if (look == LOOK_CLASSIC) { turn(101); usleep(500000); CHECK(heard("NO ZOOM ON THIS CAMERA"), "a zoom"); }
    shot("size-print");
    leave();
    check_screen_gone("at the end");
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
    exmem_asked = exmem_size;
    if (getenv("SIM_EXMEM")) exmem_size = atoi(getenv("SIM_EXMEM")) * 1024;
    if (getenv("SIM_CANON")) canon_size = atoi(getenv("SIM_CANON")) * 1024;
    if (argc > 5 && !strcmp(argv[5], "short")) return short_memory();
    on_pc = getenv("SIM_HEAP") && !strcmp(getenv("SIM_HEAP"), "pc");
    if (argc > 5 && !strcmp(argv[5], "oom")) return too_little_to_develop();
    if (argc > 5 && !strcmp(argv[5], "touch")) return touch_dial();
    if (argc > 5 && !strcmp(argv[5], "touch2")) return touch_buttons();
    if (argc > 5 && !strcmp(argv[5], "other")) return other_firmware();
    if (argc > 6 && !strcmp(argv[5], "keys")) return keys_from(argv[6]);
    if (argc > 5 && !strcmp(argv[5], "dial")) return dial_look();
    if (argc > 5 && !strcmp(argv[5], "lite")) return lite_look();
    if (argc > 5 && !strcmp(argv[5], "lite2")) return touch_lite();
    if (argc > 5 && !strcmp(argv[5], "classic")) return classic_look();
    if (argc > 5 && !strcmp(argv[5], "looks")) return all_looks();
    if (argc > 5 && !strcmp(argv[5], "gone-touchable")) return gone_files(LOOK_TOUCHABLE);
    if (argc > 5 && !strcmp(argv[5], "gone-classic")) return gone_files(LOOK_CLASSIC);
    if (argc > 5 && !strcmp(argv[5], "gone-dial")) return gone_files(LOOK_DIAL);
    if (argc > 5 && !strcmp(argv[5], "gone-lite")) return gone_files(LOOK_LITE);
    if (argc > 5 && !strcmp(argv[5], "size-touchable")) return bigger_prints(LOOK_TOUCHABLE);
    if (argc > 5 && !strcmp(argv[5], "size-classic")) return bigger_prints(LOOK_CLASSIC);
    if (argc > 5 && !strcmp(argv[5], "size-dial")) return bigger_prints(LOOK_DIAL);
    if (argc > 5 && !strcmp(argv[5], "size-lite")) return bigger_prints(LOOK_LITE);
    if (argc > 5 && !strcmp(argv[5], "many")) return many_rolls();
    if (argc > 5 && !strcmp(argv[5], "days")) return two_days();
    if (argc > 5 && !strcmp(argv[5], "plain")) return plain_camera();
    if (argc > 5 && !strcmp(argv[5], "quick")) return quick_shelf();
    if (argc > 5) return !strcmp(argv[5], "sharp") ? sharp_after_shelf() : again();
    libc_parts();

    put_picture(100, FX);                        /* older than the first roll */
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
    canon_on();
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
    CHECK(wait_for(HOME, 6000), "home");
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
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "# shots after 762___01/IMG_0100." FX), "roll log");
    usleep(300000);
    CHECK(layer_used() > 4000, "no viewfinder");
    shot("finder");

    /* two frames, with the wind between them */
    shoot(101);
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "1  IMG_0101." FX), "frame 1 not logged");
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
    CHECK(file_has("MFILM/ROLLS/ROLL_001.TXT", "2  IMG_0103." FX), "frame 2 not logged");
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
    char jpeg[3][200];
    int jpegs = list_jpegs(jpeg);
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

    /* developed again: the question, and two prints as before */
    hush();
    press(RIGHT);
    usleep(700000);
    CHECK(heard("again?"), "developed again without a question");
    shot("again");
    press(SET);
    CHECK(developed(1), "not developed again");
    usleep(1500000);
    CHECK(prints_of(1) == 2, "%d prints after it was developed again", prints_of(1));
    press(MENU);
    usleep(900000);
    CHECK(list_jpegs(jpeg) == 2, "%d JPEGs after it was developed again", list_jpegs(jpeg));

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
    CHECK(file_has("DCIM/762___01/IMG_0101." FX, NULL), "a RAW file was touched");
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
    CHECK(file_has("MFILM/ROLLS/ROLL_002.TXT", "# shots after 762___01/IMG_0103." FX), "roll 2 log");
    shoot(104);
    folder = "763___02";                            /* a new month */
    shoot(105);
    usleep(800000);
    CHECK(file_has("MFILM/ROLLS/ROLL_002.TXT", "# in 763___02") && file_has("MFILM/ROLLS/ROLL_002.TXT", "2  IMG_0105." FX), "a picture in a new folder");
    press(WIFI);
    usleep(700000);
    press(RING);
    CHECK(wait_for("Date stamp", 3000), "settings");
    CHECK(ck_mf_sharp_layer, "the sharp screen is not on by itself, or not back after developing");
    CHECK(heard("Print size"), "the size of the prints");
    CHECK(!heard("Flash") && !heard("Manual lens") && !heard("Exposure simulation"), "a setting this camera has not");
    shot("settings");
    for (int i = 0; i < 3; ++i) press(DOWN);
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
