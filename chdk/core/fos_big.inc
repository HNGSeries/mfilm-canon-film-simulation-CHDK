/* fos_big.inc: in fos_dev.c, for a camera with a few megabytes of memory: the lens put right (fos_lens.h), and
 * prints bigger than the screen's.
 *
 * fos_dev.c keeps all of a bigger print's sums in memory until the screen's print has given the exposure and the
 * glow: 13 MB for a medium one, 30 MB for a large one. Here the RAW file is read a second time instead, once
 * the screen's print is done, and the bigger one is made and written as its rows come. It lies as the sensor
 * does, and the JPEG says which way is up. There is no file to zoom into. */

static float exif_number(struct fos_dev *d, unsigned exif, int tag)
{
    uint8_t b[8];
    unsigned at = exif ? tiff_tag(d, exif, tag, 0) : 0;
    if (!at || !read_at(d, at, b, 8) || !u32le(b + 4)) return 0;
    return (float) u32le(b) / (float) u32le(b + 4);
}

static void lens_find(struct fos_dev *d, const char *model, unsigned exif)
{
    const float focal = exif_number(d, exif, 0x920A), fstop = exif_number(d, exif, 0x829D);
    const int off = d->crop_w * 2 - d->crop_h * 3;      /* 3:2, or as near to it as whole rows come */
    const int known = d->crop_l >= 0 && off > -6 && off < 6 && fos_lens_set(&d->lens, model, focal, fstop);
    char msg[120];
    snprintf(msg, sizeof(msg), "dev: lens at %d.%d mm, f/%d.%d: %s", (int) focal, (int) (focal * 10) % 10, (int) fstop,
             (int) (fstop * 10) % 10, known ? "put right" : "not known, left as it is");
    fos_port_log(msg);
}

/* ---------------------------------------------------------------- the lens, on the screen's print */

/* The means of d->sums put right in place, some rows at a time: a row is in the ring by the time that the
 * print's own is written over it. 1 when all are done. */
static int lens_rows(struct fos_dev *d)
{
    const int w = d->ow, h = d->oh;
    uint16_t *px = (uint16_t *) d->sums + 3 * d->ox0;
    if (!d->warp)
    {
        const int rows = fos_warp_rows(&d->lens, w, h), own = fos_warp_bytes(w);
        void *m = d->warp_mem = fos_port_alloc(own + rows * w * 4);
        if (!m)
        {
            fos_port_log("dev: no memory to put the lens right");
            d->lens.on = 0;
            return 1;
        }
        d->warp = fos_warp_begin(m, (uint32_t *) ((char *) m + own), rows, &d->lens, w, h, d->black16 >> 2, 128 * 4);
        d->row = 0;
    }
    for (int n = 0; n < 8 && d->row < h; n++, d->row++)
    {
        while (!fos_warp_ready(d->warp)) fos_warp_put(d->warp, px + 3 * FOS_PRINT_W * fos_warp_taken(d->warp));
        fos_warp_get(d->warp, px + 3 * FOS_PRINT_W * d->row);
    }
    if (d->row < h) return 0;
    fos_port_free(d->warp_mem);
    d->warp_mem = d->warp = 0;
    return 1;
}

/* ---------------------------------------------------------------- the bigger print */

struct big
{
    int w, h;                   /* as the sensor lies */
    uint8_t *mem;               /* what it has of the port's memory */
    uint8_t *rest;              /* where in it the finished rows and the lens go; 0: in the lab, after the ring */
    uint32_t *ring;
    int ring_rows;
    uint32_t *sum;              /* 3 a pixel: the row the RAW's rows are added up to, */
    uint16_t *mean;             /* its means, */
    uint16_t *cam, *lin;        /* camera colour and positions, linear light */
    int16_t *vx;
    uint8_t *gx, *fx;
    uint8_t *rgb;               /* BIG_ROWS rows finished */
    int filled;
    uint32_t share[2][2][3];    /* a sum to its mean: by the first row and column of a print pixel, 65536 / samples */
    int sx, sy;                 /* the RAW's next sample */
    int to;                     /* where its strip of the sensor ends */
    uint8_t *bufs;              /* a RAW in strips: the memory each strip's cursor reads into */
    uint8_t *mask;              /* the date, as the sensor lies */
    int mw, mh, mx, my;
};

/* the lab holds the screen's print, a byte a pixel, once that has its palette: the rest of it */
#define LAB_LEFT (FOS_PRINT_W * FOS_PRINT_H * 5)

/* the memory the RAW file is read into. In strips buf is the part of it that the strip read last has */
static void big_buf_free(struct fos_dev *d)
{
    if (d->lb && d->lb->bufs) d->buf = d->lb->bufs;
    fos_port_free(d->buf); d->buf = 0;
    if (d->lb) d->lb->bufs = 0;
}

static void big_free(struct fos_dev *d)
{
    if (d->lb)
    {
        fos_port_free(d->lb->mask);
        fos_port_free(d->lb->mem);
        fos_port_free(d->lb);
    }
    d->lb = 0;
    d->big = 0;
}

/* What it takes is taken now, or found to fit in the lab later, so that a frame does not fail half way for the
 * size of its print. 1 when it is all there. */
static int big_setup(struct fos_dev *d, int size)
{
    const int f = big_bin(size), w = d->crop_w / f, h = d->crop_h / f;
    char msg[160];
    if ((w <= FOS_PRINT_W && h <= FOS_PRINT_H) || d->bits > 14 || d->slices[0] >= STRIPS) return 0;
    struct big *b = d->lb = fos_port_alloc(sizeof(struct big));
    if (!b) return 0;
    memset(b, 0, sizeof(*b));
    b->w = w; b->h = h;
    b->ring_rows = d->lens.on ? fos_warp_rows(&d->lens, w, h) : 0;
    const int ring = b->ring_rows * w * 4, warp = d->lens.on ? (fos_warp_bytes(w) + 7) & ~7 : 0, rgb = BIG_ROWS * w * 3;
    int own = w * 3 * (4 + 2 + 2 + 2) + w * 2 + w * 2 + 8;
    int lab = ring + warp + rgb;
    if (lab > LAB_LEFT) { lab = ring; own += warp + rgb; }
    b->mem = lab <= LAB_LEFT ? fos_port_alloc(own) : 0;
    if (!b->mem)
    {
        snprintf(msg, sizeof(msg), "dev: no memory for a %d x %d print (%d KB and %d KB), trying smaller", w, h, lab / 1024, own / 1024);
        fos_port_log(msg);
        return 0;
    }
    uint8_t *a = b->mem;
    b->sum = (uint32_t *) a; a += w * 3 * 4;
    b->mean = (uint16_t *) a; a += w * 3 * 2;
    b->cam = (uint16_t *) a; a += w * 3 * 2;
    b->lin = (uint16_t *) a; a += w * 3 * 2;
    b->vx = (int16_t *) a; a += w * 2;
    b->gx = a; a += w;
    b->fx = a; a += w;
    b->rest = lab > ring ? 0 : a + (-(uintptr_t) a & 7);
    d->big = f; d->bsize = size;
    d->bw = d->rows_axis_x ? h : w;
    d->bh = d->rows_axis_x ? w : h;
    snprintf(msg, sizeof(msg), "dev: a %d x %d print too (the sensor %d x %d to a pixel, %d KB, and %d KB of the lab's)", d->bw, d->bh, f, f,
             own / 1024, lab / 1024);
    fos_port_log(msg);
    return 1;
}

/* the date turned as the sensor lies, and its place: bottom right on the print, as stamp_row puts it */
static void big_stamp(struct fos_dev *d, struct big *b)
{
    const int o = d->orient, margin = (d->bw < d->bh ? d->bw : d->bh) / 20;
    int mw, mh;
    uint8_t *up = stamp_mask(d->when, stamp_scale(d->bw, d->bh), &mw, &mh);
    if (!up) return;
    const int x0 = d->bw - margin - mw, y0 = d->bh - margin - mh, turned = o == 6 || o == 8;
    b->mw = turned ? mh : mw;
    b->mh = turned ? mw : mh;
    b->mask = x0 < 0 ? 0 : fos_port_alloc(mw * mh);
    if (b->mask)
    {
        /* (x, y) of the print is at (y, h - 1 - x) of the sensor's when its first row is the print's right (6) */
        b->mx = o == 6 ? y0 : o == 8 ? b->w - y0 - mh : o == 3 ? b->w - x0 - mw : x0;
        b->my = o == 6 ? b->h - x0 - mw : o == 8 ? x0 : o == 3 ? b->h - y0 - mh : y0;
        for (int y = 0; y < b->mh; y++)
            for (int x = 0; x < b->mw; x++)
            {
                int ux = o == 6 ? mw - 1 - y : o == 8 ? y : o == 3 ? mw - 1 - x : x;
                int uy = o == 6 ? x : o == 8 ? mh - 1 - x : o == 3 ? mh - 1 - y : y;
                b->mask[y * b->mw + x] = up[uy * mw + ux];
            }
    }
    fos_port_free(up);
}

/* ---- a RAW in strips: a row of the sensor is a piece of each */

static void strip_leave(struct fos_dev *d)
{
    struct cursor *c = &d->cursors[d->strip];
    c->bp = d->bp; c->be = d->be; c->ff = d->ff; c->safe = d->safe;
    c->bitbuf = d->bitbuf; c->vbits = d->vbits;
    c->file_pos = d->file_pos;
    c->jcol = d->jcol; c->comp = d->comp;
    memcpy(c->vpred, d->vpred, sizeof(c->vpred));
    memcpy(c->last, d->samples + 4 - d->clrs, d->clrs * 2);
}

static void strip_enter(struct fos_dev *d, int i)
{
    const struct cursor *c = &d->cursors[i];
    d->strip = i;
    d->buf = c->buf;
    d->bp = c->bp; d->be = c->be; d->ff = c->ff; d->safe = c->safe;
    d->bitbuf = c->bitbuf; d->vbits = c->vbits;
    d->file_pos = c->file_pos;
    d->jcol = c->jcol; d->comp = c->comp;
    memcpy(d->vpred, c->vpred, sizeof(c->vpred));
    memcpy(d->samples + 4 - d->clrs, c->last, d->clrs * 2);
    d->lb->to = i < d->slices[0] ? (i + 1) * d->slices[1] : d->raw_w;
}

/* back to the start of the RAW, and the JPEG begun. 0 when the frame has failed */
static int big_begin(struct fos_dev *d)
{
    struct big *b = d->lb;
    const int w = b->w, h = b->h, f = d->big, o = d->orient;
    /* the palette is made: its tables' memory is wanted for the RAW */
    fos_port_free(d->hist); d->hist = 0;
    fos_port_free(d->inv); d->inv = 0;
    fos_port_free(d->err_rows); d->err_rows = 0;
    d->buf = read_buf(d);               /* sets d->chunk */
    if (!d->buf) return fail_mem(d, CHUNK_LEAST + 16), 0;
    d->f = fos_port_open(d->cr2, 0);
    if (!d->f) return fail(d, /* i18n: xs */ N_("can't open the RAW file")), 0;
    d->file_at = -1;
    d->file_pos = d->scan_at;
    d->bp = d->be = d->safe = d->buf;
    d->ff = 0;
    d->bitbuf = 0; d->vbits = 0;
    d->jcol = d->comp = 0;
    for (int c = 0; c < 4; c++) d->vpred[c] = 1 << (d->bits - 1);
    d->done = 0;
    b->to = d->raw_w;
    if (d->slices[0])
    {
        /* the reading buffer shared out among the strips */
        const int n = d->slices[0] + 1;
        b->bufs = d->buf;
        d->chunk = (d->chunk / n - 16) & ~3;
        for (int i = 0; i < n; i++)
        {
            struct cursor *c = &d->cursors[i];
            c->bp = c->be = c->safe = c->buf = b->bufs + i * (d->chunk + 16);
            c->ff = 0;
        }
        strip_enter(d, 0);
    }

    uint8_t *lab = d->idx + FOS_PRINT_W * FOS_PRINT_H;
    b->ring = (uint32_t *) lab;
    uint8_t *more = b->rest ? b->rest : lab + b->ring_rows * w * 4;
    if (d->lens.on)
    {
        const int under = d->black16 >> 2 < 512 * 4 ? d->black16 >> 2 : 512 * 4;
        d->warp = fos_warp_begin(more, b->ring, b->ring_rows, &d->lens, w, h, d->black16 >> 2, under);
        more += (fos_warp_bytes(w) + 7) & ~7;
    }
    b->rgb = more;
    memset(b->sum, 0, w * 3 * 4);
    for (int r = 0; r < 2; r++)
        for (int c = 0; c < 2; c++)
        {
            /* even and odd ones of f in a row, from an even (0) or an odd one on */
            const int er = (f + 1 - r) / 2, or_ = f - er, ec = (f + 1 - c) / 2, oc = f - ec;
            b->share[r][c][0] = 65536 / (er * ec);
            b->share[r][c][1] = 65536 / (er * oc + or_ * ec);
            b->share[r][c][2] = 65536 / (or_ * oc);
        }

    for (int x = 0; x < w; x++) { float t = 2.0f * x / (w - 1) - 1; b->vx[x] = (int16_t) (0.06f * t * t * 4096); }
    /* a column's place on the glow's grid, by where it is on the screen's print: across it, or down it */
    for (int x = 0; x < w; x++)
    {
        const float p = ((o == 3 || o == 8 ? w - 1 - x : x) + 0.5f) / w;
        if (d->rows_axis_x) glow_pos_at(p * FOS_PRINT_H - 0.5f, GH, &b->gx[x], &b->fx[x]);
        else glow_pos_at(p * FOS_PRINT_W - 0.5f, GW, &b->gx[x], &b->fx[x]);
    }
    if (d->stamp) big_stamp(d, b);
    if (d->jpeg[0])
    {
        char desc[48];
        snprintf(desc, sizeof(desc), "%s %s", fos_films[d->film].brand, fos_films[d->film].name);
        struct fos_jpeg_meta m = { d->when, desc, d->fstop, o };
        d->bjpeg = fos_jpeg_begin(d->jpeg, w, h, 92, &m);
        if (!d->bjpeg)
        {
            char msg[200];
            snprintf(msg, sizeof(msg), "dev: can't write %s", d->jpeg);
            fos_port_log(msg);
            d->bfail = 1;
        }
    }
    return 1;
}

/* n samples of a row from its column x on, into the print's row */
static __attribute__((noinline)) void big_add(struct big *b, const uint16_t *s, int n, int x, int f, int odd_row, int left)
{
    /* the picture's columns: from the left one, w * f of them */
    int from = x < left ? left - x : 0, to = left + b->w * f - x;
    if (to > n) to = n;
    if (from >= to) return;
    const int at = x + from - left;
    int r = at % f, par = (x + from) & 1;
    uint32_t *p = b->sum + 3 * (at / f) + odd_row;
    const uint16_t *v = s + from, *ve = s + to;
    if (f == 2 && !r)
        for (; ve - v >= 2; v += 2, p += 3) { p[par] += v[0]; p[par ^ 1] += v[1]; }
    for (; v < ve; v++, par ^= 1)
    {
        p[par] += *v;
        if (++r == f) { r = 0; p += 3; }
    }
}

/* row y, as the sensor lies, from its means: as stage_expose and stage_finish do a row of the screen's print, with
 * the exposure and the glow that one found */
static void big_finish(struct fos_dev *d, struct big *b, int y)
{
    const struct fos_look *L = d->look;
    const int w = b->w, o = d->orient;
    uint8_t *rgb = b->rgb + b->filled * w * 3;
    expose_mean(d, b->mean, b->cam, w);
    expose_lin(d, b->cam, b->lin, w, 0, 0);
    int hal[3];
    for (int c = 0; c < 3; c++) hal[c] = d->glow ? (int) (L->halation * L->hal_tint[c] * 256) : 0;
    int32_t grow[GW > GH ? GW : GH];
    if (d->glow)
    {
        uint8_t g, t;
        const float p = ((o == 3 || o == 6 ? b->h - 1 - y : y) + 0.5f) / b->h;
        if (d->rows_axis_x)
        {
            glow_pos_at(d->ox0 + p * d->ow - 0.5f, GW, &g, &t);
            for (int j = 0; j < GH; j++) grow[j] = d->glow[j * GW + g] * (8 - t) + d->glow[j * GW + g + 1] * t;
        }
        else
        {
            glow_pos_at(p * FOS_PRINT_H - 0.5f, GH, &g, &t);
            const int32_t *g0 = d->glow + g * GW, *g1 = g0 + GW;
            for (int j = 0; j < GW; j++) grow[j] = g0[j] * (8 - t) + g1[j] * t;
        }
    }
    const float v = 2.0f * y / (b->h - 1) - 1;
    finish_pos(b->lin, b->cam, w, 4096 - (int) (0.06f * v * v * 4096), b->vx, d->glow ? grow : 0, b->gx, b->fx, hal,
               (int) (L->hal_thr * 4096));
    finish_lut(b->cam, rgb, w);
    int q3, q2, q1, q0;
    grain_taps(grain_clump(L, d->bw, grain_ref(d)), &q3, &q2, &q1, &q0);
    const int grain = grain_strength(L->grain, d->bw, grain_half_w(d->crop_w, d->crop_h, d->rows_axis_x), q3, q2, q1, q0);
    if (grain) finish_grain(rgb, w, w, d->seed, grain, L->mono, 0, y, q3, q2, q1, q0);
    if (b->mask && y >= b->my && y < b->my + b->mh)
    {
        const uint8_t *m = b->mask + (y - b->my) * b->mw;
        static const uint8_t ink[2][3] = { { 255, 142, 44 }, { 245, 245, 245 } };       /* as stamp_row's */
        for (int x = 0; x < b->mw; x++)
            if (m[x]) memcpy(rgb + 3 * (b->mx + x), ink[!!L->mono], 3);
    }
    if (++b->filled < BIG_ROWS && y < b->h - 1) return;
    if (d->bjpeg) fos_jpeg_rows(d->bjpeg, b->rgb, w * 3, b->filled);
    b->filled = 0;
}

/* a row of the RAW is through: the print's rows that can be made now are */
static void big_row_in(struct fos_dev *d, struct big *b, int sy)
{
    const int f = d->big, a = sy - d->crop_t;
    if (a < 0 || a >= b->h * f || a % f != f - 1) return;
    const uint32_t (*share)[3] = (const uint32_t (*)[3]) b->share[((sy - f + 1) ^ d->rphase) & 1];
    const uint32_t *s = b->sum;
    uint16_t *m = b->mean;
    for (int x = 0, c = d->crop_l & 1; x < b->w; x++, c ^= f & 1, s += 3, m += 3)
        for (int i = 0; i < 3; i++) m[i] = (uint16_t) ((s[i] * share[c][i] + 8192) >> 14);     /* 1/4 raw steps, as acc_flush */
    memset(b->sum, 0, b->w * 3 * 4);
    if (!d->lens.on) { big_finish(d, b, d->row++); return; }
    fos_warp_put(d->warp, b->mean);
    while (fos_warp_ready(d->warp))
    {
        fos_warp_get(d->warp, b->mean);
        big_finish(d, b, d->row++);
    }
}

/* about n of the RAW's samples more. -1: it cannot be read */
static void big_rows(struct fos_dev *d, long n)
{
    struct big *b = d->lb;
    uint16_t *s = d->samples + 4;
    while (n > 0 && d->done < d->total && d->row < b->h)
    {
        int k = b->to - b->sx;
        if (k > UNPACK) k = UNPACK;
        unpack(d, s, k);
        const int a = b->sy - d->crop_t;
        if (a >= 0 && a < b->h * d->big) big_add(b, s, k, b->sx, d->big, (b->sy ^ d->rphase) & 1, d->crop_l);
        memmove(s - d->clrs, s + k - d->clrs, d->clrs * 2);
        d->done += k;
        n -= k;
        b->sx += k;
        if (b->sx < b->to) continue;
        if (d->slices[0])
        {
            strip_leave(d);
            strip_enter(d, b->sx < d->raw_w ? d->strip + 1 : 0);
        }
        if (b->sx < d->raw_w) continue;
        b->sx = 0;
        big_row_in(d, b, b->sy++);
    }
}

static void big_end(struct fos_dev *d)
{
    /* (a JPEG the card didn't take all of is emptied: fos_jpeg_end) */
    if (d->bjpeg && !fos_jpeg_end(d->bjpeg))
    {
        char msg[200];
        snprintf(msg, sizeof(msg), "dev: can't write %s", d->jpeg);
        fos_port_log(msg);
        d->bfail = 1;
    }
    d->bjpeg = 0;
    fos_port_close(d->f); d->f = 0;
    big_buf_free(d);
    fos_port_free(d->glow); d->glow = 0;
    d->warp = 0;
    int f = d->big, size = d->bsize;
    big_free(d);
    d->big = f; d->bsize = size;        /* what was made (fos_dev_made) */
}
