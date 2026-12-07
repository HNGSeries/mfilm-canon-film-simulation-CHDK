#include "mfilm_dev_s.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * Tracked Allocator (enforces budget & proves zero leaks)
 * ------------------------------------------------------------------------- */

void mf_mem_init(mf_mem_tracker_t *tr, size_t budget_bytes) {
    if (!tr) return;
    memset(tr, 0, sizeof(*tr));
    tr->budget_bytes = budget_bytes;
}

void *mf_mem_alloc(mf_mem_tracker_t *tr, size_t bytes) {
    if (bytes == 0) return NULL;
    if (tr && tr->budget_bytes > 0 && (tr->live_bytes + bytes) > tr->budget_bytes) {
        return NULL;
    }
    void *p = calloc(1, bytes);
    if (!p) return NULL;
    if (tr) {
        tr->live_bytes += bytes;
        if (tr->live_bytes > tr->peak_bytes) tr->peak_bytes = tr->live_bytes;
        tr->alloc_count++;
    }
    return p;
}

void mf_mem_free(mf_mem_tracker_t *tr, void *ptr, size_t bytes) {
    if (!ptr) return;
    free(ptr);
    if (tr) {
        tr->live_bytes = (tr->live_bytes >= bytes) ? (tr->live_bytes - bytes) : 0;
        tr->free_count++;
    }
}

mf_dev_mode_t mf_dev_pick_mode(size_t free_ram_bytes, size_t max_block_bytes, size_t sys_free_bytes) {
    /* Canon system heap alone must stay above the 400 KB safety floor. */
    if (sys_free_bytes < MF_RAM_SYS_FLOOR) {
        return MF_DEV_MODE_NONE;
    }
    if (free_ram_bytes >= MF_RAM_MODE_B_MIN && max_block_bytes >= MF_RAM_MODE_B_MAXBLK) {
        return MF_DEV_MODE_B_STREAMING_S;
    }
    if (free_ram_bytes >= MF_RAM_MODE_C_MIN && max_block_bytes >= MF_RAM_MODE_C_MAXBLK) {
        return MF_DEV_MODE_C_FALLBACK_S_LITE;
    }
    return MF_DEV_MODE_NONE;
}

mf_err_t mf_validate_cr2_header(const char *cr2_path) {
    if (!cr2_path || !cr2_path[0]) return MF_ERR_NOCR2;
    FILE *f = fopen(cr2_path, "rb");
    if (!f) return MF_ERR_NOCR2;
    unsigned char hdr[12];
    size_t n = fread(hdr, 1, sizeof(hdr), f);
    fclose(f);
    if (n < 10) return MF_ERR_RAW;
    int tiff_le = (hdr[0] == 'I' && hdr[1] == 'I' && hdr[2] == 42 && hdr[3] == 0);
    int tiff_be = (hdr[0] == 'M' && hdr[1] == 'M' && hdr[2] == 0 && hdr[3] == 42);
    if ((!tiff_le && !tiff_be) || hdr[8] != 'C' || hdr[9] != 'R') {
        return MF_ERR_RAW;
    }
    return MF_ERR_NONE;
}

int mf_make_sibling_path(char *dst, size_t cap, const char *base_path, const char *new_ext) {
    if (!dst || cap == 0 || !base_path || !base_path[0] || !new_ext || !new_ext[0]) {
        return 0;
    }
    const char *slash = strrchr(base_path, '/');
    const char *bslash = strrchr(base_path, '\\');
    const char *sep = (slash > bslash) ? slash : bslash;
    const char *dot = strrchr(base_path, '.');
    size_t stem_len = (dot && (!sep || dot > sep)) ? (size_t)(dot - base_path) : strlen(base_path);
    size_t ext_len = strlen(new_ext);
    if (stem_len + ext_len + 1 > cap) {
        return 0;
    }
    memcpy(dst, base_path, stem_len);
    memcpy(dst + stem_len, new_ext, ext_len + 1);
    return 1;
}

static int file_exists_rb(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

/* -------------------------------------------------------------------------
 * Minimal Streaming Baseline JPEG Encoder (4:4:4, Annex K standard tables)
 * Uses only a 16 KB output buffer; jpg_writer_t is allocated via tracker
 * instead of living on CHDK's limited task stack.
 * ------------------------------------------------------------------------- */

#define JPG_BUF_SIZE 16384

static const uint8_t ZIGZAG[64] = {
     0,  1,  5,  6, 14, 15, 27, 28,
     2,  4,  7, 13, 16, 26, 29, 42,
     3,  8, 12, 17, 25, 30, 41, 43,
     9, 11, 18, 24, 31, 40, 44, 53,
    10, 19, 23, 32, 39, 45, 52, 54,
    20, 22, 33, 38, 46, 51, 55, 60,
    21, 34, 37, 47, 50, 56, 59, 61,
    35, 36, 48, 49, 57, 58, 62, 63
};

static const uint8_t STD_QUANT_Y[64] = {
     8,  6,  5,  8, 12, 20, 26, 31,
     6,  6,  7, 10, 13, 29, 30, 28,
     7,  7,  8, 12, 20, 29, 35, 28,
     7,  9, 11, 15, 26, 44, 40, 31,
     9, 11, 19, 28, 34, 55, 52, 39,
    12, 18, 28, 32, 41, 52, 57, 46,
    25, 32, 39, 44, 52, 61, 60, 51,
    36, 46, 48, 49, 56, 50, 52, 50
};

static const uint8_t STD_QUANT_C[64] = {
     9,  9, 12, 24, 50, 50, 50, 50,
     9, 11, 13, 33, 50, 50, 50, 50,
    12, 13, 28, 50, 50, 50, 50, 50,
    24, 33, 50, 50, 50, 50, 50, 50,
    50, 50, 50, 50, 50, 50, 50, 50,
    50, 50, 50, 50, 50, 50, 50, 50,
    50, 50, 50, 50, 50, 50, 50, 50,
    50, 50, 50, 50, 50, 50, 50, 50
};

static const uint8_t DC_Y_BITS[16] = { 0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0 };
static const uint8_t DC_Y_VALS[12] = { 0,1,2,3,4,5,6,7,8,9,10,11 };
static const uint8_t DC_C_BITS[16] = { 0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0 };
static const uint8_t DC_C_VALS[12] = { 0,1,2,3,4,5,6,7,8,9,10,11 };

static const uint8_t AC_Y_BITS[16] = { 0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,125 };
static const uint8_t AC_Y_VALS[162] = {
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,
    0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,
    0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,
    0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
    0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
    0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
    0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,
    0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,
    0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,
    0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

static const uint8_t AC_C_BITS[16] = { 0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,119 };
static const uint8_t AC_C_VALS[162] = {
    0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,
    0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,
    0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,
    0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,
    0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,
    0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,
    0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,
    0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,
    0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,
    0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

typedef struct {
    FILE *fp;
    uint8_t *buf;
    size_t pos;
    int io_err;
    uint32_t bitbuf;
    int bitcnt;
    uint16_t dc_y_code[12], dc_c_code[12], ac_y_code[256], ac_c_code[256];
    uint8_t  dc_y_len[12],  dc_c_len[12],  ac_y_len[256],  ac_c_len[256];
    float cos_tbl[8][8];
    int prev_dc[3];
} jpg_writer_t;

static void build_huff(const uint8_t *bits, const uint8_t *vals, uint16_t *codes, uint8_t *lens) {
    uint16_t code = 0;
    int idx = 0;
    for (int len = 1; len <= 16; ++len) {
        for (int i = 0; i < bits[len - 1]; ++i) {
            uint8_t sym = vals[idx++];
            codes[sym] = code++;
            lens[sym] = (uint8_t)len;
        }
        code <<= 1;
    }
}

static void jpg_flush(jpg_writer_t *w) {
    if (w->pos > 0 && !w->io_err) {
        if (fwrite(w->buf, 1, w->pos, w->fp) != w->pos) {
            w->io_err = 1;
        }
        w->pos = 0;
    }
}

static void jpg_putb(jpg_writer_t *w, uint8_t b) {
    if (w->io_err) return;
    w->buf[w->pos++] = b;
    if (w->pos == JPG_BUF_SIZE) jpg_flush(w);
}

static void jpg_put_bytes(jpg_writer_t *w, const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; ++i) jpg_putb(w, p[i]);
}

static void jpg_put_bits(jpg_writer_t *w, uint32_t bits, int len) {
    w->bitbuf = (w->bitbuf << len) | (bits & ((1u << len) - 1u));
    w->bitcnt += len;
    while (w->bitcnt >= 8) {
        w->bitcnt -= 8;
        uint8_t byte = (uint8_t)((w->bitbuf >> w->bitcnt) & 0xFFu);
        jpg_putb(w, byte);
        if (byte == 0xFF) jpg_putb(w, 0x00);
    }
}

static void jpg_write_dht(jpg_writer_t *w, uint8_t tc_th, const uint8_t *bits, const uint8_t *vals, int nvals) {
    uint16_t len = (uint16_t)(2 + 1 + 16 + nvals);
    jpg_putb(w, 0xFF); jpg_putb(w, 0xC4);
    jpg_putb(w, (uint8_t)(len >> 8)); jpg_putb(w, (uint8_t)(len & 0xFF));
    jpg_putb(w, tc_th);
    jpg_put_bytes(w, bits, 16);
    jpg_put_bytes(w, vals, (size_t)nvals);
}

static void jpg_write_dqt(jpg_writer_t *w, uint8_t id, const uint8_t *q) {
    jpg_putb(w, 0xFF); jpg_putb(w, 0xDB);
    jpg_putb(w, 0x00); jpg_putb(w, 67);
    jpg_putb(w, id);
    uint8_t zz[64];
    for (int i = 0; i < 64; ++i) zz[ZIGZAG[i]] = q[i];
    jpg_put_bytes(w, zz, 64);
}

static void jpg_start(jpg_writer_t *w, FILE *fp, uint8_t *io_buf, int width, int height) {
    memset(w, 0, sizeof(*w));
    w->fp = fp;
    w->buf = io_buf;
    build_huff(DC_Y_BITS, DC_Y_VALS, w->dc_y_code, w->dc_y_len);
    build_huff(DC_C_BITS, DC_C_VALS, w->dc_c_code, w->dc_c_len);
    build_huff(AC_Y_BITS, AC_Y_VALS, w->ac_y_code, w->ac_y_len);
    build_huff(AC_C_BITS, AC_C_VALS, w->ac_c_code, w->ac_c_len);
    for (int u = 0; u < 8; ++u) {
        float alpha = (u == 0) ? 0.35355339f : 0.5f;
        for (int x = 0; x < 8; ++x) {
            w->cos_tbl[u][x] = alpha * cosf((float)((2 * x + 1) * u) * 3.14159265f / 16.0f);
        }
    }
    /* SOI + APP0 JFIF */
    static const uint8_t app0[] = {
        0xFF,0xD8, 0xFF,0xE0, 0x00,0x10, 'J','F','I','F',0x00, 0x01,0x01, 0x00, 0x00,0x01, 0x00,0x01, 0x00,0x00
    };
    jpg_put_bytes(w, app0, sizeof(app0));
    jpg_write_dqt(w, 0, STD_QUANT_Y);
    jpg_write_dqt(w, 1, STD_QUANT_C);
    /* SOF0 (Baseline DCT, 3 components 4:4:4) */
    uint8_t sof0[19] = {
        0xFF,0xC0, 0x00,17, 8,
        (uint8_t)(height >> 8), (uint8_t)(height & 0xFF),
        (uint8_t)(width >> 8),  (uint8_t)(width & 0xFF),
        3,
        1, 0x11, 0,
        2, 0x11, 1,
        3, 0x11, 1
    };
    jpg_put_bytes(w, sof0, sizeof(sof0));
    jpg_write_dht(w, 0x00, DC_Y_BITS, DC_Y_VALS, 12);
    jpg_write_dht(w, 0x10, AC_Y_BITS, AC_Y_VALS, 162);
    jpg_write_dht(w, 0x01, DC_C_BITS, DC_C_VALS, 12);
    jpg_write_dht(w, 0x11, AC_C_BITS, AC_C_VALS, 162);
    /* SOS */
    static const uint8_t sos[] = {
        0xFF,0xDA, 0x00,12, 3, 1,0x00, 2,0x11, 3,0x11, 0x00,0x3F,0x00
    };
    jpg_put_bytes(w, sos, sizeof(sos));
}

static int bit_size(int v) {
    int a = (v < 0) ? -v : v;
    int n = 0;
    while (a > 0) { a >>= 1; n++; }
    return n;
}

static void jpg_encode_block(jpg_writer_t *w, const float blk[64], int comp) {
    const uint8_t *q = (comp == 0) ? STD_QUANT_Y : STD_QUANT_C;
    const uint16_t *dc_c = (comp == 0) ? w->dc_y_code : w->dc_c_code;
    const uint8_t  *dc_l = (comp == 0) ? w->dc_y_len  : w->dc_c_len;
    const uint16_t *ac_c = (comp == 0) ? w->ac_y_code : w->ac_c_code;
    const uint8_t  *ac_l = (comp == 0) ? w->ac_y_len  : w->ac_c_len;

    /* Separable 2D DCT (8x8) */
    float tmp[64];
    for (int y = 0; y < 8; ++y) {
        for (int u = 0; u < 8; ++u) {
            float sum = 0.0f;
            for (int x = 0; x < 8; ++x) sum += blk[y * 8 + x] * w->cos_tbl[u][x];
            tmp[y * 8 + u] = sum;
        }
    }
    int zz[64];
    for (int v = 0; v < 8; ++v) {
        for (int u = 0; u < 8; ++u) {
            float sum = 0.0f;
            for (int y = 0; y < 8; ++y) sum += tmp[y * 8 + u] * w->cos_tbl[v][y];
            float qv = sum / (float)q[v * 8 + u];
            int iv = (qv >= 0.0f) ? (int)(qv + 0.5f) : (int)(qv - 0.5f);
            zz[ZIGZAG[v * 8 + u]] = iv;
        }
    }

    int diff = zz[0] - w->prev_dc[comp];
    w->prev_dc[comp] = zz[0];
    int s = bit_size(diff);
    jpg_put_bits(w, dc_c[s], dc_l[s]);
    if (s > 0) {
        uint32_t bits = (diff < 0) ? (uint32_t)(diff + ((1 << s) - 1)) : (uint32_t)diff;
        jpg_put_bits(w, bits, s);
    }

    int last_nz = 63;
    while (last_nz > 0 && zz[last_nz] == 0) last_nz--;
    int run = 0;
    for (int i = 1; i <= last_nz; ++i) {
        if (zz[i] == 0) {
            run++;
            if (run == 16) {
                jpg_put_bits(w, ac_c[0xF0], ac_l[0xF0]);
                run = 0;
            }
        } else {
            int as = bit_size(zz[i]);
            uint8_t sym = (uint8_t)((run << 4) | as);
            jpg_put_bits(w, ac_c[sym], ac_l[sym]);
            uint32_t bits = (zz[i] < 0) ? (uint32_t)(zz[i] + ((1 << as) - 1)) : (uint32_t)zz[i];
            jpg_put_bits(w, bits, as);
            run = 0;
        }
    }
    if (last_nz < 63) {
        jpg_put_bits(w, ac_c[0x00], ac_l[0x00]);
    }
}

static void jpg_encode_band(jpg_writer_t *w, const uint8_t *rgb, int width, int band_rows) {
    float by[64], bcb[64], bcr[64];
    for (int my = 0; my < band_rows; my += 8) {
        for (int mx = 0; mx < width; mx += 8) {
            for (int y = 0; y < 8; ++y) {
                int sy = (my + y < band_rows) ? (my + y) : (band_rows - 1);
                for (int x = 0; x < 8; ++x) {
                    int sx = (mx + x < width) ? (mx + x) : (width - 1);
                    const uint8_t *p = rgb + ((size_t)sy * (size_t)width + (size_t)sx) * 3u;
                    float r = (float)p[0], g = (float)p[1], b = (float)p[2];
                    by[y * 8 + x]  =  0.29900f * r + 0.58700f * g + 0.11400f * b - 128.0f;
                    bcb[y * 8 + x] = -0.16874f * r - 0.33126f * g + 0.50000f * b;
                    bcr[y * 8 + x] =  0.50000f * r - 0.41869f * g - 0.08131f * b;
                }
            }
            jpg_encode_block(w, by, 0);
            jpg_encode_block(w, bcb, 1);
            jpg_encode_block(w, bcr, 2);
        }
    }
}

static int jpg_finish(jpg_writer_t *w) {
    if (w->bitcnt > 0) {
        jpg_put_bits(w, (1u << (8 - w->bitcnt)) - 1u, 8 - w->bitcnt);
    }
    jpg_putb(w, 0xFF);
    jpg_putb(w, 0xD9);
    jpg_flush(w);
    return !w->io_err;
}

/* -------------------------------------------------------------------------
 * Band-Buffered S Developing Prototype
 * ------------------------------------------------------------------------- */

static int bayer_channel(mf_cfa_t cfa, int y_odd, int x_odd) {
    /* 0 = R, 1 = G, 2 = B */
    static const uint8_t CFA_MAP[4][2][2] = {
        { { 0, 1 }, { 1, 2 } }, /* MF_CFA_RGGB (G7 X, G5 X) */
        { { 1, 2 }, { 0, 1 } }, /* MF_CFA_GBRG (G15) */
        { { 1, 0 }, { 2, 1 } }, /* MF_CFA_GRBG */
        { { 2, 1 }, { 1, 0 } }  /* MF_CFA_BGGR */
    };
    int idx = (cfa >= MF_CFA_RGGB && cfa <= MF_CFA_BGGR) ? (int)cfa : 0;
    return CFA_MAP[idx][y_odd & 1][x_odd & 1];
}

static uint8_t apply_tone_lut(float lin, const uint8_t *lut, int channel) {
    /* Prototype note: samples LUT diagonal only; full 3D tetrahedral interpolation + 1D integer
     * tone table (avoiding soft-float powf / libm) will replace this for the camera .flt build. */
    if (lin < 0.0f) lin = 0.0f;
    float s = powf(lin / (lin + 0.35f) * 1.35f, 1.0f / 2.2f);
    if (s > 1.0f) s = 1.0f;
    int idx = (int)(s * (float)(MF_LUT_GRID - 1) + 0.5f);
    if (idx < 0) idx = 0;
    if (idx >= MF_LUT_GRID) idx = MF_LUT_GRID - 1;
    size_t off = ((size_t)idx * MF_LUT_GRID * MF_LUT_GRID + (size_t)idx * MF_LUT_GRID + (size_t)idx) * 3u + (size_t)channel;
    return lut[off];
}

mf_dev_result_t mf_dev_s_run(const mf_dev_request_t *req, mf_mem_tracker_t *tracker) {
    mf_dev_result_t res;
    memset(&res, 0, sizeof(res));

    if (!req || !req->raw_src || !req->raw_src->read_row || !req->out_jpg_path) {
        res.err = MF_ERR_DEV;
        return res;
    }

    /* Enforce v0 rule: ONLY Size S is enabled; M and L cannot run */
    if (!mf_size_is_enabled(req->requested_size)) {
        res.err = MF_ERR_DEV;
        return res;
    }

    /* Pre-flight order matching Mina ux-spec.md §6: 1) CR2 -> 2) RAM -> 3) Card -> 4) Battery */
    mf_err_t hdr_err = mf_validate_cr2_header(req->cr2_path);
    if (hdr_err != MF_ERR_NONE) {
        res.err = hdr_err;
        return res;
    }
    const mf_raw_source_t *src = req->raw_src;
    if (src->cr2_sliced || src->width < 4 || src->height < 4 || src->white <= src->black) {
        res.err = MF_ERR_RAW;
        return res;
    }

    size_t sys_free = (req->sys_free_bytes > 0) ? req->sys_free_bytes : req->free_ram_bytes;
    mf_dev_mode_t mode = mf_dev_pick_mode(req->free_ram_bytes, req->max_block_bytes, sys_free);
    if (mode == MF_DEV_MODE_NONE) {
        res.err = MF_ERR_MEM;
        return res;
    }
    if (req->free_card_kb < MF_CARD_MIN_FREE_KB) {
        res.err = MF_ERR_CARD;
        return res;
    }
    if (req->battery_pct >= 0 && req->battery_pct < MF_BATT_MIN_PCT) {
        res.err = MF_ERR_BATT;
        return res;
    }

    int out_w = (mode == MF_DEV_MODE_C_FALLBACK_S_LITE) ? MF_S_FALLBACK_WIDTH : MF_S_WIDTH;
    int out_h = (mode == MF_DEV_MODE_C_FALLBACK_S_LITE) ? MF_S_FALLBACK_HEIGHT : MF_S_HEIGHT;
    int band_h = (mode == MF_DEV_MODE_C_FALLBACK_S_LITE) ? MF_S_FALLBACK_BAND_H : MF_S_BAND_H;
    if (band_h <= 0 || (band_h % 8) != 0) {
        res.err = MF_ERR_DEV;
        return res;
    }
    res.mode_used = mode;
    res.out_width = out_w;
    res.out_height = out_h;

    char tmp_path[512];
    char old_path[512];
    if (!mf_make_sibling_path(tmp_path, sizeof(tmp_path), req->out_jpg_path, ".TMP") ||
        !mf_make_sibling_path(old_path, sizeof(old_path), req->out_jpg_path, ".OLD")) {
        res.err = MF_ERR_SAVE;
        return res;
    }
    /* Clean up any stale .TMP left by an earlier power loss before starting */
    remove(tmp_path);

    /* Allocate band-streaming working buffers (all freed unconditionally at cleanup) */
    size_t sz_row   = (size_t)src->width * sizeof(uint16_t);
    size_t sz_sums  = (size_t)out_w * (size_t)band_h * 3u * sizeof(uint32_t);
    size_t sz_cnts  = (size_t)out_w * (size_t)band_h * 3u * sizeof(uint16_t);
    size_t sz_lut   = (size_t)MF_LUT_BYTES;
    size_t sz_rgb   = (size_t)out_w * (size_t)band_h * 3u;
    size_t sz_jbuf  = (size_t)JPG_BUF_SIZE;
    size_t sz_jw    = sizeof(jpg_writer_t);
    size_t sz_glow  = (mode == MF_DEV_MODE_C_FALLBACK_S_LITE) ? 0u : (180u * 120u * sizeof(float));

    uint16_t     *raw_row   = (uint16_t     *)mf_mem_alloc(tracker, sz_row);
    uint32_t     *band_sums = (uint32_t     *)mf_mem_alloc(tracker, sz_sums);
    uint16_t     *band_cnts = (uint16_t     *)mf_mem_alloc(tracker, sz_cnts);
    uint8_t      *lut       = (uint8_t      *)mf_mem_alloc(tracker, sz_lut);
    uint8_t      *band_rgb  = (uint8_t      *)mf_mem_alloc(tracker, sz_rgb);
    uint8_t      *jpg_buf   = (uint8_t      *)mf_mem_alloc(tracker, sz_jbuf);
    jpg_writer_t *jw        = (jpg_writer_t *)mf_mem_alloc(tracker, sz_jw);
    float        *glow_grid = sz_glow ? (float *)mf_mem_alloc(tracker, sz_glow) : NULL;

    int tmp_created = 0;
    FILE *fp = NULL;

    if (!raw_row || !band_sums || !band_cnts || !lut || !band_rgb || !jpg_buf || !jw || (sz_glow && !glow_grid)) {
        res.err = MF_ERR_MEM;
        goto cleanup;
    }

    /* Populate identity 33^3 film LUT (placeholder until LOOKnn.LUT loader is wired on camera) */
    for (int b = 0; b < MF_LUT_GRID; ++b) {
        for (int g = 0; g < MF_LUT_GRID; ++g) {
            for (int r = 0; r < MF_LUT_GRID; ++r) {
                size_t off = ((size_t)b * MF_LUT_GRID * MF_LUT_GRID + (size_t)g * MF_LUT_GRID + (size_t)r) * 3u;
                lut[off + 0] = (uint8_t)((r * 255 + (MF_LUT_GRID - 1) / 2) / (MF_LUT_GRID - 1));
                lut[off + 1] = (uint8_t)((g * 255 + (MF_LUT_GRID - 1) / 2) / (MF_LUT_GRID - 1));
                lut[off + 2] = (uint8_t)((b * 255 + (MF_LUT_GRID - 1) / 2) / (MF_LUT_GRID - 1));
            }
        }
    }

    /* Step 1: Reading RAW (0 -> 25%) */
    if (req->on_progress) req->on_progress(req->cb_ctx, 1, 5);
    if (req->should_cancel && req->should_cancel(req->cb_ctx)) {
        res.canceled = 1;
        res.err = MF_ERR_NONE;
        goto cleanup;
    }

    fp = fopen(tmp_path, "wb");
    if (!fp) {
        res.err = MF_ERR_SAVE;
        goto cleanup;
    }
    tmp_created = 1;

    jpg_start(jw, fp, jpg_buf, out_w, out_h);
    if (req->on_progress) req->on_progress(req->cb_ctx, 1, 25);

    /* Steps 2 & 3: Developing + Streaming JPEG band by band (25% -> 85%) */
    float inv_span = 1.0f / (float)(src->white - src->black);
    float wb_r = (src->wb_r > 0.1f) ? src->wb_r : 1.0f;
    float wb_b = (src->wb_b > 0.1f) ? src->wb_b : 1.0f;
    int nbands = (out_h + band_h - 1) / band_h;

    for (int bi = 0; bi < nbands; ++bi) {
        if (req->should_cancel && req->should_cancel(req->cb_ctx)) {
            res.canceled = 1;
            res.err = MF_ERR_NONE;
            goto cleanup;
        }
        int oy0 = bi * band_h;
        int cur_h = (oy0 + band_h <= out_h) ? band_h : (out_h - oy0);
        memset(band_sums, 0, sz_sums);
        memset(band_cnts, 0, sz_cnts);

        int sy0 = (int)((int64_t)oy0 * src->height / out_h);
        int sy1 = (int)((int64_t)(oy0 + cur_h) * src->height / out_h);
        if (sy1 > src->height) sy1 = src->height;

        for (int sy = sy0; sy < sy1; ++sy) {
            if (!src->read_row(src->ctx, sy, raw_row)) {
                res.err = MF_ERR_RAW;
                goto cleanup;
            }
            int oy = (int)((int64_t)sy * out_h / src->height) - oy0;
            if (oy < 0) oy = 0;
            if (oy >= cur_h) oy = cur_h - 1;
            int row_odd = sy & 1;
            for (int sx = 0; sx < src->width; ++sx) {
                int ox = (int)((int64_t)sx * out_w / src->width);
                if (ox >= out_w) ox = out_w - 1;
                int ch = bayer_channel(src->cfa, row_odd, sx & 1);
                int v = (int)raw_row[sx] - src->black;
                if (v < 0) v = 0;
                size_t idx = ((size_t)oy * (size_t)out_w + (size_t)ox) * 3u + (size_t)ch;
                band_sums[idx] += (uint32_t)v;
                band_cnts[idx]++;
            }
        }

        for (int y = 0; y < cur_h; ++y) {
            for (int x = 0; x < out_w; ++x) {
                size_t base = ((size_t)y * (size_t)out_w + (size_t)x) * 3u;
                float r = band_cnts[base + 0] ? ((float)band_sums[base + 0] / (float)band_cnts[base + 0]) * inv_span * wb_r : 0.0f;
                float g = band_cnts[base + 1] ? ((float)band_sums[base + 1] / (float)band_cnts[base + 1]) * inv_span        : 0.0f;
                float b = band_cnts[base + 2] ? ((float)band_sums[base + 2] / (float)band_cnts[base + 2]) * inv_span * wb_b : 0.0f;
                band_rgb[base + 0] = apply_tone_lut(r, lut, 0);
                band_rgb[base + 1] = apply_tone_lut(g, lut, 1);
                band_rgb[base + 2] = apply_tone_lut(b, lut, 2);
            }
        }

        jpg_encode_band(jw, band_rgb, out_w, cur_h);
        if (jw->io_err) {
            res.err = MF_ERR_SAVE;
            goto cleanup;
        }

        if (req->on_progress) {
            int pct = 25 + ((bi + 1) * 60) / nbands;
            int step = (pct < 65) ? 2 : 3;
            req->on_progress(req->cb_ctx, step, pct);
        }
    }

    /* Final cancel check BEFORE entering Step 4 Saving ("Nothing is saved" guarantee) */
    if (req->should_cancel && req->should_cancel(req->cb_ctx)) {
        res.canceled = 1;
        res.err = MF_ERR_NONE;
        goto cleanup;
    }

    /* Step 4: Saving (85% -> 100%, keys locked, safe .JPG -> .OLD, .TMP -> .JPG, remove .OLD) */
    if (req->on_enter_saving) req->on_enter_saving(req->cb_ctx, 90);
    int ok_finish = jpg_finish(jw);
    int ok_close = (fclose(fp) == 0);
    fp = NULL;
    if (!ok_finish || !ok_close) {
        res.err = MF_ERR_SAVE;
        goto cleanup;
    }

    int had_old = 0;
    if (file_exists_rb(req->out_jpg_path)) {
        remove(old_path);
        if (rename(req->out_jpg_path, old_path) != 0) {
            res.err = MF_ERR_SAVE;
            goto cleanup;
        }
        had_old = 1;
    }

    if (rename(tmp_path, req->out_jpg_path) != 0) {
        if (had_old) {
            /* Restore previous JPEG so neither old nor new is lost */
            rename(old_path, req->out_jpg_path);
        }
        res.err = MF_ERR_SAVE;
        goto cleanup;
    }
    tmp_created = 0;
    if (had_old) {
        remove(old_path);
    }

    if (req->on_progress) req->on_progress(req->cb_ctx, 4, 100);
    res.err = MF_ERR_NONE;

cleanup:
    if (fp) fclose(fp);
    if (tmp_created) remove(tmp_path);
    mf_mem_free(tracker, glow_grid, sz_glow);
    mf_mem_free(tracker, jw, sz_jw);
    mf_mem_free(tracker, jpg_buf, sz_jbuf);
    mf_mem_free(tracker, band_rgb, sz_rgb);
    mf_mem_free(tracker, lut, sz_lut);
    mf_mem_free(tracker, band_cnts, sz_cnts);
    mf_mem_free(tracker, band_sums, sz_sums);
    mf_mem_free(tracker, raw_row, sz_row);
    res.peak_ram_bytes = tracker ? tracker->peak_bytes : 0;
    return res;
}
