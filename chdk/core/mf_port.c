/* What the film OS (filmos.patch, chdk/core/README.md) asks of the camera, on CHDK: the fos_port_*
 * functions of fos.h. Files, memory, settings, clock and battery; the screen's are in mf_screen.c.
 *
 * Two of Canon's file functions are never called: rename() crashes the G7 X Mark II, and remove() goes
 * the same way inside its firmware. Nothing is renamed, and a file M-Film no longer wants is emptied:
 * every function here takes a file of 0 bytes for one that is not there. */

#include "platform.h"
#include "camera_info.h"
#include "battery.h"
#include "cache.h"
#include "cachebit.h"
#include "callfunc.h"
#include "dirent.h"
#include "exmem.h"
#include "modes.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "time.h"

#include "fos.h"
#include "fos_dev.h"
#include "fos_touch.h"
#include "mf_core.h"

#define CARD            "A/"
#define HOME            "A/MFILM"       /* the film OS's own folder is ML, as on Canon's EOS cameras: see real_path */
#define SAVE_AFTER_MS   1200            /* the last change to a setting, and it is written: not each step of a slider */
#define CANON_KEEPS     (500 * 1024)    /* of its own memory, however much the darkroom would like */

/* ---- time ---- */

int fos_port_ms() { return (int)get_tick_count(); }
int fos_port_dev_cap() { return 0; }

#if MF_TEST_LOG
static int tries_ok_at;                 /* what has been tried is taken to be all right then (mf_try), 0 = nothing is */
#endif
static int save_at;                     /* the settings have changed: they are written then, 0 = as they are */

/* A frame that is late already is not held back by a rest every time: the least msleep has is one of
 * the camera's 10 ms ticks. The tasks below ours still get one every 200 ms, and every time while a
 * roll develops. */
void fos_port_sleep(int ms) {
    static int rested;
    mf_screen_flush();
    int now = fos_port_ms();
    if (ms > 1 || mf_busy || now - rested >= 200) {
        msleep(ms > 0 ? ms : 1);
        rested = fos_port_ms();
    }
    mf_rolls_poll();                    /* Wi-Fi right after a picture: it is still being saved */
#if MF_TEST_LOG
    if (tries_ok_at && fos_port_ms() - tries_ok_at >= 0) mf_try_ok(NULL);
#endif
    /* The camera may be switched off from here, and nothing of M-Film runs then */
    if (save_at && !mf_busy && fos_port_ms() - save_at >= 0) mf_settings_save();
}

int fos_port_key() { return mf_next_key(); }
int fos_port_touch(struct fos_touch *t) { return mf_next_touch(t); }

void fos_port_clock(char *buf, int size) {
    static char text[8];
    static int last = -100000;
    int now = fos_port_ms();
    if (now - last > 1000) {
        struct tm *t = get_localtime();
        mf_snprintf(text, sizeof(text), "%02d:%02d", t->tm_hour, t->tm_min);
        last = now;
    }
    mf_snprintf(buf, size, "%s", text);
}

/* ---- memory ----
 *
 * Developing needs 2 MB in one piece. Of the 4 MB there are, much more than that is always free, but not in
 * one piece for long: one small thing that stays, such as a language's file, may come to lie in the middle.
 * So these 2 MB are taken before anything else and kept for good, as a heap of their own, the lab. While
 * nothing is developed, what the film OS keeps only to save time is in it (fos_port_spare).
 *
 * The sharp screen's 1.3 MB are taken next and kept, too, so that the darkroom is as sharp as the rest. That
 * asks for a fifth megabyte (chdk/core/chdk.patch, memmgmt.c). Should the camera give only four, the sharp
 * screen is in the lab, and off while a roll develops. The cameras with Canon's own screen of 8 bits a pixel
 * have none (mf_screen8.inc), and 3 or 4 MB in all. */

extern void *suba_init(void *heap, unsigned size, unsigned mincell, char *name);        /* core/suba.c */
extern void *suba_alloc(void *heap, unsigned size, unsigned zero);
extern int suba_free(void *heap, void *p);
extern void suba_getmeminfo(void *, int *, int *, int *, int *, int *, int *);

#define LAB_BYTES (FOS_PRINT_W * FOS_PRINT_H * 6 + 2048)        /* + the heap's own, and the sharp screen's alignment */
#define THE_REST (1500 * 1024)          /* what must be left for all that is in neither: it takes 1.1 MB at most */
static char *lab_mem;
static void *lab;
void *mf_sharp_home;
static int lab_used(void);

void mf_lab_init(void) {
#if !MF_BORROW
    cam_meminfo ex;
    lab_mem = malloc(LAB_BYTES);
    if (lab_mem) lab = suba_init(lab_mem, LAB_BYTES, 8, "mf_lab");
    if (!MF_PALETTE && GetExMemInfo(&ex) && ex.free_block_max_size >= MF_SHARP_BYTES + THE_REST) mf_sharp_home = malloc(MF_SHARP_BYTES);
#endif
}

#if MF_BORROW
/* The IXUS 185 (MF_BORROW). Nobody has ever kept a part of its EXMEM, and with 3 MB of the pool that CHDK takes on other
 * cameras M-Film's first run on one ended with the camera hung as it showed a picture. So nothing is taken at start:
 * M-Film lives in Canon's own memory, and only while it is open, and Canon does nothing, it borrows a block of a kind
 * that Canon wants for a firmware update or in one shooting mode, as CHDK's file_shelter does. In it are the lab and
 * EXTRA for the rest. It goes back when M-Film closes, unless something in it is still wanted. */
#define EXTRA_BYTES (1024 * 1024)
#define GUARD 256                       /* bytes at each end that nobody writes */
#ifndef CACHED                          /* the PC's tests have their own */
#define CACHED(p) ADR_TO_CACHED(p)
#endif
static char *block;
static int block_len, block_type;
static void *extra;                     /* a heap in it, before the lab */

static int block_hurt(void) {
    int n = 0;
    for (int i = 0; block && i < GUARD; ++i) n += (block[i] != 0x4D) + (block[block_len - 1 - i] != 0x4D);
    return n;
}

static int heap_used(void *heap) {
    int used = 0, peak, count, avail, largest, blocks;
    if (heap) suba_getmeminfo(heap, &used, &peak, &count, &avail, &largest, &blocks);
    return used;
}

/* The IXUS 185's names have spaces after them, all to one length ("EXMEM_FIRMUP         "): seen in its log, 2026-12-30 */
static int is_kind(const char *name, const char *kind) {
    int n = strlen(kind);
    if (!name || strncmp(name, kind, n) != 0) return 0;
    while (name[n] == ' ') ++n;
    return !name[n];
}

void mf_lab_borrow(void) {
    /* the last two: it has neither Wi-Fi nor GPS */
    static const char *const kinds[] = { "EXMEM_FIRMUP", "EXMEM_FAMODE", "EXMEM_WIFI", "EXMEM_GPS" };
    int len = 2 * GUARD + EXTRA_BYTES + LAB_BYTES;
    if (block || !mf_try("EXMEM")) return;
    for (unsigned k = 0; k < sizeof(kinds) / sizeof(kinds[0]) && !block; ++k)
        for (unsigned t = 0; t < exmem_type_count && !block; ++t) {
            exmem_alloc_info is = { 0, 0 };
            const char *name = get_exmem_type_name(t);
            if (!is_kind(name, kinds[k])) continue;
            get_exmem_type_status(t, &is);
            if (is.len) {               /* asked for twice, the camera stops */
                mf_log("memory: %s is taken, %d KB", name, is.len / 1024);
                continue;
            }
            char *p = exmem_alloc_uncached(t, len, &is);
            mf_log("memory: %s, %d KB asked for: %x", name, len / 1024, (unsigned)(unsigned long)p);
            if (!p) continue;
            dcache_clean_all();
            block = CACHED(p);
            block_len = len;
            block_type = (int)t;
        }
    if (!block) {
        mf_log("memory: no block to borrow, nothing can be developed");
        return;
    }
    memset(block, 0x4D, GUARD);
    memset(block + len - GUARD, 0x4D, GUARD);
    extra = suba_init(block + GUARD, EXTRA_BYTES, 8, "mf_extra");
    lab_mem = block + GUARD + EXTRA_BYTES;
    lab = suba_init(lab_mem, LAB_BYTES, 8, "mf_lab");
}

void mf_lab_return(void) {
    if (!block) return;
    while (ui_plain_free()) {}
    int hurt = block_hurt(), used = heap_used(extra) + lab_used();
    if (hurt) mf_log("memory: %d bytes of the borrowed block's ends were written over", hurt);
    if (used) {
        mf_log("memory: %d KB of the borrowed block are still wanted, it stays", (used + 1023) / 1024);
        return;
    }
    extra = lab = NULL;
    block = lab_mem = NULL;
    dcache_clean_all();                 /* nothing of ours is written into it once it is Canon's again */
    exmem_free_uncached(block_type);
}

/* Memory that is wanted from the start on and for good: Canon's, if that leaves it enough, else the borrowed block's,
 * which then never goes back */
static void *get(int size);
void *mf_start_alloc(int size) {
    void *p = get(size);
    if (p) return p;
    mf_mem_log("at start is little");
    mf_lab_borrow();
    return extra ? suba_alloc(extra, size, 0) : NULL;
}
#endif

/* core/memmgmt.c (chdk.patch): how many words of the pattern at the ends of the memory it took are gone. That memory
 * is what the camera says is free, but on most of these cameras nobody has asked for so much of it before. */
extern int mf_exmem_hurt(void);

int mf_mem_hurt(void) {
    static int hurt;
    if (hurt) return 1;
    hurt = mf_exmem_hurt();
#if MF_BORROW
    hurt += block_hurt();
#endif
    if (hurt) mf_log("memory: the camera wrote %d words into M-Film's. M-Film stops until the camera is switched on again.", hurt);
    return hurt != 0;
}

/* core/memmgmt.c (chdk.patch): how many KB of that memory M-Film has, and how many it asked for */
extern int mf_exmem_kb(int *asked);

/* At start: whether the camera gave too little to develop with, a megabyte less than asked for or more (CHDK #10).
 * The lab is 2 MB of it, and the rest of the film OS needs about one more: with 2 MB in all nothing is developed,
 * and on the S110 not even the shelf opens. Said in the log whenever it is less than asked for. The G12 and the S95
 * have CHDK itself in it, which is not tried a megabyte smaller: they have all they ask for. */
int mf_mem_short(void) {
    int asked, given = mf_exmem_kb(&asked), least = LAB_BYTES / 1024 + 1024;
    if (given >= asked) return 0;
    if (given >= least) {
        mf_log("memory: the camera gave M-Film %d KB of the %d it asks for", given, asked);
        return 0;
    }
    mf_log("memory: the camera gave M-Film %d KB of the %d it asks for, too little to develop (%d at least). Switch the camera "
           "off and on to try again.", given, asked, least);
    return 1;
}

static int lab_used(void) {
    int used = 0, peak, count, avail, largest, blocks;
    if (lab) suba_getmeminfo(lab, &used, &peak, &count, &avail, &largest, &blocks);
    return used;
}

void mf_mem_log(const char *when) {
    cam_meminfo canon, all;
    GetMemInfo(&canon);
    GetCombinedMemInfo(&all);
    mf_log("memory %s: %d KB free of M-Film's and Canon's, largest %d; Canon's alone %d KB; the lab's %d KB: %d in use; %s", when,
           all.free_size / 1024, all.free_block_max_size / 1024, canon.free_size / 1024, lab ? LAB_BYTES / 1024 : 0, lab_used() / 1024,
           mf_sharp_home ? "the sharp screen's own" : "none for the sharp screen alone");
}

/* malloc looks in ARAM, then EXMEM, then Canon's own memory, of which a big piece is not even tried. */
static void *get(int size) {
    cam_meminfo canon, ex;
    GetMemInfo(&canon);
    int before = canon.free_size;
    void *p = before - size >= CANON_KEEPS || (GetExMemInfo(&ex) && ex.free_block_max_size >= size + 32) ? malloc(size) : NULL;
    if (p) {
        GetMemInfo(&canon);             /* one that is not from there may be had where Canon has little itself */
        if (canon.free_size >= CANON_KEEPS || before - canon.free_size < size) return p;
        free(p);
    }
    return NULL;
}

void *fos_port_alloc(int size) {
#if MF_BORROW
    void *b = extra && size < 16 * 1024 ? get(size) : NULL;     /* the small ones may be for good: not in what goes back */
    if (!b && extra) b = suba_alloc(extra, size, 0);
    if (b) return b;
#endif
    void *p = get(size);
    if (!p && ui_plain_free()) p = get(size);
    if (p) return p;
    /* what only saves time is asked for again with every picture drawn: said once. The last few sizes, as
     * the RAW's buffer is asked for at several (fos_dev.c, read_buf) */
    static int no[4], at[4], next;
    int now = (int)get_tick_count();
    for (int i = 0; i < 4; ++i)
        if (size == no[i] && now - at[i] < 30000) return NULL;
    no[next] = size; at[next] = now;
    next = (next + 1) & 3;
    mf_log("memory: no %d KB", size / 1024);
    mf_mem_log("then");
    return NULL;
}

void *fos_port_spare(int size) {
    void *p = lab ? suba_alloc(lab, size, 0) : NULL;
    return p ? p : fos_port_alloc(size);
}

void fos_port_free(void *p) {
    if (!p) return;
    if (lab && (char *)p >= lab_mem && (char *)p < lab_mem + LAB_BYTES) suba_free(lab, p);
#if MF_BORROW
    else if (extra && (char *)p >= block && (char *)p < lab_mem) suba_free(extra, p);
#endif
    else free(p);
}
void *fos_port_keep(int size) {
#if MF_BORROW
    void *p = get(size);                /* not in what goes back */
    if (p) return p;
#endif
    return fos_port_alloc(size);
}
void fos_port_unkeep(void *p) { fos_port_free(p); }

/* ---- files ---- */

const char *fos_port_card() { return CARD; }

/* "A/ML/PRINTS/..." is "A/MFILM/PRINTS/..." on this card: ML is Magic Lantern's */
static const char *real_path(const char *path, char *buf, int size) {
    if (strncmp(path, CARD "ML/", 5) != 0) return path;
    mf_snprintf(buf, size, HOME "/%s", path + 5);
    return buf;
}
#define REAL(p) char real_[96]; p = real_path(p, real_, sizeof(real_))

/* reading is stdio's, as CHDK reads its own files; writing is open / write / close through memory the
 * processor does not cache, as CHDK writes them (core/conf.c) */
#define WRITE_BUF (16 * 1024)
struct file { FILE *in; int out; char *buf; int n, ok; };

static int file_size(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0 || (st.st_attrib & DOS_ATTR_DIRECTORY)) return -1;
    return (int)st.st_size;
}

void *fos_port_open(const char *path, int write) {
    if (!path || !*path) return NULL;
    REAL(path);
    if (!write && file_size(path) <= 0) return NULL;
    struct file *f = malloc(sizeof(*f));
    if (!f) return NULL;
    memset(f, 0, sizeof(*f));
    f->out = -1;
    f->ok = 1;
    if (write) {
        f->buf = umalloc(WRITE_BUF);
        f->out = f->buf ? open(path, O_WRONLY | O_CREAT | O_TRUNC, 0777) : -1;
        if (f->out >= 0) return f;
        mf_log("files: cannot write %s", path);
        if (f->buf) ufree(f->buf);
    } else if ((f->in = fopen(path, "rb"))) {
        return f;
    }
    free(f);
    return NULL;
}

int fos_port_read(void *h, void *buf, int size) {
    struct file *f = h;
    return f && f->in && size > 0 ? (int)fread(buf, 1, size, f->in) : 0;
}

static void write_out(struct file *f) {
    if (f->n && f->ok && write(f->out, f->buf, f->n) != f->n) {
        f->ok = 0;
        mf_log("files: a write failed: card full?");
    }
    f->n = 0;
}

int fos_port_write(void *h, const void *buf, int size) {
    struct file *f = h;
    if (!f || f->out < 0) return 0;
    const char *p = buf;
    for (int left = size; left > 0 && f->ok;) {
        int n = left < WRITE_BUF - f->n ? left : WRITE_BUF - f->n;
        memcpy(f->buf + f->n, p, n);
        f->n += n;
        p += n;
        left -= n;
        if (f->n == WRITE_BUF) write_out(f);
    }
    return f->ok ? size : 0;
}

int fos_port_seek(void *h, int offset) {
    struct file *f = h;
    return f && f->in && fseek(f->in, offset, SEEK_SET) == 0 ? 0 : -1;
}

int fos_port_close(void *h) {
    struct file *f = h;
    if (!f) return 0;
    if (f->in) fclose(f->in);
    if (f->out >= 0) {
        write_out(f);
        if (close(f->out) < 0) f->ok = 0;
        ufree(f->buf);
    }
    int ok = f->ok;
    free(f);
    return ok;
}

static const char *listed_dir;
static const char *listed_name;

/* the size is looked up only if it is asked for: a folder of pictures has hundreds */
int fos_port_listed_size() {
    char path[128];
    if (!listed_dir) return 0;
    mf_snprintf(path, sizeof(path), "%s/%s", listed_dir, listed_name);
    int size = file_size(path);
    return size > 0 ? size : 0;
}

/* what is a folder: the names of DCIM's folders and of ours have no dot, every file's has one */
int fos_port_list(const char *dir, int (*fn)(void *ctx, const char *name, int is_dir), void *ctx) {
    REAL(dir);
    DIR *d = opendir(dir);
    if (!d) return -1;
    int n = 0, in_dcim = strncmp(dir, CARD "DCIM", 6) == 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || (unsigned char)e->d_name[0] == 0xE5) continue;
        int is_dir = strchr(e->d_name, '.') == NULL;
        if (!is_dir && !in_dcim) {      /* one of ours, emptied */
            listed_dir = dir;
            listed_name = e->d_name;
            int size = fos_port_listed_size();
            listed_dir = NULL;
            if (!size) continue;
        }
        ++n;
        listed_dir = is_dir ? NULL : dir;
        listed_name = e->d_name;
        int more = fn(ctx, e->d_name, is_dir);
        listed_dir = NULL;
        if (!more) break;
    }
    closedir(d);
    return n;
}

int fos_port_size(const char *path) {
    if (!path || !*path) return -1;
    REAL(path);
    int size = file_size(path);
    return size > 0 ? size : -1;
}

static int is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && (st.st_attrib & DOS_ATTR_DIRECTORY);
}

int fos_port_mkdir(const char *path) {
    if (!path || !*path) return -1;
    REAL(path);
    if (strncmp(path, HOME, sizeof(HOME) - 1) != 0) return -1;         /* never in DCIM */
    if (is_dir(path)) return 0;
    mkdir(path);
    return is_dir(path) ? 0 : -1;
}

int fos_port_remove(const char *path) {
    REAL(path);
    if (strncmp(path, HOME "/", sizeof(HOME)) != 0) return -1;         /* Canon's own files are Canon's */
    if (is_dir(path)) return 0;         /* never called on one that shows anything: as good as gone */
    int size = file_size(path);
    if (size <= 0) return 0;
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd >= 0) close(fd);
    return file_size(path) > 0 ? -1 : 0;
}

void *mf_read_whole(const char *path, int *size) {
    int n = file_size(path);
    FILE *f = n > 0 ? fopen(path, "rb") : NULL;
    void *p = f ? malloc(n) : NULL;
    if (p && fread(p, 1, n, f) != n) {
        free(p);
        p = NULL;
    }
    if (f) fclose(f);
    *size = p ? n : 0;
    return p;
}

void mf_card_init(void) {
    static const char *const dirs[] = { HOME, HOME "/ROLLS", HOME "/PRINTS", HOME "/DARKROOM" };
    for (unsigned i = 0; i < sizeof(dirs) / sizeof(dirs[0]); ++i)
        if (!is_dir(dirs[i])) mkdir(dirs[i]);
}

#if MF_TEST_LOG
/* ---- a port that hardly anybody has run (MF_TEST_LOG) ----
 *
 * mf_try("NAME"), before the first use of something that is not known to work: a file A/MFILM/NAME.TRY says that this
 * build has begun it, and mf_try_ok(), some seconds later, that it came through. Where the file says begun when the
 * camera is switched on again, that is where it stopped, and it is left alone from then on: 0. */
#define TRIES 4
static struct { const char *name; int state; } tried[TRIES];        /* 1: begun; 2: came through; 3: it did not, the last time */

static void try_write(const char *name, const char *state) {
    char path[48], text[32];
    mf_snprintf(path, sizeof(path), HOME "/%s.TRY", name);
    int n = mf_snprintf(text, sizeof(text), "%s %s\n", MF_GIT_HASH, state), fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (fd < 0) return;
    write(fd, text, n);
    close(fd);
}

int mf_try(const char *name) {
    int i = 0;
    while (i < TRIES - 1 && tried[i].name && strcmp(tried[i].name, name) != 0) ++i;
    if (!tried[i].name) {
        char path[48], begun[32];
        int size, n = mf_snprintf(begun, sizeof(begun), "%s begun\n", MF_GIT_HASH);
        mf_snprintf(path, sizeof(path), HOME "/%s.TRY", name);
        char *was = mf_read_whole(path, &size);
        tried[i].name = name;
        tried[i].state = was && size == n && memcmp(was, begun, n) == 0 ? 3 : 1;
        if (was) free(was);
        mf_log("try: %s%s", name, tried[i].state == 3 ? " did not come through the last time" : "");
        if (tried[i].state == 1) {
            try_write(name, "begun");
            tries_ok_at = (fos_port_ms() + 4000) | 1;
        }
    }
    return tried[i].state != 3;
}

/* the camera has been switched on: 0 where it stopped soon after that the last time */
int mf_try_start(void) {
    if (mf_try("START")) return 1;
    try_write("START", "begun");        /* that is tried every time */
    tried[0].state = 1;
    return 0;
}

/* name NULL: all of them but the start, which has its own time (mf_core.c) */
void mf_try_ok(const char *name) {
    if (!name) tries_ok_at = 0;
    for (int i = 0; i < TRIES && tried[i].name; ++i)
        if (tried[i].state == 1 && (name ? strcmp(name, tried[i].name) == 0 : i > 0)) {    /* 0 is the start */
            tried[i].state = 2;
            try_write(tried[i].name, "ok");
            mf_log("try: %s is all right", tried[i].name);
        }
}

/* What Canon's program noted down the last time it stopped, as CHDK's menu and romlog.lua get it: A/ROMLOGnn.LOG */
void mf_save_romlog(int stopped) {
    static char path[20];
    extern unsigned _ExecuteEventProcedure(const char *name, ...);
    int i = 1;
    for (; i < 30; ++i) {
        struct stat st;
        mf_snprintf(path, sizeof(path), CARD "ROMLOG%02d.LOG", i);
        if (stat(path, &st) != 0) break;
    }
    if (i == 30 || (i > 1 && !stopped) || !mf_try("ROMLOG")) return;
    unsigned a[3] = { (unsigned)(unsigned long)"SystemEventInit", 0, 0 };
    unsigned r = call_func_ptr(_ExecuteEventProcedure, a, 1);
    if (r == (unsigned)-1) {
        a[0] = (unsigned)(unsigned long)"System.Create";
        r = call_func_ptr(_ExecuteEventProcedure, a, 1);
    }
    if (r != (unsigned)-1) {
        a[0] = (unsigned)(unsigned long)"GetLogToFile";
        a[1] = (unsigned)(unsigned long)path;
        a[2] = 1;                       /* 0: and switch the camera off */
        r = call_func_ptr(_ExecuteEventProcedure, a, 3);
    }
    mf_log("the camera's own log: %s, %d, %d bytes", path, (int)r, file_size(path));
    mf_try_ok("ROMLOG");
}

/* Which kinds of EXMEM the camera has, and which are in use */
void mf_exmem_log(void) {
    char line[260];
    int n = 0;
    for (unsigned t = 0; t < exmem_type_count; ++t) {
        exmem_alloc_info is = { 0, 0 };
        const char *name = get_exmem_type_name(t);
        get_exmem_type_status(t, &is);
        n += mf_snprintf(line + n, sizeof(line) - n, " %d %s", (int)t, name ? name : "-");
        if (is.len) n += mf_snprintf(line + n, sizeof(line) - n, " %x+%x", (unsigned)(unsigned long)is.addr, is.len);
        if (n > 200 || t + 1 == exmem_type_count) {
            mf_log("exmem:%s", line);
            n = 0;
        }
    }
}
#endif

/* ---- settings ---- */

int fos_port_kind(void) { return MF_KIND; }

int mf_last_roll;

static int set[FS_COUNT] = {
    [FS_HUD] = 1, [FS_LEDS] = 1, [FS_FOCUS] = 1, [FS_WIND] = 1,
    [FS_PLAYLOCK] = 1, [FS_BOOTANIM] = 1, [FS_DEBUG] = 1,
    [FS_HUD_BATT] = 1, [FS_FADE] = 1, [FS_SHARP] = 1,
};
static int changed;

/* Two files, written in turn: with the power gone in the middle of one, the other is still whole.
 * The numbers are by place (FS_), so a setting keeps its place for ever; new ones are added at the end
 * of the film OS's list. */
struct saved { uint32_t magic, count; int32_t seq, last_roll, v[40]; uint32_t sum; };
#define SAVED_MAGIC 0x3153464Du         /* "MFS1" */
typedef char saved_fits[FS_COUNT <= 40 ? 1 : -1];
static const char *const saved_path[2] = { HOME "/SET_A.BIN", HOME "/SET_B.BIN" };
static int saved_seq;

static uint32_t saved_sum(const struct saved *s) {
    const uint32_t *p = (const uint32_t *)(const void *)s;
    uint32_t sum = 0x4D46;
    for (unsigned i = 0; i < sizeof(*s) / 4 - 1; ++i) sum = (sum << 5 | sum >> 27) ^ p[i];
    return sum;
}

void mf_settings_load(void) {
    for (int i = 0; i < 2; ++i) {
        int size;
        struct saved *s = mf_read_whole(saved_path[i], &size);
        if (s && size == (int)sizeof(*s) && s->magic == SAVED_MAGIC && s->count <= 40 && s->sum == saved_sum(s) && s->seq > saved_seq) {
            saved_seq = s->seq;
            mf_last_roll = s->last_roll;
            for (unsigned k = 0; k < s->count && k < FS_COUNT; ++k) set[k] = s->v[k];
        }
        if (s) free(s);
    }
    mf_log_on = set[FS_DEBUG];
}

void mf_settings_save(void) {
    static int roll_saved = -1;
    save_at = 0;
    if (roll_saved < 0) roll_saved = saved_seq ? mf_last_roll : 0;
    if (!changed && roll_saved == mf_last_roll) return;
    struct saved s;
    memset(&s, 0, sizeof(s));
    s.magic = SAVED_MAGIC;
    s.count = FS_COUNT;
    s.seq = saved_seq + 1;
    s.last_roll = mf_last_roll;
    for (int i = 0; i < FS_COUNT; ++i) s.v[i] = set[i];
    s.sum = saved_sum(&s);
    void *f = fos_port_open(saved_path[s.seq & 1], 1);
    int ok = f && fos_port_write(f, &s, sizeof(s)) == (int)sizeof(s);
    if (!fos_port_close(f) || !ok) return;
    saved_seq = s.seq;
    roll_saved = mf_last_roll;
    changed = 0;
}

int mf_fstop(int av96) {
    int i = 1 + (av96 + 16) / 32;       /* thirds of a stop from f/1, which is the second of them */
    return i < 1 ? 1 : i >= fos_nfstops ? fos_nfstops - 1 : i;
}

int fos_port_get(int s) {
    switch (s) {
        /* what this camera has not, or Canon's own menu does: not shown */
        case FS_LENS_WIDE: case FS_SCR_STD: case FS_SCR_FLIP: case FS_EXPSIM: case FS_CANON_OFF: case FS_FLASH:
        case FS_CAM_LANG:
#if !MF_PLAY_CLOSED
        case FS_PLAYLOCK:
#endif
#if MF_PALETTE
        case FS_SHARP:
#endif
#if MF_FRAME_JPEG
        case FS_SIZE:           /* a JPEG gives the small print only (fos_jsrc.inc) */
#endif
            return -1;
        case FS_CAF: return 0;
#if !MF_PALETTE
        case FS_SHARP: return mf_screen_is_sharp();
#endif
        case FS_FSTOP: return mf_fstop(mf_av96());
    }
    return s >= 0 && s < FS_COUNT ? set[s] : 0;
}

/* the lab emptied for it: canisters, backgrounds, the screen a fade starts from. They are drawn again. */
static int sharp_on(void) {
    if (mf_sharp_home) return mf_screen_sharp(1);
    ui_cans_free();
    ui_spare_free();
    int on = mf_screen_sharp(1);
    ui_snap_again();
    return on;
}

void fos_port_set(int s, int value) {
    if (s == FS_SHARP) {
        value = value ? sharp_on() : mf_screen_sharp(0);
    }
    if (s < 0 || s >= FS_COUNT || set[s] == value) return;
    set[s] = value;
    changed = 1;
    save_at = (fos_port_ms() + SAVE_AFTER_MS) | 1;
    if (s == FS_DEBUG) mf_log_on = value;
    if (s == FS_SCR_SAT || s == FS_SCR_WARM || s == FS_SCR_BRIGHT) fos_port_palette();
}

void mf_sharp_restore(void) {
    if (set[FS_SHARP] == 1) mf_screen_sharp(1);
}

/* ---- the camera ---- */

void fos_port_roll(struct fos_roll *r) { mf_rolls_get(r); }

int fos_port_abort() { return mf_must_leave(); }

/* When a roll starts to develop: what the camera is at meanwhile (ready to shoot, it goes on with its live picture and
 * histogram), and the battery's voltage, for its icon (CHDK #16). get_vbatt_min and _max: what CHDK calls empty and full */
static void camera_log(void) {
    mode_get();
    mf_log("camera at developing: %s, battery %d mV (%d empty, %d full)", camera_info.state.mode_rec ? "ready to shoot" : "playing pictures",
           (int)stat_get_vbatt(), (int)get_vbatt_min(), (int)get_vbatt_max());
}

void fos_port_action(int action, int a, int b) {
    switch (action) {
        case FA_LOAD:
            if (mf_roll.loaded) mf_rolls_rewind();
            mf_rolls_load(a, fos_exposure_choices[b < 0 || b >= FOS_NEXP ? 0 : b]);
            if (set[FS_ISO_LOCK]) mf_after_apply();
            break;
        case FA_REWIND: mf_rolls_rewind(); break;
        case FA_REAPPLY: if (mf_roll.loaded) mf_after_apply(); break;
        case FA_CANON_MENU: mf_after_canon_menu(); break;
        case FA_DIM: mf_screen_dim(a); break;
        case FA_BUSY: {
            static int was_sharp;
            mf_busy = a;
            /* without memory of its own, the sharp screen's is the darkroom's while it works */
            if (mf_sharp_home) {
                was_sharp = 0;
            } else if (a) {
                was_sharp = mf_screen_is_sharp();
                mf_screen_sharp(0);
            } else if (was_sharp) {
                was_sharp = 0;
                sharp_on();
            }
            mf_mem_log(a ? "at developing" : "after developing");
            if (a) camera_log();
            break;
        }
    }
}

int fos_port_lens_manual() { return 0; }
const char *fos_port_lens_name() { return MF_LENS; }
const char *fos_port_version() { return MF_VERSION_CORE; }
const char *fos_port_model() { return MF_MODEL; }

/* CHDK reads the battery's voltage: too coarse for a number */
int fos_port_battery(int *exact) {
    if (exact) *exact = 0;
    int pct = (int)get_batt_perc();
    return pct < 10 ? 5 : pct < 35 ? 30 : 100;
}

/* with the names the files have here */
void fos_port_log(const char *msg) {
    char s[256];
    int n = 0;
    for (const char *p = msg; *p && n < (int)sizeof(s) - 8; ++p) {
        if (!strncmp(p, "ML/", 3) && (p == msg || p[-1] == '/' || p[-1] == ' ')) {
            memcpy(s + n, "MFILM", 5);
            n += 5;
            ++p;                        /* on the L, and past it */
        } else s[n++] = *p;
    }
    s[n] = 0;
    mf_log("%s", s);
}

/* summed while the film OS runs, said when it closes: a card write would stall an animation */
static struct fos_stat total;

void fos_port_stat(const struct fos_stat *s) {
    total.frames += s->frames;
    total.draw_ms += s->draw_ms;
    total.present_ms += s->present_ms;
    total.rest_ms += s->rest_ms;
    total.paint_ms += s->paint_ms;
    total.labels += s->labels;
    total.labels_ms += s->labels_ms;
    total.coarse += s->coarse;
    if (s->worst_ms > total.worst_ms) total.worst_ms = s->worst_ms;
    if (s->open_ms) total.open_ms = s->open_ms;
}

void mf_stat_log(void) {
    int n = total.frames, ms = total.draw_ms + total.paint_ms + total.present_ms + total.rest_ms;
    if (n)
        mf_log("film os: %d frames, %d a second; each %d ms drawing + %d labels + %d present + %d rest, worst %d, first %d ms, quality %d, %d coarse",
               n, ms ? n * 1000 / ms : 0, total.draw_ms / n, total.paint_ms / n, total.present_ms / n, total.rest_ms / n, total.worst_ms,
               total.open_ms, fos_can_quality, total.coarse);
    if (total.labels) mf_log("film os: %d labels painted in %d ms", total.labels, total.labels_ms);
    memset(&total, 0, sizeof(total));
    mf_screen_log();
}
