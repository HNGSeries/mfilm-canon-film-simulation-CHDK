#include "mfilm_jpgdec.h"

#include <string.h>

static const uint8_t ZZ[64] = {
     0, 1, 8,16, 9, 2, 3,10,17,24,32,25,18,11, 4, 5,
    12,19,26,33,40,48,41,34,27,20,13, 6, 7,14,21,28,
    35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,
    58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63
};

/* c(u) * cos((2x + 1) u pi / 16) / 2 in Q12, row = u, column = x */
static const int16_t IDCT[8][8] = {
    { 1448, 1448, 1448, 1448, 1448, 1448, 1448, 1448 },
    { 2009, 1703, 1138,  400, -400,-1138,-1703,-2009 },
    { 1892,  784, -784,-1892,-1892, -784,  784, 1892 },
    { 1703, -400,-2009,-1138, 1138, 2009,  400,-1703 },
    { 1448,-1448,-1448, 1448, 1448,-1448,-1448, 1448 },
    { 1138,-2009,  400, 1703,-1703, -400, 2009,-1138 },
    {  784,-1892, 1892, -784, -784, 1892,-1892,  784 },
    {  400,-1138, 1703,-2009, 2009,-1703, 1138, -400 }
};

static int u16be(const uint8_t *p) { return (p[0] << 8) | p[1]; }

static int build(mf_jd_huff_t *h, const uint8_t *bits, const uint8_t *vals, int n) {
    int32_t code = 0;
    int k = 0;
    memset(h, 0, sizeof(*h));
    for (int i = 0; i < n; ++i) h->vals[i] = vals[i];
    for (int len = 1; len <= 16; ++len) {
        int c = bits[len - 1];
        h->valoff[len] = k - code;
        if (code + c > (1 << len)) return 0;
        for (int i = 0; i < c; ++i, ++code, ++k) {
            if (len > 8) continue;
            int first = code << (8 - len);
            for (int j = 0; j < (1 << (8 - len)); ++j) {
                h->look_len[first + j] = (uint8_t)len;
                h->look_sym[first + j] = vals[k];
            }
        }
        h->maxcode[len] = c ? code - 1 : -1;
        code <<= 1;
    }
    h->ok = 1;
    return 1;
}

static void fill(mf_jpgdec_t *d) {
    while (d->bitcnt <= 24) {
        uint32_t b = 0;
        if (d->hit_marker) {
            if (d->pad < 1000) d->pad++;
        } else {
            if (d->p >= d->end) {
                d->hit_marker = 1;
            } else {
                b = *d->p;
                if (b == 0xFF) {
                    if (d->p + 1 < d->end && d->p[1] == 0x00) d->p += 2;
                    else { d->hit_marker = 1; b = 0; }
                } else {
                    d->p++;
                }
            }
        }
        d->bitbuf |= b << (24 - d->bitcnt);     /* after a marker: zero bits, as libjpeg does */
        d->bitcnt += 8;
    }
}

static int get_bits(mf_jpgdec_t *d, int n) {
    if (n == 0) return 0;
    fill(d);
    int v = (int)(d->bitbuf >> (32 - n));
    d->bitbuf <<= n;
    d->bitcnt -= n;
    return v;
}

static int huff(mf_jpgdec_t *d, const mf_jd_huff_t *h) {
    fill(d);
    int i = (int)(d->bitbuf >> 24);
    int len = h->look_len[i];
    if (len) {
        d->bitbuf <<= len;
        d->bitcnt -= len;
        return h->look_sym[i];
    }
    for (len = 9; len <= 16; ++len) {
        int32_t code = (int32_t)(d->bitbuf >> (32 - len));
        if (h->maxcode[len] >= 0 && code <= h->maxcode[len]) {
            d->bitbuf <<= len;
            d->bitcnt -= len;
            return h->vals[(code + h->valoff[len]) & 255];
        }
    }
    return -1;
}

static int extend(int v, int n) {
    return (n && v < (1 << (n - 1))) ? v - (1 << n) + 1 : v;
}

static int clamp_coef(int v) { return v > 32767 ? 32767 : (v < -32768 ? -32768 : v); }

static int block(mf_jpgdec_t *d, int c, uint8_t *out) {
    const mf_jd_huff_t *hd = &d->dc[d->comp_dc[c]], *ha = &d->ac[d->comp_ac[c]];
    const uint8_t *q = d->qt[d->comp_q[c]];
    int32_t *k = d->coef;
    memset(k, 0, sizeof(d->coef));
    int s = huff(d, hd);
    if (s < 0 || s > 11) return 0;
    d->prev_dc[c] = clamp_coef(d->prev_dc[c] + extend(get_bits(d, s), s));
    k[0] = clamp_coef(d->prev_dc[c] * q[0]);
    int last = 0;
    for (int i = 1; i < 64; ++i) {
        int rs = huff(d, ha);
        if (rs < 0) return 0;
        int r = rs >> 4;
        s = rs & 15;
        if (s == 0) {
            if (r != 15) break;
            i += 15;
            continue;
        }
        i += r;
        if (i > 63 || s > 10) return 0;
        k[ZZ[i]] = clamp_coef(extend(get_bits(d, s), s) * q[i]);
        last = i;
    }
    if (last == 0) {                            /* flat block */
        int v = ((k[0] + 4) >> 3) + 128;
        memset(out, v < 0 ? 0 : (v > 255 ? 255 : v), 64);
        return 1;
    }
    /* |coef| <= 2^15 and the rows of IDCT sum below 2^13.5: both passes stay inside 32 bits once the
     * first one is cut back by 9 bits and clamped */
    int32_t t[64];
    for (int v = 0; v < 8; ++v) {
        const int32_t *kr = k + v * 8;
        int any = 0;
        for (int u = 0; u < 8; ++u) any |= kr[u];
        for (int x = 0; x < 8; ++x) {
            int32_t a = 0;
            if (any)
                for (int u = 0; u < 8; ++u) a += kr[u] * IDCT[u][x];
            a = (a + 256) >> 9;
            t[v * 8 + x] = a > 131071 ? 131071 : (a < -131071 ? -131071 : a);
        }
    }
    for (int x = 0; x < 8; ++x)
        for (int y = 0; y < 8; ++y) {
            int32_t a = 0;
            for (int v = 0; v < 8; ++v) a += t[v * 8 + x] * IDCT[v][y];
            a = ((a + (1 << 14)) >> 15) + 128;
            out[y * 8 + x] = (uint8_t)(a < 0 ? 0 : (a > 255 ? 255 : a));
        }
    return 1;
}

/* Markers up to and including SOS. Returns 1 with the decoder at the first entropy-coded byte. */
static int headers(mf_jpgdec_t *d, const uint8_t *data, size_t size) {
    const uint8_t *p = data, *end = data + size;
    int sof = 0;
    memset(d, 0, sizeof(*d));
    if (size < 4 || p[0] != 0xFF || p[1] != 0xD8) return 0;
    p += 2;
    while (end - p >= 4) {
        if (p[0] != 0xFF) return 0;
        int m = p[1];
        if (m == 0xFF) { ++p; continue; }
        int len = u16be(p + 2);
        const uint8_t *s = p + 4, *e = p + 2 + len;
        if (len < 2 || e > end) return 0;
        if (m == 0xDB) {
            while (e - s >= 65) {
                int id = s[0];
                if (id > 3) return 0;           /* 16-bit tables are not baseline */
                memcpy(d->qt[id], s + 1, 64);
                d->qt_ok[id] = 1;
                s += 65;
            }
        } else if (m == 0xC4) {
            while (e - s >= 17) {
                int tc = s[0] >> 4, th = s[0] & 15, n = 0;
                if (tc > 1 || th > 1) return 0;
                for (int i = 0; i < 16; ++i) n += s[1 + i];
                if (n > 256 || e - s < 17 + n) return 0;
                if (!build(tc ? &d->ac[th] : &d->dc[th], s + 1, s + 17, n)) return 0;
                s += 17 + n;
            }
        } else if (m == 0xC0 || m == 0xC1) {
            if (e - s < 15 || s[0] != 8 || s[5] != 3) return 0;
            d->height = u16be(s + 1);
            d->width = u16be(s + 3);
            for (int i = 0; i < 3; ++i) {
                d->comp_id[i] = s[6 + 3 * i];
                d->comp_h[i] = s[7 + 3 * i] >> 4;
                d->comp_v[i] = s[7 + 3 * i] & 15;
                d->comp_q[i] = s[8 + 3 * i] & 3;
            }
            if (d->comp_h[0] < 1 || d->comp_h[0] > 2 || d->comp_v[0] < 1 || d->comp_v[0] > d->comp_h[0] ||
                d->comp_h[1] != 1 || d->comp_v[1] != 1 || d->comp_h[2] != 1 || d->comp_v[2] != 1) return 0;
            sof = d->width > 0 && d->height > 0;
        } else if (m == 0xC2 || (m > 0xC4 && m < 0xD0 && m != 0xC8 && m != 0xCC)) {
            return 0;                           /* progressive, lossless, arithmetic */
        } else if (m == 0xDD) {
            if (e - s < 2) return 0;
            d->restart = u16be(s);
        } else if (m == 0xDA) {
            if (!sof || e - s < 10 || s[0] != 3) return 0;
            for (int i = 0; i < 3; ++i) {
                if (s[1 + 2 * i] != d->comp_id[i]) return 0;
                d->comp_dc[i] = (s[2 + 2 * i] >> 4) & 1;
                d->comp_ac[i] = s[2 + 2 * i] & 1;
                if (!d->dc[d->comp_dc[i]].ok || !d->ac[d->comp_ac[i]].ok || !d->qt_ok[d->comp_q[i]]) return 0;
            }
            d->p = e;
            d->end = end;
            return 1;
        }
        p = e;
    }
    return 0;
}

int mf_jpg_info(mf_jpgdec_t *d, const uint8_t *data, size_t size, int *width, int *height) {
    if (!headers(d, data, size)) return 0;
    *width = d->width;
    *height = d->height;
    return 1;
}

static const uint8_t BAYER[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

uint16_t mf_dither565(int r, int g, int b, int x, int y) {
    int t = BAYER[y & 3][x & 3];
    r += t >> 1;                                /* 0 .. 7 against 3 lost bits */
    g += t >> 2;                                /* 0 .. 3 against 2 lost bits */
    b += t >> 1;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return MF_RGB565(r, g, b);
}

static int clamp8(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

/* Skip to just after the next RSTn. Returns 0 when there is none. */
static int do_restart(mf_jpgdec_t *d) {
    const uint8_t *p = d->p;
    while (d->end - p >= 2 && !(p[0] == 0xFF && p[1] >= 0xD0 && p[1] <= 0xD7)) {
        if (p[0] == 0xFF && p[1] == 0xD9) return 0;
        ++p;
    }
    if (d->end - p < 2) return 0;
    d->p = p + 2;
    d->bitbuf = 0;
    d->bitcnt = 0;
    d->hit_marker = 0;
    d->pad = 0;
    d->prev_dc[0] = d->prev_dc[1] = d->prev_dc[2] = 0;
    return 1;
}

int mf_jpg_decode(mf_jpgdec_t *d, const uint8_t *data, size_t size, uint16_t *out, int stride,
                  int cap_w, int cap_h, int dither) {
    if (!headers(d, data, size)) return 0;
    if (d->width > cap_w || d->height > cap_h || cap_w > stride) return 0;
    int hs = d->comp_h[0], vs = d->comp_v[0];
    int mw = 8 * hs, mh = 8 * vs, left = d->restart;
    for (int my = 0; my < d->height; my += mh) {
        for (int mx = 0; mx < d->width; mx += mw) {
            if (d->restart && left-- == 0) {
                if (!do_restart(d)) return 0;
                left = d->restart - 1;
            }
            for (int i = 0; i < hs * vs; ++i)
                if (!block(d, 0, d->y[i])) return 0;
            if (!block(d, 1, d->cb) || !block(d, 2, d->cr)) return 0;
            if (d->pad > 8) return 0;           /* the scan ended early: only zero bits since */
            for (int y = 0; y < mh && my + y < d->height; ++y) {
                uint16_t *row = out + (size_t)(my + y) * (size_t)stride + mx;
                for (int x = 0; x < mw && mx + x < d->width; ++x) {
                    int yy = d->y[(y >> 3) * hs + (x >> 3)][(y & 7) * 8 + (x & 7)];
                    int ci = (y / vs) * 8 + x / hs;
                    int cb = d->cb[ci] - 128, cr = d->cr[ci] - 128;
                    int r = clamp8(yy + ((91881 * cr + 32768) >> 16));
                    int g = clamp8(yy - ((22554 * cb + 46802 * cr + 32768) >> 16));
                    int b = clamp8(yy + ((116130 * cb + 32768) >> 16));
                    row[x] = dither ? mf_dither565(r, g, b, mx + x, my + y) : MF_RGB565(r, g, b);
                }
            }
        }
    }
    return 1;
}

void mf_shrink565(const uint16_t *src, int sstride, int sx, int sy, int sw, int sh,
                  uint16_t *dst, int dstride, int dw, int dh) {
    for (int y = 0; y < dh; ++y) {
        int y0 = sy + y * sh / dh, y1 = sy + (y + 1) * sh / dh;
        for (int x = 0; x < dw; ++x) {
            int x0 = sx + x * sw / dw, x1 = sx + (x + 1) * sw / dw;
            uint32_t r = 0, g = 0, b = 0, n = 0;
            for (int j = y0; j < y1; ++j)
                for (int i = x0; i < x1; ++i, ++n) {
                    uint16_t p = src[(size_t)j * (size_t)sstride + i];
                    r += p >> 11;
                    g += (p >> 5) & 63;
                    b += p & 31;
                }
            if (!n) continue;
            dst[(size_t)y * (size_t)dstride + x] =
                (uint16_t)(((r + n / 2) / n) << 11 | ((g + n / 2) / n) << 5 | ((b + n / 2) / n));
        }
    }
}
