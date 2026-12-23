/* The film OS's screen on a PowerShot: 720 x 480 palette indices (mf_shadow), turned into the RGBA
 * layer CHDK adds on top of Canon's screen (platform/<camera>/lib.c).
 *
 * CHDK is known to draw that layer at half the screen's size each way, 360 x 240, doubled by the
 * camera. So does this: each pixel is the average of 2 x 2, which keeps thin lines and small text
 * readable. The sharp screen (Settings) gives the camera a layer of 720 x 480 instead, in memory of
 * our own. Canon's own layer is one like it (MFILM.LOG of a G7 X Mark II: 720 x 480 of 960 x 480, not
 * scaled), but no camera has shown ours yet: it is off until somebody turns it on, and what is on the
 * screen has to be confirmed or it goes off again (mf_port.c). */

#include "platform.h"
#include "cache.h"
#include "stdlib.h"
#include "string.h"

#include "fos.h"
#include "fos_dev.h"
#include "mf_core.h"

extern unsigned char *chdk_rgba;        /* lib.c; NULL until Canon's screen has started */
extern int bm_w, bm_h, display_needs_refresh;
extern void vid_bitmap_refresh(void);
extern void vid_bitmap_erase(void);
#define LAYER_STRIDE 480                /* CB_W in lib.c */

/* chdk/core/chdk.patch, lib.c: a 720 x 480 layer to show instead of chdk_rgba, 0 = none; and
 * whether the screen is the camera's own (the sharp layer is not for HDMI) */
extern volatile unsigned int mf_sharp_layer;
extern int mf_on_lcd(void);

unsigned char *mf_shadow;
static uint32_t lut[256];               /* three lanes of 10 bits, so that four pixels add up: see mix() */
static int dirty0 = FOS_H, dirty1;
static int dimmed;
#define SHARP_BYTES (FOS_W * FOS_H * 4)
static uint32_t *sharp;                 /* 720 x 480, by its address without the cache */
static void *sharp_mem;                 /* the memory it is in, as malloc gave it */
static int t_convert, t_refresh, n_flush;

#define CLEAR (1u << 30)                /* lut[0]: Canon's picture shows through */

int mf_screen_init(void) {
    mf_shadow = malloc(FOS_W * FOS_H);
    if (!mf_shadow) return 0;
    memset(mf_shadow, IX_CLEAR, FOS_W * FOS_H);
    lut[IX_CLEAR] = CLEAR;
    return 1;
}

int mf_screen_ready(void) { return chdk_rgba != 0; }

void mf_screen_dirty(int y0, int y1) {
    if (y0 < dirty0) dirty0 = y0 < 0 ? 0 : y0;
    if (y1 > dirty1) dirty1 = y1 > FOS_H ? FOS_H : y1;
}

/* the film OS has drawn rows y0 .. y1; the picture goes out with the rest that follows (fos_port_sleep) */
void fos_port_present(const uint8_t *rows, int pitch, int y0, int y1) {
    for (int y = y0; y < y1; ++y) memcpy(mf_shadow + y * FOS_W, rows + (y - y0) * pitch, FOS_W);
    mf_screen_dirty(y0, y1);
}

/* the sum of four lut entries -> 0xAARRGGBB */
static inline uint32_t mix(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    uint32_t s = a + b + c + d;
    if (s < CLEAR && s) return 0xFF000000u | (s >> 6 & 0xFF0000u) | (s >> 4 & 0xFF00u) | (s >> 2 & 0xFFu);
    if (!s) return 0;                   /* four clear ones: 4 << 30 is 0 again (no colour is 0: put_lut) */
    /* an edge: the colour of the drawn ones, as solid as there are many */
    uint32_t v[4] = { a, b, c, d }, sum = 0;
    int n = 0;
    for (int i = 0; i < 4; ++i)
        if (v[i] != CLEAR) { sum += v[i]; ++n; }
    static const uint32_t third[4] = { 0, 256, 128, 85 };
    uint32_t k = third[n];
    return (uint32_t)(n * 64 - 1) << 24 | ((sum >> 20) * k >> 8 & 0xFFu) << 16 | ((sum >> 10 & 0x3FFu) * k >> 8 & 0xFFu) << 8 |
           ((sum & 0x3FFu) * k >> 8 & 0xFFu);
}

static inline uint32_t solid(uint32_t v) {
    return v == CLEAR ? 0 : 0xFF000000u | (v >> 4 & 0xFF0000u) | (v >> 2 & 0xFF00u) | (v & 0xFFu);
}

void mf_screen_flush(void) {
    if (!chdk_rgba || !mf_shadow) return;
    if (display_needs_refresh) {        /* lib.c has just cleared the layer (LCD <-> HDMI) */
        display_needs_refresh = 0;
        mf_screen_dirty(0, FOS_H);
    }
    if (dirty1 <= dirty0) return;
    int y0 = dirty0 & ~1, y1 = (dirty1 + 1) & ~1;
    dirty0 = FOS_H;
    dirty1 = 0;
    int t0 = (int)get_tick_count();
    if (mf_sharp_layer && mf_on_lcd()) {
        for (int y = y0; y < y1; ++y) {
            const uint8_t *s = mf_shadow + y * FOS_W;
            uint32_t *d = sharp + y * FOS_W;
            for (int x = 0; x < FOS_W; ++x) d[x] = solid(lut[s[x]]);
        }
    } else {
        int left = (bm_w - FOS_W / 2) / 2, top = (bm_h - FOS_H / 2) / 2;        /* HDMI: 480 x 270 */
        if (left < 0 || top < 0) return;
        for (int y = y0; y < y1; y += 2) {
            const uint8_t *a = mf_shadow + y * FOS_W, *b = a + FOS_W;
            uint32_t *d = (uint32_t *)(void *)chdk_rgba + (top + y / 2) * LAYER_STRIDE + left;
            for (int x = 0; x < FOS_W / 2; ++x, a += 2, b += 2) *d++ = mix(lut[a[0]], lut[a[1]], lut[b[0]], lut[b[1]]);
        }
    }
    int t1 = (int)get_tick_count();
    vid_bitmap_refresh();
    t_refresh += (int)get_tick_count() - t1;
    t_convert += t1 - t0;
    ++n_flush;
}

void mf_screen_log(void) {
    if (n_flush)
        mf_log("screen: %d times, %d ms each to draw + %d for the camera's part%s", n_flush, t_convert / n_flush,
               t_refresh / n_flush, mf_sharp_layer ? ", sharp" : "");
    n_flush = t_convert = t_refresh = 0;
}

void mf_screen_clear(void) {
    if (mf_shadow) memset(mf_shadow, IX_CLEAR, FOS_W * FOS_H);
    dirty0 = FOS_H;
    dirty1 = 0;
    if (!chdk_rgba) return;
    if (mf_sharp_layer) memset(sharp, 0, SHARP_BYTES);
    vid_bitmap_erase();
    vid_bitmap_refresh();
}

/* ---- the palette ---- */

static void put_lut(int i, uint32_t rgb) {
    uint32_t r = rgb >> 16 & 0xFF, g = rgb >> 8 & 0xFF, b = rgb & 0xFF;
    if (dimmed) { r /= 5; g /= 5; b /= 5; }
    lut[i] = r << 20 | g << 10 | (b ? b : 1);       /* never 0, so that a sum of 0 is four clear pixels */
}

/* the screen colour settings, as the film OS has them on Canon's EOS cameras */
static uint32_t tuned(uint32_t rgb) {
    int sat = fos_port_get(FS_SCR_SAT), warm = fos_port_get(FS_SCR_WARM), bright = fos_port_get(FS_SCR_BRIGHT);
    if (!sat && !warm && !bright) return rgb;
    return fos_screen_rgb(fos_screen_yuv_rgb(rgb, 235, 0, sat, warm, bright), 235);
}

/* what was asked for last, for mf_screen_dim: 0 the film OS's own, else a photograph's */
static const uint8_t (*photo_pal)[3];
static uint8_t photo[FOS_PRINT_COLOURS][3];
static int photo_n, photo_k;

void fos_port_palette(void) {
    photo_pal = 0;
    for (int i = 1; i < 256; ++i) put_lut(i, tuned(fos_pal[i]));
    mf_screen_dirty(0, FOS_H);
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
        put_lut(i, tuned((uint32_t)(c[0] * k >> 8) << 16 | (uint32_t)(c[1] * k >> 8) << 8 | (uint32_t)(c[2] * k >> 8)));
    }
    mf_screen_dirty(0, FOS_H);
}

/* The camera's backlight is Canon's; our own colours can go down. */
void mf_screen_dim(int on) {
    if (on == dimmed) return;
    dimmed = on;
    if (photo_pal) fos_port_photo(photo_pal, photo_n, photo_k);
    else fos_port_palette();
}

/* ---- the sharp screen ---- */

int mf_screen_is_sharp(void) { return mf_sharp_layer != 0; }

#define LINE        64                  /* a cache line, or two: ours shares none with its neighbours */

#ifdef UNCACHED                         /* tests/build_core_sim.sh */
extern uint32_t *UNCACHED(void *mem);
#else
/* The same memory by its other address, past the caches: the screen reads what is in the memory. What a
 * cache still has to write there of what was in it before must be out first. dcache_clean_all sees to the
 * processor's own cache; reading more than a second one behind it could hold pushes the rest out of that. */
static uint32_t *uncached(void *mem) {
    const volatile uint32_t *p = mem;
    dcache_clean_all();
    for (int pass = 0; pass < 3; ++pass)
        for (int i = 0; i < SHARP_BYTES / 4; i += 8) (void)p[i];
    return (uint32_t *)((uint32_t)mem | CAM_UNCACHED_BIT);
}
#define UNCACHED uncached
#endif

/* umalloc's memory is Canon's, which has not as much. This is at the low end of EXMEM, where nothing else
 * is: what is asked for next comes from the high end of the free block, and the darkroom gets this and the
 * free block above it back as one piece. */
static int sharp_alloc(void) {
    const int size = SHARP_BYTES + 2 * LINE, room = size + 256;
    cam_meminfo ex;
    if (!GetExMemInfo(&ex) || ex.free_block_max_size < room) return 0;
    void *above = ex.free_block_max_size - room > 1024 ? malloc(ex.free_block_max_size - room) : NULL;
    sharp_mem = malloc(size);
    if (above) free(above);
    if (!sharp_mem) return 0;
    sharp = UNCACHED((void *)(((unsigned long)sharp_mem + LINE - 1) & ~(unsigned long)(LINE - 1)));
    return 1;
}

int mf_screen_sharp(int on) {
    if (on && !sharp) {
        if (!sharp_alloc()) {
            mf_log("screen: no memory for the sharp one");
            mf_mem_log("then");
            return 0;
        }
        memset(sharp, 0, SHARP_BYTES);
        if (chdk_rgba) vid_bitmap_erase();
        mf_sharp_layer = (unsigned int)sharp;
        mf_screen_dirty(0, FOS_H);
        mf_log("screen: sharp, layer at %x", mf_sharp_layer);
    } else if (!on && sharp) {
        mf_sharp_layer = 0;
        if (chdk_rgba) vid_bitmap_refresh();
        msleep(100);                    /* the camera may still be reading it for the picture on show */
        free(sharp_mem);
        sharp = 0;
        mf_screen_dirty(0, FOS_H);
    }
    return mf_sharp_layer != 0;
}
