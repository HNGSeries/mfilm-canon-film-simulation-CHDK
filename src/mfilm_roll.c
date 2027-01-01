#include "mfilm_roll.h"

#include "mfilm_fmt.h"
#include "mfilm_io.h"

#include <stdio.h>
#include <string.h>

/* DryOS file systems may ignore O_EXCL; the header writer then relies on its stat() check alone. */
static int g_excl_supported = 1;

void mf_roll_set_excl_supported(int supported) {
    g_excl_supported = supported ? 1 : 0;
}

static mf_err_t write_all(const char *path, int flags, const char *buf, size_t len) {
    if (!path || !buf) {
        return MF_ERR_LOG;
    }
    int fd = MF_OPEN(path, flags, MF_CREAT_MODE);
    if (fd < 0) {
        return MF_ERR_LOG;
    }
    size_t off = 0;
    while (off < len) {
        int n = (int)MF_WRITE(fd, buf + off, len - off);
        if (n <= 0) {
            MF_CLOSE(fd);
            return MF_ERR_LOG;
        }
        off += (size_t)n;
    }
    if (MF_CLOSE(fd) != 0) {
        return MF_ERR_LOG;
    }
    return MF_ERR_NONE;
}

mf_err_t mf_roll_write_header(const char *log_path, const mf_roll_header_t *hdr) {
    if (!log_path || !hdr || hdr->roll_number <= 0 || hdr->film_key[0] == '\0' || hdr->exposures <= 0) {
        return MF_ERR_LOG;
    }
    char buf[256];
    int n = mf_snprintf(buf, sizeof(buf),
                     "# M-Film CHDK roll log\n"
                     "roll = %03d\n"
                     "film = %s\n"
                     "exposures = %d\n"
                     "loaded = %s\n",
                     hdr->roll_number, hdr->film_key, hdr->exposures, hdr->loaded_at);
    if (n <= 0 || (size_t)n >= sizeof(buf)) {
        return MF_ERR_LOG;
    }
    int m = hdr->start_after[0]
                ? mf_snprintf(buf + n, sizeof(buf) - (size_t)n, "# shots after %s\n\n", hdr->start_after)
                : mf_snprintf(buf + n, sizeof(buf) - (size_t)n, "\n");
    if (m <= 0 || (size_t)(n + m) >= sizeof(buf)) {
        return MF_ERR_LOG;
    }
    n += m;
    /* Never overwrite an existing real roll log on the card: stat() first (DryOS may not honour
     * O_EXCL), then O_EXCL where the platform has it, for a file created in between. */
    MF_STAT_T st;
    if (MF_STAT(log_path, &st) == 0) {
        return MF_ERR_LOG;
    }
    int flags = O_WRONLY | O_CREAT | (g_excl_supported ? O_EXCL : 0);
    return write_all(log_path, flags, buf, (size_t)n);
}

mf_err_t mf_roll_append_frame(const char *log_path, int frame_no, const char *filename,
                              const char *taken_at, const char *fstop_or_null) {
    if (!log_path || frame_no <= 0 || !filename || !filename[0] || !taken_at || !taken_at[0]) {
        return MF_ERR_LOG;
    }
    char buf[160];
    int n;
    if (fstop_or_null && fstop_or_null[0]) {
        n = mf_snprintf(buf, sizeof(buf), "%d  %s  %s  f/%s\n", frame_no, filename, taken_at, fstop_or_null);
    } else {
        n = mf_snprintf(buf, sizeof(buf), "%d  %s  %s\n", frame_no, filename, taken_at);
    }
    if (n <= 0 || (size_t)n >= sizeof(buf)) {
        return MF_ERR_LOG;
    }
    return write_all(log_path, O_WRONLY | O_CREAT | O_APPEND, buf, (size_t)n);
}

mf_err_t mf_roll_append_folder(const char *log_path, const char *folder) {
    if (!log_path || !folder || !folder[0]) {
        return MF_ERR_LOG;
    }
    char buf[40];
    int n = mf_snprintf(buf, sizeof(buf), "# in %s\n", folder);
    if (n <= 0 || (size_t)n >= sizeof(buf)) {
        return MF_ERR_LOG;
    }
    return write_all(log_path, O_WRONLY | O_CREAT | O_APPEND, buf, (size_t)n);
}

mf_err_t mf_roll_append_rewind(const char *log_path, const char *rewound_at,
                               int shot_count, int exposures) {
    if (!log_path || !rewound_at || !rewound_at[0] || shot_count < 0 || exposures <= 0) {
        return MF_ERR_LOG;
    }
    char buf[160];
    int n = mf_snprintf(buf, sizeof(buf), "\n# rewound %s after %d of %d frames\n",
                     rewound_at, shot_count, exposures);
    if (n <= 0 || (size_t)n >= sizeof(buf)) {
        return MF_ERR_LOG;
    }
    return write_all(log_path, O_WRONLY | O_CREAT | O_APPEND, buf, (size_t)n);
}

/* -------------------------------------------------------------------------
 * Reader
 * ------------------------------------------------------------------------- */

static const char *skip_sp(const char *p) {
    while (*p == ' ' || *p == '\t') ++p;
    return p;
}

/* A decimal number of 1..6 digits. More digits: the whole number is skipped and *out is -1
 * ("1234567 X" is not frame 123456 named "7"). */
#define MF_ROLL_MAX_DIGITS 6

static const char *read_int(const char *p, int *out) {
    int v = 0, digits = 0;
    while (*p >= '0' && *p <= '9') {
        if (digits < MF_ROLL_MAX_DIGITS) v = v * 10 + (*p - '0');
        ++digits;
        ++p;
    }
    *out = (digits > 0 && digits <= MF_ROLL_MAX_DIGITS) ? v : -1;
    return p;
}

/* Copy one token (up to a space or line end) into dst */
static void read_token(const char *p, char *dst, size_t cap) {
    size_t n = 0;
    while (*p && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n' && n + 1 < cap) dst[n++] = *p++;
    dst[n] = '\0';
}

/* The rest of the line into dst, up to cap - 1 characters */
static void read_rest(const char *p, char *dst, size_t cap) {
    size_t n = 0;
    while (*p && *p != '\r' && *p != '\n' && n + 1 < cap) dst[n++] = *p++;
    dst[n] = '\0';
}

static const char *next_token(const char *p) {
    while (*p && *p != ' ' && *p != '\t') ++p;
    return skip_sp(p);
}

/* "key = value": the value after '=' when the line starts with key, else NULL */
static const char *value_of(const char *line, const char *key) {
    size_t k = strlen(key);
    if (strncmp(line, key, k) != 0) return NULL;
    const char *p = skip_sp(line + k);
    return (*p == '=') ? skip_sp(p + 1) : NULL;
}

mf_err_t mf_roll_read(const char *log_path, mf_roll_info_t *info, mf_roll_frame_fn on_frame, void *ctx) {
    if (!log_path || !info) return MF_ERR_LOG;
    memset(info, 0, sizeof(*info));
    FILE *f = fopen(log_path, "rb");
    if (!f) return MF_ERR_LOG;
    char line[160];
    const char *v;
    while (fgets(line, (int)sizeof(line), f)) {
        if (strlen(line) == sizeof(line) - 1 && line[sizeof(line) - 2] != '\n') {
            /* Longer than any line M-Film writes: drop all of it up to its '\n', so its tail is
             * never read as a line of its own (a fake frame). */
            while (fgets(line, (int)sizeof(line), f) && !strchr(line, '\n')) {
            }
            continue;
        }
        const char *p = skip_sp(line);
        if ((v = value_of(p, "roll")) != NULL) {
            read_int(v, &info->roll_number);
        } else if ((v = value_of(p, "film")) != NULL) {
            read_token(v, info->film_key, sizeof(info->film_key));
        } else if ((v = value_of(p, "exposures")) != NULL) {
            read_int(v, &info->exposures);
        } else if ((v = value_of(p, "loaded")) != NULL) {
            read_rest(v, info->loaded_at, sizeof(info->loaded_at));
        } else if (strncmp(p, "# in ", 5) == 0) {
            read_token(skip_sp(p + 5), info->folder, sizeof(info->folder));
        } else if (strncmp(p, "# rewound", 9) == 0) {
            info->rewound = 1;
        } else if (strncmp(p, "# shots after ", 14) == 0) {
            char marker[40];
            read_token(skip_sp(p + 14), marker, sizeof(marker));
            info->has_start = mf_dcim_marker_key(marker, &info->start_key);
        } else if (*p >= '0' && *p <= '9') {
            int n;
            p = skip_sp(read_int(p, &n));
            char name[16];
            read_token(p, name, sizeof(name));
            if (n > 0 && name[0]) {
                info->frame_count++;
                for (int i = MF_ROLL_LAST - 1; i > 0; --i) info->last[i] = info->last[i - 1];
                info->last[0].no = n;
                p = next_token(p);
                read_rest(p, info->last[0].when, sizeof(info->last[0].when));       /* date and time: 19 */
                p = next_token(next_token(p));
                info->last[0].fstop[0] = '\0';
                if (p[0] == 'f' && p[1] == '/') read_token(p + 2, info->last[0].fstop, sizeof(info->last[0].fstop));
                if (on_frame) on_frame(ctx, n, name);
            }
        }
    }
    fclose(f);
    return (info->roll_number > 0 && info->film_key[0] && info->exposures > 0) ? MF_ERR_NONE : MF_ERR_LOG;
}

/* -------------------------------------------------------------------------
 * N5 frame sync
 * ------------------------------------------------------------------------- */

static int digits_at(const char *s, int count) {
    int v = 0;
    for (int i = 0; i < count; ++i) {
        if (s[i] < '0' || s[i] > '9') return -1;
        v = v * 10 + (s[i] - '0');
    }
    return v;
}

int mf_dcim_folder_num(const char *folder) {
    if (!folder || strlen(folder) != 8) return -1;      /* DCF: 3 digits + 5 characters */
    int v = digits_at(folder, 3);
    return (v >= 100 && v <= 999) ? v : -1;
}

/* File number of "IMG_0123.CR2" / "_MG_0123.JPG": 4 characters, 4 digits, '.', 3 characters */
static int file_num(const char *file) {
    if (!file || strlen(file) != 12 || file[8] != '.') return -1;
    int v = digits_at(file + 4, 4);
    return (v >= 1) ? v : -1;
}

int mf_dcim_key(const char *folder, const char *file) {
    int d = mf_dcim_folder_num(folder);
    if (d < 0 || !file) return -1;
    if (strcmp(file, "-") == 0) return d * 10000;
    int f = file_num(file);
    return (f < 0) ? -1 : d * 10000 + f;
}

int mf_dcim_marker_key(const char *marker, int *key) {
    if (!marker || !key) return 0;
    if (strcmp(marker, "none") == 0) {
        *key = -1;
        return 1;
    }
    const char *slash = strchr(marker, '/');
    if (!slash || slash - marker >= 16) return 0;
    char folder[16];
    memcpy(folder, marker, (size_t)(slash - marker));
    folder[slash - marker] = '\0';
    int k = mf_dcim_key(folder, slash + 1);
    if (k < 0) return 0;
    *key = k;
    return 1;
}

static char up(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

/* Equal ignoring ASCII case (FAT names: "IMG_0123.CR2" and "img_0123.cr2" are one file) */
static int ci_eq(const char *a, const char *b) {
    for (; *a && *b; ++a, ++b)
        if (up(*a) != up(*b)) return 0;
    return *a == *b;
}

void mf_roll_sync_init(mf_roll_sync_t *s, int start_key, int room) {
    if (!s) return;
    memset(s, 0, sizeof(*s));
    s->start_key = start_key;
    s->room = room < 0 ? 0 : (room > MF_SYNC_MAX ? MF_SYNC_MAX : room);
}

void mf_roll_sync_known(mf_roll_sync_t *s, const char *folder, const char *file) {
    if (!s || !file || s->known_n >= MF_SYNC_MAX) return;
    s->known_dir[s->known_n] = mf_dcim_folder_num(folder);
    mf_snprintf(s->known[s->known_n++], sizeof(s->known[0]), "%s", file);
}

int mf_roll_sync_folder_ok(const mf_roll_sync_t *s, const char *folder) {
    int d = mf_dcim_folder_num(folder);
    return s && d >= 0 && d * 10000 + 9999 > s->start_key;
}

int mf_roll_sync_offer(mf_roll_sync_t *s, const char *folder, const char *file) {
    if (!s || s->room <= 0 || file_num(file) < 0) return 0;     /* also keeps file + 8 in bounds */
    int key = mf_dcim_key(folder, file);
    if (key < 0 || key <= s->start_key || !ci_eq(file + 8, MF_FRAME_EXT)) return 0;
    for (int i = 0; i < s->known_n; ++i)
        if (ci_eq(file, s->known[i]) && (s->known_dir[i] < 0 || s->known_dir[i] == key / 10000)) return 0;
    int at = s->n;                      /* insertion point, oldest first */
    for (int i = 0; i < s->n; ++i) {
        if (s->items[i].key == key) return 0;
        if (s->items[i].key > key && at == s->n) at = i;
    }
    if (at >= s->room) return 0;        /* newer than every frame that still fits */
    int last = (s->n < s->room) ? s->n : s->room - 1;   /* the newest one drops off when full */
    for (int i = last; i > at; --i) s->items[i] = s->items[i - 1];
    s->items[at].key = key;
    mf_snprintf(s->items[at].folder, sizeof(s->items[at].folder), "%s", folder);
    mf_snprintf(s->items[at].file, sizeof(s->items[at].file), "%s", file);
    if (s->n < s->room) s->n++;
    return 1;
}
