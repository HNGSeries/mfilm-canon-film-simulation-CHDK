/* The roll in the camera and its log, A/MFILM/ROLLS/ROLL_nnn.TXT (src/mfilm_roll.h; Darkrooms reads the
 * same format). The newest log with no "# rewound" line is the roll in the camera, so nothing about it
 * has to be kept anywhere else.
 *
 * A frame is a CR2 newer than the picture that was the newest when the film was loaded. Canon's file
 * counter says when to look; the picture itself, on the card, says that there is one. A movie or a JPEG
 * takes a number but no frame. */

#include "platform.h"
#include "dirent.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "time.h"

#include "fos.h"
#include "mf_core.h"
#include "mfilm_roll.h"

#define ROLLS           "A/MFILM/ROLLS"
#define DCIM            "A/DCIM"
#define LOOK_EVERY_MS   300
#define LOOK_FOR_MS     10000           /* a picture is on the card this long after Canon has counted it, or not at all */
#define LOOK_AHEAD      6               /* numbers after the newest picture that are tried: movies take some */

struct mf_roll_now mf_roll;

static char log_file[40];
static char log_folder[12];             /* the DCIM folder the log says its last frames are in */
static char loaded_at[20];
static struct { int no; char when[20], fstop[8]; } last[FOS_RECENT];

/* the newest picture (or movie) on the card */
static char top[12];                    /* its folder, "" = there is none yet */
static int newest;                      /* its number, 0 = the folder is empty */

static long counter;                    /* Canon's, when it was last looked at */
static int look_until, look_next, look_folder;  /* a picture is expected on the card */
static int shot_av96;

/* the lab writes numbers up to 999 only */
static void roll_path(int number) { mf_snprintf(log_file, sizeof(log_file), ROLLS "/ROLL_%03d.TXT", number); }

static int digits(const char *s, int n) {
    int v = 0;
    for (; n > 0; --n, ++s) {
        if (*s < '0' || *s > '9') return -1;
        v = v * 10 + (*s - '0');
    }
    return v;
}

static int there(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

/* ---- what is on the card ---- */

static void find_newest(void) {
    int folder = -1;
    struct dirent *e;
    top[0] = 0;
    newest = 0;
    DIR *d = opendir(DCIM);
    if (!d) return;
    while ((e = readdir(d)) != NULL) {
        int n = mf_dcim_folder_num(e->d_name);
        if (n > folder) {
            folder = n;
            mf_snprintf(top, sizeof(top), "%s", e->d_name);
        }
    }
    closedir(d);
    if (!top[0]) return;
    char path[32];
    mf_snprintf(path, sizeof(path), DCIM "/%s", top);
    if (!(d = opendir(path))) return;
    while ((e = readdir(d)) != NULL) {
        int k = e->d_name[0] == '-' ? -1 : mf_dcim_key(top, e->d_name);
        if (k >= 0 && k % 10000 > newest) newest = k % 10000;
    }
    closedir(d);
}

/* ---- the log ---- */

static int film_of(const char *key) {
    for (int i = 0; i < fos_nfilms; ++i)
        if (!strcmp(fos_films[i].key, key)) return i;
    mf_log("rolls: no film %s here", key);
    return 0;
}

/* read the log at log_file; 0: it is no log */
static mf_roll_info_t info;

static int read_log(mf_roll_frame_fn fn, void *ctx) {
    if (mf_roll_read(log_file, &info, fn, ctx) != MF_ERR_NONE) return 0;
    mf_roll.number = info.roll_number;
    mf_roll.loaded = !info.rewound;
    mf_roll.film = film_of(info.film_key);
    mf_roll.exposures = info.exposures;
    mf_roll.shot = info.frame_count;
    mf_snprintf(loaded_at, sizeof(loaded_at), "%s", info.loaded_at);
    mf_snprintf(log_folder, sizeof(log_folder), "%s", info.folder);
    /* a roll loaded before the logs said it: the folder of its marker */
    if (!log_folder[0] && info.start_key >= 0 && mf_dcim_folder_num(top) == info.start_key / 10000)
        mf_snprintf(log_folder, sizeof(log_folder), "%s", top);
    memset(last, 0, sizeof(last));
    for (int i = 0; i < FOS_RECENT && i < MF_ROLL_LAST; ++i) {
        last[i].no = info.last[i].no;
        mf_snprintf(last[i].when, sizeof(last[i].when), "%s", info.last[i].when);
        mf_snprintf(last[i].fstop, sizeof(last[i].fstop), "%s", info.last[i].fstop);
    }
    return 1;
}

/* a picture on the card is the next frame of the roll */
static int add_frame(const char *folder, const char *file, int av96) {
    char path[48], when[20], fstop[8];
    struct stat st;
    mf_snprintf(path, sizeof(path), DCIM "/%s/%s", folder, file);
    mf_time_text(when, sizeof(when), stat(path, &st) == 0 ? st.st_mtime : 0);
    fstop[0] = 0;
    if (av96 > 0) fos_format_fstop(fstop, sizeof(fstop), mf_fstop(av96));
    if (strcmp(folder, log_folder) != 0) {
        if (mf_roll_append_folder(log_file, folder) != MF_ERR_NONE) return 0;
        mf_snprintf(log_folder, sizeof(log_folder), "%s", folder);
    }
    int no = mf_roll.shot + 1;
    if (mf_roll_append_frame(log_file, no, file, when, fstop) != MF_ERR_NONE) {
        mf_log("rolls: cannot write %s", log_file);
        return 0;
    }
    mf_roll.shot = no;
    for (int i = FOS_RECENT - 1; i > 0; --i) last[i] = last[i - 1];
    last[0].no = no;
    mf_snprintf(last[0].when, sizeof(last[0].when), "%s", when);
    mf_snprintf(last[0].fstop, sizeof(last[0].fstop), "%s", fstop);
    mf_roll.need_wind = no < mf_roll.exposures && fos_port_get(FS_WIND) == 1;
    mf_log("rolls: frame %d of %d is %s/%s", no, mf_roll.exposures, folder, file);
    return 1;
}

static void known(void *ctx, int no, const char *file) {
    (void)no;
    mf_roll_sync_known(ctx, file);
}

/* Every picture on the card that is newer than the roll and not in its log. Reads whole folders. av96 is
 * the aperture of the picture just taken, if it is the only one. */
static int full_sync(int av96) {
    find_newest();
    if (!mf_roll.loaded || mf_roll.shot >= mf_roll.exposures) return 0;
    mf_roll_sync_t *s = malloc(sizeof(*s));
    if (!s) return 0;
    int added = 0;
    mf_roll_sync_init(s, 0, mf_roll.exposures - mf_roll.shot);
    if (mf_roll_read(log_file, &info, known, s) == MF_ERR_NONE && info.has_start) {
        s->start_key = info.start_key;
        struct dirent *e;
        DIR *all = mf_dcim_folder_num(top) * 10000 + newest > s->start_key ? opendir(DCIM) : NULL;
        while (all && (e = readdir(all)) != NULL) {
            char folder[12], path[32];
            if (!mf_roll_sync_folder_ok(s, e->d_name)) continue;
            mf_snprintf(folder, sizeof(folder), "%s", e->d_name);
            mf_snprintf(path, sizeof(path), DCIM "/%s", folder);
            DIR *d = opendir(path);
            if (!d) continue;
            while ((e = readdir(d)) != NULL) mf_roll_sync_offer(s, folder, e->d_name);
            closedir(d);
        }
        if (all) closedir(all);
        while (added < s->n && add_frame(s->items[added].folder, s->items[added].file, s->n == 1 ? av96 : 0)) ++added;
    }
    free(s);
    return added;
}

void mf_rolls_init(void) {
    int n = 0;
    struct dirent *e;
    DIR *d = opendir(ROLLS);
    while (d && (e = readdir(d)) != NULL) {
        if (strncmp(e->d_name, "ROLL_", 5) != 0 || strlen(e->d_name) != 12 || strncmp(e->d_name + 8, ".TXT", 4) != 0) continue;
        int k = digits(e->d_name + 5, 3);
        if (k > n) n = k;
    }
    if (d) closedir(d);
    if (n > mf_last_roll) mf_last_roll = n;
    find_newest();
    counter = get_exposure_counter();
    memset(&mf_roll, 0, sizeof(mf_roll));
    if (n) {
        roll_path(n);
        if (!read_log(NULL, NULL)) mf_roll.loaded = 0;
    }
    int added = full_sync(0);
    mf_roll.need_wind = 0;
    mf_log("rolls: %d, film %s, loaded %d, %d of %d shot (%d new); newest %s %d, counter %d", n, n ? fos_films[mf_roll.film].key : "-",
           mf_roll.loaded, mf_roll.shot, mf_roll.exposures, added, top[0] ? top : "-", newest, (int)counter);
}

/* the pictures numbered after the newest one known, in its folder */
static int look(void) {
    int added = 0;
    for (int k = 1; top[0] && k <= LOOK_AHEAD && newest + k <= 9999; ++k) {
        static const char *const prefix[2] = { "IMG_", "_MG_" };        /* sRGB, Adobe RGB */
        for (int p = 0; p < 2; ++p) {
            char file[16], path[48];
            mf_snprintf(file, sizeof(file), "%s%04d.CR2", prefix[p], newest + k);
            mf_snprintf(path, sizeof(path), DCIM "/%s/%s", top, file);
            if (!there(path)) continue;
            newest += k;
            k = 0;
            ++added;
            if (mf_roll.loaded && mf_roll.shot < mf_roll.exposures) add_frame(top, file, shot_av96);
            break;
        }
    }
    return added;
}

/* Canon starts a new folder every month (or day). The numbers go on in it, unless Canon was told to begin
 * again at 1: the full_sync at the end of the wait finds those. */
static int in_new_folder(void) {
    int folder = mf_dcim_folder_num(top), newer = 0, before = newest, added;
    struct dirent *e;
    DIR *d = opendir(DCIM);
    while (d && (e = readdir(d)) != NULL) newer |= mf_dcim_folder_num(e->d_name) > folder;
    if (d) closedir(d);
    if (!newer) return 0;
    added = full_sync(shot_av96);
    if (!newest) newest = before % 9999;        /* the folder is there and its picture not yet */
    return added;
}

int mf_rolls_poll(void) {
    long c = get_exposure_counter();
    int now = fos_port_ms(), added = 0;
    if (c != counter) {
        counter = c;
        shot_av96 = mf_av96();
        look_until = now + LOOK_FOR_MS;
        look_next = now;
        look_folder = now + 1000;
    }
    if (!look_until || now - look_next < 0) return 0;
    added = look();
    look_next = fos_port_ms() + LOOK_EVERY_MS;
    if (!added && now - look_folder > 0) added = in_new_folder();
    if (added) return added;
    if (now - look_until > 0) {
        /* A new folder, a movie, a JPEG: look at everything, once. It is quiet by now. */
        look_until = 0;
        added = full_sync(shot_av96);
    }
    return added;
}

void mf_rolls_sync(void) {
    if (look_until) look();
}

/* ---- load, rewind ---- */

void mf_rolls_rewind(void) {
    char when[20];
    if (!mf_roll.loaded) return;
    mf_time_text(when, sizeof(when), 0);
    mf_roll_append_rewind(log_file, when, mf_roll.shot, mf_roll.exposures);
    mf_log("rolls: %03d rewound at %d of %d", mf_roll.number, mf_roll.shot, mf_roll.exposures);
    mf_roll.loaded = mf_roll.need_wind = 0;
}

void mf_rolls_load(int film, int exposures) {
    mf_roll_header_t h;
    memset(&h, 0, sizeof(h));
    mf_card_init();
    for (int i = 0; i < 999; ++i) {
        mf_last_roll = mf_last_roll % 999 + 1;
        roll_path(mf_last_roll);
        if (!there(log_file)) break;
    }
    find_newest();
    counter = get_exposure_counter();
    look_until = 0;
    h.roll_number = mf_last_roll;
    h.exposures = exposures;
    mf_snprintf(h.film_key, sizeof(h.film_key), "%s", fos_films[film].key);
    mf_time_text(h.loaded_at, sizeof(h.loaded_at), 0);
    if (!top[0]) mf_snprintf(h.start_after, sizeof(h.start_after), "none");
    else if (!newest) mf_snprintf(h.start_after, sizeof(h.start_after), "%s/-", top);
    else mf_snprintf(h.start_after, sizeof(h.start_after), "%s/IMG_%04d.CR2", top, newest);
    if (mf_roll_write_header(log_file, &h) != MF_ERR_NONE || !read_log(NULL, NULL)) {
        mf_log("rolls: cannot write %s", log_file);
        mf_roll.loaded = 0;
        return;
    }
    mf_roll.need_wind = 0;
    mf_log("rolls: %03d loaded, %s, %d exposures, after %s", mf_roll.number, h.film_key, exposures, h.start_after);
}

void mf_rolls_get(struct fos_roll *r) {
    memset(r, 0, sizeof(*r));
    r->loaded = mf_roll.loaded;
    r->number = mf_roll.number;
    r->film = mf_roll.film;
    r->exposures = mf_roll.exposures ? mf_roll.exposures : 36;
    r->shot = mf_roll.shot;
    r->need_wind = mf_roll.need_wind;
    fos_copy(r->loaded_at, sizeof(r->loaded_at), loaded_at, 16);
    for (int i = 0; i < FOS_RECENT && last[i].no; ++i) {
        r->recent[i].no = last[i].no;
        if (strlen(last[i].when) >= 16) fos_copy(r->recent[i].time, sizeof(r->recent[i].time), last[i].when + 11, 5);
        fos_copy(r->recent[i].fstop, sizeof(r->recent[i].fstop), last[i].fstop, 5);
        r->nrecent = i + 1;
    }
}
