/* The screen of a DIGIC 6 PowerShot: the RGBA layer CHDK adds on top of Canon's screen
 * (platform/<camera>/lib.c). Part of mf_screen.c.
 *
 * That layer can be the size of the screen, 720 x 480, in memory of our own: the sharp screen. With it
 * off in Settings, and on HDMI, it is CHDK's own of half that each way, doubled by the camera: each pixel
 * is the average of 2 x 2, which keeps thin lines and small text readable. */

extern unsigned char *chdk_rgba;        /* lib.c; NULL until Canon's screen has started */
extern int bm_w, bm_h, display_needs_refresh;
extern void vid_bitmap_refresh(void);
extern void vid_bitmap_erase(void);
#define LAYER_STRIDE 480                /* CB_W in lib.c */

/* chdk/core/chdk.patch, lib.c: a 720 x 480 layer to show instead of chdk_rgba, 0 = none; and
 * whether the screen is the camera's own (the sharp layer is not for HDMI) */
extern volatile unsigned int mf_sharp_layer;
extern int mf_on_lcd(void);

static uint32_t lut[256];               /* three lanes of 10 bits, so that four pixels add up: see mix() */
static uint32_t whole[256];             /* the same colours as the layer has them, 0xAARRGGBB; 0 is clear */
#define SHARP_BYTES (FOS_W * FOS_H * 4)
static uint32_t *sharp;                 /* 720 x 480, by its address without the cache */
static void *sharp_mem;                 /* the memory it is in, as it was given */

#define CLEAR (1u << 30)                /* lut[0]: Canon's picture shows through */

int mf_screen_init(void) {
    mf_shadow = malloc(FOS_W * FOS_H);
    if (!mf_shadow) return 0;
    memset(mf_shadow, IX_CLEAR, FOS_W * FOS_H);
    lut[IX_CLEAR] = CLEAR;
    return 1;
}

int mf_screen_ready(void) { return chdk_rgba != 0; }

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

static inline uint32_t from565(uint32_t c) {
    c = (c & 0xF800u) << 8 | (c & 0x7E0u) << 5 | (c & 0x1Fu) << 3;
    return 0xFF000000u | c | (c >> 5 & 0x070007u) | (c >> 6 & 0x0300u);
}

/* the mean of four of them: red and blue in the low half, green in the high one, each with room for the sum */
static inline uint32_t mean565(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    const uint32_t m = 0x07E0F81Fu;
    uint32_t s = ((a | a << 16) & m) + ((b | b << 16) & m) + ((c | c << 16) & m) + ((d | d << 16) & m);
    s = s >> 2 & m;
    return (s | s >> 16) & 0xFFFFu;
}

/* row y's pixels of them onto d, the layer's row: each pixel of the screen (step 1), or one for two by two */
static void tile_row(int y, uint32_t *d, int step) {
    const uint8_t *s = mf_shadow + y * FOS_W;
    for (int i = 0; i < ntiles; ++i) {
        const struct fos_tile *t = &tiles[i];
        if (y < t->y || y >= t->y + t->h) continue;
        const uint16_t *p = t->px + (y - t->y) * t->w - t->x;
        int x = t->x < 0 ? 0 : (t->x + step - 1) / step * step, x1 = t->x + t->w > FOS_W ? FOS_W : t->x + t->w;
        if (step == 1) {
            for (; x < x1; ++x)
                if (s[x] == IX_TILE) d[x] = from565(p[x]);
            continue;
        }
        const uint16_t *q = y + 1 < t->y + t->h ? p + t->w : p;
        for (; x < x1; x += 2) {
            int r = x + 1 < x1 ? x + 1 : x;
            if (s[x] == IX_TILE) d[x / 2] = from565(mean565(p[x], p[r], q[x], q[r]));
        }
    }
}

void mf_screen_flush(void) {
    if (!chdk_rgba || !mf_shadow || suspended()) return;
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
            const uint32_t *s = (const uint32_t *)(const void *)(mf_shadow + y * FOS_W);
            uint32_t *d = sharp + y * FOS_W;
            for (int x = 0; x < FOS_W; x += 4, d += 4) {       /* four at a time: the memory is not cached */
                uint32_t p = *s++, a = whole[p & 0xFF], b = whole[p >> 8 & 0xFF], c = whole[p >> 16 & 0xFF], e = whole[p >> 24];
                d[0] = a; d[1] = b; d[2] = c; d[3] = e;
            }
            if (ntiles) tile_row(y, sharp + y * FOS_W, 1);
        }
    } else {
        int left = (bm_w - FOS_W / 2) / 2, top = (bm_h - FOS_H / 2) / 2;        /* HDMI: 480 x 270 */
        if (left < 0 || top < 0) return;
        for (int y = y0; y < y1; y += 2) {
            const uint8_t *a = mf_shadow + y * FOS_W, *b = a + FOS_W;
            uint32_t *d = (uint32_t *)(void *)chdk_rgba + (top + y / 2) * LAYER_STRIDE + left;
            for (int x = 0; x < FOS_W / 2; ++x, a += 2, b += 2) *d++ = mix(lut[a[0]], lut[a[1]], lut[b[0]], lut[b[1]]);
            if (ntiles) tile_row(y, d - FOS_W / 2, 2);
        }
    }
    int t1 = (int)get_tick_count();
    vid_bitmap_refresh();
    t_refresh += (int)get_tick_count() - t1;
    t_convert += t1 - t0;
    ++n_flush;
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

void mf_screen_film_os(int on) {
    if (!on) mf_screen_dim(0);
    mf_screen_clear();
}

static void put_lut(int i, uint32_t rgb) {
    uint32_t r = rgb >> 16 & 0xFF, g = rgb >> 8 & 0xFF, b = rgb & 0xFF;
    if (dimmed) { r /= 5; g /= 5; b /= 5; }
    lut[i] = r << 20 | g << 10 | (b ? b : 1);       /* never 0, so that a sum of 0 is four clear pixels */
    whole[i] = 0xFF000000u | r << 16 | g << 8 | b;
}

static void colours(int k) {
    for (int i = 1; i < 256; ++i)
        put_lut(i, k >= 256 ? rgb[i] : (uint32_t)((rgb[i] >> 16) * k >> 8) << 16 | (uint32_t)((rgb[i] >> 8 & 0xFF) * k >> 8) << 8 |
                                       (uint32_t)((rgb[i] & 0xFF) * k >> 8));
    mf_screen_dirty(0, FOS_H);
}

/* ---- the sharp screen ---- */

int mf_screen_is_sharp(void) { return mf_sharp_layer != 0; }

/* The camera reads the layer from an address of so many bytes, rounded down. With 64 the picture was 16
 * pixels too far to the right on a G7 X Mark II, and the end of each row stood at the left of the next.
 * CHDK's own layer is at one of 256. It is more than a cache line, too: ours shares none with others. */
#define ALIGN       MF_SHARP_ALIGN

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

/* umalloc's memory is Canon's, which has not as much. This is M-Film's own (mf_port.c). */
static int sharp_alloc(void) {
    sharp_mem = mf_sharp_home ? mf_sharp_home : fos_port_spare(MF_SHARP_BYTES);
    if (!sharp_mem) return 0;
    sharp = UNCACHED((void *)(((unsigned long)sharp_mem + ALIGN - 1) & ~(unsigned long)(ALIGN - 1)));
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
        if (sharp_mem != mf_sharp_home) {
            msleep(100);                /* the camera may still be reading it for the picture on show */
            fos_port_free(sharp_mem);
        }
        sharp = 0;
        mf_screen_dirty(0, FOS_H);
    }
    return mf_sharp_layer != 0;
}
