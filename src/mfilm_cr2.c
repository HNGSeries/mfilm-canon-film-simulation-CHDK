#include "mfilm_cr2.h"

#include "mfilm_div.h"
#include "mfilm_tables.h"

#include <stdio.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * Canon CR2 reader: TIFF header walk + streaming lossless JPEG (ITU T.81 SOF3)
 * ------------------------------------------------------------------------- */

#define CR2_IO_SIZE     32768u      /* file buffer: the RAW is read 32 KB at a time */
#define HUFF_FAST_BITS  9           /* codes up to 9 bits decode with one lookup */
#define OB_TOP_ROWS     16          /* rows above the picture used for the first black estimate */

static unsigned rd16(const uint8_t *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int read_at(FILE *f, uint32_t off, void *buf, size_t n) {
    if (fseek(f, (long)off, SEEK_SET) != 0) return 0;
    return fread(buf, 1, n, f) == n;
}

/* TIFF tag `want` in the IFD at `ifd`: its value (SHORT/LONG), or the offset of its data. */
static int tiff_tag(FILE *f, uint32_t ifd, unsigned want, uint32_t *value, uint32_t *count) {
    uint8_t n2[2], e[12];
    if (!ifd || !read_at(f, ifd, n2, 2)) return 0;
    unsigned n = rd16(n2);
    if (n == 0 || n > 512) return 0;
    for (unsigned i = 0; i < n; ++i) {
        uint32_t at = ifd + 2u + 12u * i;
        if (!read_at(f, at, e, 12)) return 0;
        if (rd16(e) != want) continue;
        unsigned type = rd16(e + 2);
        uint32_t cnt = rd32(e + 4);
        if (count) *count = cnt;
        if (type == 3 && cnt <= 2) {
            *value = rd16(e + 8);
        } else if ((type == 2 || type == 7) && cnt <= 4) {
            *value = at + 8u;               /* small ASCII/UNDEFINED data sits in the entry itself */
        } else {
            *value = rd32(e + 8);
        }
        return 1;
    }
    return 0;
}

/* The 2 x 2 colour layout of each CFA, rows then columns: 0 = R, 1 = G, 2 = B */
static const uint8_t CFA_LAYOUT[4][2][2] = {
    { { 0, 1 }, { 1, 2 } },     /* MF_CFA_RGGB */
    { { 1, 2 }, { 0, 1 } },     /* MF_CFA_GBRG */
    { { 1, 0 }, { 2, 1 } },     /* MF_CFA_GRBG */
    { { 2, 1 }, { 1, 0 } }      /* MF_CFA_BGGR */
};

static mf_cfa_t cfa_shift(mf_cfa_t at_origin, int dy, int dx) {
    int o = ((unsigned)at_origin <= 3u) ? (int)at_origin : 0;
    for (int c = 0; c < 4; ++c) {
        int same = 1;
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 2; ++x)
                if (CFA_LAYOUT[c][y][x] != CFA_LAYOUT[o][(y + dy) & 1][(x + dx) & 1]) same = 0;
        if (same) return (mf_cfa_t)c;
    }
    return MF_CFA_RGGB;
}

/* The lossless JPEG header up to the scan, read a marker at a time with small reads */
static mf_err_t probe_ljpeg(FILE *f, mf_cr2_info_t *info) {
    uint8_t m[4];
    uint32_t pos = info->ljpeg_off;
    if (!read_at(f, pos, m, 2) || m[0] != 0xFF || m[1] != 0xD8) return MF_ERR_RAW;
    pos += 2;
    int have_sof = 0;
    for (int guard = 0; guard < 64; ++guard) {
        if (!read_at(f, pos, m, 4) || m[0] != 0xFF) return MF_ERR_RAW;
        unsigned tag = m[1];
        unsigned len = ((unsigned)m[2] << 8) | m[3];
        if (len < 2) return MF_ERR_RAW;
        if (tag == 0xC3) {
            uint8_t s[24];
            if (len < 2 + 6 + 3 || len - 2 > sizeof(s) || !read_at(f, pos + 4, s, len - 2)) return MF_ERR_RAW;
            info->lj_high = (s[1] << 8) | s[2];
            info->lj_wide = (s[3] << 8) | s[4];
            info->lj_clrs = s[5];
            info->bits = s[0];
            if ((int)len - 2 < 6 + 3 * info->lj_clrs) return MF_ERR_RAW;
            /* sRAW / mRAW: the first component is sub-sampled; v0 needs the sensor's own samples */
            if ((((s[7] >> 4) * (s[7] & 15)) - 1) & 3) return MF_ERR_RAW;
            have_sof = 1;
        } else if (tag == 0xC0 || tag == 0xC1 || tag == 0xC2) {
            return MF_ERR_RAW;              /* a lossy JPEG is not a RAW */
        } else if (tag == 0xDA) {
            uint8_t s[16];
            if (len - 2 > sizeof(s) || !read_at(f, pos + 4, s, len - 2)) return MF_ERR_RAW;
            unsigned ns = s[0];
            if (ns < 1 || ns > 4 || len < 2 + 1 + 2 * ns + 3) return MF_ERR_RAW;
            info->lj_psv = s[1 + 2 * ns];
            info->lj_pt = s[3 + 2 * ns] & 15;
            return have_sof ? MF_ERR_NONE : MF_ERR_RAW;
        }
        pos += 2u + len;
        if (pos >= info->ljpeg_end) return MF_ERR_RAW;
    }
    return MF_ERR_RAW;
}

mf_err_t mf_cr2_probe(const char *path, mf_cr2_info_t *info) {
    if (!info) return MF_ERR_RAW;
    memset(info, 0, sizeof(*info));
    if (!path || !path[0]) return MF_ERR_NOCR2;
    FILE *f = fopen(path, "rb");
    if (!f) return MF_ERR_NOCR2;

    mf_err_t err = MF_ERR_RAW;
    uint8_t h[16];
    uint32_t v = 0, cnt = 0;
    if (!read_at(f, 0, h, sizeof(h))) goto done;
    if (h[0] != 'I' || h[1] != 'I' || h[2] != 42 || h[3] != 0 || h[8] != 'C' || h[9] != 'R') goto done;
    uint32_t ifd0 = rd32(h + 4), raw_ifd = rd32(h + 12);

    /* Model (IFD0 0x0110) */
    if (tiff_tag(f, ifd0, 0x0110, &v, &cnt) && cnt > 0) {
        size_t n = cnt < MF_CR2_MODEL_LEN ? (size_t)cnt : (size_t)MF_CR2_MODEL_LEN - 1;
        if (read_at(f, v, info->model, n)) {
            info->model[n] = '\0';
            for (size_t i = strlen(info->model); i > 0 && (info->model[i - 1] == ' '); --i) info->model[i - 1] = '\0';
        } else {
            info->model[0] = '\0';
        }
    }
    info->orientation = tiff_tag(f, ifd0, 0x0112, &v, NULL) ? (int)v : 1;

    /* Canon maker note: SensorInfo (0x00E0) and ColorData (0x4001) */
    uint32_t exif = 0, mn = 0, si = 0, cd = 0, si_cnt = 0, cd_cnt = 0;
    if (!tiff_tag(f, ifd0, 0x8769, &exif, NULL) || !tiff_tag(f, exif, 0x927C, &mn, NULL)) goto done;
    if (!tiff_tag(f, mn, 0x00E0, &si, &si_cnt) || si_cnt < 9) goto done;
    uint8_t s[18];
    if (!read_at(f, si, s, sizeof(s))) goto done;
    int crop_l = (int)rd16(s + 10), crop_t = (int)rd16(s + 12);
    int crop_r = (int)rd16(s + 14), crop_b = (int)rd16(s + 16);

    int wb_ok = 0, wr = 0, wg = 0, wb = 0;
    if (tiff_tag(f, mn, 0x4001, &cd, &cd_cnt) && cd_cnt > 75) {
        /* As-shot R, G, G, B: index 71 in the 5120-value block (PowerShot G5 X / G7 X / G15, checked
         * against LibRaw on CC0 samples), index 63 on the EOS layouts M-Film already reads. */
        uint32_t idx = (cd_cnt == 5120u) ? 71u : 63u;
        uint8_t w[8];
        if (read_at(f, cd + 2u * idx, w, 8)) {
            int r = (int)rd16(w), g = (int)rd16(w + 2), g2 = (int)rd16(w + 4), b = (int)rd16(w + 6);
            if (g == g2 && g >= 512 && g <= 4096 && r * 4 >= g && r <= g * 8 && b * 4 >= g && b <= g * 8) {
                wb_ok = 1; wr = r; wg = g; wb = b;
            }
        }
    }

    /* Raw IFD (#3): strip, length, cr2_slice */
    if (!tiff_tag(f, raw_ifd, 0x0111, &info->ljpeg_off, NULL) || info->ljpeg_off == 0) goto done;
    uint32_t len = 0;
    info->ljpeg_end = tiff_tag(f, raw_ifd, 0x0117, &len, NULL) && len > 0 ? info->ljpeg_off + len : 0xFFFFFFFFu;
    uint32_t sl = 0, sl_cnt = 0;
    if (tiff_tag(f, raw_ifd, 0xC640, &sl, &sl_cnt) && sl_cnt == 3) {
        uint8_t q[6];
        if (read_at(f, sl, q, 6)) {
            info->slices[0] = (int)rd16(q);
            info->slices[1] = (int)rd16(q + 2);
            info->slices[2] = (int)rd16(q + 4);
        }
    }
    info->sliced = info->slices[0] != 0;

    err = probe_ljpeg(f, info);
    if (err != MF_ERR_NONE) goto done;
    err = MF_ERR_RAW;
    info->bits -= info->lj_pt;
    if (info->bits < 8 || info->bits > 16 || info->lj_clrs < 1 || info->lj_clrs > 4 ||
        info->lj_wide < 1 || info->lj_high < 1 || info->lj_psv < 1 || info->lj_psv > 7) goto done;
    if ((uint32_t)info->lj_wide * (uint32_t)info->lj_clrs > (uint32_t)MF_CR2_MAX_WIDTH) goto done;

    /* The sensor as stored. Unsigned math: cr2_slice values come from the file (up to 65535 each). */
    {
        uint32_t w;
        if (info->sliced) {
            w = (uint32_t)info->slices[0] * (uint32_t)info->slices[1] + (uint32_t)info->slices[2];
        } else {
            w = info->slices[2] > 0 ? (uint32_t)info->slices[2]
                                    : (uint32_t)info->lj_wide * (uint32_t)info->lj_clrs;
        }
        if (w == 0 || w > (uint32_t)MF_CR2_MAX_WIDTH) goto done;
        info->raw_w = (int)w;
    }
    {
        uint32_t total = (uint32_t)info->lj_wide * (uint32_t)info->lj_clrs * (uint32_t)info->lj_high;
        if (total % (uint32_t)info->raw_w) goto done;
        info->raw_h = (int)(total / (uint32_t)info->raw_w);
    }
    if (!info->sliced && (info->raw_w % info->lj_clrs)) goto done;

    /* The picture: Canon's crop, aligned to whole 2 x 2 Bayer blocks (as Darkrooms does) */
    if (crop_r <= crop_l || crop_b <= crop_t || crop_r >= info->raw_w || crop_b >= info->raw_h) goto done;
    info->crop_l = crop_l;
    info->crop_t = crop_t;
    info->crop_w = crop_r - crop_l + 1;
    info->crop_h = crop_b - crop_t + 1;
    if (info->crop_l & 1) { info->crop_l++; info->crop_w--; }
    if (info->crop_t & 1) { info->crop_t++; info->crop_h--; }
    info->crop_w &= ~1;
    info->crop_h &= ~1;
    if (info->crop_w < 64 || info->crop_h < 64) goto done;

    /* Masked columns left of the picture, well clear of it */
    info->ob_l = 4;
    info->ob_r = info->crop_l / 2;
    if (info->ob_r - info->ob_l < 8) info->ob_r = info->ob_l;     /* none: the default black is used */

    info->white = (1 << info->bits) - 1;
    info->black_default = 1 << (info->bits - 3);

    /* Colour: the camera's own matrix and daylight, or identity for a camera not in the table */
    const mf_camera_color_t *cam = NULL;
    for (int i = 0; i < MF_CAMERA_COUNT; ++i) {
        if (strcmp(info->model, MF_CAMERAS[i].model) == 0) cam = &MF_CAMERAS[i];
    }
    mf_cfa_t origin = MF_CFA_RGGB;
    if (cam) {
        info->known_camera = 1;
        origin = (mf_cfa_t)cam->cfa_at_origin;
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) info->matrix_q12[r][c] = cam->rgb_cam_q12[r][c];
    } else {
        for (int r = 0; r < 3; ++r) info->matrix_q12[r][r] = 4096;
    }
    info->cfa = cfa_shift(origin, info->crop_t & 1, info->crop_l & 1);

    if (wb_ok) {
        info->wb_from_camera = 1;
        info->wb_q12[0] = (int)(((uint32_t)wr * 4096u + (uint32_t)wg / 2u) / (uint32_t)wg);
        info->wb_q12[1] = 4096;
        info->wb_q12[2] = (int)(((uint32_t)wb * 4096u + (uint32_t)wg / 2u) / (uint32_t)wg);
    } else if (cam) {
        for (int c = 0; c < 3; ++c) info->wb_q12[c] = cam->daylight_q12[c];
    } else {
        info->wb_q12[0] = 8192; info->wb_q12[1] = 4096; info->wb_q12[2] = 6144;
    }
    err = MF_ERR_NONE;

done:
    fclose(f);
    return err;
}

/* -------------------------------------------------------------------------
 * Stream decoder
 * ------------------------------------------------------------------------- */

typedef struct {
    uint16_t fast[1u << HUFF_FAST_BITS];    /* (len << 8) | symbol; 0 = a longer code */
    int32_t maxcode[18];
    int32_t valoff[17];                     /* index of the first value of a length, minus its first code */
    uint8_t vals[256];
    int defined;
} huff_t;

struct mf_cr2_reader {
    FILE *fp;
    mf_cr2_info_t info;
    size_t bytes;
    /* file buffer */
    uint8_t *io;
    size_t io_len, io_pos;
    uint32_t file_pos, scan_start;
    /* bit reader */
    uint32_t bitbuf;
    int nbits;
    int at_marker;
    int pad_bits;                           /* zero bits added after a marker (the low end of bitbuf) */
    int failed;
    /* lossless JPEG */
    huff_t huff[4];
    int comp_tab[4];
    int bits, psv, clrs, lj_w;
    int lj_row, lj_col;
    int vpred[4], last[4];
    uint16_t *lj_cur, *lj_prev;             /* only for predictors 2..7 */
    /* sensor rows */
    uint16_t *raw_row;
    int raw_y;                              /* row now in raw_row (-1: none yet) */
    int pass;
    /* black level from the masked columns */
    uint64_t ob_sum, top_sum;
    uint32_t ob_n, top_n;
    long clamped;
};

static int build_huff(huff_t *h, const uint8_t *counts, const uint8_t *vals, int nvals) {
    memset(h, 0, sizeof(*h));
    if (nvals > 256) return 0;
    for (int i = 0; i < nvals; ++i)
        if (vals[i] > 16) return 0;
    memcpy(h->vals, vals, (size_t)nvals);
    int code = 0, k = 0;
    for (int len = 1; len <= 16; ++len) {
        int n = counts[len - 1];
        if (code + n > (1 << len)) return 0;
        h->valoff[len] = k - code;
        for (int i = 0; i < n; ++i, ++k, ++code) {
            if (len <= HUFF_FAST_BITS) {
                int shift = HUFF_FAST_BITS - len;
                for (int j = 0; j < (1 << shift); ++j)
                    h->fast[(code << shift) | j] = (uint16_t)((len << 8) | vals[k]);
            }
        }
        h->maxcode[len] = n ? code - 1 : -1;
        code <<= 1;
    }
    h->maxcode[17] = 0x7FFFFFFF;
    h->defined = 1;
    return 1;
}

static int next_byte(mf_cr2_reader_t *r) {
    if (r->io_pos >= r->io_len) {
        uint32_t want = CR2_IO_SIZE;
        if (r->info.ljpeg_end != 0xFFFFFFFFu) {
            if (r->file_pos >= r->info.ljpeg_end) { r->failed = 1; return 0; }
            if (r->info.ljpeg_end - r->file_pos < want) want = r->info.ljpeg_end - r->file_pos;
        }
        if (fseek(r->fp, (long)r->file_pos, SEEK_SET) != 0) { r->failed = 1; return 0; }
        size_t n = fread(r->io, 1, want, r->fp);
        if (n == 0) { r->failed = 1; return 0; }
        r->file_pos += (uint32_t)n;
        r->io_len = n;
        r->io_pos = 0;
    }
    return r->io[r->io_pos++];
}

/* At least 25 bits in the buffer. Byte stuffing (FF 00) is removed; at a marker zeros follow.
 * The zeros are counted in pad_bits so that a code reaching into them is caught (take_bits). */
static void fill_bits(mf_cr2_reader_t *r) {
    while (r->nbits <= 24) {
        unsigned b = 0;
        if (!r->at_marker) {
            b = (unsigned)next_byte(r);
            if (b == 0xFF) {
                unsigned b2 = (unsigned)next_byte(r);
                if (b2 != 0x00) { r->at_marker = 1; b = 0; }
            }
        }
        if (r->at_marker) r->pad_bits += 8;
        r->bitbuf = (r->bitbuf << 8) | b;
        r->nbits += 8;
    }
}

/* Drop n decoded bits. A marker (EOI, RST, ...) inside the picture data means the scan ended early:
 * the codes would come from the padding zeros, so the file is reported as unreadable (E-RAW). */
static void take_bits(mf_cr2_reader_t *r, int n) {
    r->nbits -= n;
    if (r->at_marker && r->nbits < r->pad_bits) r->failed = 1;
}

static int huff_diff(mf_cr2_reader_t *r, const huff_t *h) {
    fill_bits(r);
    unsigned peek = (r->bitbuf >> (r->nbits - HUFF_FAST_BITS)) & ((1u << HUFF_FAST_BITS) - 1u);
    unsigned e = h->fast[peek];
    int len, sym;
    if (e) {
        len = (int)(e >> 8);
        sym = (int)(e & 0xFF);
    } else {
        int code16 = (int)((r->bitbuf >> (r->nbits - 16)) & 0xFFFFu);
        int code = 0;
        for (len = HUFF_FAST_BITS + 1; len <= 16; ++len) {
            code = code16 >> (16 - len);
            if (code <= h->maxcode[len]) break;
        }
        if (len > 16) { r->failed = 1; return 0; }
        int at = h->valoff[len] + code;
        if (at < 0 || at > 255) { r->failed = 1; return 0; }
        sym = h->vals[at];
    }
    take_bits(r, len);
    if (r->failed || sym == 0) return 0;
    if (sym == 16) return -32768;
    fill_bits(r);
    int v = (int)((r->bitbuf >> (r->nbits - sym)) & ((1u << sym) - 1u));
    take_bits(r, sym);
    if (r->failed) return 0;
    if (!(v >> (sym - 1))) v -= (1 << sym) - 1;
    return v;
}

static void reset_stream(mf_cr2_reader_t *r) {
    r->file_pos = r->scan_start;
    r->io_len = r->io_pos = 0;
    r->bitbuf = 0;
    r->nbits = 0;
    r->at_marker = 0;
    r->pad_bits = 0;
    r->failed = 0;
    r->lj_row = 0;
    r->lj_col = 0;
    for (int c = 0; c < 4; ++c) { r->vpred[c] = 1 << (r->bits - 1); r->last[c] = 0; }
    r->raw_y = -1;
}

/* x >> 1 as ITU T.81 means it (an arithmetic shift), without relying on how C shifts a negative */
static int half_floor(int x) {
    return x >= 0 ? x >> 1 : -((-x + 1) >> 1);
}

/* Decode the next sensor row into raw_row */
static int decode_raw_row(mf_cr2_reader_t *r) {
    const int raw_w = r->info.raw_w;
    const int wide = r->info.lj_wide;
    const int clrs = r->clrs;
    const int maxv = (1 << r->bits) - 1;
    int fill = 0;
    while (fill < raw_w) {
        if (r->lj_col >= wide) {
            r->lj_col = 0;
            r->lj_row++;
            if (r->lj_row >= r->info.lj_high) { r->failed = 1; return 0; }
            if (r->lj_cur) { uint16_t *t = r->lj_prev; r->lj_prev = r->lj_cur; r->lj_cur = t; }
        }
        const int col = r->lj_col;
        for (int c = 0; c < clrs; ++c) {
            int diff = huff_diff(r, &r->huff[r->comp_tab[c]]);
            if (r->failed) return 0;
            int pred;
            if (col == 0) {
                pred = r->vpred[c];
                r->vpred[c] += diff;
            } else {
                pred = r->last[c];
            }
            if (r->psv != 1 && r->lj_row > 0 && col > 0) {
                int idx = col * clrs + c;
                int up = r->lj_prev[idx], ul = r->lj_prev[idx - clrs];
                switch (r->psv) {
                    case 2: pred = up; break;
                    case 3: pred = ul; break;
                    case 4: pred = pred + up - ul; break;
                    case 5: pred = pred + half_floor(up - ul); break;
                    case 6: pred = up + half_floor(pred - ul); break;
                    case 7: pred = half_floor(pred + up); break;
                    default: break;
                }
            }
            int val = pred + diff;
            if (val < 0 || val > maxv) {
                r->clamped++;
                val = val < 0 ? 0 : maxv;
            }
            r->last[c] = val;
            if (r->lj_cur) r->lj_cur[col * clrs + c] = (uint16_t)val;
            r->raw_row[fill + c] = (uint16_t)val;
        }
        fill += clrs;
        r->lj_col++;
    }
    return 1;
}

static void measure_black(mf_cr2_reader_t *r, int y) {
    const mf_cr2_info_t *in = &r->info;
    if (r->pass != 1 || in->ob_r <= in->ob_l) return;
    int top = y >= in->crop_t - OB_TOP_ROWS && y < in->crop_t;
    int pic = y >= in->crop_t && y < in->crop_t + in->crop_h;
    if (!top && !pic) return;
    uint32_t s = 0;
    for (int x = in->ob_l; x <= in->ob_r; ++x) s += r->raw_row[x];
    uint32_t n = (uint32_t)(in->ob_r - in->ob_l + 1);
    if (top) { r->top_sum += s; r->top_n += n; }
    else     { r->ob_sum += s;  r->ob_n += n; }
}

static int src_read_row(void *ctx, int y, uint16_t *row_buf) {
    mf_cr2_reader_t *r = (mf_cr2_reader_t *)ctx;
    if (!r || y < 0 || y >= r->info.crop_h) return 0;
    int target = r->info.crop_t + y;
    if (target < r->raw_y) return 0;            /* rows only go forward within a pass */
    while (r->raw_y < target) {
        if (!decode_raw_row(r)) return 0;
        r->raw_y++;
        measure_black(r, r->raw_y);
    }
    memcpy(row_buf, r->raw_row + r->info.crop_l, (size_t)r->info.crop_w * sizeof(uint16_t));
    return 1;
}

static int src_rewind(void *ctx) {
    mf_cr2_reader_t *r = (mf_cr2_reader_t *)ctx;
    if (!r) return 0;
    reset_stream(r);
    r->pass++;
    return 1;
}

static int src_black_q4(void *ctx) {
    mf_cr2_reader_t *r = (mf_cr2_reader_t *)ctx;
    const mf_cr2_info_t *in = &r->info;
    int def = in->black_default * 16;
    int b;
    if (r->ob_n >= 256u)       b = (int)mf_udiv64_32(r->ob_sum * 16u + r->ob_n / 2u, r->ob_n);
    else if (r->top_n >= 64u)  b = (int)mf_udiv64_32(r->top_sum * 16u + r->top_n / 2u, r->top_n);
    else                       return def;
    /* not believable (light in the mask, a bias strip): the default, as Darkrooms falls back */
    int tol = (in->white / 256 > 8 ? in->white / 256 : 8) * 16;
    if (b < 0 || b > in->white * 8 || b - def > tol || def - b > tol) return def;
    return b;
}

mf_err_t mf_cr2_reader_open(mf_cr2_reader_t **out, const char *path, const mf_cr2_info_t *info,
                            mf_mem_tracker_t *tr) {
    if (!out || !info) return MF_ERR_RAW;
    *out = NULL;
    if (info->sliced) return MF_ERR_RAW;
    mf_cr2_reader_t *r = (mf_cr2_reader_t *)mf_mem_alloc(tr, sizeof(*r));
    if (!r) return MF_ERR_MEM;
    r->bytes = sizeof(*r);
    r->info = *info;
    r->clrs = info->lj_clrs;
    r->lj_w = info->lj_wide * info->lj_clrs;
    r->psv = info->lj_psv;
    r->bits = info->bits;
    mf_err_t err = MF_ERR_MEM;

    r->io = (uint8_t *)mf_mem_alloc(tr, CR2_IO_SIZE);
    r->raw_row = (uint16_t *)mf_mem_alloc(tr, (size_t)info->raw_w * sizeof(uint16_t));
    if (r->io) r->bytes += CR2_IO_SIZE;
    if (r->raw_row) r->bytes += (size_t)info->raw_w * sizeof(uint16_t);
    if (!r->io || !r->raw_row) goto fail;
    if (r->psv != 1) {
        r->lj_cur = (uint16_t *)mf_mem_alloc(tr, (size_t)r->lj_w * sizeof(uint16_t));
        r->lj_prev = (uint16_t *)mf_mem_alloc(tr, (size_t)r->lj_w * sizeof(uint16_t));
        if (r->lj_cur) r->bytes += (size_t)r->lj_w * sizeof(uint16_t);
        if (r->lj_prev) r->bytes += (size_t)r->lj_w * sizeof(uint16_t);
        if (!r->lj_cur || !r->lj_prev) goto fail;
    }

    err = MF_ERR_NOCR2;
    r->fp = fopen(path, "rb");
    if (!r->fp) goto fail;

    /* Parse the header again, this time keeping the Huffman tables */
    err = MF_ERR_RAW;
    uint32_t pos = info->ljpeg_off + 2u;
    int ntab = 0;
    for (int guard = 0; guard < 64; ++guard) {
        uint8_t m[4];
        if (!read_at(r->fp, pos, m, 4) || m[0] != 0xFF) goto fail;
        unsigned tag = m[1];
        unsigned len = ((unsigned)m[2] << 8) | m[3];
        if (len < 2) goto fail;
        if (tag == 0xC4) {
            if (len - 2 > CR2_IO_SIZE || !read_at(r->fp, pos + 4, r->io, len - 2)) goto fail;
            const uint8_t *q = r->io, *end = r->io + (len - 2);
            while (q < end) {
                if (end - q < 17) goto fail;
                unsigned id = *q++;
                if (id > 3) goto fail;              /* lossless tables are class 0, ids 0..3 */
                int total = 0;
                for (int i = 0; i < 16; ++i) total += q[i];
                if (end - q < 16 + total || !build_huff(&r->huff[id], q, q + 16, total)) goto fail;
                if ((int)id + 1 > ntab) ntab = (int)id + 1;
                q += 16 + total;
            }
        } else if (tag == 0xDD) {
            uint8_t ri[2];
            if (len < 4 || !read_at(r->fp, pos + 4, ri, 2) || (ri[0] | ri[1])) goto fail;   /* restart markers */
        } else if (tag == 0xDA) {
            r->scan_start = pos + 2u + len;
            break;
        }
        pos += 2u + len;
    }
    if (!r->scan_start || ntab == 0 || !r->huff[0].defined) goto fail;
    /* LibRaw's rule, which Canon follows: component c takes table c, or the last one defined before it */
    for (int c = 0; c < 4; ++c) {
        int t = c;
        while (t > 0 && !r->huff[t].defined) t--;
        r->comp_tab[c] = t;
    }
    reset_stream(r);
    r->pass = 1;
    *out = r;
    return MF_ERR_NONE;

fail:
    mf_cr2_reader_close(r, tr);
    return err;
}

void mf_cr2_reader_close(mf_cr2_reader_t *r, mf_mem_tracker_t *tr) {
    if (!r) return;
    if (r->fp) fclose(r->fp);
    mf_mem_free(tr, r->lj_prev, (size_t)r->lj_w * sizeof(uint16_t));
    mf_mem_free(tr, r->lj_cur, (size_t)r->lj_w * sizeof(uint16_t));
    mf_mem_free(tr, r->raw_row, (size_t)r->info.raw_w * sizeof(uint16_t));
    mf_mem_free(tr, r->io, CR2_IO_SIZE);
    mf_mem_free(tr, r, sizeof(*r));
}

size_t mf_cr2_reader_bytes(const mf_cr2_reader_t *r) {
    return r ? r->bytes : 0;
}

long mf_cr2_reader_clamped(const mf_cr2_reader_t *r) {
    return r ? r->clamped : 0;
}

void mf_cr2_bind_source(mf_raw_source_t *src, mf_cr2_reader_t *r, const mf_cr2_info_t *info) {
    memset(src, 0, sizeof(*src));
    src->width = info->crop_w;
    src->height = info->crop_h;
    src->bits = info->bits;
    src->black = info->black_default;
    src->white = info->white;
    for (int c = 0; c < 3; ++c) src->wb_q12[c] = info->wb_q12[c];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) src->matrix_q12[i][j] = info->matrix_q12[i][j];
    src->cfa = info->cfa;
    src->cr2_sliced = info->sliced;
    src->ctx = r;
    src->read_row = src_read_row;
    src->rewind = src_rewind;
    src->black_q4 = src_black_q4;
}
