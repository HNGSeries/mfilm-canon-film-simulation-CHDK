#include "mfilm_roll.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#define MF_OPEN(p, f, m) _open((p), (f) | _O_BINARY, (m))
#define MF_WRITE(fd, b, n) _write((fd), (b), (unsigned int)(n))
#define MF_CLOSE(fd) _close(fd)
#define MF_CREAT_MODE (_S_IREAD | _S_IWRITE)
#else
#include <fcntl.h>
#include <unistd.h>
#define MF_OPEN(p, f, m) open((p), (f), (m))
#define MF_WRITE(fd, b, n) write((fd), (b), (n))
#define MF_CLOSE(fd) close(fd)
#define MF_CREAT_MODE 0644
#endif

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
    int n = snprintf(buf, sizeof(buf),
                     "# M-Film CHDK roll log\n"
                     "roll = %03d\n"
                     "film = %s\n"
                     "exposures = %d\n"
                     "loaded = %s\n\n",
                     hdr->roll_number, hdr->film_key, hdr->exposures, hdr->loaded_at);
    if (n <= 0 || (size_t)n >= sizeof(buf)) {
        return MF_ERR_LOG;
    }
    /* O_EXCL prevents overwriting an existing real roll log on the card */
    return write_all(log_path, O_WRONLY | O_CREAT | O_EXCL, buf, (size_t)n);
}

mf_err_t mf_roll_append_frame(const char *log_path, int frame_no, const char *filename,
                              const char *taken_at, const char *fstop_or_null) {
    if (!log_path || frame_no <= 0 || !filename || !filename[0] || !taken_at || !taken_at[0]) {
        return MF_ERR_LOG;
    }
    char buf[160];
    int n;
    if (fstop_or_null && fstop_or_null[0]) {
        n = snprintf(buf, sizeof(buf), "%d  %s  %s  f/%s\n", frame_no, filename, taken_at, fstop_or_null);
    } else {
        n = snprintf(buf, sizeof(buf), "%d  %s  %s\n", frame_no, filename, taken_at);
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
    int n = snprintf(buf, sizeof(buf), "\n# rewound %s after %d of %d frames\n",
                     rewound_at, shot_count, exposures);
    if (n <= 0 || (size_t)n >= sizeof(buf)) {
        return MF_ERR_LOG;
    }
    return write_all(log_path, O_WRONLY | O_CREAT | O_APPEND, buf, (size_t)n);
}
