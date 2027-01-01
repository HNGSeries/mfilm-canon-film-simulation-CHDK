/* The screen of a DIGIC 4 or 5 PowerShot: Canon's own, 8 bits a pixel. Part of mf_screen.c.
 *
 * It has 720 pixels across and 240 down, so two of the film OS's rows make one of the screen's. A pixel is
 * a number in a palette of 256 colours, and both the pixels and the palette are the ones Canon's menus and
 * viewfinder are drawn with:
 *
 *   - While the film OS is open the palette is all ours: Canon's is kept and put back at the end. The film
 *     OS's 254 colours have the numbers they have in mf_shadow.
 *   - The viewfinder and the note are drawn among Canon's own signs, and leave every other pixel as it is.
 *     They make do with the few numbers Canon leaves free, the ones CHDK takes for its menus; and with
 *     Canon's own colours in a palette without any, and on the S95, where nobody has looked for them.
 *
 * Canon goes on drawing when something of its own changes. A few pixels are looked at all the time, and
 * where they are not ours any more, those rows are drawn again.
 *
 * Canon's program loads the palette when it draws its whole screen, so we have it do that (load_palette).
 * It takes a moment and shows, so there are no fades here: a picture is there or the screen is black. */

#include "platform_palette.h"
#include "viewport.h"

extern char *bitmap_buffer[];           /* two; Canon shows one and may go over to the other */
extern int active_bitmap_buffer;
extern int active_palette_buffer;       /* Canon has a palette for shooting, one for its menus ... */
#ifndef MF_PALETTE_CANON
extern char palette_control;
#endif

extern void vid_bitmap_refresh(void);

/* Canon is told to load the palette again. Nobody has found where the IXUS 185 is told so (CHDK's port has no
 * palette_control). Where the other DIGIC 4+ IXUS have it, 8 before active_palette_buffer, a 1 is put back to 0 at
 * once, but the screen keeps Canon's colours (seen on the camera, 2026-12-30). So there M-Film leaves the palette
 * alone and draws in Canon's own colours: MF_PALETTE_CANON. */
#ifdef MF_PALETTE_CANON
#define our_own 0
#define reload_palette() ((void)0)
#else
#define our_own 1
static void reload_palette(void) { palette_control = 1; }
#endif

/* How a solid colour is marked in Canon's palette: MF_PALETTE, or where that is a guess, too, what most of the
 * colours have. The palette goes to MFILM/PALETTEn.BIN, for the tests on a PC */
#ifdef MF_PALETTE_CANON
static uint32_t solid = MF_PALETTE;
static void find_solid(const uint32_t *p) {
    static uint32_t said[4];
    int most = 0, n;
    for (int i = 1; i < 256; ++i) {
        if (!(p[i] >> 24)) continue;
        n = 0;
        for (int k = 1; k < 256; ++k) n += p[k] >> 24 == p[i] >> 24;
        if (n > most) {
            most = n;
            solid = p[i] >> 24;
        }
    }
    n = active_palette_buffer & 3;
    if (said[n] == solid + 1) return;
    said[n] = solid + 1;
    static char path[24];
    mf_snprintf(path, sizeof(path), "A/MFILM/PALETTE%d.BIN", n);
    int f = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0777);
    if (f >= 0) {
        write(f, p, 1024);
        close(f);
    }
    mf_log("screen: palette %d at %x, %d of 255 solid with %x; 1 %x, 2 %x, 15 %x, 128 %x, 255 %x", active_palette_buffer, (unsigned)(unsigned long)p,
           most, solid, p[1], p[2], p[15], p[128], p[255]);
}
#else
#define solid MF_PALETTE
#define find_solid(p) ((void)0)
#endif

/* Canon's two buffers. Where CHDK's port says that only the one that shows is drawn on, the other is looked at
 * before anything is written there */
static char *buffer_at(int b) {
    char *p = bitmap_buffer[b];
#ifdef MF_PALETTE_CANON
    static char *said[2];
    long off = (long)p - (long)vid_get_bitmap_fb();
    int ok = off > -(4 << 20) && off < 4 << 20 && !((long)p & 3);
    if (said[b] != p) {
        said[b] = p;
        mf_log("screen: buffer %d at %x%s", b, (unsigned)(unsigned long)p, ok ? "" : ", not used");
    }
    if (!ok) return NULL;
#endif
    return p;
}

#define ROWS            (FOS_H / 2)
#define STRIDE          CAM_BITMAP_WIDTH
#define PX_CLEAR        0               /* Canon's: the picture shows through */
#define PX_BLACK        255             /* in Canon's palettes too */
#ifdef CHDK_COLOR_BASE                  /* the numbers that Canon leaves free */
#define FREE_BASE       CHDK_COLOR_BASE
#define FREE_N          14
#else
#define FREE_BASE       0
#define FREE_N          0
#endif

static int nfree(void) { return MF_PALETTES_FREE >> active_palette_buffer & 1 ? FREE_N : 0; }

static int film_os;                     /* it is open: the palette is ours */
#define OURS    (film_os && our_own)    /* or never is: MF_PALETTE_CANON */
static enum { SHOWN, BLACK, BLACK_YET } blank;  /* the screen is black, whatever is in mf_shadow; or until something is */
static uint32_t *pal_at;                /* the palette of Canon's that has our colours now */
static uint32_t *pal_near;              /* the one that the viewfinder's colours are made for */
static uint32_t pal_kept[256];          /* what was in it */

/* What the viewfinder and the note are drawn with: greys, the two reds of the viewfinder's figures and one half way to
 * black, and the ambers */
static const uint32_t free_rgb[14] = {
    0x1C1B19, 0x35332F, 0x54514B, 0x77736B, 0x9B978E, 0xBDB9B0, 0xDEDAD2, 0xFFFCF5,
    0xEC7274, 0x8A4243, 0x731417, 0xF0A020, 0xA06A14, 0x50350A,
};

/* The colours there are now: by their numbers, and the numbers in order of green, for nearest() */
static uint32_t have[256];
static uint8_t by_green[256], first[257];
static int nhave;
static uint8_t as[256];                 /* of each of the film OS's 255 indices, where two rows are the same */
static uint8_t *pairs;                  /* 64 K: of two rows' indices, above << 8 | below; 0: not asked for yet */
static uint8_t *cells;                  /* 32 K: of a colour of a picture, 5 bits each; 0: the same */
static uint32_t *drawn;                 /* a bit for each pixel the viewfinder or the note is on */

#ifdef FOS_BIGUI
#define HALVES 2039
static struct { uint16_t key; uint8_t to; } halves[HALVES];     /* of two numbers side by side, what is between them */
#endif
#define MIXED (film_os && !our_own && photo_pal)

#define PAIRS   (256 * 256)
#define CELLS   (32 * 32 * 32)
#define DRAWN   (ROWS * ((FOS_W + 31) / 32))

int mf_screen_init(void) {
    mf_shadow = mf_start_alloc(FOS_W * FOS_H);
    pairs = mf_start_alloc(PAIRS);
    cells = mf_start_alloc(CELLS);
    drawn = mf_start_alloc(DRAWN * 4);
    if (!mf_shadow || !pairs || !cells || !drawn) return 0;
    memset(mf_shadow, IX_CLEAR, FOS_W * FOS_H);
    memset(drawn, 0, DRAWN * 4);
    return 1;
}

int mf_screen_ready(void) {
    return bitmap_buffer[0] && bitmap_buffer[1] && buffer_at(active_bitmap_buffer & 1) && vid_get_bitmap_active_palette();
}

/* ---- colours ---- */

/* As Canon's palettes have them: how solid, then brightness and the two colour differences */
static uint32_t entry(uint32_t c) {
    int r = c >> 16 & 0xFF, g = c >> 8 & 0xFF, b = c & 0xFF;
    if (dimmed) { r /= 5; g /= 5; b /= 5; }
    int y = (77 * r + 150 * g + 29 * b + 128) >> 8;
    int u = (-43 * r - 85 * g + 128 * b + 128) >> 8, v = (128 * r - 107 * g - 21 * b + 128) >> 8;
    if (u > 127) u = 127;
    if (v > 127) v = 127;
    return (uint32_t)solid << 24 | (uint32_t)y << 16 | ((uint32_t)u & 0xFF) << 8 | ((uint32_t)v & 0xFF);
}

static uint32_t from_entry(uint32_t e) {
    int y = e >> 16 & 0xFF, u = (int8_t)(e >> 8), v = (int8_t)e;
    int r = y + (359 * v >> 8), g = y - ((88 * u + 183 * v) >> 8), b = y + (454 * u >> 8);
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    return (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
}

/* the number of the colour that is most like this one */
static int nearest(int r, int g, int b) {
    int best = 1 << 30, at = PX_BLACK;
    int up = first[g], down = up - 1;
    while (up < nhave || down >= 0) {
        int i;
        if (up < nhave && (down < 0 || (int)(have[by_green[up]] >> 8 & 0xFF) - g <= g - (int)(have[by_green[down]] >> 8 & 0xFF)))
            i = by_green[up++];
        else
            i = by_green[down--];
        int dg = (int)(have[i] >> 8 & 0xFF) - g, dr = (int)(have[i] >> 16) - r, db = (int)(have[i] & 0xFF) - b;
        int d = 6 * dg * dg;
        if (d >= best) break;           /* and so are all the others */
        d += 3 * dr * dr + 2 * db * db;
        if (d < best) { best = d; at = i; }
    }
    return at;
}

/* The colours the screen has from now on, out of have[] and which[] of n */
static void sort_colours(const uint8_t *which, int n) {
    int count[257];
    memset(count, 0, sizeof(count));
    for (int i = 0; i < n; ++i) ++count[(have[which[i]] >> 8 & 0xFF) + 1];
    for (int g = 0; g < 256; ++g) {
        count[g + 1] += count[g];
        first[g] = (uint8_t)count[g];
    }
    for (int i = 0; i < n; ++i) by_green[count[have[which[i]] >> 8 & 0xFF]++] = which[i];
    nhave = n;
    memset(pairs, 0, PAIRS);
    memset(cells, 0, CELLS);
#ifdef FOS_BIGUI
    memset(halves, 0, sizeof(halves));
#endif
}

/* Our colours into the palette of Canon's screen: all of them, or the free numbers only */
static void load_palette(void) {
    uint32_t *p = vid_get_bitmap_active_palette();
    if (!p) return;
    if (OURS && p != pal_at) {
        if (pal_at) memcpy(pal_at, pal_kept, sizeof(pal_kept));
        memcpy(pal_kept, p, sizeof(pal_kept));
        pal_at = p;
    }
    if (OURS)
        for (int i = 1; i < 256; ++i) p[i] = entry(have[i]);
    else {
        int same = 1;
        for (int i = 0; i < nfree(); ++i) {
            uint32_t e = entry(free_rgb[i]);
            if (p[FREE_BASE + i] != e) same = 0;
            p[FREE_BASE + i] = e;
        }
        if (same) return;
    }
    reload_palette();
    vid_bitmap_refresh();
}

static void fill(int c) {
    uint32_t w = (uint32_t)c * 0x01010101u;
    for (int b = 0; b < 2; ++b) {
        char *at = buffer_at(b);
        for (int y = 0; at && y < ROWS; ++y) {
            volatile uint32_t *d = (volatile uint32_t *)(void *)(at + y * STRIDE);
            for (int x = 0; x < FOS_W / 4; ++x) d[x] = w;
        }
    }
}

/* Canon's palette, or what is in it, is another than the viewfinder's colours were made for */
static uint32_t near_sum;
static uint32_t sum_of(const uint32_t *p) {
    uint32_t s = 0;
#ifdef MF_PALETTE_CANON                 /* one place for all its palettes */
    for (int i = 1; i < 256; ++i) s = (s << 5 | s >> 27) ^ p[i];
#else
    (void)p;
#endif
    return s;
}
static int near_is_old(void) { return pal_near != vid_get_bitmap_active_palette() || near_sum != sum_of(pal_near); }

/* The nearest there are among Canon's */
static void near_colours(void) {
    static uint8_t which[256];
    int n = 0;
    pal_near = vid_get_bitmap_active_palette();
    near_sum = sum_of(pal_near);
    find_solid(pal_near);
    have[PX_BLACK] = 0;
    which[n++] = PX_BLACK;
    for (int i = 0; i < nfree(); ++i) {
        have[FREE_BASE + i] = free_rgb[i];
        which[n++] = (uint8_t)(FREE_BASE + i);
    }
    for (int i = 1; i < 255 && !nfree(); ++i)
        if (pal_near[i] >> 24 == solid) {
            have[i] = from_entry(pal_near[i]);
            which[n++] = (uint8_t)i;
        }
    sort_colours(which, n);
    for (int i = 1; i < 256; ++i) {
        int by = dimmed && film_os ? 5 : 1;
        as[i] = (uint8_t)nearest((int)(rgb[i] >> 16) / by, (int)(rgb[i] >> 8 & 0xFF) / by, (int)(rgb[i] & 0xFF) / by);
    }
    load_palette();
    mf_screen_dirty(0, FOS_H);
}

static void colours(int k) {
    static uint8_t which[256];
    static int dim_was;
    if (!mf_screen_ready()) return;
    if (!film_os) {
        near_colours();
        return;
    }
    if (k < 128) {
        if (!blank) fill(PX_BLACK);
        blank = BLACK;
        return;
    }
    if (!our_own) {
        near_colours();
        if (blank != BLACK_YET) blank = SHOWN;
        return;
    }
    rgb[PX_BLACK] = 0;
    int other = memcmp(have + 1, rgb + 1, 255 * 4) != 0;
    if (other) {
        if (!blank) fill(PX_BLACK);     /* what is there has the numbers of the old ones */
        memcpy(have + 1, rgb + 1, 255 * 4);
        for (int i = 0; i < 255; ++i) which[i] = (uint8_t)(i + 1);
        sort_colours(which, 255);
        for (int i = 1; i < 256; ++i) as[i] = (uint8_t)i;
    }
    if (other || dim_was != dimmed || pal_at != vid_get_bitmap_active_palette()) load_palette();
    dim_was = dimmed;
    if (blank == BLACK_YET) return;
    if (other || blank) mf_screen_dirty(0, FOS_H);
    blank = SHOWN;
}

/* The film OS opens or has closed. The screen is black until it draws; at the end it is Canon's again. */
void mf_screen_film_os(int on) {
    mf_screen_clear();
    if (!mf_screen_ready()) return;
    dimmed = 0;
    pal_near = 0;
    if (on) {
        find_solid(vid_get_bitmap_active_palette());
        film_os = 1;
        blank = BLACK_YET;
        memset(have, 0xFF, sizeof(have));       /* no colour is this: colours() has to load its own */
        fill(PX_BLACK);
        fos_port_palette();
        return;
    }
    film_os = 0;
    blank = SHOWN;
    ntiles = 0;
    fill(PX_CLEAR);
    if (pal_at) memcpy(pal_at, pal_kept, sizeof(pal_kept));
    pal_at = 0;
    reload_palette();
    vid_bitmap_refresh();
}

/* ---- pixels ---- */

static inline int pair(int a, int b) {
    if (a == b) return as[a];
    if (a == IX_CLEAR || a == IX_TILE) return as[b];
    if (b == IX_CLEAR || b == IX_TILE) return as[a];
    uint8_t *p = &pairs[a << 8 | b];
    if (!*p) {
        uint32_t s = (rgb[a] & 0xFEFEFEu) / 2 + (rgb[b] & 0xFEFEFEu) / 2 + (rgb[a] & rgb[b] & 0x010101u);
        *p = (uint8_t)nearest(s >> 16, s >> 8 & 0xFF, s & 0xFF);
    }
    return *p;
}

/* a picture's pixels onto d, a row of the screen (fos_port_tiles): its colours are mixed from the ones there are */
static void tile_row(int row, uint8_t *d) {
    static const int8_t mix[4][4] = { { -15, 1, -11, 5 }, { 9, -7, 13, -3 }, { -9, 7, -13, 3 }, { 15, -1, 11, -5 } };
    int y = row * 2;
    const uint8_t *s = mf_shadow + y * FOS_W;
    for (int i = 0; i < ntiles; ++i) {
        const struct fos_tile *t = &tiles[i];
        if (y < t->y || y >= t->y + t->h) continue;
        const uint16_t *p = t->px + (y - t->y) * t->w - t->x, *q = y + 1 < t->y + t->h ? p + t->w : p;
        int x = t->x < 0 ? 0 : t->x, x1 = t->x + t->w > FOS_W ? FOS_W : t->x + t->w;
        for (; x < x1; ++x) {
            if (s[x] != IX_TILE || s[x + FOS_W] != IX_TILE) continue;
            int m = mix[row & 3][x & 3], a = p[x], b = q[x];
            int r = ((a >> 11) + (b >> 11)) * 4 + 2 + m, g = ((a >> 5 & 63) + (b >> 5 & 63)) * 2 + 1 + m, l = ((a & 31) + (b & 31)) * 4 + 2 + m;
            r = r < 0 ? 0 : r > 255 ? 31 : r >> 3;
            g = g < 0 ? 0 : g > 255 ? 31 : g >> 3;
            l = l < 0 ? 0 : l > 255 ? 31 : l >> 3;
            uint8_t *c = &cells[r << 10 | g << 5 | l];
            if (!*c) *c = (uint8_t)nearest(r << 3 | r >> 2, g << 3 | g >> 2, l << 3 | l >> 2);
            d[x] = *c;
        }
    }
}

/* The IXUS 185's screen has fewer than half these points across (320), and leaves out what is between: thin strokes
 * come and go. So there two and two are one, of the colour between them. */
#ifdef FOS_BIGUI
#define HALVED film_os
static int halved(int a, int b) {       /* two numbers of the screen's */
    if (a == b || !a || !b) return a;
    unsigned key = (unsigned)(a << 8 | b), at = (key ^ key >> 5) % HALVES;
    if (halves[at].key != key) {
        uint32_t s = (have[a] & 0xFEFEFEu) / 2 + (have[b] & 0xFEFEFEu) / 2 + (have[a] & have[b] & 0x010101u);
        halves[at].to = (uint8_t)nearest(s >> 16, s >> 8 & 0xFF, s & 0xFF);
        halves[at].key = (uint16_t)key;
    }
    return halves[at].to;
}
#else
#define HALVED 0
#define halved(a, b) (a)
#endif

/* A photograph in Canon's colours: they are few, so it is mixed from them */
static void photo_row(int row, uint8_t *d) {
    static const int8_t mix[4][4] = { { -30, 2, -22, 10 }, { 18, -14, 26, -6 }, { -18, 14, -26, 6 }, { 30, -2, 22, -10 } };
    const uint8_t *a = mf_shadow + row * 2 * FOS_W, *b = a + FOS_W;
    for (int x = 0; x < FOS_W; ++x) {
        uint32_t p = rgb[a[x]], q = rgb[b[x]];
        int m = mix[row & 3][x >> 1 & 3], by = dimmed ? 10 : 2;
        int r = (int)((p >> 16) + (q >> 16)) / by + m, g = (int)((p >> 8 & 0xFF) + (q >> 8 & 0xFF)) / by + m, l = (int)((p & 0xFF) + (q & 0xFF)) / by + m;
        r = r < 0 ? 0 : r > 255 ? 31 : r >> 3;
        g = g < 0 ? 0 : g > 255 ? 31 : g >> 3;
        l = l < 0 ? 0 : l > 255 ? 31 : l >> 3;
        uint8_t *c = &cells[r << 10 | g << 5 | l];
        if (!*c) *c = (uint8_t)nearest(r << 3 | r >> 2, g << 3 | g >> 2, l << 3 | l >> 2);
        d[x] = *c;
    }
}

/* row (of the screen) as it has to be */
static void compose(int row, uint32_t *line) {
    if (MIXED) {
        photo_row(row, (uint8_t *)line);
        return;
    }
    const uint32_t *a = (const uint32_t *)(const void *)(mf_shadow + row * 2 * FOS_W), *b = a + FOS_W / 4;
    for (int x = 0; x < FOS_W / 4; ++x) {
        uint32_t p = a[x], q = b[x];
        if (p == q && (OURS || !p)) line[x] = p;
        else line[x] = (uint32_t)pair(p & 0xFF, q & 0xFF) | (uint32_t)pair(p >> 8 & 0xFF, q >> 8 & 0xFF) << 8 |
                       (uint32_t)pair(p >> 16 & 0xFF, q >> 16 & 0xFF) << 16 | (uint32_t)pair(p >> 24, q >> 24) << 24;
    }
    if (ntiles) tile_row(row, (uint8_t *)line);
    if (!HALVED) return;
    uint8_t *l = (uint8_t *)line;
    for (int x = 0; x < FOS_W; x += 2) l[x] = l[x + 1] = (uint8_t)halved(l[x], l[x + 1]);
}

static void put_row(int row) {
    uint32_t line[FOS_W / 4];
    volatile uint32_t *d[2];
    int nd = 0;
    for (int b = 0; b < 2; ++b)
        if (buffer_at(b)) d[nd++] = (volatile uint32_t *)(void *)(buffer_at(b) + row * STRIDE);
    compose(row, line);
    if (film_os) {
        for (int b = 0; b < nd; ++b)
            for (int x = 0; x < FOS_W / 4; ++x) d[b][x] = line[x];
        return;
    }
    /* among Canon's: only where something of ours is, or was */
    uint32_t *seen = drawn + row * ((FOS_W + 31) / 32);
    for (int x = 0; x < FOS_W / 4; ++x) {
        uint32_t w = line[x], bit = 1u << (x * 4 & 31), *s = &seen[x / 8];
        if (!w && !(*s & bit * 15)) continue;
        for (int i = 0; i < 4; ++i, w >>= 8, bit <<= 1) {
            if (!(w & 0xFF) && !(*s & bit)) continue;
            for (int b = 0; b < nd; ++b) ((volatile uint8_t *)&d[b][x])[i] = (uint8_t)w;
            if (w & 0xFF) *s |= bit;
            else *s &= ~bit;
        }
    }
}

/* Has Canon drawn over it? Every eighth pixel of every 16th row, others each time: Canon may have drawn while
 * put_row did, and be left on a row or two */
static void look(void) {
    static int turn, next;
    int now = (int)get_tick_count();
    if (now - next < 0) return;
    next = now + 20;
    turn = (turn + 7) & 15;
    const volatile uint8_t *at = (const volatile uint8_t *)bitmap_buffer[active_bitmap_buffer & 1];
    if (!OURS || vid_get_bitmap_active_palette() != pal_at) load_palette();     /* Canon has gone over to another, or
                                                                                     * has loaded its own again */
    for (int row = turn; row < ROWS; row += 16) {
        const uint8_t *a = mf_shadow + row * 2 * FOS_W, *b = a + FOS_W;
        if (MIXED && !blank) {
            uint32_t line[FOS_W / 4];
            int x = 4;
            photo_row(row, (uint8_t *)line);
            while (x < FOS_W && at[row * STRIDE + x] == ((const uint8_t *)line)[x]) x += 8;
            if (x < FOS_W) mf_screen_dirty(row * 2 - 24, row * 2 + 26);
            continue;
        }
        for (int x = 4; x < FOS_W; x += 8) {
            int want = blank ? PX_BLACK : pair(a[x], b[x]);
            if (HALVED && !blank) {
                if (a[x + 1] == IX_TILE && b[x + 1] == IX_TILE) continue;
                want = halved(want, pair(a[x + 1], b[x + 1]));
            }
            if ((!want && !film_os) || (a[x] == IX_TILE && b[x] == IX_TILE && !blank)) continue;
            if (at[row * STRIDE + x] == want) continue;
            if (blank) {
                fill(PX_BLACK);
                return;
            }
            mf_screen_dirty(row * 2 - 24, row * 2 + 26);
            break;
        }
    }
}

void mf_screen_flush(void) {
    if (!mf_shadow || !mf_screen_ready() || suspended()) return;
    if (!OURS && near_is_old()) {
        if (photo_pal) fos_port_photo(photo_pal, photo_n, photo_k);
        else fos_port_palette();
    }
    if (blank == BLACK_YET && dirty1 > dirty0) blank = SHOWN;
    if (dirty1 <= dirty0 || blank) look();
    if (dirty1 <= dirty0 || blank) return;
    int y0 = dirty0 / 2, y1 = (dirty1 + 1) / 2;
    dirty0 = FOS_H;
    dirty1 = 0;
    int t0 = (int)get_tick_count();
    for (int row = y0; row < y1; ++row) put_row(row);
    t_convert += (int)get_tick_count() - t0;
    ++n_flush;
}

/* Canon draws its whole screen again: over what was ours, too */
void mf_screen_clear(void) {
    if (!mf_shadow) return;
    memset(mf_shadow, IX_CLEAR, FOS_W * FOS_H);
    dirty0 = FOS_H;
    dirty1 = 0;
    if (!mf_screen_ready() || film_os) return;
    for (int row = 0; row < ROWS; ++row) put_row(row);
    vid_bitmap_refresh();
}

/* ---- the sharp screen: there is none ---- */

int mf_screen_is_sharp(void) { return 0; }
int mf_screen_sharp(int on) { (void)on; return 0; }
