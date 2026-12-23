/* The lens of the camera put right in the darkroom's prints (fos_lens.h).
 *
 * The figures are those of the Lensfun database for this lens (data/db/compact-canon.xml, "Canon G7 X &
 * compatibles"), measured by its contributors and published under CC BY-SA 3.0: https://lensfun.github.io.
 *
 *   distortion  "ptlens": a point at r in the print is at r (a r^3 + b r^2 + c r + 1 - a - b - c) in the RAW,
 *               with r = 1 at the middle of the long sides
 *   vignetting  "pa": the RAW has 1 + k1 r^2 + k2 r^4 + k3 r^6 of the light, with r = 1 in its corners
 *
 * The print is what fills the frame: as much of the RAW as there is without an edge of it to be seen. */

#include <math.h>
#include <string.h>
#include "fos_lens.h"

struct bend { float focal, a, b, c; };
struct dark { float focal, fstop, k1, k2, k3; };

static const struct bend g7x_bend[] = {
    { 8.8f, 0.03872f, -0.15563f, 0.02544f }, { 10.2f, 0.02069f, -0.08948f, -0.00758f },
    { 12.8f, 0.00157f, -0.01787f, -0.04424f }, { 18.1f, 0, -0.01038f, 0 },
    { 31.0f, 0, 0.00302f, 0 }, { 36.8f, 0, 0.00625f, 0 },
};
static const struct dark g7x_dark[] = {
    { 8.8f, 1.8f, -0.2553f, -0.1170f, -0.7056f }, { 8.8f, 2.5f, 0.0116f, -0.3654f, -0.7260f },
    { 8.8f, 3.5f, -0.0396f, -0.0536f, -0.9917f }, { 8.8f, 5.0f, -0.2345f, 0.8117f, -1.6607f },
    { 8.8f, 11.0f, -0.3502f, 1.3201f, -2.0550f },
    { 12.2f, 2.2f, -0.9433f, 1.5959f, -1.1783f }, { 12.2f, 3.2f, -0.0705f, -0.0631f, -0.2402f },
    { 12.2f, 4.5f, -0.3210f, 0.6479f, -0.6690f }, { 12.2f, 6.3f, -0.3130f, 0.5326f, -0.4661f },
    { 12.2f, 9.0f, -0.2301f, 0.2070f, -0.1677f }, { 12.2f, 11.0f, -0.2130f, 0.1342f, -0.0993f },
    { 16.8f, 2.5f, -0.5504f, 0.5311f, -0.3166f }, { 16.8f, 3.5f, -0.0703f, -0.1104f, -0.1004f },
    { 16.8f, 5.0f, -0.2687f, 0.5568f, -0.4949f }, { 16.8f, 7.1f, -0.2001f, 0.2552f, -0.1775f },
    { 16.8f, 10.0f, -0.1708f, 0.1409f, -0.0725f }, { 16.8f, 11.0f, -0.1797f, 0.1623f, -0.0873f },
    { 23.4f, 2.8f, -0.3289f, 0.9280f, -0.8241f }, { 23.4f, 4.0f, -0.1598f, 0.2689f, -0.2806f },
    { 23.4f, 5.6f, -0.1551f, 0.1893f, -0.1145f }, { 23.4f, 8.0f, -0.1492f, 0.1581f, -0.0767f },
    { 23.4f, 11.0f, -0.1533f, 0.1661f, -0.0794f },
    { 36.8f, 2.8f, -0.1704f, -0.2258f, 0.0705f }, { 36.8f, 4.0f, -0.1958f, 0.4549f, -0.4959f },
    { 36.8f, 5.6f, -0.2475f, 0.3334f, -0.2460f }, { 36.8f, 8.0f, -0.1842f, 0.0868f, -0.0198f },
    { 36.8f, 11.0f, -0.1869f, 0.0890f, -0.0178f },
};
#define N_BEND ((int)(sizeof(g7x_bend) / sizeof(g7x_bend[0])))
#define N_DARK ((int)(sizeof(g7x_dark) / sizeof(g7x_dark[0])))

#define CORNER2 3.25f                   /* a 3:2 frame's corner: 1.5^2 + 1^2, in half short sides */
#define MOST_GAIN 2.5f                  /* noise is brightened, too */

static float mix(float a, float b, float t) { return a + (b - a) * t; }

static float bent(const struct bend *m, float r) {
    return ((m->a * r + m->b) * r + m->c) * r + 1 - m->a - m->b - m->c;
}

/* the light left at r2 (of the RAW's corner) at one of the focal lengths measured, from line i of its table on */
static float light_at(int i, float fstop, float r2) {
    int j = i;
    while (j + 1 < N_DARK && g7x_dark[j + 1].focal == g7x_dark[i].focal && g7x_dark[j].fstop < fstop) ++j;
    float v[2], t = 1;
    if (j > i) t = (fstop - g7x_dark[j - 1].fstop) / (g7x_dark[j].fstop - g7x_dark[j - 1].fstop);
    if (t > 1) t = 1;
    for (int k = 0; k < 2; ++k) {
        const struct dark *m = &g7x_dark[k || j == i ? j : j - 1];
        v[k] = 1 + ((m->k3 * r2 + m->k2) * r2 + m->k1) * r2;
    }
    return mix(v[0], v[1], t);
}

static float light(float focal, float fstop, float r2) {
    int lo = 0, hi = 0;
    for (int i = 0; i < N_DARK; ++i)
        if (!i || g7x_dark[i].focal != g7x_dark[i - 1].focal) {
            hi = i;
            if (g7x_dark[i].focal >= focal) break;
            lo = i;
        }
    if (hi == lo) return light_at(lo, fstop, r2);
    float t = (focal - g7x_dark[lo].focal) / (g7x_dark[hi].focal - g7x_dark[lo].focal);
    return t <= 0 ? light_at(lo, fstop, r2) : mix(light_at(lo, fstop, r2), light_at(hi, fstop, r2), t);
}

int fos_lens_set(struct fos_lens *l, const char *model, float focal, float fstop) {
    memset(l, 0, sizeof(*l));
    if (!model || strcmp(model, "Canon PowerShot G7 X Mark II") != 0) return 0;
    if (!(focal > 8 && focal < 38) || !(fstop > 1 && fstop < 23)) return 0;
    struct bend m = g7x_bend[0];
    if (focal >= g7x_bend[N_BEND - 1].focal) m = g7x_bend[N_BEND - 1];
    else
        for (int i = 1; i < N_BEND; ++i) {
            const struct bend *p = &g7x_bend[i - 1], *q = &g7x_bend[i];
            if (focal < p->focal || focal >= q->focal) continue;
            float t = (focal - p->focal) / (q->focal - p->focal);
            m.a = mix(p->a, q->a, t);
            m.b = mix(p->b, q->b, t);
            m.c = mix(p->c, q->c, t);
        }
    /* The scale at which the print's edge touches the RAW's: at the middle of a long side where the lens bows
     * lines outwards, in the corners where it bows them inwards. An edge's point is out by its longer way. */
    float scale = 1;
    for (int pass = 0; pass < 8; ++pass) {
        float most = 0;
        for (int i = 0; i <= 16; ++i) {
            float along = scale * sqrtf(1 + i * i * (2.25f / 256)), side = scale * sqrtf(2.25f + i * i * (1.0f / 256));
            float a = bent(&m, along), b = bent(&m, side);
            if (a > most) most = a;
            if (b > most) most = b;
        }
        scale /= scale * most;
    }
    for (int i = 0; i < LENS_STEPS + 2; ++i) {
        float r2 = i * (1.0f / LENS_STEPS), k = scale * bent(&m, scale * sqrtf(r2 * CORNER2));
        float g = light(focal, fstop, r2 * k * k);
        g = g > 1 / MOST_GAIN ? 1 / g : MOST_GAIN;
        if (g < 1) g = 1;
        l->warp[i] = (uint16_t)(k * 32768 + 0.5f);
        l->gain[i] = (uint16_t)(g * 4096 + 0.5f);
    }
    l->on = 1;
    return 1;
}

/* ---- the rows ----
 *
 * A row of the print is a curve in the RAW. It is made in two steps, each of 4 pixels to one (Catmull and Rom's
 * cubic, which keeps a print sharp): first the picture along that curve, a pixel for each of the RAW's columns,
 * from the 4 rows about it; then the print's row from the 4 pixels of that about each of its own. Where the
 * curve is, and the brightening, is worked out every 8th pixel, and lies on a straight line between.
 *
 * The rows kept are 11 + 11 + 10 bits a pixel, by the square root of the light: that is finer than the
 * sensor's own noise from the darkest to the brightest. */

#define NODE 8
#define PHASES 32
#define PAD 4

struct fos_warp {
    const struct fos_lens *l;
    uint32_t *ring;
    int rows, w, h, in, out, need;      /* need: rows that must be in for the next one out */
    int floor, black;                   /* the darkest value kept; what is black */
    uint32_t to_step;                   /* the square of a distance to LENS_STEPS, << 24 */
    int16_t weight[PHASES][4];
    uint16_t lo[4096], hi[4096], back[4096];
    int nodes, *sx, *sy, *gain;
    int16_t *v;                         /* the first step's row, PAD pixels more at each end */
};

static int nodes_of(int w) { return (w + NODE - 1) / NODE + 1; }

int fos_warp_bytes(int w) {
    return (int)sizeof(struct fos_warp) + nodes_of(w) * 3 * (int)sizeof(int) + (w + 2 * PAD) * 3 * 2;
}

static uint32_t to_step(int w, int h) {
    return (uint32_t)(((uint64_t)LENS_STEPS << 48) / ((uint64_t)(w * w + h * h) << 8) >> 8);
}

/* the place in the RAW, in 1/256 pixel, of the print's pixel x (which may be past the edge) of row y */
static int place(const struct fos_lens *l, uint32_t ts, int w, int h, int x, int y, int *sx, int *sy) {
    const int X = 2 * x + 1 - w, Y = 2 * y + 1 - h;
    uint32_t t = (uint32_t)(((uint64_t)(uint32_t)(X * X + Y * Y) * ts) >> 24);      /* 8 bits below the point */
    if (t > LENS_STEPS << 8) t = LENS_STEPS << 8;
    int i = (int)(t >> 8), f = (int)(t & 255);
    int k = l->warp[i] + (((l->warp[i + 1] - l->warp[i]) * f) >> 8);
    *sx = ((X * k) >> 8) + (w - 1) * 128;
    *sy = ((Y * k) >> 8) + (h - 1) * 128;
    return l->gain[i] + (((l->gain[i + 1] - l->gain[i]) * f) >> 8);
}

int fos_warp_rows(const struct fos_lens *l, int w, int h) {
    uint32_t ts = to_step(w, h);
    int most = 0, newest = 0;
    for (int y = 0; y < h; ++y) {
        int lo = h, hi = y;
        for (int i = 0; i <= 8; ++i) {          /* the row is the same on both sides of the middle */
            int sx, sy;
            place(l, ts, w, h, i * (w / 2) / 8, y, &sx, &sy);
            if ((sy >> 8) - 1 < lo) lo = (sy >> 8) - 1;
            if ((sy >> 8) + 2 > hi) hi = (sy >> 8) + 2;
        }
        if (lo < 0) lo = 0;
        if (hi > newest) newest = hi;
        if (newest - lo > most) most = newest - lo;
    }
    return most + 1 + 2;                        /* 2 more for what lies between the places looked at */
}

static void look_ahead(struct fos_warp *p) {
    const int y = p->out;
    int hi = y;
    for (int i = 0; i < p->nodes; ++i) {
        p->gain[i] = place(p->l, p->to_step, p->w, p->h, i * NODE, y, &p->sx[i], &p->sy[i]);
        int r = ((p->sy[i] + 4) >> 8) + 2;
        if (r > hi) hi = r;
    }
    p->need = hi < p->h ? hi + 1 : p->h;
}

struct fos_warp *fos_warp_begin(void *mem, uint32_t *ring, int rows, const struct fos_lens *l, int w, int h, int black, int under) {
    struct fos_warp *p = mem;
    memset(p, 0, sizeof(*p));
    p->l = l;
    p->ring = ring;
    p->rows = rows;
    p->w = w;
    p->h = h;
    p->black = black;
    p->floor = black > under ? black - under : 0;
    p->nodes = nodes_of(w);
    p->sx = (int *)(p + 1);
    p->sy = p->sx + p->nodes;
    p->gain = p->sy + p->nodes;
    p->v = (int16_t *)(p->gain + p->nodes);
    p->to_step = to_step(w, h);
    const float range = (float)(65535 - p->floor);
    for (int i = 0; i < 4096; ++i) {
        p->lo[i] = (uint16_t)(sqrtf((i * 4 + 2) / range) * 2046 + 0.5f);
        float v = (i * 16 + 8) / range;
        p->hi[i] = (uint16_t)(v < 1 ? sqrtf(v) * 2046 + 0.5f : 2046);
        v = i * (1.0f / 4092);
        p->back[i] = (uint16_t)(v < 1 ? v * v * range + 0.5f : range);
    }
    for (int i = 0; i < PHASES; ++i) {
        float t = i / (float)PHASES;
        int a = -(int)(64 * t * (0.5f - t * (1 - 0.5f * t)) + 0.5f), d = -(int)(64 * t * t * (0.5f - 0.5f * t) + 0.5f);
        int c = (int)(64 * t * (0.5f + t * (2 - 1.5f * t)) + 0.5f);
        p->weight[i][0] = (int16_t)a;
        p->weight[i][1] = (int16_t)(64 - a - c - d);
        p->weight[i][2] = (int16_t)c;
        p->weight[i][3] = (int16_t)d;
    }
    look_ahead(p);
    return p;
}

int fos_warp_taken(const struct fos_warp *p) { return p->in; }
int fos_warp_ready(const struct fos_warp *p) { return p->out < p->h && p->in >= p->need; }

void fos_warp_put(struct fos_warp *p, const uint16_t *row) {
    const uint16_t *lo = p->lo, *hi = p->hi;
    const int floor = p->floor;
    uint32_t *o = p->ring + p->in % p->rows * p->w;
#define KEPT(v) ((v) < 0 ? 0u : (v) < 16384 ? lo[(v) >> 2] : hi[(v) >> 4])
    for (uint32_t *e = o + p->w; o < e; ++o, row += 3) {
        const int r = row[0] - floor, g = row[1] - floor, b = row[2] - floor;
        *o = KEPT(r) | KEPT(g) << 11 | ((KEPT(b) + 1) >> 1) << 22;
    }
#undef KEPT
    ++p->in;
}

static const uint32_t *kept_row(const struct fos_warp *p, int r) {
    if (r < p->in - p->rows) r = p->in - p->rows;       /* (never, with fos_warp_rows() of them) */
    if (r >= p->in) r = p->in - 1;
    return p->ring + (r < 0 ? 0 : r) % p->rows * p->w;
}

/* the first step: columns c0 .. c1 - 1, at rows sy + (c - c0) step, in 1/65536 */
static __attribute__((noinline)) void along(struct fos_warp *p, int c0, int c1, int sy, int step) {
    int16_t *v = p->v + 3 * (c0 + PAD);
    const uint32_t *r0 = NULL, *r1 = NULL, *r2 = NULL, *r3 = NULL;
    int at = -1000000;
    sy += 4 << 8;                       /* to the nearest of the PHASES */
    for (int c = c0; c < c1; ++c, sy += step, v += 3) {
        int row = sy >> 16;
        if (row != at) {
            at = row;
            r0 = kept_row(p, row - 1);
            r1 = kept_row(p, row);
            r2 = kept_row(p, row + 1);
            r3 = kept_row(p, row + 2);
        }
        const int16_t *w = p->weight[(sy >> 11) & (PHASES - 1)];
        const int w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3];
        const uint32_t a = r0[c], b = r1[c], d = r2[c], e = r3[c];
        v[0] = (int16_t)(((int)(a & 2047) * w0 + (int)(b & 2047) * w1 + (int)(d & 2047) * w2 + (int)(e & 2047) * w3) >> 3);
        v[1] = (int16_t)(((int)(a >> 11 & 2047) * w0 + (int)(b >> 11 & 2047) * w1 + (int)(d >> 11 & 2047) * w2 + (int)(e >> 11 & 2047) * w3) >> 3);
        v[2] = (int16_t)(((int)(a >> 22) * w0 + (int)(b >> 22) * w1 + (int)(d >> 22) * w2 + (int)(e >> 22) * w3) >> 2);
    }
}

/* the second: n of the print's pixels, from place sx on, each step further (1/65536) */
static __attribute__((noinline)) void across(const struct fos_warp *p, uint16_t *o, int n, int sx, int step, int gain, int gstep) {
    const uint16_t *back = p->back;
    const int floor = p->floor, black = p->black;
    sx += 4 << 8;
    for (; n > 0; --n, sx += step, gain += gstep, o += 3) {
        const int16_t *v = p->v + 3 * ((sx >> 16) - 1 + PAD), *w = p->weight[(sx >> 11) & (PHASES - 1)];
        const int w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3], g = gain >> 8;
        for (int c = 0; c < 3; ++c, ++v) {
            int s = (v[0] * w0 + v[3] * w1 + v[6] * w2 + v[9] * w3 + 128) >> 8;
            s = s < 0 ? 0 : s > 4095 ? 4095 : s;
            s = back[s] + floor - black;
            s = black + (int)((s * (int64_t)g) >> 12);
            o[c] = (uint16_t)(s < 0 ? 0 : s > 65535 ? 65535 : s);
        }
    }
}

void fos_warp_get(struct fos_warp *p, uint16_t *row) {
    const int w = p->w, *sx = p->sx, *sy = p->sy;
    /* the columns there are, between the first one needed and the last */
    int from = (sx[0] >> 8) - 1, to = (sx[p->nodes - 1] >> 8) + 4;
    if (from < 0) from = 0;
    if (to > w) to = w;
    int c = from;
    for (int i = 0; i + 1 < p->nodes && c < to; ++i) {
        int end = i + 2 < p->nodes ? (sx[i + 1] + 255) >> 8 : to;
        if (end > to) end = to;
        if (end <= c) continue;
        int step = ((sy[i + 1] - sy[i]) * 65536) / (sx[i + 1] - sx[i]);
        along(p, c, end, sy[i] * 256 + (c * 256 - sx[i]) * (step >> 8), step);
        c = end;
    }
    for (int i = 1; i <= PAD; ++i) {
        memcpy(p->v + 3 * (from + PAD - i), p->v + 3 * (from + PAD), 6);
        memcpy(p->v + 3 * (to + PAD - 1 + i), p->v + 3 * (to + PAD - 1), 6);
    }
    for (int i = 0; i * NODE < w; ++i) {
        int n = w - i * NODE < NODE ? w - i * NODE : NODE;
        across(p, row + 3 * i * NODE, n, sx[i] * 256, (sx[i + 1] - sx[i]) * (256 / NODE), p->gain[i] * 256,
               (p->gain[i + 1] - p->gain[i]) * (256 / NODE));
    }
    if (++p->out < p->h) look_ahead(p);
}
