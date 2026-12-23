#ifndef MFILM_IO_H
#define MFILM_IO_H

#include <stddef.h>

/* open / write / close / stat on the camera (CHDK) and on a PC. */
#if defined(MF_TARGET_CHDK)
/* CHDK include/std/stdlib.h declares open/write/close/stat, the O_* values and struct stat. */
#include <stdlib.h>
#include <string.h>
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

#ifndef O_TRUNC
#define O_TRUNC _O_TRUNC
#endif

#define MF_WRITE_STEP 16384u

/* Write a whole file in one open / write / close, replacing what was there. Returns 1 when every
 * byte was written. No temporary file: see jpg_ram in mfilm_dev_s.h. */
static inline int mf_write_file(const char *path, const void *data, size_t len) {
    int fd = MF_OPEN(path, O_WRONLY | O_CREAT | O_TRUNC, MF_CREAT_MODE);
    if (fd < 0) return 0;
    const char *p = (const char *)data;
    size_t off = 0;
#if defined(MF_TARGET_CHDK)
    /* Through uncached memory, as CHDK writes its own files with write() (core/conf.c) */
    char *bounce = (char *)umalloc((long)MF_WRITE_STEP);
#endif
    while (off < len) {
        size_t step = len - off > MF_WRITE_STEP ? MF_WRITE_STEP : len - off;
        const char *from = p + off;
#if defined(MF_TARGET_CHDK)
        if (bounce) {
            memcpy(bounce, from, (long)step);
            from = bounce;
        }
#endif
        int n = (int)MF_WRITE(fd, from, step);
        if (n <= 0) break;
        off += (size_t)n;
    }
#if defined(MF_TARGET_CHDK)
    if (bounce) ufree(bounce);
#endif
    return (MF_CLOSE(fd) == 0) & (off == len);
}

#endif /* MFILM_IO_H */
