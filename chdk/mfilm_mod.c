/* M-Film CHDK module glue: a CHDK 1.7.0 tool module (MTYPE_TOOL). The same source builds three
 * MFILM.FLT files, one per CHDK processor family (chdk/build_flt.sh): DIGIC 4 / 5 (G12, S95, G15,
 * S110, G1 X, SX50 HS), DIGIC 6 (G7 X, G5 X, G16) and DIGIC 7 (G7 X Mark II). Colours are CHDK's
 * own colour slots and the frame is drawn in CHDK's 360 x 240 screen space, so the palette screens
 * of DIGIC 4 / 5 and the RGBA screens of DIGIC 6 / 7 take the same code.
 *
 * The portable core (src/) knows nothing about CHDK. This file connects it to the camera:
 *   - gui_handler: keys -> mf_menu_key, redraw -> mf_menu_render_frame drawn with draw_string
 *   - host actions: roll logs on the card, Darkroom lists, RAM / card / battery checks for S6
 *   - the S develop runs in its own DryOS task so the GUI task keeps drawing the progress
 * Only functions in CHDK's module export list are called (modules/module_exportlist.c).
 * Not yet run on a camera: see docs/chdk-module.md for what still needs checking there. */

#include "camera_info.h"
#include "keyboard.h"
#include "gui.h"
#include "gui_draw.h"
#include "gui_batt.h"
#include "meminfo.h"
#include "sd_card.h"
#include "task.h"
#include "clock.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "time.h"
#include "dirent.h"
#include "exmem.h"
#include "cache.h"
#include "cachebit.h"
#include "file_counter.h"
#include "module_def.h"
#include "simple_module.h"

#include "mfilm_dev_s.h"
#include "mfilm_fmt.h"
#include "mfilm_mem.h"
#include "mfilm_menu.h"
#include "mfilm_roll.h"

#define MF_DIR          "A/MFILM"
#define MF_LUT_DIR      "A/MFILM/LUT"
#define MF_PRINT_DIR    "A/MFILM/PRINTS"
#define MF_LOG_PATH     "A/MFILM/MFILM.LOG"
#define MF_DCIM         "A/DCIM"
/* Roll logs live next to the pictures in A/DCIM/<folder>, where Darkrooms reads them, except in a
 * build with MF_ROLLS_IN_MFILM (chdk/build_flt.sh sets it for d7, the G7 X Mark II): CHDK's port
 * notes for that camera (platform/g7x2/notes.txt) say creating or deleting non-Canon files in the
 * DCIM image folders may crash it, so there every roll log goes to one folder outside DCIM. */
#if defined(MF_ROLLS_IN_MFILM)
#define MF_ROLL_DIR     "A/MFILM/ROLLS"
#endif
#define DEV_TASK_PRIO   0x1A        /* as CHDK's own module tasks (dng.c, scrdump.c); 0x19 is SpyTask */
#define DEV_TASK_STACK  0x2000

static mf_menu_state_t g_st;
static mf_frame_t g_fr;
static int g_running;

/* ---- Develop task ----
 * w_busy: set by the GUI task when it starts the task, cleared when it has taken the result.
 * w_task_live: set before CreateTask, cleared by the task itself as its very last step before
 * ExitTask(); the module is never unloaded while it is set (_module_can_unload).
 * The task writes w_done, w_step, w_pct, w_saving, w_res; the GUI task reads them. */
static volatile int w_busy, w_task_live, w_done, w_cancel, w_step, w_pct, w_saving;
static mf_dev_request_t w_req;
static mf_dev_result_t w_res;
static char w_cr2[64], w_out[64], w_lut[40];
/* The finished JPEG waits here for its one write (open / write / close of the .JPG): no .TMP and
 * no rename(). Canon's rename crashes on the G7 X Mark II (seen 2026-12-23) and the G15's first
 * develop ended with E-SAVE while saving (issue #5), so every camera with the heap to spare takes
 * this way; the others (S95: too little heap) still write a .TMP and rename it. */
static uint8_t *w_jpg;
/* Canon system heap free bytes when the develop starts and the lowest seen while it runs (sampled
 * by the GUI task), for the MEM line in MFILM.LOG */
static size_t w_sys_start, w_sys_min;

/* ---- Borrowed EXMEM ----
 * A camera whose Canon system heap is too small for Mode B / C (the S95 has 378 KB free before
 * the module is loaded, under the 400 KB floor alone) borrows one block of MF_RAM_BORROW_BYTES
 * from Canon's EXMEM pool for the length of a develop, the way CHDK's own file_shelter module
 * does: an EXMEM type only used for a firmware update or by one shooting mode, taken only when
 * nobody holds it. The block comes uncached; the develop uses its cached view (much faster) and
 * the data cache is cleaned before the block goes back to Canon (CHDK include/exmem.h). */
static void log_line(const char *what, const char *file, int a, int b);

static const char *const BORROW_TYPES[] = { "EXMEM_FIRMUP", "EXMEM_FAMODE", 0 };
static int w_borrow_type = -1;          /* EXMEM type held by the develop, -1: none */
static void *w_borrow_base;             /* uncached address exmem_alloc_uncached returned */
static unsigned w_borrow_len;

/* A borrowable EXMEM type nobody holds now, or -1 */
static int borrow_free_type(void) {
    for (int i = 0; BORROW_TYPES[i]; ++i) {
        size_t n = strlen(BORROW_TYPES[i]);
        for (unsigned t = 0; t < exmem_type_count; ++t) {
            const char *name = get_exmem_type_name(t);
            if (!name || strncmp(name, BORROW_TYPES[i], n) != 0) continue;
            exmem_alloc_info ai;
            memset(&ai, 0, sizeof(ai));
            get_exmem_type_status(t, &ai);
            if (ai.len == 0) return (int)t;
            break;
        }
    }
    return -1;
}

static void borrow_give_back(void) {
    if (w_borrow_type < 0) return;
    dcache_clean_all();                 /* the develop wrote through the cached view */
    exmem_free_uncached((unsigned)w_borrow_type);
    w_borrow_type = -1;
    w_borrow_base = 0;
    w_borrow_len = 0;
}

/* Borrow MF_RAM_BORROW_BYTES. Returns the cached view, or NULL (nothing is held then). */
static void *borrow_take(void) {
    int t = borrow_free_type();
    if (t < 0) return NULL;
    exmem_alloc_info ai;
    memset(&ai, 0, sizeof(ai));
    void *p = exmem_alloc_uncached((unsigned)t, MF_RAM_BORROW_BYTES, &ai);
    get_exmem_type_status((unsigned)t, &ai);
    if (!p && ai.len == 0) return NULL;
    w_borrow_type = t;
    w_borrow_base = p ? p : ai.addr;
    w_borrow_len = ai.len;
    if (!w_borrow_base || w_borrow_len < MF_RAM_BORROW_BYTES) {
        log_line("E-MEM", get_exmem_type_name((unsigned)t), (int)(w_borrow_len / 1024u), 0);
        borrow_give_back();
        return NULL;
    }
    dcache_clean_all();                 /* no dirty line of an older user is written over it later */
    return ADR_TO_CACHED(w_borrow_base);
}

/* -------------------------------------------------------------------------
 * Small helpers
 * ------------------------------------------------------------------------- */

static int path_exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static void ensure_dir(const char *path) {
    if (!path_exists(path)) mkdir(path);
}

static void tm_text(char *buf, size_t cap, const struct tm *t) {
    if (!t) {
        mf_snprintf(buf, cap, "0000-00-00 00:00:00");
        return;
    }
    mf_snprintf(buf, cap, "%04d-%02d-%02d %02d:%02d:%02d", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
                t->tm_hour, t->tm_min, t->tm_sec);
}

static void now_text(char *buf, size_t cap) {
    tm_text(buf, cap, get_localtime());
}

/* An image folder name in A/DCIM ("100CANON", "101_0705"): not ".", "..", at most 8.3 long */
static int dcim_dir_ok(const char *name) {
    return name[0] != '.' && strlen(name) <= 12;
}

/* `file` in an image folder of A/DCIM (roll logs and CR2 files live there, as Darkrooms reads
 * them). Every folder is checked, however many there are (the PowerShots can make one per day); when
 * the name is in more than one, the newest folder wins (highest name: the folder number leads).
 * Returns 1 with the path in buf, 0 when no folder has it. */
static int dcim_find(const char *file, char *buf, size_t cap) {
    char best[16], path[64];
    best[0] = '\0';
    DIR *d = opendir(MF_DCIM);
    if (!d) return 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (!dcim_dir_ok(de->d_name)) continue;
        if (best[0] && strcmp(de->d_name, best) <= 0) continue;
        mf_snprintf(path, sizeof(path), MF_DCIM "/%s/%s", de->d_name, file);
        if (path_exists(path)) mf_snprintf(best, sizeof(best), "%s", de->d_name);
    }
    closedir(d);
    if (!best[0]) return 0;
    mf_snprintf(buf, cap, MF_DCIM "/%s/%s", best, file);
    return 1;
}

/* ROLL_nnn.TXT in whichever image folder holds it (or in MF_ROLL_DIR). Returns 0 when there is none. */
static int roll_path(char *buf, size_t cap, int number) {
    char name[16];
    mf_snprintf(name, sizeof(name), "ROLL_%03d.TXT", number);
#if defined(MF_ROLL_DIR)
    mf_snprintf(buf, cap, MF_ROLL_DIR "/%s", name);
    return path_exists(buf);
#else
    return dcim_find(name, buf, cap);
#endif
}

/* A/MFILM/PRINTS/R012/MF_1201S.JPG (8.3 names) */
static void print_path(char *buf, size_t cap, int roll, int frame) {
    mf_snprintf(buf, cap, MF_PRINT_DIR "/R%03d/MF_%02d%02dS.JPG", roll, roll % 100, frame % 100);
}

static void log_write(const char *line, int n, int cap) {
    if (n <= 0 || n >= cap) return;
    ensure_dir(MF_DIR);
    int fd = open(MF_LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0777);
    if (fd < 0) return;
    write(fd, line, n);
    close(fd);
}

/* One line per error / result in A/MFILM/MFILM.LOG (ux-spec.md section 5, S11) */
static void log_line(const char *what, const char *file, int a, int b) {
    char ts[24], line[128];
    now_text(ts, sizeof(ts));
    int n = mf_snprintf(line, sizeof(line), "%s %s %s %d %d\n", ts, what, file ? file : "-", a, b);
    log_write(line, n, (int)sizeof(line));
}

#define OR_DASH(s) ((s) ? (s) : "-")

/* "2026-12-10 09:00:00 W-CAMERA unknown camera "Canon PowerShot SX60 HS" A/DCIM/100CANON/IMG_0001.CR2":
 * no colour data for this model, the print used an identity colour matrix and RGGB */
static void log_camera(const char *model, const char *file) {
    char ts[24], line[200];
    now_text(ts, sizeof(ts));
    int n = mf_snprintf(line, sizeof(line), "%s W-CAMERA unknown camera \"%s\" %s\n", ts,
                        (model && model[0]) ? model : "?", OR_DASH(file));
    log_write(line, n, (int)sizeof(line));
}

#if defined(MF_ROLL_DIR)
#define MF_ROLLS_AT     MF_ROLL_DIR
#else
#define MF_ROLLS_AT     "DCIM"
#endif

/* First line of each session, so a tester's log says what ran where:
 * "2026-12-10 09:00:00 START M-Film 0.1.2 Beta d6 0df514b g7x 100d CHDK 1.7.0-6358 rolls DCIM"
 * ("rolls A/MFILM/ROLLS" in the G7 X Mark II build) */
static void log_start(void) {
    char ts[24], line[160];
    now_text(ts, sizeof(ts));
    int n = mf_snprintf(line, sizeof(line), "%s START M-Film %s %s %s CHDK %s-%s rolls %s\n", ts, MF_BUILD_ID,
                        OR_DASH(camera_info.platform), OR_DASH(camera_info.platformsub),
                        OR_DASH(camera_info.build_number), OR_DASH(camera_info.build_svnrev), MF_ROLLS_AT);
    log_write(line, n, (int)sizeof(line));
}

/* -------------------------------------------------------------------------
 * Card scans: rolls (S4), frames (S5), CR2 files in A/DCIM
 * ------------------------------------------------------------------------- */

static int parse_roll_name(const char *name) {
    /* "ROLL_nnn.TXT" */
    if (strncmp(name, "ROLL_", 5) != 0 || strcmp(name + 8, ".TXT") != 0) return 0;
    int n = 0;
    for (int i = 5; i < 8; ++i) {
        if (name[i] < '0' || name[i] > '9') return 0;
        n = n * 10 + (name[i] - '0');
    }
    return n;
}

/* The rolls in one folder ("A/DCIM/100CANON" or MF_ROLL_DIR), added to out newest first */
static void scan_roll_folder(const char *dir, mf_roll_item_t *out, int max, int *count,
                             mf_roll_info_t *latest) {
    char path[48];
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (parse_roll_name(de->d_name) <= 0) continue;
        mf_roll_info_t info;
        mf_snprintf(path, sizeof(path), "%s/%s", dir, de->d_name);
        if (mf_roll_read(path, &info, NULL, NULL) != MF_ERR_NONE) continue;
        if (latest && info.roll_number > latest->roll_number) *latest = info;
        if (*count >= max) continue;
        int film = mf_film_find(info.film_key);
        mf_roll_item_t it = { info.roll_number, film < 0 ? 0 : film, info.frame_count, 0 };
        int i = (*count)++;
        while (i > 0 && out[i - 1].number < it.number) {     /* insertion sort, newest first */
            out[i] = out[i - 1];
            --i;
        }
        out[i] = it;
    }
    closedir(d);
}

/* All rolls in every image folder (no folder limit) or in MF_ROLL_DIR, newest first. Returns the count. */
static int scan_rolls(mf_roll_item_t *out, int max, mf_roll_info_t *latest) {
    int count = 0;
    if (latest) memset(latest, 0, sizeof(*latest));
#if defined(MF_ROLL_DIR)
    scan_roll_folder(MF_ROLL_DIR, out, max, &count, latest);
#else
    char dir[32];
    DIR *top = opendir(MF_DCIM);
    if (!top) return 0;
    struct dirent *te;
    while ((te = readdir(top)) != NULL) {
        if (!dcim_dir_ok(te->d_name)) continue;
        mf_snprintf(dir, sizeof(dir), MF_DCIM "/%s", te->d_name);
        scan_roll_folder(dir, out, max, &count, latest);
    }
    closedir(top);
#endif
    return count;
}

static int find_cr2(const char *file, char *path, size_t cap) {
    return dcim_find(file, path, cap);
}

typedef struct {
    mf_frame_item_t items[MF_MENU_MAX_FRAMES];
    int n;
    int roll;
} frame_scan_t;

static frame_scan_t g_scan;

static void on_frame(void *ctx, int frame_no, const char *filename) {
    frame_scan_t *s = ctx;
    if (s->n >= MF_MENU_MAX_FRAMES) return;
    mf_frame_item_t *it = &s->items[s->n++];
    char path[64];
    it->number = frame_no;
    mf_snprintf(it->file, sizeof(it->file), "%s", filename);
    print_path(path, sizeof(path), s->roll, frame_no);
    if (path_exists(path)) it->print = MF_PRINT_S;
    else it->print = find_cr2(filename, path, sizeof(path)) ? MF_PRINT_NONE : MF_PRINT_NORAW;
}

static void list_frames(void) {
    const mf_roll_item_t *r = &g_st.rolls[g_st.roll_sel];
    char path[48];
    mf_roll_info_t info;
    g_scan.n = 0;
    g_scan.roll = r->number;
    if (roll_path(path, sizeof(path), r->number)) mf_roll_read(path, &info, on_frame, &g_scan);
    mf_menu_set_frames(&g_st, g_scan.items, g_scan.n);
}

static mf_roll_item_t g_rolls[MF_MENU_MAX_ROLLS];

static void list_rolls(void) {
    int n = scan_rolls(g_rolls, MF_MENU_MAX_ROLLS, NULL);
    for (int i = 0; i < n; ++i) g_rolls[i].in_camera = (g_st.roll_open && g_rolls[i].number == g_st.roll_number);
    mf_menu_set_rolls(&g_st, g_rolls, n);
}

/* -------------------------------------------------------------------------
 * N5: frames shot since the last open, counted on the camera (src/mfilm_roll.h)
 * ------------------------------------------------------------------------- */

static mf_roll_sync_t g_sync;

/* The newest picture on the card now, as a roll marker: "100CANON/IMG_0123.CR2", "101CANON/-"
 * (the newest folder is empty) or "none" (no image folder). Canon numbers folders and files in
 * order, so only the highest-numbered folder needs reading. */
static void newest_picture(char *buf, size_t cap) {
    char top[16], best[16], path[32];
    int top_num = -1, best_key = -1;
    top[0] = best[0] = '\0';
    DIR *d = opendir(MF_DCIM);
    struct dirent *de;
    if (d) {
        while ((de = readdir(d)) != NULL) {
            int n = mf_dcim_folder_num(de->d_name);
            if (n > top_num) {
                top_num = n;
                mf_snprintf(top, sizeof(top), "%s", de->d_name);
            }
        }
        closedir(d);
    }
    if (top_num < 0) {
        mf_snprintf(buf, cap, "none");
        return;
    }
    mf_snprintf(path, sizeof(path), MF_DCIM "/%s", top);
    d = opendir(path);
    if (d) {
        while ((de = readdir(d)) != NULL) {
            int k = (strcmp(de->d_name, "-") == 0) ? -1 : mf_dcim_key(top, de->d_name);
            if (k > best_key) {
                best_key = k;
                mf_snprintf(best, sizeof(best), "%s", de->d_name);
            }
        }
        closedir(d);
    }
    mf_snprintf(buf, cap, "%s/%s", top, best[0] ? best : "-");
}

static void on_known_frame(void *ctx, int frame_no, const char *filename) {
    (void)frame_no;
    mf_roll_sync_known(ctx, "", filename);         /* this build's logs do not say the folder */
}

/* Add the CR2 files shot since the film was loaded (or since the last open) to the roll in the
 * camera, oldest first, up to its exposures. Rolls without a marker (older builds) are left alone. */
static void sync_roll(void) {
    mf_roll_info_t latest, info;
    char path[48], dir[32], file[64], ts[24];
    scan_rolls(g_rolls, MF_MENU_MAX_ROLLS, &latest);
    if (latest.roll_number <= 0 || latest.rewound || !latest.has_start) return;
    if (latest.frame_count >= latest.exposures) return;
    if (!roll_path(path, sizeof(path), latest.roll_number)) return;
    mf_roll_sync_init(&g_sync, latest.start_key, latest.exposures - latest.frame_count);
    if (mf_roll_read(path, &info, on_known_frame, &g_sync) != MF_ERR_NONE) return;

    DIR *top = opendir(MF_DCIM);
    if (!top) return;
    struct dirent *te;
    while ((te = readdir(top)) != NULL) {
        if (!mf_roll_sync_folder_ok(&g_sync, te->d_name)) continue;
        char folder[16];
        mf_snprintf(folder, sizeof(folder), "%s", te->d_name);
        mf_snprintf(dir, sizeof(dir), MF_DCIM "/%s", folder);
        DIR *d = opendir(dir);
        if (!d) continue;
        struct dirent *de;
        while ((de = readdir(d)) != NULL) mf_roll_sync_offer(&g_sync, folder, de->d_name);
        closedir(d);
    }
    closedir(top);

    int added = 0;
    for (int i = 0; i < g_sync.n; ++i) {
        const mf_sync_item_t *it = &g_sync.items[i];
        struct stat st;
        mf_snprintf(file, sizeof(file), MF_DCIM "/%s/%s", it->folder, it->file);
        if (stat(file, &st) == 0) {
            time_t t = (time_t)st.st_mtime;
            tm_text(ts, sizeof(ts), localtime(&t));
        } else {
            now_text(ts, sizeof(ts));
        }
        int no = info.frame_count + 1 + i;
        if (mf_roll_append_frame(path, no, it->file, ts, NULL) != MF_ERR_NONE) {
            log_line("E-LOG", path, latest.roll_number, no);
            break;
        }
        ++added;
    }
    if (g_sync.n > 0) log_line("SYNC", path, info.frame_count, added);
}

/* The newest roll without a rewind footer is the roll in the camera. */
static void restore_roll(void) {
    mf_roll_info_t latest;
    scan_rolls(g_rolls, MF_MENU_MAX_ROLLS, &latest);
    int film = mf_film_find(latest.film_key);
    mf_menu_set_roll(&g_st, latest.roll_number > 0 && !latest.rewound, latest.roll_number,
                     film < 0 ? 0 : film, latest.exposures, latest.frame_count);
}

/* -------------------------------------------------------------------------
 * Actions
 * ------------------------------------------------------------------------- */

static void load_roll(int old_open, int old_number, int old_shot, int old_exposures) {
    char path[48], dir[32], ts[24];
    now_text(ts, sizeof(ts));
    if (old_open && old_number > 0 && roll_path(path, sizeof(path), old_number)) {
        mf_roll_append_rewind(path, ts, old_shot, old_exposures);
    }
    mf_roll_header_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.roll_number = g_st.roll_number;
    mf_snprintf(hdr.film_key, sizeof(hdr.film_key), "%s", MF_FILMS[g_st.film].key);
    hdr.exposures = g_st.exposures;
    mf_snprintf(hdr.loaded_at, sizeof(hdr.loaded_at), "%s", ts);
    newest_picture(hdr.start_after, sizeof(hdr.start_after));  /* N5: later pictures are its frames */
#if defined(MF_ROLL_DIR)
    /* New roll log in MF_ROLL_DIR: nothing of M-Film's is written in A/DCIM on this camera */
    mf_snprintf(dir, sizeof(dir), "%s", MF_ROLL_DIR);
    ensure_dir(MF_DIR);
    ensure_dir(dir);
#else
    /* New roll log in the folder Canon writes the next pictures to (e.g. A/DCIM/100CANON) */
    memset(dir, 0, sizeof(dir));
    get_target_dir_name(dir);
    if (!dir[0]) mf_snprintf(dir, sizeof(dir), MF_DCIM "/100CANON");
    ensure_dir(MF_DCIM);
    ensure_dir(dir);
#endif
    mf_snprintf(path, sizeof(path), "%s/ROLL_%03d.TXT", dir, g_st.roll_number);
    if (mf_roll_write_header(path, &hdr) != MF_ERR_NONE) {
        log_line("E-LOG", path, g_st.roll_number, 0);
        mf_menu_show_error(&g_st, MF_ERR_LOG);
    }
}

static void enter_size(void) {
    cam_meminfo all, sys;
    memset(&all, 0, sizeof(all));
    memset(&sys, 0, sizeof(sys));
    GetCombinedMemInfo(&all);           /* ARAM + EXMEM + Canon system heap */
    GetMemInfo(&sys);                   /* Canon system heap alone (400 KB floor) */
    unsigned long batt = get_batt_perc();
    mf_menu_enter_size(&g_st, (size_t)all.free_size, (size_t)all.free_block_max_size, (size_t)sys.free_size,
                       GetFreeCardSpaceKb(), batt <= 100 ? (int)batt : -1);
    /* Too little heap: the develop will borrow EXMEM if a type is free (start_develop takes it) */
    if (g_st.dev_mode == MF_DEV_MODE_NONE && borrow_free_type() >= 0)
        mf_menu_set_dev_mode(&g_st, mf_dev_pick_mode_borrowed(MF_RAM_BORROW_BYTES, (size_t)sys.free_size));
    /* Warn on S6 when the frame comes from a model without colour data (header reads only, no heap) */
    if (g_st.frame_count > 0) {
        mf_cr2_info_t info;
        char path[64];
        if (find_cr2(g_st.frames[g_st.selected_frame].file, path, sizeof(path)) &&
            mf_cr2_probe(path, &info) == MF_ERR_NONE && !info.known_camera)
            mf_menu_set_unknown_camera(&g_st, 1);
    }
}

static void cb_progress(void *ctx, int step, int percent) { (void)ctx; w_step = step; w_pct = percent; }
static void cb_saving(void *ctx, int percent) { (void)ctx; w_saving = 1; w_pct = percent; }
static int cb_cancel(void *ctx) { (void)ctx; return w_cancel; }

static void *w_arena;                   /* cached view of the borrowed EXMEM, NULL: malloc */

static void dev_task(void) {
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 0);                /* 0: mf_dev_s_run sets the budget of the mode it picks */
    if (w_arena) mf_mem_use_arena(&tr, w_arena, MF_RAM_BORROW_BYTES);
    w_res = mf_dev_s_run(&w_req, &tr);
    w_done = 1;
    w_task_live = 0;                    /* last step: nothing of this task runs after this but ExitTask */
    ExitTask();
}

static void free_jpg(void) {
    if (w_jpg) free(w_jpg);
    w_jpg = NULL;
}

static void start_develop(void) {
    /* One develop at a time: the menu locks SET while dev_busy; this is the second guard. A
     * second task would overwrite w_req / w_cr2 / w_out under the first one. */
    if (w_busy) return;                 /* the running task's result ends S7 (poll_develop) */
    if (w_task_live) {                  /* the last task has given its result but not yet exited */
        log_line("E-DEV", "busy", 0, 0);
        mf_menu_finish_dev(&g_st, MF_ERR_DEV, 0, NULL);     /* S11 "Try again" */
        return;
    }
    const mf_roll_item_t *r = &g_st.rolls[g_st.roll_sel];
    const mf_frame_item_t *f = &g_st.frames[g_st.selected_frame];
    const mf_film_t *film = &MF_FILMS[(r->film >= 0 && r->film < MF_FILM_COUNT) ? r->film : 0];
    char dir[32];

    if (!find_cr2(f->file, w_cr2, sizeof(w_cr2))) {
        log_line(mf_err_code(MF_ERR_NOCR2), f->file, r->number, f->number);
        mf_menu_finish_dev(&g_st, MF_ERR_NOCR2, 0, NULL);
        return;
    }
    ensure_dir(MF_DIR);
    ensure_dir(MF_PRINT_DIR);
    mf_snprintf(dir, sizeof(dir), MF_PRINT_DIR "/R%03d", r->number);
    ensure_dir(dir);
    print_path(w_out, sizeof(w_out), r->number, f->number);
    mf_snprintf(w_lut, sizeof(w_lut), MF_LUT_DIR "/LOOK%02d.LUT", film->lut_index);

    cam_meminfo all, sys;
    memset(&all, 0, sizeof(all));
    memset(&sys, 0, sizeof(sys));
    GetCombinedMemInfo(&all);
    GetMemInfo(&sys);
    w_jpg = NULL;
#if defined(MF_ROLLS_IN_MFILM)
    /* The G7 X Mark II must never rename: without this buffer the develop does not start. */
    w_jpg = malloc(MF_JPG_RAM_BYTES);
    if (!w_jpg) {
        log_line("E-MEM", "jpg", (int)(MF_JPG_RAM_BYTES / 1024u), 0);
        mf_menu_finish_dev(&g_st, MF_ERR_MEM, 0, NULL);
        return;
    }
#else
    /* Other cameras take it only when Mode B still fits next to it, so the mode never changes */
    if ((size_t)sys.free_size >= MF_RAM_MODE_B_MIN + MF_JPG_RAM_BYTES &&
        (size_t)all.free_size >= MF_RAM_MODE_B_MIN + MF_JPG_RAM_BYTES)
        w_jpg = malloc(MF_JPG_RAM_BYTES);
#endif
    if (w_jpg) {                        /* measure again: the mode is picked from what is left */
        GetCombinedMemInfo(&all);
        GetMemInfo(&sys);
    }
    memset(&w_req, 0, sizeof(w_req));
    w_req.cr2_path = w_cr2;
    w_req.out_jpg_path = w_out;
    w_req.requested_size = MF_SIZE_S;
    w_req.free_ram_bytes = (size_t)all.free_size;
    w_req.max_block_bytes = (size_t)all.free_block_max_size;
    w_req.sys_free_bytes = (size_t)sys.free_size;
    w_sys_start = w_sys_min = (size_t)sys.free_size;
    /* The heap alone is too small: borrow EXMEM for this develop (given back in poll_develop) */
    w_arena = NULL;
    if (mf_dev_pick_mode(w_req.free_ram_bytes, w_req.max_block_bytes, w_req.sys_free_bytes) == MF_DEV_MODE_NONE) {
        w_arena = borrow_take();
        if (w_arena) log_line("MEM", get_exmem_type_name((unsigned)w_borrow_type), (int)(w_borrow_len / 1024u), 0);
    }
    w_req.free_card_kb = GetFreeCardSpaceKb();
    w_req.battery_pct = g_st.battery_pct;
    w_req.lut_path = path_exists(w_lut) ? w_lut : NULL;   /* no table on the card: neutral print */
    w_req.film_ev_q16 = film->ev_q16;
    w_req.film_slide = film->slide;
    if (w_jpg) {
        w_req.jpg_ram = w_jpg;
        w_req.jpg_ram_cap = MF_JPG_RAM_BYTES;
    }
    w_req.on_progress = cb_progress;
    w_req.on_enter_saving = cb_saving;
    w_req.should_cancel = cb_cancel;

    w_done = w_cancel = w_saving = 0;
    w_step = 1;
    w_pct = 0;
    w_busy = 1;
    w_task_live = 1;
    if (CreateTask("MFilmDev", DEV_TASK_PRIO, DEV_TASK_STACK, (void *)dev_task) < 0) {
        w_task_live = 0;
        w_busy = 0;
        borrow_give_back();
        free_jpg();
        log_line("E-DEV", "CreateTask", 0, 0);
        mf_menu_finish_dev(&g_st, MF_ERR_DEV, 0, NULL);
    }
}

/* Called from the GUI task: hand the develop task's progress and result to the menu. */
static void poll_develop(void) {
    if (!w_busy) return;
    cam_meminfo sys;
    memset(&sys, 0, sizeof(sys));
    GetMemInfo(&sys);
    if ((size_t)sys.free_size < w_sys_min) w_sys_min = (size_t)sys.free_size;
    mf_menu_dev_progress(&g_st, w_step, w_pct, w_saving);   /* Step 4 shows S7b, keys locked */
    if (!w_done) return;
    w_busy = 0;
    borrow_give_back();                 /* the task touches no buffer after w_done */
    free_jpg();
    if (w_res.unknown_camera) log_camera(w_res.model, w_cr2);
    /* "MEM sys-free-kb <at start> <lowest seen during the develop>" */
    log_line("MEM", "sys-free-kb", (int)(w_sys_start / 1024u), (int)(w_sys_min / 1024u));
    if (w_res.err != MF_ERR_NONE) log_line(mf_err_code(w_res.err), w_cr2, (int)w_res.peak_ram_bytes, w_res.mode_used);
    /* "SAVE step <n> <1: one write from RAM, 0: .TMP + rename>" (n: mf_dev_result_t.save_step) */
    if (w_res.err == MF_ERR_SAVE) log_line("SAVE", "step", w_res.save_step, w_req.jpg_ram != NULL);
    else if (w_res.err == MF_ERR_NONE && !w_res.canceled) log_line("SAVE", w_req.jpg_ram ? "ram" : "rename", (int)w_res.jpg_bytes, 0);
    else if (!w_res.canceled) log_line("OK", w_out, (int)w_res.peak_ram_bytes, w_res.mode_used);
    mf_menu_finish_dev(&g_st, w_res.err, w_res.canceled, w_out);
}

/* -------------------------------------------------------------------------
 * GUI mode
 * ------------------------------------------------------------------------- */

static color tok_color(int t) {
    /* Provisional token -> CHDK palette slots; real RGB values to be read on the camera (ux-spec.md 2.3) */
    switch (t) {
        case MF_COL_PANEL:    return COLOR_GREY_DK;
        case MF_COL_TEXT:     return COLOR_WHITE;
        case MF_COL_TEXT_DIM: return COLOR_GREY_LT;
        case MF_COL_DISABLED: return COLOR_GREY;
        case MF_COL_ACCENT:   return COLOR_YELLOW;
        case MF_COL_ERROR:    return COLOR_RED;
        default:              return COLOR_BLACK;
    }
}

static void draw_frame(void) {
    int x0 = camera_screen.disp_left + (camera_screen.disp_width - MF_SCREEN_W) / 2;
    int y0 = (camera_screen.height - MF_SCREEN_H) / 2;
    char run[MF_GRID_COLS + 1];
    mf_menu_render_frame(&g_st, &g_fr);
    for (int r = 0; r < MF_GRID_ROWS; ++r) {
        int c = 0;
        while (c < MF_GRID_COLS) {
            int fg = g_fr.fg[r][c], bg = g_fr.bg[r][c], start = c, n = 0;
            while (c < MF_GRID_COLS && g_fr.fg[r][c] == fg && g_fr.bg[r][c] == bg) {
                int big = g_fr.big_len && r == g_fr.big_row && c >= g_fr.big_col && c < g_fr.big_col + g_fr.big_len;
                run[n++] = big ? ' ' : g_fr.text[r][c];
                ++c;
            }
            run[n] = '\0';
            if (bg != MF_COL_CLEAR)
                draw_string(x0 + start * FONT_WIDTH, y0 + r * FONT_HEIGHT, run, MAKE_COLOR(tok_color(bg), tok_color(fg)));
        }
    }
    if (g_fr.big_len) {
        /* Progress % at 2x (16 x 32 px), centred, ACCENT, over rows big_row..big_row+1 */
        memcpy(run, &g_fr.text[g_fr.big_row][g_fr.big_col], g_fr.big_len);
        run[g_fr.big_len] = '\0';
        int x = x0 + (MF_SCREEN_W - g_fr.big_len * FONT_WIDTH * 2) / 2;
        draw_string_scaled(x, y0 + g_fr.big_row * FONT_HEIGHT, run,
                           MAKE_COLOR(tok_color(MF_COL_BG), tok_color(MF_COL_ACCENT)), 2, 2);
    }
}

static void mf_redraw(int force) {
    poll_develop();
    if (force) g_st.dirty = 1;
    long now = get_tick_count();
    if (mf_menu_need_redraw(&g_st, (uint32_t)now)) {
        draw_frame();
        mf_menu_drawn(&g_st, (uint32_t)now);
    }
}

static void handle_key(mf_key_t key) {
    int old_open = g_st.roll_open, old_number = g_st.roll_number;
    int old_shot = g_st.shot, old_exposures = g_st.exposures;
    mf_action_t act = mf_menu_key(&g_st, key);
    /* Errors the menu found itself (E-NOCR2, E-MEM, E-CARD, E-BATT before a develop): MFILM.LOG */
    mf_err_t err = mf_menu_take_error(&g_st);
    if (err != MF_ERR_NONE) {
        const char *file = g_st.frame_count > 0 ? g_st.frames[g_st.selected_frame].file : NULL;
        log_line(mf_err_code(err), file, g_st.frame_count > 0 ? g_st.rolls[g_st.roll_sel].number : 0,
                 g_st.frame_count > 0 ? g_st.frames[g_st.selected_frame].number : 0);
    }
    switch (act) {
        case MF_ACT_LOAD_ROLL:   load_roll(old_open, old_number, old_shot, old_exposures); break;
        case MF_ACT_LIST_ROLLS:  list_rolls(); break;
        case MF_ACT_LIST_FRAMES: list_frames(); break;
        case MF_ACT_ENTER_SIZE:  enter_size(); break;
        case MF_ACT_START_DEV_S: start_develop(); break;
        case MF_ACT_ABORT_DEV:   w_cancel = 1; break;
        case MF_ACT_CLOSE:
            /* Back to shooting. g_running is cleared by _module_exit_alt, which CHDK calls from
             * exit_alt() after it has left this GUI mode, so the module is never unloaded while
             * gui_set_mode still uses its handler. */
            exit_alt();
            break;
        default: break;
    }
}

static int mf_kbd(void) {
    mf_key_t key = MF_KEY_NONE;
    switch (kbd_get_autoclicked_key()) {
        case KEY_UP:    key = MF_KEY_UP; break;
        case KEY_DOWN:  key = MF_KEY_DOWN; break;
        case KEY_LEFT:  key = MF_KEY_LEFT; break;
        case KEY_RIGHT: key = MF_KEY_RIGHT; break;
        case KEY_SET:   key = MF_KEY_SET; break;
        default: break;
    }
    if (key == MF_KEY_NONE) {
        long jog = get_jogdial_direction();
        if (jog == JOGDIAL_LEFT) key = MF_KEY_WHEEL_UP;
        else if (jog == JOGDIAL_RIGHT) key = MF_KEY_WHEEL_DOWN;
    }
    if (key != MF_KEY_NONE) handle_key(key);
    return 0;
}

/* MENU belongs to M-Film while it is open (ux-spec.md 4.1), not to the CHDK menu */
static void mf_menu_btn(void) {
    handle_key(MF_KEY_MENU);
}

static gui_handler GUI_MODE_MFILM = {
    GUI_MODE_MODULE, mf_redraw, mf_kbd, mf_menu_btn, 0, GUI_MODE_FLAG_NODRAWRESTORE
};

/* -------------------------------------------------------------------------
 * Module interface
 * ------------------------------------------------------------------------- */

int _run(void) {
    g_running = 1;
    /* Opened again while a develop still runs (the module stays loaded then): keep the state
     * and show S7 / S7b with the progress so far. Never reset it under the running task. */
    if (!mf_menu_reopen(&g_st, w_busy, w_saving)) {
        log_start();
        mf_menu_init(&g_st);
        sync_roll();                            /* N5: count the frames shot since the last open */
        restore_roll();
        mf_menu_key(&g_st, MF_KEY_ALT);         /* S0 -> S1 Home, cursor on the first row */
    }
    gui_set_mode(&GUI_MODE_MFILM);
    return 0;
}

int _module_unload(void) {
    if (!w_task_live) borrow_give_back();   /* never left held: the unload waits for the task */
    return 0;
}

int _module_can_unload(void) {
    /* Never unload under a running develop task, nor before its result was taken */
    return g_running == 0 && w_busy == 0 && w_task_live == 0;
}

int _module_exit_alt(void) {
    g_running = 0;
    return 0;
}

libsimple_sym _librun = {
    { 0, _module_unload, _module_can_unload, _module_exit_alt, _run }
};

ModuleInfo _module_info = {
    MODULEINFO_V1_MAGICNUM,
    sizeof(ModuleInfo),
    SIMPLE_MODULE_VERSION,              /* Module version */
    ANY_CHDK_BRANCH, 0, OPT_ARCHITECTURE,
    ANY_PLATFORM_ALLOWED,
    (int32_t)"M-Film",
    MTYPE_TOOL,
    &_librun.base,
    ANY_VERSION,                        /* CONF version */
    CAM_SCREEN_VERSION,                 /* CAM SCREEN version */
    ANY_VERSION,                        /* CAM SENSOR version */
    CAM_INFO_VERSION,                   /* CAM INFO version: camera_info is read (log_start). {5,0}
                                         * is CHDK 1.7.0; 1.6.x has {3,0} and refuses the module. */
    0,
};
