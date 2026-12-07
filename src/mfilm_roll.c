#include "mfilm_roll.h"

#include "mfilm_fmt.h"

#include <stdio.h>
#include <string.h>

#if defined(MF_TARGET_CHDK)
/* CHDK include/std/stdlib.h declares open/write/close/stat, the O_* values and struct stat. */
#include <stdlib.h>
#define MF_OPEN(p, f, m) open((p), (f), (m))
#define MF_WRITE(fd, b, n) write((fd), (b), (long)(n))
#define MF_CLOSE(fd) close(fd)
#define MF_CREAT_MODE 0777
#define MF_STAT_T struct stat
#define MF_STAT(p, st) stat((p), (st))
/* CHDK has no O_EXCL: the header writer relies on its stat() check alone on the camera. */
#define O_EXCL 0
#elif defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#define MF_OPEN(p, f, m) _open((p), (f) | _O_BINARY, (m))
#define MF_WRITE(fd, b, n) _write((fd), (b), (unsigned int)(n))
#define MF_CLOSE(fd) _close(fd)
#define MF_CREAT_MODE (_S_IREAD | _S_IWRITE)
#define MF_STAT_T struct _stat
#define MF_STAT(p, st) _stat((p), (st))
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#define MF_OPEN(p, f, m) open((p), (f), (m))
#define MF_WRITE(fd, b, n) write((fd), (b), (n))
#define MF_CLOSE(fd) close(fd)
#define MF_CREAT_MODE 0644
#define MF_STAT_T struct stat
#define MF_STAT(p, st) stat((p), (st))
#endif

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
                     "loaded = %s\n\n",
                     hdr->roll_number, hdr->film_key, hdr->exposures, hdr->loaded_at);
    if (n <= 0 || (size_t)n >= sizeof(buf)) {
        return MF_ERR_LOG;
    }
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
        } else if (strncmp(p, "# rewound", 9) == 0) {
            info->rewound = 1;
        } else if (*p >= '0' && *p <= '9') {
            int n;
            p = skip_sp(read_int(p, &n));
            char name[16];
            read_token(p, name, sizeof(name));
            if (n > 0 && name[0]) {
                info->frame_count++;
                if (on_frame) on_frame(ctx, n, name);
            }
        }
    }
    fclose(f);
    return (info->roll_number > 0 && info->film_key[0] && info->exposures > 0) ? MF_ERR_NONE : MF_ERR_LOG;
}
