/* The touch test, in builds made with MF_TOUCH_TEST=1 only (chdk/build_core.sh). It is there to find out how
 * this camera reads its touch screen, which nobody has written down: CHDK has no touch on any camera like it.
 *
 * The first time Wi-Fi opens M-Film, it copies to A/MFILM/TOUCH:
 *   ROM.BIN        the camera's own program, to look its touch driver up in
 *   RAM.BIN        Canon's data, with no finger on the screen
 *   DIFF_n.BIN     what in it is not the same later on: pairs of address and value, 32 bits each.
 *                  0: still no finger; 1 to 5: a finger held on TARGETS[n - 1]; 6: no finger again
 *   DONE.TXT       the addresses and the places. While it is there, the test does not come back
 * It only reads the camera's memory. The files are for whoever has the camera, and belong in no repository. */

#ifdef MF_TOUCH_TEST

#include "platform.h"
#include "meminfo.h"
#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "time.h"
#include "fos.h"
#include "fos_gfx.h"
#include "mf_core.h"

#define DIR             "A/MFILM/TOUCH"
#define STEP            (32 * 1024)     /* written, or compared, at a time */
#define SQUARE          112             /* a finger's width, on this screen of 11.4 pixels to the millimetre */

#ifndef MF_ROM                          /* tests/build_core_sim.sh has others */
#define MF_ROM          ((const char *)0xE0000000)
#define MF_ROM_BYTES    (32 * 1024 * 1024)
#define MF_DATA         ((const char *)0x1000)
#define MF_DATA_END     ((const char *)MEMISOSTART)
#endif

static const short TARGETS[5][2] = { { 360, 240 }, { 80, 80 }, { 640, 80 }, { 80, 400 }, { 640, 400 } };

static struct fos_canvas cv;
static struct { const char *from; int bytes; } part[2];         /* Canon's data, and its heap */
static char *buf;                       /* STEP bytes the processor does not cache, as write() likes them */

static void page(const char *title, const char *line1, const char *line2, const char *keys) {
    fos_fill(&cv, 0, 0, FOS_W, FOS_H, FC(RAMP_GRAY, 0));
    fos_text_c(&cv, &fos_font_lg, FOS_W / 2, 216, title, FC(RAMP_GRAY, 255), OPAQUE, 0);
    if (line1) fos_text_c(&cv, &fos_font_md, FOS_W / 2, 256, line1, FC(RAMP_GRAY, 200), OPAQUE, 0);
    if (line2) fos_text_c(&cv, &fos_font_md, FOS_W / 2, 286, line2, FC(RAMP_GRAY, 200), OPAQUE, 0);
    if (keys) fos_text_c(&cv, &fos_font_md, FOS_W / 2, 336, keys, FC(RAMP_AMBER, 220), OPAQUE, 0);
    mf_screen_dirty(0, FOS_H);
    mf_screen_flush();
}

static void bar(int done, int all) {
    fos_fill(&cv, 160, 320, 400, 8, FC(RAMP_GRAY, 50));
    fos_fill(&cv, 160, 320, done / 1024 * 400 / (all / 1024), 8, FC(RAMP_AMBER, 220));
    mf_screen_dirty(320, 328);
    mf_screen_flush();
}

/* 1: SET; 0: MENU, or M-Film has to close */
static int ask(void) {
    for (;;) {
        int key = mf_next_key();
        if (key == FK_SET) return 1;
        if (key == FK_MENU || mf_must_leave()) return 0;
        msleep(20);
    }
}

static int create(const char *name) {
    char path[48];
    mf_snprintf(path, sizeof(path), DIR "/%s", name);
    return open(path, O_WRONLY | O_CREAT | O_TRUNC, 0777);
}

static int copy_out(int fd, const char *from, int bytes, int show) {
    for (int at = 0; at < bytes; at += STEP) {
        int n = bytes - at < STEP ? bytes - at : STEP;
        memcpy(buf, from + at, n);
        if (write(fd, buf, n) != n) return 0;
        if (show && at % (STEP * 16) == 0) {
            bar(at, bytes);
            msleep(10);
            if (mf_must_leave()) return 0;
        }
    }
    return 1;
}

static int copy_rom(void) {
    int fd = create("ROM.BIN");
    if (fd < 0) return 0;
    int ok = copy_out(fd, MF_ROM, MF_ROM_BYTES, 1);
    close(fd);
    return ok;
}

static int copy_ram(void) {
    int fd = create("RAM.BIN"), ok = fd >= 0;
    for (int i = 0; ok && i < 2; ++i) ok = copy_out(fd, part[i].from, part[i].bytes, 0);
    if (fd >= 0) close(fd);
    return ok;
}

/* The camera's memory now against RAM.BIN. How many words are different, -1: the card failed */
static int compare(int number) {
    char name[16];
    mf_snprintf(name, sizeof(name), "DIFF_%d.BIN", number);
    FILE *was = fopen(DIR "/RAM.BIN", "rb");
    int fd = create(name), count = 0, n = 0, ok = 1;
    unsigned *old = malloc(STEP), *out = (unsigned *)buf;
    if (was && fd >= 0 && old) {
        for (int i = 0; i < 2 && ok; ++i)
            for (int at = 0; at < part[i].bytes && ok; at += STEP) {
                int bytes = part[i].bytes - at < STEP ? part[i].bytes - at : STEP;
                const unsigned *now = (const unsigned *)(part[i].from + at);
                ok = (int)fread(old, 1, bytes, was) == bytes;
                for (int k = 0; k < bytes / 4 && ok; ++k) {
                    unsigned v = now[k];
                    if (v == old[k]) continue;
                    out[n++] = (unsigned)(unsigned long)(now + k);
                    out[n++] = v;
                    ++count;
                    if (n < STEP / 4) continue;
                    ok = write(fd, buf, STEP) == STEP;
                    n = 0;
                }
            }
        if (n && ok) ok = write(fd, buf, n * 4) == n * 4;
    } else ok = 0;
    free(old);
    if (fd >= 0) close(fd);
    if (was) fclose(was);
    mf_log("touch: DIFF_%d, %d words", number, ok ? count : -1);
    return ok ? count : -1;
}

static int five_fingers(void) {
    for (int i = 0; i < 5; ++i) {
        const int x = TARGETS[i][0], y = TARGETS[i][1];
        page(i ? "The next square" : "Hold a finger on the square", i ? "Hold a finger on it, then press SET." : 0, 0, 0);
        if (!i) {                       /* the words are where this square is */
            fos_fill(&cv, 0, 0, FOS_W, FOS_H, FC(RAMP_GRAY, 0));
            fos_text_c(&cv, &fos_font_lg, x, 100, "Hold a finger on the square", FC(RAMP_GRAY, 255), OPAQUE, 0);
            fos_text_c(&cv, &fos_font_md, x, 140, "Keep it there, and press SET with the other hand.", FC(RAMP_GRAY, 200), OPAQUE, 0);
        }
        fos_fill(&cv, x - SQUARE / 2, y - SQUARE / 2, SQUARE, SQUARE, FC(RAMP_AMBER, 220));
        mf_screen_dirty(0, FOS_H);
        mf_screen_flush();
        if (!ask()) return 0;
        fos_fill(&cv, x - SQUARE / 2, y - SQUARE / 2, SQUARE, SQUARE, FC(RAMP_RED, 200));
        mf_screen_dirty(0, FOS_H);
        mf_screen_flush();
        if (compare(i + 1) < 0) return -1;
    }
    return 1;
}

static int write_done(void) {
    int fd = create("DONE.TXT");
    if (fd < 0) return 0;
    int n = mf_snprintf(buf, STEP, "M-Film touch test, build %s, %s %s\nROM.BIN %x %d\nRAM.BIN %x %d\nthen %x %d\n", MF_GIT_HASH, PLATFORM, PLATFORMSUB,
                        (unsigned)(unsigned long)MF_ROM, MF_ROM_BYTES, (unsigned)(unsigned long)part[0].from, part[0].bytes,
                        (unsigned)(unsigned long)part[1].from, part[1].bytes);
    for (int i = 0; i < 5; ++i) n += mf_snprintf(buf + n, STEP - n, "DIFF_%d %d,%d\n", i + 1, TARGETS[i][0], TARGETS[i][1]);
    int ok = write(fd, buf, n) == n;
    close(fd);
    return ok;
}

static int run(void) {
    page("Copying the camera's program", "Leave the camera on. This takes a minute.", 0, 0);
    mf_busy = 1;                        /* no key for a minute: M-Film is not to close by itself */
    int copied = copy_rom();
    mf_busy = 0;
    if (!copied) return mf_must_leave() ? 0 : -1;
    page("Take your fingers off the screen", "and press SET.", 0, 0);
    if (!ask()) return 0;
    page("Do not touch the screen", 0, 0, 0);
    msleep(500);
    if (!copy_ram() || compare(0) < 0) return -1;
    int ok = five_fingers();
    if (ok <= 0) return ok;
    page("Take your fingers off the screen", "and press SET.", 0, 0);
    if (!ask()) return 0;
    msleep(500);
    return compare(6) >= 0 && write_done() ? 1 : -1;
}

void mf_touch_test(void) {
    struct stat st;
    cam_meminfo canon;
    if (stat(DIR "/DONE.TXT", &st) == 0) return;
    fos_canvas_init(&cv, mf_shadow, FOS_W, FOS_W, FOS_H);
    page("Touch test", "Copies the camera's program to the card,", "then asks for a finger on five squares.", "SET  start        MENU  not now");
    if (!ask()) return;
    if (stat(DIR, &st) != 0) mkdir(DIR);
    GetMemInfo(&canon);
    part[0].from = MF_DATA;
    part[0].bytes = (int)(MF_DATA_END - MF_DATA) & ~3;
    part[1].from = (const char *)(unsigned long)(unsigned)canon.start_address;
    part[1].bytes = canon.end_address - canon.start_address;
    if (part[1].bytes < 0 || part[1].bytes > 8 * 1024 * 1024 || !canon.start_address) part[1].bytes = 0;
    buf = umalloc(STEP);
    int ok = buf ? run() : -1;
    if (buf) ufree(buf);
    mf_log("touch: the test ended with %d", ok);
    if (!ok) return;
    page(ok > 0 ? "Done, thank you" : "The card could not be written", ok > 0 ? "Send the folder MFILM/TOUCH." : "Send MFILM/MFILM.LOG.", 0, "SET  M-Film");
    ask();
}

#endif /* MF_TOUCH_TEST */
