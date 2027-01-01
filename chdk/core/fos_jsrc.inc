/* A frame that is a JPEG: for a camera that writes no RAW at all (the IXUS 185). Part of fos_dev.c, with FOS_JSRC.
 *
 * Canon's JPEG is read as the RAW is: once, top to bottom, a little at each step, into the print's sums, which then
 * go on through the same darkroom (stage_key on) as a RAW's do. Only the small print is made from it.
 *
 * Nothing of the picture is decoded at its full size. Every 8 x 8 block of the JPEG gives the means of its four
 * 4 x 4 quarters, straight from its coefficients: a quarter's mean has a share of only those whose frequencies are 0
 * or odd both ways (the even ones are as much above as below the mean there), 25 of the 64, and those are summed as
 * they come out of the Huffman decoder. So a 5152 x 3864 picture becomes 1288 x 966 "cells" of 4 x 4 pixels, which
 * are summed into the 720 x 480 print as the RAW's samples are. A cell's colour is turned from YCbCr into the scene's
 * linear sRGB, Canon's tone curve taken out (js_scene), before it is added.
 *
 * What the JPEG has is what Canon made of the picture: its white balance, colours, curve and sharpening, in 8 bits,
 * with the highlights cut at white. The film is put on that; it can not be as it is on a RAW.
 *
 * Baseline JPEG only (SOF0 / SOF1, 8 bits, 1 or 3 components, any sampling, restart markers), as cameras write it. */

#define JS_SEG          1200            /* the largest marker segment read (DHT, DQT, SOF, SOS) */
#define JS_W_SHIFT      8               /* a quarter's sum of coefficients times weights, >> this: 4 x the pixel value */
#define JS_NONE         0xFFFFu

struct js_huff
{
    uint16_t look[1 << 9];              /* the next 9 bits -> length << 8 | symbol; 0 = longer than 9 bits */
    int32_t maxcode[18], valptr[17], mincode[17];
    uint8_t vals[256];
    int ok;
};

struct js
{
    int w, h, ncomp, hmax, vmax, mcux, mcuy, restart;
    struct { int id, h, v, tq, td, ta, pred; } c[3];
    int32_t qw[4][64];                  /* coefficient k (zigzag) of a block with table t, dequantized and weighted */
    uint8_t cls[64];                    /* k -> 0: no share in the quarters' means; 1 + (u odd) + 2 (v odd) */
    int have_q;
    struct js_huff dc[2], ac[2];

    /* the entropy-coded data, read a chunk at a time */
    const uint8_t *bp, *be;
    uint32_t bits;                      /* the next bits, from the top */
    int nbits, marker, todo, ended;

    /* the picture onto the print */
    int cw, ch;                         /* cells across and down: 4 x 4 pixels each */
    uint16_t *colmap, *rowmap;          /* a cell's column / row -> the print's line along it, or JS_NONE */
    int sh;                             /* a cell's linear value >> this into the sums, so that they can not wrap */
    int16_t q[3][16];                   /* this MCU's quarters, per component: (2 v) rows of (2 h) */
    /* by a JPEG's value, 4 x its 8 bits; 4096 = white: */
    uint16_t scene[1024];               /* the scene's light (js_scene) */
    uint16_t srgb[1024];                /* what sRGB says it is */
    uint16_t gain[1024];                /* the one over the other, 4096 = 1, never more */
};

static const uint8_t js_zz[64] = {      /* zigzag -> natural (row * 8 + column) */
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };

static int js_is_jpeg(const char *path)
{
    const char *e = strrchr(path, '.');
    return e && (e[1] == 'J' || e[1] == 'j') && (e[2] == 'P' || e[2] == 'p') && (e[3] == 'G' || e[3] == 'g') && !e[4];
}

static int js_fail(struct fos_dev *d, const char *why)
{
    char msg[120];
    snprintf(msg, sizeof(msg), "dev: JPEG %s: %s", d->cr2, why);
    fos_port_log(msg);
    return fail(d, /* i18n: xs */ N_("can't read this JPEG"));
}

/* ---- headers ---- */

static int js_huff_build(struct js_huff *h, const uint8_t *counts, const uint8_t *vals, int n)
{
    int code = 0, k = 0;
    memset(h, 0, sizeof(*h));
    memcpy(h->vals, vals, n);
    for (int len = 1; len <= 16; len++)
    {
        h->valptr[len] = k;
        h->mincode[len] = code;
        for (int i = 0; i < counts[len - 1]; i++, k++, code++)
        {
            if (code >= 1 << len) return 0;
            if (len <= 9)
                for (int f = code << (9 - len), e = (code + 1) << (9 - len); f < e; f++)
                    h->look[f] = (uint16_t) (len << 8 | vals[k]);
        }
        h->maxcode[len] = counts[len - 1] ? code - 1 : -1;
        code <<= 1;
    }
    h->maxcode[17] = 0x7fffffff;
    h->ok = 1;
    return 1;
}

/* the weights: a quarter's mean (4 x the pixel value) is the sum of coefficient times weight over the 25 that count,
 * with the sign of each odd frequency turned for the right / lower quarters */
static void js_weights(struct js *j, int t, const uint16_t *qt)
{
    static float a[8];
    if (a[1] == 0)
        for (int u = 0; u < 8; u++)
        {
            float s = 0;
            for (int x = 0; x < 4; x++) s += cosf((2 * x + 1) * u * 3.14159265f / 16);
            a[u] = u == 0 ? 1 : s / 4;
        }
    for (int k = 0; k < 64; k++)
    {
        int n = js_zz[k], u = n & 7, v = n >> 3;
        int counts = (u == 0 || (u & 1)) && (v == 0 || (v & 1));
        j->cls[k] = (uint8_t) (counts ? 1 + (u & 1) + 2 * (v & 1) : 0);
        float cu = u ? 1 : 0.70710678f, cv = v ? 1 : 0.70710678f;
        float w = counts ? 0.25f * cu * cv * a[u] * a[v] * 4 * (1 << JS_W_SHIFT) * qt[k] : 0;
        j->qw[t][k] = (int32_t) (w + (w < 0 ? -0.5f : 0.5f));
    }
}

/* Exif's orientation, in either byte order (Canon's is Intel's) */
static void js_exif(struct fos_dev *d, unsigned at, int len)
{
    uint8_t h[14], n2[2], e[12];
    if (!read_at(d, at, h, 14) || memcmp(h, "Exif\0\0", 6)) return;
    int le = h[6] == 'I' && h[7] == 'I';
    if (!le && !(h[6] == 'M' && h[7] == 'M')) return;
#define JS16(p) (le ? (p)[0] | (p)[1] << 8 : (p)[0] << 8 | (p)[1])
#define JS32(p) (le ? u32le(p) : (unsigned) (p)[0] << 24 | (p)[1] << 16 | (p)[2] << 8 | (p)[3])
    unsigned ifd = JS32(h + 10);
    if (ifd > (unsigned) len || !read_at(d, at + 6 + ifd, n2, 2)) return;
    for (int i = 0, n = JS16(n2); i < n && i < 200; i++)
    {
        if (!read_at(d, at + 6 + ifd + 2 + 12 * i, e, 12)) return;
        if (JS16(e) != 0x0112) continue;
        int o = JS16(e + 8);
        d->orient = o >= 1 && o <= 8 ? o : 1;
        return;
    }
#undef JS16
#undef JS32
}

/* What the scene was behind a JPEG's value, 4096 = white, at every eighth of its 255 steps. sRGB alone made linear
 * is not it: the camera has lifted the middle by a stop and a half and pressed the highlights together, and the film
 * does that again, for grey whites and hard shadows. This is the way back, from five frames that have both a RAW and
 * the camera's own JPEG (a5000 _DSC5509-5511 and 5517, EOS 5D Mark II: their curves are the same to a tenth).
 * A colour goes a quarter by its three values each, which reddens bright skin, and three quarters by its luma, which
 * keeps the camera's colours: Canon's red to green is then a tenth of a stop from its RAW's, and not a quarter. */
static const uint16_t js_scene[33] = {
    0, 11, 24, 42, 59, 77, 94, 114, 135, 159, 183, 207, 232, 260, 290, 321, 357, 396, 437, 482, 532, 586, 646, 714, 794,
    889, 1008, 1163, 1377, 1690, 2178, 2947, 4096 };

/* the markers up to the scan, read where they are in the file */
static int js_headers(struct fos_dev *d, struct js *j, unsigned *scan_at)
{
    uint8_t m[4], *s = fos_port_alloc(JS_SEG);
    uint16_t qt[4][64];
    int have_qt = 0, frame = 0;
    unsigned at = 2;
    if (!s) return fail_mem(d, JS_SEG);
    if (!read_at(d, 0, m, 2) || m[0] != 0xFF || m[1] != 0xD8) { fos_port_free(s); return js_fail(d, "no SOI"); }
    for (int guard = 0; guard < 400; guard++)
    {
        if (!read_at(d, at, m, 4)) break;
        if (m[0] != 0xFF) break;
        if (m[1] == 0xFF) { at++; continue; }           /* fill */
        int code = m[1], len = m[2] << 8 | m[3];
        if (len < 2) break;
        unsigned body = at + 4;
        at += 2 + len;
        if (code == 0xE1 && len > 16)                   /* APP1: Exif, a TIFF from its 7th byte */
            js_exif(d, body, len - 2);
        if (code != 0xDB && code != 0xC4 && code != 0xC0 && code != 0xC1 && code != 0xDD && code != 0xDA)
        {
            if (code >= 0xC2 && code <= 0xCF && code != 0xC4 && code != 0xC8 && code != 0xCC)
            {
                fos_port_free(s);
                return js_fail(d, code == 0xC2 ? "progressive" : "not a baseline JPEG");
            }
            continue;
        }
        if (len - 2 > JS_SEG || !read_at(d, body, s, len - 2)) { fos_port_free(s); return js_fail(d, "a marker too long"); }
        const uint8_t *p = s, *e = s + len - 2;
        if (code == 0xDB)                               /* DQT */
            while (p + 1 + 64 <= e)
            {
                int pq = p[0] >> 4, tq = p[0] & 3;
                p++;
                if (pq && p + 128 > e) break;
                for (int k = 0; k < 64; k++, p += 1 + pq) qt[tq][k] = (uint16_t) (pq ? p[0] << 8 | p[1] : p[0]);
                have_qt |= 1 << tq;
            }
        else if (code == 0xC4)                          /* DHT */
            while (p + 17 <= e)
            {
                int tc = p[0] >> 4, th = p[0] & 1, n = 0;
                for (int i = 0; i < 16; i++) n += p[1 + i];
                if (n > 256 || p + 17 + n > e || tc > 1) break;
                if (!js_huff_build(tc ? &j->ac[th] : &j->dc[th], p + 1, p + 17, n)) { fos_port_free(s); return js_fail(d, "a bad Huffman table"); }
                p += 17 + n;
            }
        else if (code == 0xDD && len >= 4)              /* DRI */
            j->restart = s[0] << 8 | s[1];
        else if (code == 0xC0 || code == 0xC1)          /* SOF */
        {
            if (len < 8 || s[0] != 8) { fos_port_free(s); return js_fail(d, "not 8 bits"); }
            j->h = s[1] << 8 | s[2];
            j->w = s[3] << 8 | s[4];
            j->ncomp = s[5];
            if ((j->ncomp != 1 && j->ncomp != 3) || len < 8 + 3 * j->ncomp) { fos_port_free(s); return js_fail(d, "not 1 or 3 components"); }
            for (int c = 0; c < j->ncomp; c++)
            {
                j->c[c].id = s[6 + 3 * c];
                j->c[c].h = s[7 + 3 * c] >> 4;
                j->c[c].v = s[7 + 3 * c] & 15;
                j->c[c].tq = s[8 + 3 * c] & 3;
                if (j->c[c].h < 1 || j->c[c].h > 2 || j->c[c].v < 1 || j->c[c].v > 2) { fos_port_free(s); return js_fail(d, "sampling"); }
                if (j->c[c].h > j->hmax) j->hmax = j->c[c].h;
                if (j->c[c].v > j->vmax) j->vmax = j->c[c].v;
            }
            frame = 1;
        }
        else if (code == 0xDA)                          /* SOS: the data follows */
        {
            if (!frame || s[0] != j->ncomp || len < 6 + 2 * j->ncomp) { fos_port_free(s); return js_fail(d, "a scan that is not the whole picture"); }
            for (int i = 0; i < j->ncomp; i++)
            {
                if (s[1 + 2 * i] != j->c[i].id) { fos_port_free(s); return js_fail(d, "components out of order"); }
                j->c[i].td = s[2 + 2 * i] >> 4 & 1;
                j->c[i].ta = s[2 + 2 * i] & 1;
                if (!j->dc[j->c[i].td].ok || !j->ac[j->c[i].ta].ok) { fos_port_free(s); return js_fail(d, "a Huffman table missing"); }
                if (!(have_qt >> j->c[i].tq & 1)) { fos_port_free(s); return js_fail(d, "a quantization table missing"); }
                js_weights(j, i, qt[j->c[i].tq]);
            }
            fos_port_free(s);
            *scan_at = at;
            return 1;
        }
    }
    fos_port_free(s);
    return js_fail(d, "no picture in it");
}

/* ---- the picture onto the print ---- */

static int js_maps(struct fos_dev *d, struct js *j)
{
    /* the middle 3:2 of it, in cells */
    int cl = 0, ct = 0, cw = j->cw, ch = j->ch;
    if (cw * 2 > ch * 3) { cl = (cw - ch * 3 / 2) / 2; cw = ch * 3 / 2; }
    else { ct = (ch - cw * 2 / 3) / 2; ch = cw * 2 / 3; }
    int portrait = d->orient == 6 || d->orient == 8;
    d->rows_axis_x = portrait;
    d->oh = FOS_PRINT_H;
    d->ow = portrait ? FOS_PRINT_H * FOS_PRINT_H / FOS_PRINT_W : FOS_PRINT_W;
    d->ox0 = (FOS_PRINT_W - d->ow) / 2;
    d->crop_l = cl * 4; d->crop_t = ct * 4; d->crop_w = cw * 4; d->crop_h = ch * 4;
    /* as setup_maps has the RAW's rows and columns, and with its counts: the picture's rows run across the
     * print's height (landscape) or its width (portrait) */
    j->colmap = fos_port_alloc(j->cw * 2);
    j->rowmap = fos_port_alloc(j->ch * 2);
    d->ne_r = fos_port_alloc(FOS_PRINT_W * 2 * 2);
    d->ne_c = fos_port_alloc(FOS_PRINT_W * 2 * 2);
    if (!j->colmap || !j->rowmap || !d->ne_r || !d->ne_c) return fail_mem(d, (j->cw + j->ch) * 2 + FOS_PRINT_W * 8);
    d->no_r = d->ne_r + FOS_PRINT_W;
    d->no_c = d->ne_c + FOS_PRINT_W;
    memset(d->ne_r, 0, FOS_PRINT_W * 4);
    memset(d->ne_c, 0, FOS_PRINT_W * 4);
    int rlen = portrait ? d->ow : d->oh, clen = portrait ? d->oh : d->ow;
    int rflip = d->orient == 6 || d->orient == 3, cflip = d->orient == 8 || d->orient == 3;
    for (int y = 0; y < j->ch; y++)
    {
        int a = y - ct;
        j->rowmap[y] = JS_NONE;
        if (a < 0 || a >= ch) continue;
        int o = (int) ((long) a * rlen / ch);
        if (rflip) o = rlen - 1 - o;
        d->ne_r[o]++;
        j->rowmap[y] = (uint16_t) (portrait ? d->ox0 + o : o);
    }
    for (int x = 0; x < j->cw; x++)
    {
        int a = x - cl;
        j->colmap[x] = JS_NONE;
        if (a < 0 || a >= cw) continue;
        int k = (int) ((long) a * clen / cw);
        if (cflip) k = clen - 1 - k;
        d->ne_c[k]++;
        j->colmap[x] = (uint16_t) k;
    }
    /* the most cells a print pixel sums: at 4096 each, they must stay within 16 bits */
    int most_r = 0, most_c = 0;
    for (int i = 0; i < rlen; i++) if (d->ne_r[i] > most_r) most_r = d->ne_r[i];
    for (int i = 0; i < clen; i++) if (d->ne_c[i] > most_c) most_c = d->ne_c[i];
    if (!most_r || !most_c || most_r * most_c >= NMAX) return js_fail(d, "a picture too small or too large");
    while ((most_r * most_c * 4096) >> j->sh > 65535) j->sh++;
    for (int i = 0; i < 1024; i++)
    {
        int at = i >= 1020 ? 1024 : i * 1024 / 1020, k = at >> 5, f = at & 31;      /* 4 x 255 is white */
        int v = at == 1024 ? 4096 : (js_scene[k] * (32 - f) + js_scene[k + 1] * f + 16) >> 5;
        float c = i >= 1020 ? 1 : i / 1020.0f;
        int l = (int) ((c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f)) * 4096 + 0.5f);
        j->scene[i] = (uint16_t) v;
        j->srgb[i] = (uint16_t) l;
        j->gain[i] = (uint16_t) (v >= l ? 4096 : v * 4096 / l);
    }
    return 1;
}

/* ---- the entropy-coded data ---- */

static int js_more(struct fos_dev *d, struct js *j)
{
    int n = fos_port_read(d->f, d->buf, d->chunk);
    if (n <= 0) return 0;
    j->bp = d->buf;
    j->be = d->buf + n;
    return 1;
}

/* the next byte of data; 0s once a marker is reached */
static int js_byte(struct fos_dev *d, struct js *j)
{
    if (j->marker) return 0;
    if (j->bp >= j->be && !js_more(d, j)) { j->marker = 0xD9; j->ended = 1; return 0; }
    int b = *j->bp++;
    if (b != 0xFF) return b;
    for (;;)
    {
        if (j->bp >= j->be && !js_more(d, j)) { j->marker = 0xD9; j->ended = 1; return 0; }
        int m = *j->bp++;
        if (m == 0) return 0xFF;
        if (m != 0xFF) { j->marker = m; return 0; }
    }
}

FOS_INLINE void js_need(struct fos_dev *d, struct js *j)
{
    while (j->nbits <= 24)
    {
        j->bits |= (uint32_t) js_byte(d, j) << (24 - j->nbits);
        j->nbits += 8;
    }
}

FOS_INLINE int js_get(struct js *j, int n)             /* n <= 16, after js_need */
{
    int v = (int) (j->bits >> (32 - n));
    j->bits <<= n;
    j->nbits -= n;
    return v;
}

FOS_INLINE int js_extend(int v, int n) { return v < 1 << (n - 1) ? v - (1 << n) + 1 : v; }

static int js_symbol(struct fos_dev *d, struct js *j, const struct js_huff *h)
{
    js_need(d, j);
    int l = h->look[j->bits >> 23];
    if (l)
    {
        j->bits <<= l >> 8;
        j->nbits -= l >> 8;
        return l & 0xFF;
    }
    for (int len = 10; len <= 16; len++)
    {
        int code = (int) (j->bits >> (32 - len));
        if (code <= h->maxcode[len])
        {
            j->bits <<= len;
            j->nbits -= len;
            int i = h->valptr[len] + code - h->mincode[len];
            return i >= 0 && i < 256 ? h->vals[i] : 0;
        }
    }
    j->bits <<= 16;                     /* not a code: damaged data; it goes on, as the RAW's decoder does */
    j->nbits -= 16;
    return 0;
}

/* one block of component c: the means of its quarters into q[] at (qx, qy), row length qn */
static __attribute__((noinline)) void js_block(struct fos_dev *d, struct js *j, int c, int16_t *q, int qn)
{
    const int32_t *w = j->qw[c];
    int32_t s[4] = { 0, 0, 0, 0 };
    int t = js_symbol(d, j, &j->dc[j->c[c].td]);
    int diff = 0;
    if (t)
    {
        if (t > 11) t = 11;
        js_need(d, j);
        diff = js_extend(js_get(j, t), t);
    }
    int pred = j->c[c].pred + diff;
    pred = pred < -2048 ? -2048 : pred > 2047 ? 2047 : pred;
    j->c[c].pred = pred;
    s[0] = pred * w[0];
    const struct js_huff *ac = &j->ac[j->c[c].ta];
    for (int k = 1; k < 64; )
    {
        int rs = js_symbol(d, j, ac), r = rs >> 4, n = rs & 15;
        if (!n)
        {
            if (r != 15) break;
            k += 16;
            continue;
        }
        k += r;
        if (k > 63) break;
        js_need(d, j);
        int v = js_extend(js_get(j, n), n);
        int cl = j->cls[k];
        if (cl) s[cl - 1] += v * w[k];
        k++;
    }
    /* the four quarters: 512 + 4 x the pixel value less 128 */
    for (int qy = 0; qy < 2; qy++)
        for (int qx = 0; qx < 2; qx++)
        {
            int32_t m = s[0] + (qx ? -s[1] : s[1]) + (qy ? -s[2] : s[2]) + (qx ^ qy ? -s[3] : s[3]);
            int v = 512 + ((m + (1 << (JS_W_SHIFT - 1))) >> JS_W_SHIFT);
            q[qy * qn + qx] = (int16_t) (v < 0 ? 0 : v > 1023 ? 1023 : v);
        }
}

/* a restart marker is due: the bits left are padding, and the predictions start again */
static void js_restart(struct fos_dev *d, struct js *j)
{
    j->bits = 0;
    j->nbits = 0;
    if (!j->marker)
        for (int guard = 0; guard < 1 << 20 && !j->marker; guard++) js_byte(d, j);   /* damaged: look for it */
    if (j->marker >= 0xD0 && j->marker <= 0xD7) j->marker = 0;
    for (int c = 0; c < j->ncomp; c++) j->c[c].pred = 0;
    j->todo = j->restart;
}

/* one row of MCUs into the sums */
static __attribute__((noinline)) void js_row(struct fos_dev *d, struct js *j, int row)
{
    uint16_t *sums = (uint16_t *) d->sums;
    const int cpw = 2 * j->hmax, cph = 2 * j->vmax, sh = j->sh;
    for (int mx = 0; mx < j->mcux; mx++)
    {
        if (j->restart)
        {
            if (!j->todo) js_restart(d, j);
            j->todo--;
        }
        for (int c = 0; c < j->ncomp; c++)
        {
            const int h = j->ncomp == 1 ? 1 : j->c[c].h, v = j->ncomp == 1 ? 1 : j->c[c].v;
            for (int by = 0; by < v; by++)
                for (int bx = 0; bx < h; bx++)
                    js_block(d, j, c, &j->q[c][2 * by * 2 * h + 2 * bx], 2 * h);
        }
        /* the MCU's cells */
        for (int cj = 0; cj < cph; cj++)
        {
            int cy = row * cph + cj;
            if (cy >= j->ch || j->rowmap[cy] == JS_NONE) continue;
            for (int ci = 0; ci < cpw; ci++)
            {
                int cx = mx * cpw + ci;
                if (cx >= j->cw || j->colmap[cx] == JS_NONE) continue;
                int yy, cb = 512, cr = 512;
                if (j->ncomp == 1) yy = j->q[0][cj * 2 + ci];
                else
                {
                    int i0 = cj * j->c[0].v / j->vmax * 2 * j->c[0].h + ci * j->c[0].h / j->hmax;
                    int i1 = cj * j->c[1].v / j->vmax * 2 * j->c[1].h + ci * j->c[1].h / j->hmax;
                    int i2 = cj * j->c[2].v / j->vmax * 2 * j->c[2].h + ci * j->c[2].h / j->hmax;
                    yy = j->q[0][i0];
                    cb = j->q[1][i1];
                    cr = j->q[2][i2];
                }
                cb -= 512;
                cr -= 512;
                int r = yy + ((1436 * cr) >> 10), g = yy - ((352 * cb + 731 * cr) >> 10), b = yy + ((1815 * cb) >> 10);
                r = r < 0 ? 0 : r > 1023 ? 1023 : r;
                g = g < 0 ? 0 : g > 1023 ? 1023 : g;
                b = b < 0 ? 0 : b > 1023 ? 1023 : b;
                int px, py;
                if (d->rows_axis_x) { px = j->rowmap[cy]; py = j->colmap[cx]; }
                else { px = j->colmap[cx]; py = j->rowmap[cy]; }
                uint16_t *o = sums + 3 * (py * FOS_PRINT_W + px);
                const int k = j->gain[yy];
                o[0] = (uint16_t) (o[0] + ((j->scene[r] + 3 * (j->srgb[r] * k >> 12)) >> 2 >> sh));
                o[1] = (uint16_t) (o[1] + ((j->scene[g] + 3 * (j->srgb[g] * k >> 12)) >> 2 >> sh));
                o[2] = (uint16_t) (o[2] + ((j->scene[b] + 3 * (j->srgb[b] * k >> 12)) >> 2 >> sh));
            }
        }
    }
}

/* ---- in dev_step ---- */

/* ST_OPEN */
static int js_open(struct fos_dev *d)
{
    struct js *j = fos_port_alloc(sizeof(struct js));
    if (!j) return fail_mem(d, (int) sizeof(struct js));
    memset(j, 0, sizeof(*j));
    d->js = j;
    d->orient = 1;
    d->shot = -1;
    d->want_big = FOS_SIZE_S;           /* the small print only */
    unsigned scan = 0;
    if (js_headers(d, j, &scan) < 0) return -1;
    if (j->w < 64 || j->h < 64 || j->w > RAW_MAX || j->h > RAW_MAX) return js_fail(d, "an odd size");
    if (j->ncomp == 1) j->hmax = j->vmax = 1;
    j->mcux = (j->w + 8 * j->hmax - 1) / (8 * j->hmax);
    j->mcuy = (j->h + 8 * j->vmax - 1) / (8 * j->vmax);
    j->cw = j->w / 4;
    j->ch = j->h / 4;
    if (js_maps(d, j) < 0) return -1;
    fos_dev_reserve();
    d->sums = lab_sums;
    if (!d->sums) return fail_mem(d, SUMS_SIZE);
    memset(d->sums, 0, SUMS_SIZE);
    d->buf = read_buf(d);
    if (!d->buf) return fail_mem(d, CHUNK_LEAST + 16);
    if (fos_port_seek(d->f, (int) scan) < 0) return js_fail(d, "can't find its data");
    j->bp = j->be = d->buf;
    j->todo = j->restart;
    d->done = 0;
    d->total = j->mcuy;
    char msg[200];
    const char *name = strrchr(d->cr2, '/');
    snprintf(msg, sizeof(msg), "dev: %s JPEG %dx%d, %d comps %dx%d, restart %d, picture %d,%d %dx%d, orientation %d, cells >> %d",
             name ? name + 1 : d->cr2, j->w, j->h, j->ncomp, j->hmax, j->vmax, j->restart,
             d->crop_l, d->crop_t, d->crop_w, d->crop_h, d->orient, j->sh);
    fos_port_log(msg);
    return 1;
}

/* A JPEG under 2880 pixels wide (Canon's M2 and S) has fewer cells than the print has lines: those that got none have
 * their neighbour's */
static void js_fill(struct fos_dev *d)
{
    const uint16_t *nx = d->rows_axis_x ? d->ne_r : d->ne_c, *ny = d->rows_axis_x ? d->ne_c : d->ne_r;
    const int w = d->ow, h = d->oh;
    uint16_t *s = (uint16_t *) d->sums + 3 * d->ox0;
    int fx = 0, fy = 0;                 /* the first that has one */
    while (fx < w - 1 && !nx[fx]) fx++;
    while (fy < h - 1 && !ny[fy]) fy++;
    for (int y = fy; y < h; y++)
        for (int x = 0; x < w && ny[y]; x++)
            if (!nx[x]) memcpy(s + 3 * (y * FOS_PRINT_W + x), s + 3 * (y * FOS_PRINT_W + (x < fx ? fx : x - 1)), 6);
    for (int y = 0; y < h; y++)
        if (!ny[y]) memcpy(s + 3 * y * FOS_PRINT_W, s + 3 * (y < fy ? fy : y - 1) * FOS_PRINT_W, w * 6);
}

/* ST_DECODE: a row of MCUs at a time; 1 when the picture is all in */
static int js_decode(struct fos_dev *d)
{
    struct js *j = d->js;
    if (d->done < d->total)
    {
        js_row(d, j, (int) d->done);
        d->done++;
        if (d->done < d->total) return 0;
    }
    if (j->ended && j->marker == 0xD9)
        fos_port_log("dev: the JPEG ends before its last row");
    /* the sums to means, as acc_flush leaves a RAW's */
    uint16_t *s = (uint16_t *) d->sums;
    for (int y = 0; y < FOS_PRINT_H; y++)
        for (int x = 0; x < FOS_PRINT_W; x++, s += 3)
        {
            int r, c;
            if (d->rows_axis_x) { if (x < d->ox0 || x >= d->ox0 + d->ow) continue; r = d->ne_r[x - d->ox0]; c = d->ne_c[y]; }
            else { r = d->ne_r[y]; c = d->ne_c[x]; }
            int n = r * c;
            if (!n) { s[0] = s[1] = s[2] = 0; continue; }
            for (int k = 0; k < 3; k++) s[k] = (uint16_t) ((s[k] * recip[n] + 32768) >> 16);
        }
    js_fill(d);
    /* MEAN16 is 4 x the mean, black 0, and a mean of 4096 >> sh is white */
    d->black16 = 0;
    d->clip = 4096;
    for (int c = 0; c < 3; c++)
    {
        d->pre[c] = 4096 << j->sh;
        d->mul[c] = 4096;
        for (int k = 0; k < 3; k++) d->mat[c][k] = c == k ? 4096 : 0;
    }
    fos_port_free(j->colmap); j->colmap = 0;
    fos_port_free(j->rowmap); j->rowmap = 0;
    return 1;
}

static void js_free(struct fos_dev *d)
{
    if (!d->js) return;
    fos_port_free(d->js->colmap);
    fos_port_free(d->js->rowmap);
    fos_port_free(d->js);
    d->js = 0;
}
