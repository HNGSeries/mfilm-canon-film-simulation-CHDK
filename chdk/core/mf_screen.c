/* The film OS's screen on a PowerShot: 720 x 480 palette indices (mf_shadow), put on Canon's screen. Two
 * kinds of camera (mf_camera.h, MF_PALETTE), one of the two files at the end of this one:
 *   mf_screen32.inc   DIGIC 6: a layer of colours of our own over Canon's screen
 *   mf_screen8.inc    DIGIC 4 and 5: Canon's own screen of 8 bits a pixel, in a palette
 * What both have in common is here. */

#include "platform.h"
#include "cache.h"
#include "stdlib.h"
#include "string.h"

#include "fos.h"
#include "fos_dev.h"
#include "fos_touch.h"
#include "mf_core.h"

unsigned char *mf_shadow;
static int dirty0 = FOS_H, dirty1;
static int dimmed;
static int t_convert, t_refresh, n_flush;

void mf_screen_dirty(int y0, int y1) {
    if (y0 < dirty0) dirty0 = y0 < 0 ? 0 : y0;
    if (y1 > dirty1) dirty1 = y1 > FOS_H ? FOS_H : y1;
}

/* core/kbd_common.c: a plug has just gone into the video socket, or out of it. The camera may stop if something is
 * drawn while it goes over to the other screen. */
static volatile int suspend_until;
void draw_suspend(int ms) { suspend_until = ((int)get_tick_count() + ms) | 1; }

static int suspended(void) {
    if (suspend_until && (int)get_tick_count() - suspend_until >= 0) suspend_until = 0;
    return suspend_until != 0;
}

/* the film OS has drawn rows y0 .. y1; the picture goes out with the rest that follows (fos_port_sleep) */
void fos_port_present(const uint8_t *rows, int pitch, int y0, int y1) {
    if (rows != mf_shadow + y0 * FOS_W)         /* else it has drawn them here (fos_port_screen) */
        for (int y = y0; y < y1; ++y) memcpy(mf_shadow + y * FOS_W, rows + (y - y0) * pitch, FOS_W);
    mf_screen_dirty(y0, y1);
}

uint8_t *fos_port_screen(void) { return mf_shadow; }

/* ---- pictures in their own colours (fos_touch.h) ---- */

static struct fos_tile tiles[FOS_TILES];
static int ntiles;

void fos_port_tiles(const struct fos_tile *t, int n) {
    ntiles = n > FOS_TILES ? FOS_TILES : n;
    memcpy(tiles, t, ntiles * sizeof(*t));
}

void mf_screen_log(void) {
    if (n_flush)
        mf_log("screen: %d times, %d ms each to draw + %d for the camera's part%s", n_flush, t_convert / n_flush,
               t_refresh / n_flush, mf_screen_is_sharp() ? ", sharp" : "");
    n_flush = t_convert = t_refresh = 0;
}

/* ---- the palette ---- */

/* the screen colour settings, as the film OS has them on Canon's EOS cameras */
static uint32_t tuned(uint32_t rgb) {
    int sat = fos_port_get(FS_SCR_SAT), warm = fos_port_get(FS_SCR_WARM), bright = fos_port_get(FS_SCR_BRIGHT);
    if (!sat && !warm && !bright) return rgb;
    return fos_screen_rgb(fos_screen_yuv_rgb(rgb, 235, 0, sat, warm, bright), 235);
}

static uint32_t rgb[256];               /* the colours of the 255 indices */
static void colours(int k);             /* they have been set: to be shown at k of 256 of their brightness */

/* what was asked for last, for mf_screen_dim: 0 the film OS's own, else a photograph's */
static const uint8_t (*photo_pal)[3];
static uint8_t photo[FOS_PRINT_COLOURS][3];
static int photo_n, photo_k;

void fos_port_palette(void) {
    photo_pal = 0;
    for (int i = 1; i < 256; ++i) rgb[i] = tuned(fos_pal[i]);
    colours(256);
}

void fos_port_photo(const uint8_t (*pal)[3], int n, int k) {
    if (n > FOS_PRINT_COLOURS) n = FOS_PRINT_COLOURS;
    if (pal != (const uint8_t (*)[3])photo) memcpy(photo, pal, n * 3);
    photo_pal = (const uint8_t (*)[3])photo;
    photo_n = n;
    photo_k = k;
    for (int i = 1; i < 256; ++i) {
        const uint8_t *c = i <= n ? photo[i - 1] : i >= FOS_FIXED_BASE && i < FOS_FIXED_BASE + FOS_FIXED_N ?
                           fos_fixed_rgb[i - FOS_FIXED_BASE] : (const uint8_t *)"\0\0\0";
        rgb[i] = tuned((uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2]);
    }
    colours(k);
}

/* The camera's backlight is Canon's; our own colours can go down. */
void mf_screen_dim(int on) {
    if (on == dimmed) return;
    dimmed = on;
    if (photo_pal) fos_port_photo(photo_pal, photo_n, photo_k);
    else fos_port_palette();
}

#if MF_PALETTE
#include "mf_screen8.inc"
#else
#include "mf_screen32.inc"
#endif
