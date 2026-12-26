#include "mfilm_dev_s.h"

#include "mfilm_cr2.h"
#include "mfilm_div.h"
#include "mfilm_io.h"
#include "mfilm_tables.h"

#include <stdio.h>
#include <stdlib.h>     /* CHDK declares rename() and remove() here */
#include <string.h>

/* =========================================================================
 * Size S develop: integer pipeline (no float, no libm)
 *
 *   pass 1  Step 1 "Reading RAW"   meter a 720 x 480 virtual print (every 4th row and column,
 *                                  a log-average exposure meter) and measure the black level
 *   pass 2  Steps 2-3              2 x 2 Bayer blocks -> box mean per output pixel -> white balance
 *                                  -> camera matrix -> exposure -> vignette -> Cineon place
 *                                  -> tetrahedral 33^3 film table -> integer DCT JPEG, band by band
 *   Step 4  Saving                 .JPG -> .OLD, .TMP -> .JPG, remove .OLD
 *           or, with req->jpg_ram  the whole JPEG was kept in RAM: open / write / close the .JPG once
 * ========================================================================= */

#define METER_W         720         /* the exposure meter works on a 720 x 480 print */
#define METER_H         480
#define METER_STEP      4           /* every 4th row and column of that print */
#define LOG2_KEY_Q16    (-208694)   /* log2(0.11): the meter brings the log-average luminance to 0.11 */
#define SCAN_EV_MIN     (-2 * 65536)
#define SCAN_EV_MAX     (229376)    /* 3.5 EV */
#define SLIDE_EV_Q16    65536       /* slide film: nothing is measured, +1 EV */
#define TOTAL_EV_MIN    (-8 * 65536)
#define TOTAL_EV_MAX    (7 * 65536 - 1)
#define LOG_FLOOR_Q16   7           /* 1e-4 in Q16 (log of black stays finite) */
#define LUMA_R_Q16      13933       /* 0.2126 */
#define LUMA_G_Q16      46871       /* 0.7152 */
#define LUMA_B_Q16      4732        /* 0.0722 */
#define VIGNETTE_Q12    2458        /* 0.06 * 4096 * 10 (one decimal kept) */
#define LIGHT_MAX       65535       /* 16.0 in Q12: light above 16.0 is cut */

static int (*g_rename)(const char *, const char *) = rename;

void mf_dev_set_rename_hook(int (*fn)(const char *from, const char *to)) {
    g_rename = fn ? fn : rename;
}

static mf_dev_band_fn g_band_hook;
static void *g_band_ctx;

void mf_dev_set_band_hook(mf_dev_band_fn fn, void *ctx) {
    g_band_hook = fn;
    g_band_ctx = ctx;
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

mf_dev_mode_t mf_dev_pick_mode_borrowed(size_t arena_bytes, size_t sys_free_bytes) {
    if (sys_free_bytes < MF_RAM_SYS_FLOOR_BORROW) return MF_DEV_MODE_NONE;
    if (arena_bytes >= MF_RAM_MODE_B_WORK) return MF_DEV_MODE_B_STREAMING_S;
    if (arena_bytes >= MF_RAM_MODE_C_WORK) return MF_DEV_MODE_C_FALLBACK_S_LITE;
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
 * Film table (LOOKnn.LUT)
 * ------------------------------------------------------------------------- */

mf_err_t mf_dev_load_lut(const char *lut_path, uint8_t *lut) {
    if (!lut) return MF_ERR_DEV;
    if (!lut_path || !lut_path[0]) {
        /* Neutral print: each colour through the same plain curve over Cineon code */
        size_t off = 0;
        for (int b = 0; b < MF_LUT_GRID; ++b)
            for (int g = 0; g < MF_LUT_GRID; ++g)
                for (int r = 0; r < MF_LUT_GRID; ++r) {
                    lut[off++] = MF_PLAIN_PRINT[r];
                    lut[off++] = MF_PLAIN_PRINT[g];
                    lut[off++] = MF_PLAIN_PRINT[b];
                }
        return MF_ERR_NONE;
    }
    FILE *f = fopen(lut_path, "rb");
    if (!f) return MF_ERR_DEV;
    uint8_t hdr[8], extra;
    /* The table must end exactly after 33^3 x 3 bytes (fread of one more byte gives 0; CHDK has no fgetc). */
    int ok = fread(hdr, 1, sizeof(hdr), f) == sizeof(hdr) && memcmp(hdr, "FOL1", 4) == 0 &&
             fread(lut, 1, MF_LUT_BYTES, f) == (size_t)MF_LUT_BYTES && fread(&extra, 1, 1, f) == 0;
    fclose(f);
    return ok ? MF_ERR_NONE : MF_ERR_DEV;
}

/* Tetrahedral lookup at grid places in 1/256 (the same interpolation as fos_dev.c lut_apply) */
void mf_dev_lut_apply(const uint8_t *lut, int pr, int pg, int pb, uint8_t out[3]) {
    int fr = pr & 255, fg = pg & 255, fb = pb & 255;
    const uint8_t *p = lut + ((size_t)(((pb >> 8) * MF_LUT_GRID + (pg >> 8)) * MF_LUT_GRID + (pr >> 8))) * 3u;
    const int R = 3, G = 3 * MF_LUT_GRID, B = 3 * MF_LUT_GRID * MF_LUT_GRID;
    int o1, o2, w0, w1, w2, w3;
    if (fr >= fg) {
        if (fg >= fb)      { o1 = R; o2 = R + G; w0 = 256 - fr; w1 = fr - fg; w2 = fg - fb; w3 = fb; }
        else if (fr >= fb) { o1 = R; o2 = R + B; w0 = 256 - fr; w1 = fr - fb; w2 = fb - fg; w3 = fg; }
        else               { o1 = B; o2 = R + B; w0 = 256 - fb; w1 = fb - fr; w2 = fr - fg; w3 = fg; }
    } else {
        if (fb >= fg)      { o1 = B; o2 = G + B; w0 = 256 - fb; w1 = fb - fg; w2 = fg - fr; w3 = fr; }
        else if (fb >= fr) { o1 = G; o2 = G + B; w0 = 256 - fg; w1 = fg - fb; w2 = fb - fr; w3 = fr; }
        else               { o1 = G; o2 = R + G; w0 = 256 - fg; w1 = fg - fr; w2 = fr - fb; w3 = fb; }
    }
    const int o3 = R + G + B;
    for (int c = 0; c < 3; ++c, ++p)
        out[c] = (uint8_t)((w0 * p[0] + w1 * p[o1] + w2 * p[o2] + w3 * p[o3] + 128) >> 8);
}

/* -------------------------------------------------------------------------
 * Fixed-point log2 / exp2 (tables from tools/gen_tables.py)
 * ------------------------------------------------------------------------- */

/* log2(x) in Q16 for x >= 1 */
static int32_t ilog2_q16(uint32_t x) {
    int n = 0;
    while ((x >> n) > 1u) n++;
    uint32_t y = (n >= 16) ? (x >> (n - 16)) : (x << (16 - n));     /* 65536 .. 131071 */
    uint32_t idx = (y >> 8) & 255u, f = y & 255u;
    uint32_t a = MF_LOG2_Q16[idx], b = MF_LOG2_Q16[idx + 1];
    return (int32_t)(n * 65536) + (int32_t)(a + (((b - a) * f + 128u) >> 8));
}

/* 2^(ev) as a Q12 gain, ev in Q16 within [TOTAL_EV_MIN, TOTAL_EV_MAX] */
static uint32_t exp2_gain_q12(int32_t ev) {
    int32_t n = (ev >= 0) ? (ev / 65536) : -((-ev + 65535) / 65536);
    uint32_t frac = (uint32_t)(ev - n * 65536);                         /* 0 .. 65535 */
    uint32_t idx = frac >> 8, f = frac & 255u;
    uint32_t a = MF_EXP2_Q16[idx], b = MF_EXP2_Q16[idx + 1];
    uint32_t e = a + (((b - a) * f + 128u) >> 8);                        /* Q16, 1.0 .. 2.0 */
    return (n >= 4) ? (e << (n - 4)) : (e >> (4 - n));
}

/* -------------------------------------------------------------------------
 * Streaming Baseline JPEG encoder (4:4:4, integer DCT)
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
    FILE *fp;                   /* NULL: the whole JPEG stays in buf (req->jpg_ram) */
    uint8_t *buf;
    size_t cap;
    size_t pos;
    int io_err;
    uint32_t bitbuf;
    int bitcnt;
    uint16_t dc_y_code[12], dc_c_code[12], ac_y_code[256], ac_c_code[256];
    uint8_t  dc_y_len[12],  dc_c_len[12],  ac_y_len[256],  ac_c_len[256];
    int prev_dc[3];
    int32_t blk[3][64];         /* Y, Cb, Cr work blocks (kept off the CHDK task stack) */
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
        code = (uint16_t)(code << 1);
    }
}

static void jpg_flush(jpg_writer_t *w) {
    if (!w->fp) {
        w->io_err = 1;                      /* RAM is full: only reached with bytes still to come */
        return;
    }
    if (w->pos > 0 && !w->io_err) {
        if (fwrite(w->buf, 1, w->pos, w->fp) != w->pos) {
            w->io_err = 1;
        }
        w->pos = 0;
    }
}

static void jpg_putb(jpg_writer_t *w, uint8_t b) {
    if (w->io_err) return;
    if (w->pos == w->cap) {
        jpg_flush(w);
        if (w->io_err) return;
    }
    w->buf[w->pos++] = b;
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

static void jpg_start(jpg_writer_t *w, FILE *fp, uint8_t *io_buf, size_t cap, int width, int height) {
    memset(w, 0, sizeof(*w));
    w->fp = fp;
    w->buf = io_buf;
    w->cap = cap;
    build_huff(DC_Y_BITS, DC_Y_VALS, w->dc_y_code, w->dc_y_len);
    build_huff(DC_C_BITS, DC_C_VALS, w->dc_c_code, w->dc_c_len);
    build_huff(AC_Y_BITS, AC_Y_VALS, w->ac_y_code, w->ac_y_len);
    build_huff(AC_C_BITS, AC_C_VALS, w->ac_c_code, w->ac_c_len);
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

/* Forward DCT: the IJG "islow" integer algorithm (jfdctint.c, Loeffler-Ligtenberg-Moschytz),
 * 13-bit constants. The result is 8x the orthonormal JPEG DCT; quantization divides it out. */
#define DCT_CONST_BITS  13
#define DCT_PASS1_BITS  2
#define FIX_0_298631336 2446
#define FIX_0_390180644 3196
#define FIX_0_541196100 4433
#define FIX_0_765366865 6270
#define FIX_0_899976223 7373
#define FIX_1_175875602 9633
#define FIX_1_501321110 12299
#define FIX_1_847759065 15137
#define FIX_1_961570560 16069
#define FIX_2_053119869 16819
#define FIX_2_562915447 20995
#define FIX_3_072711026 25172
#define DESCALE(x, n)   (((x) + ((int32_t)1 << ((n) - 1))) >> (n))

void mf_dev_fdct_islow(int32_t *d) {
    int32_t tmp0, tmp1, tmp2, tmp3, tmp4, tmp5, tmp6, tmp7;
    int32_t tmp10, tmp11, tmp12, tmp13, z1, z2, z3, z4, z5;

    for (int r = 0; r < 8; ++r) {
        int32_t *p = d + 8 * r;
        tmp0 = p[0] + p[7]; tmp7 = p[0] - p[7];
        tmp1 = p[1] + p[6]; tmp6 = p[1] - p[6];
        tmp2 = p[2] + p[5]; tmp5 = p[2] - p[5];
        tmp3 = p[3] + p[4]; tmp4 = p[3] - p[4];
        tmp10 = tmp0 + tmp3; tmp13 = tmp0 - tmp3;
        tmp11 = tmp1 + tmp2; tmp12 = tmp1 - tmp2;
        p[0] = (tmp10 + tmp11) * (1 << DCT_PASS1_BITS);
        p[4] = (tmp10 - tmp11) * (1 << DCT_PASS1_BITS);
        z1 = (tmp12 + tmp13) * FIX_0_541196100;
        p[2] = DESCALE(z1 + tmp13 * FIX_0_765366865, DCT_CONST_BITS - DCT_PASS1_BITS);
        p[6] = DESCALE(z1 - tmp12 * FIX_1_847759065, DCT_CONST_BITS - DCT_PASS1_BITS);
        z1 = tmp4 + tmp7; z2 = tmp5 + tmp6; z3 = tmp4 + tmp6; z4 = tmp5 + tmp7;
        z5 = (z3 + z4) * FIX_1_175875602;
        tmp4 *= FIX_0_298631336; tmp5 *= FIX_2_053119869;
        tmp6 *= FIX_3_072711026; tmp7 *= FIX_1_501321110;
        z1 *= -FIX_0_899976223; z2 *= -FIX_2_562915447;
        z3 *= -FIX_1_961570560; z4 *= -FIX_0_390180644;
        z3 += z5; z4 += z5;
        p[7] = DESCALE(tmp4 + z1 + z3, DCT_CONST_BITS - DCT_PASS1_BITS);
        p[5] = DESCALE(tmp5 + z2 + z4, DCT_CONST_BITS - DCT_PASS1_BITS);
        p[3] = DESCALE(tmp6 + z2 + z3, DCT_CONST_BITS - DCT_PASS1_BITS);
        p[1] = DESCALE(tmp7 + z1 + z4, DCT_CONST_BITS - DCT_PASS1_BITS);
    }
    for (int c = 0; c < 8; ++c) {
        int32_t *p = d + c;
        tmp0 = p[0] + p[56]; tmp7 = p[0] - p[56];
        tmp1 = p[8] + p[48]; tmp6 = p[8] - p[48];
        tmp2 = p[16] + p[40]; tmp5 = p[16] - p[40];
        tmp3 = p[24] + p[32]; tmp4 = p[24] - p[32];
        tmp10 = tmp0 + tmp3; tmp13 = tmp0 - tmp3;
        tmp11 = tmp1 + tmp2; tmp12 = tmp1 - tmp2;
        p[0]  = DESCALE(tmp10 + tmp11, DCT_PASS1_BITS);
        p[32] = DESCALE(tmp10 - tmp11, DCT_PASS1_BITS);
        z1 = (tmp12 + tmp13) * FIX_0_541196100;
        p[16] = DESCALE(z1 + tmp13 * FIX_0_765366865, DCT_CONST_BITS + DCT_PASS1_BITS);
        p[48] = DESCALE(z1 - tmp12 * FIX_1_847759065, DCT_CONST_BITS + DCT_PASS1_BITS);
        z1 = tmp4 + tmp7; z2 = tmp5 + tmp6; z3 = tmp4 + tmp6; z4 = tmp5 + tmp7;
        z5 = (z3 + z4) * FIX_1_175875602;
        tmp4 *= FIX_0_298631336; tmp5 *= FIX_2_053119869;
        tmp6 *= FIX_3_072711026; tmp7 *= FIX_1_501321110;
        z1 *= -FIX_0_899976223; z2 *= -FIX_2_562915447;
        z3 *= -FIX_1_961570560; z4 *= -FIX_0_390180644;
        z3 += z5; z4 += z5;
        p[56] = DESCALE(tmp4 + z1 + z3, DCT_CONST_BITS + DCT_PASS1_BITS);
        p[40] = DESCALE(tmp5 + z2 + z4, DCT_CONST_BITS + DCT_PASS1_BITS);
        p[24] = DESCALE(tmp6 + z2 + z3, DCT_CONST_BITS + DCT_PASS1_BITS);
        p[8]  = DESCALE(tmp7 + z1 + z4, DCT_CONST_BITS + DCT_PASS1_BITS);
    }
}

static void jpg_encode_block(jpg_writer_t *w, int32_t *blk, int comp) {
    const uint8_t *q = (comp == 0) ? STD_QUANT_Y : STD_QUANT_C;
    const uint16_t *dc_c = (comp == 0) ? w->dc_y_code : w->dc_c_code;
    const uint8_t  *dc_l = (comp == 0) ? w->dc_y_len  : w->dc_c_len;
    const uint16_t *ac_c = (comp == 0) ? w->ac_y_code : w->ac_c_code;
    const uint8_t  *ac_l = (comp == 0) ? w->ac_y_len  : w->ac_c_len;

    mf_dev_fdct_islow(blk);
    int zz[64];
    for (int i = 0; i < 64; ++i) {
        int32_t div = (int32_t)q[i] * 8;            /* the DCT is 8x scaled */
        int32_t v = blk[i];
        int32_t qv = (v >= 0) ? (v + div / 2) / div : -((-v + div / 2) / div);
        zz[ZIGZAG[i]] = (int)qv;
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
    int32_t *by = w->blk[0], *bcb = w->blk[1], *bcr = w->blk[2];
    for (int my = 0; my < band_rows; my += 8) {
        for (int mx = 0; mx < width; mx += 8) {
            for (int y = 0; y < 8; ++y) {
                int sy = (my + y < band_rows) ? (my + y) : (band_rows - 1);
                for (int x = 0; x < 8; ++x) {
                    int sx = (mx + x < width) ? (mx + x) : (width - 1);
                    const uint8_t *p = rgb + ((size_t)sy * (size_t)width + (size_t)sx) * 3u;
                    int32_t r = p[0], g = p[1], b = p[2];
                    /* JFIF YCbCr in 16-bit fixed point (IJG jccolor.c), centred on 0 for the DCT */
                    by[y * 8 + x]  = ((19595 * r + 38470 * g + 7471 * b + 32768) >> 16) - 128;
                    bcb[y * 8 + x] = ((-11059 * r - 21709 * g + 32768 * b + (128 << 16) + 32767) >> 16) - 128;
                    bcr[y * 8 + x] = ((32768 * r - 27439 * g - 5329 * b + (128 << 16) + 32767) >> 16) - 128;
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
    if (w->fp) jpg_flush(w);
    return !w->io_err;
}

/* -------------------------------------------------------------------------
 * Light: Bayer sums -> linear sRGB (Q12)
 * ------------------------------------------------------------------------- */

static const uint8_t CFA_LAYOUT[4][2][2] = {    /* 0 = R, 1 = G, 2 = B */
    { { 0, 1 }, { 1, 2 } },     /* MF_CFA_RGGB (G7 X, G5 X, G16, G1 X, SX50 HS, G12, S95...) */
    { { 1, 2 }, { 0, 1 } },     /* MF_CFA_GBRG (G15, S110) */
    { { 1, 0 }, { 2, 1 } },     /* MF_CFA_GRBG */
    { { 2, 1 }, { 1, 0 } }      /* MF_CFA_BGGR */
};

typedef struct {
    int black_q4;
    uint32_t f_q16[3];          /* white balance / (white - black), per 1/16 raw unit, Q16 of Q12 */
    int32_t m[3][3];            /* camera RGB -> linear sRGB, Q12 */
} light_t;

static void light_setup(light_t *L, const mf_raw_source_t *src, int black_q4) {
    L->black_q4 = black_q4;
    uint32_t span_q4 = (uint32_t)(src->white * 16 - black_q4);
    if (span_q4 < 16u) span_q4 = 16u;
    int wb_zero = !src->wb_q12[0] && !src->wb_q12[1] && !src->wb_q12[2];
    for (int c = 0; c < 3; ++c) {
        uint32_t mul = wb_zero ? 4096u : (uint32_t)src->wb_q12[c];
        if (mul < 256u) mul = 256u;             /* 1/16 .. 8 */
        if (mul > 32768u) mul = 32768u;
        L->f_q16[c] = (mul << 16) / span_q4;     /* mul <= 2^15: fits 32 bits */
    }
    int mat_zero = 1;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            if (src->matrix_q12[i][j]) mat_zero = 0;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            L->m[i][j] = mat_zero ? (i == j ? 4096 : 0) : src->matrix_q12[i][j];
}

/* Mean of the Bayer sums of nb 2 x 2 blocks -> white-balanced camera RGB clipped at 1.0 -> matrix
 * -> linear sRGB in Q12, clamped to [0, 4096] (as a clipped LibRaw sRGB output). */
static void light_px(const light_t *L, const uint32_t sums[3], uint32_t nb, int32_t out[3]) {
    int32_t cam[3];
    for (int c = 0; c < 3; ++c) {
        uint32_t cnt = (c == 1) ? 2u * nb : nb;
        uint32_t s = sums[c];
        uint32_t avg_q4 = (s / cnt) * 16u + ((s % cnt) * 16u + cnt / 2u) / cnt;
        int32_t v = (int32_t)avg_q4 - L->black_q4;
        if (v <= 0) { cam[c] = 0; continue; }
        uint64_t lin = ((uint64_t)(uint32_t)v * L->f_q16[c]) >> 16;
        cam[c] = lin > 4096u ? 4096 : (int32_t)lin;
    }
    for (int i = 0; i < 3; ++i) {
        int32_t s = L->m[i][0] * cam[0] + L->m[i][1] * cam[1] + L->m[i][2] * cam[2];
        int32_t v = s <= 0 ? 0 : (s + 2048) >> 12;
        out[i] = v > 4096 ? 4096 : v;
    }
}

/* Lens fall-off: 0.06 t^2 in Q12 for t = 2i / (n - 1) - 1 across the print; n <= 720 keeps it in 32 bits */
static uint32_t vignette_q12(int i, int n) {
    uint32_t a = (uint32_t)(2 * i > n - 1 ? 2 * i - (n - 1) : (n - 1) - 2 * i);
    uint32_t den = (uint32_t)(n - 1) * (uint32_t)(n - 1);
    return (VIGNETTE_Q12 * a * a + 5u * den) / (10u * den);
}

/* First block (row or column) of each output cell: o -> ceil(o * nblocks / nout), o = 0..nout */
static void cell_starts(uint16_t *start, int nout, int nblocks) {
    for (int o = 0; o <= nout; ++o)
        start[o] = (uint16_t)(((uint32_t)o * (uint32_t)nblocks + (uint32_t)nout - 1u) / (uint32_t)nout);
}

/* Add one RAW row's 2 x 2 block columns into the cell sums of one output row */
static void add_row(uint32_t *acc, const uint16_t *row, const uint16_t *cs, int nout, int step,
                    const uint8_t layout_row[2]) {
    const int c0 = layout_row[0], c1 = layout_row[1];
    for (int o = 0; o < nout; o += step) {
        uint32_t s0 = 0, s1 = 0;
        for (int bx = cs[o]; bx < cs[o + 1]; ++bx) {
            s0 += row[2 * bx];
            s1 += row[2 * bx + 1];
        }
        uint32_t *a = acc + (size_t)(o / step) * 3u;
        a[c0] += s0;
        a[c1] += s1;
    }
}

/* -------------------------------------------------------------------------
 * The develop
 * ------------------------------------------------------------------------- */

static int canceled(const mf_dev_request_t *req) {
    return req->should_cancel && req->should_cancel(req->cb_ctx);
}

static void progress(const mf_dev_request_t *req, int step, int pct) {
    if (req->on_progress) req->on_progress(req->cb_ctx, step, pct);
}

/* Power loss between ".JPG -> .OLD" and ".TMP -> .JPG" leaves only .OLD: put it back. */
static void recover_old(const char *jpg_path, const char *old_path) {
    if (!file_exists_rb(jpg_path) && file_exists_rb(old_path)) {
        g_rename(old_path, jpg_path);
    }
}

mf_dev_result_t mf_dev_s_run(const mf_dev_request_t *req, mf_mem_tracker_t *tracker) {
    mf_dev_result_t res;
    memset(&res, 0, sizeof(res));

    if (!req || !req->out_jpg_path || (req->raw_src && !req->raw_src->read_row)) {
        res.err = MF_ERR_DEV;
        return res;
    }

    /* Enforce v0 rule: ONLY Size S is enabled; M and L cannot run */
    if (!mf_size_is_enabled(req->requested_size)) {
        res.err = MF_ERR_DEV;
        return res;
    }

    char tmp_path[512];
    char old_path[512];
    if (!mf_make_sibling_path(tmp_path, sizeof(tmp_path), req->out_jpg_path, ".TMP") ||
        !mf_make_sibling_path(old_path, sizeof(old_path), req->out_jpg_path, ".OLD")) {
        res.err = MF_ERR_SAVE;
        res.save_step = 7;
        return res;
    }
    /* req->jpg_ram: no .TMP / .OLD file, no rename() and no remove() anywhere in the develop. The
     * G7 X Mark II crashes inside Canon's rename (seen on the camera, 2026-12-23). */
    const int in_ram = (req->jpg_ram != NULL);
    if (!in_ram) {
        recover_old(req->out_jpg_path, old_path);
        /* A stale .TMP from an earlier power loss is never a finished print */
        remove(tmp_path);
    }

    /* Pre-flight order of the UX spec, section 6: 1) CR2 -> 2) RAM -> 3) Card -> 4) Battery */
    mf_cr2_info_t info;
    mf_raw_source_t cr2_src;
    const mf_raw_source_t *src = req->raw_src;
    if (src) {
        mf_err_t hdr_err = mf_validate_cr2_header(req->cr2_path);
        if (hdr_err != MF_ERR_NONE) {
            res.err = hdr_err;
            return res;
        }
    } else {
        mf_err_t perr = mf_cr2_probe(req->cr2_path, &info);
        if (perr != MF_ERR_NONE) {
            res.err = perr;
            return res;
        }
        for (size_t i = 0; i + 1 < sizeof(res.model) && info.model[i]; ++i) res.model[i] = info.model[i];
        res.unknown_camera = info.known_camera ? 0 : 1;
        /* The source is bound after the reader is open; this one only carries the sizes */
        mf_cr2_bind_source(&cr2_src, NULL, &info);
        src = &cr2_src;
    }
    if (src->width < 2 * MF_S_FALLBACK_WIDTH || src->height < 2 * MF_S_FALLBACK_HEIGHT ||
        src->bits < 8 || src->bits > 16 || src->white <= src->black || src->black < 0 || src->width > 2 * 65535) {
        res.err = MF_ERR_RAW;
        return res;
    }

    size_t sys_free = (req->sys_free_bytes > 0) ? req->sys_free_bytes : req->free_ram_bytes;
    mf_dev_mode_t mode = (tracker && tracker->arena)
        ? mf_dev_pick_mode_borrowed(tracker->arena_size, sys_free)
        : mf_dev_pick_mode(req->free_ram_bytes, req->max_block_bytes, sys_free);
    if (mode == MF_DEV_MODE_NONE) {
        res.err = MF_ERR_MEM;
        return res;
    }
    /* No budget from the caller (the camera module passes 0): hold the develop to the mode's
     * working budget, so a header that asks for more fails with E-MEM instead of draining RAM. */
    if (tracker && tracker->budget_bytes == 0) {
        tracker->budget_bytes = (mode == MF_DEV_MODE_C_FALLBACK_S_LITE) ? MF_RAM_MODE_C_WORK : MF_RAM_MODE_B_WORK;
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
    int bw = src->width / 2, bh = src->height / 2;             /* 2 x 2 Bayer blocks */
    /* The print is 3:2, like a 35 mm frame. A 4:3 sensor (G1 X, G12, G15, G16, S95, S110, SX50 HS)
     * gives its centred 3:2 part instead of being squeezed into it; bx0 / by0 are in blocks. */
    int bx0 = 0, by0 = 0;
    if ((uint32_t)bw * 2u > (uint32_t)bh * 3u) {
        int w = (int)(((uint32_t)bh * 3u) / 2u);
        bx0 = (bw - w) / 2;
        bw = w;
    } else if ((uint32_t)bw * 2u < (uint32_t)bh * 3u) {
        int h = (int)(((uint32_t)bw * 2u) / 3u);
        by0 = (bh - h) / 2;
        bh = h;
    }
    if (bw < out_w || bh < out_h) {
        res.err = MF_ERR_RAW;
        return res;
    }
    /* The meter works on a 720 x 480 print whenever the RAW is big enough */
    const int meter_w = (bw >= METER_W && bh >= METER_H) ? METER_W : out_w;
    const int meter_h = (bw >= METER_W && bh >= METER_H) ? METER_H : out_h;
    const int meter_cells = (meter_w + METER_STEP - 1) / METER_STEP;
    res.mode_used = mode;
    res.out_width = out_w;
    res.out_height = out_h;

    /* Working buffers (all freed unconditionally at cleanup) */
    int cs_n = (meter_w > out_w ? meter_w : out_w) + 1;
    size_t sz_row   = (size_t)src->width * sizeof(uint16_t);
    size_t sz_sums  = (size_t)out_w * (size_t)band_h * 3u * sizeof(uint32_t);
    size_t sz_meter = (size_t)meter_cells * 3u * sizeof(uint32_t);
    size_t sz_cs    = (size_t)cs_n * sizeof(uint16_t);
    size_t sz_vx    = (size_t)out_w * sizeof(uint16_t);
    size_t sz_lut   = (size_t)MF_LUT_BYTES;
    size_t sz_rgb   = (size_t)out_w * (size_t)band_h * 3u;
    size_t sz_jbuf  = (size_t)JPG_BUF_SIZE;
    size_t sz_jw    = sizeof(jpg_writer_t);

    mf_cr2_reader_t *reader = NULL;
    uint16_t     *raw_row   = NULL;
    uint32_t     *band_sums = NULL;
    uint32_t     *meter     = NULL;
    uint16_t     *cs        = NULL;
    uint16_t     *vx        = NULL;
    uint8_t      *lut       = NULL;
    uint8_t      *band_rgb  = NULL;
    uint8_t      *jpg_buf   = NULL;
    jpg_writer_t *jw        = NULL;
    int tmp_created = 0;
    FILE *fp = NULL;

    if (!req->raw_src) {
        mf_err_t oerr = mf_cr2_reader_open(&reader, req->cr2_path, &info, tracker);
        if (oerr != MF_ERR_NONE) {
            res.err = oerr;
            goto cleanup;
        }
        mf_cr2_bind_source(&cr2_src, reader, &info);
    }

    raw_row   = (uint16_t     *)mf_mem_alloc(tracker, sz_row);
    band_sums = (uint32_t     *)mf_mem_alloc(tracker, sz_sums);
    meter     = (uint32_t     *)mf_mem_alloc(tracker, sz_meter);
    cs        = (uint16_t     *)mf_mem_alloc(tracker, sz_cs);
    vx        = (uint16_t     *)mf_mem_alloc(tracker, sz_vx);
    lut       = (uint8_t      *)mf_mem_alloc(tracker, sz_lut);
    band_rgb  = (uint8_t      *)mf_mem_alloc(tracker, sz_rgb);
    jpg_buf   = (uint8_t      *)mf_mem_alloc(tracker, sz_jbuf);
    jw        = (jpg_writer_t *)mf_mem_alloc(tracker, sz_jw);
    if (!raw_row || !band_sums || !meter || !cs || !vx || !lut || !band_rgb || !jpg_buf || !jw) {
        res.err = MF_ERR_MEM;
        goto cleanup;
    }

    if (mf_dev_load_lut(req->lut_path, lut) != MF_ERR_NONE) {
        res.err = MF_ERR_DEV;
        goto cleanup;
    }
    res.lut_loaded = (req->lut_path && req->lut_path[0]) ? 1 : 0;

    const uint8_t (*layout)[2] = CFA_LAYOUT[((unsigned)src->cfa <= 3u) ? (int)src->cfa : 0];

    /* ---- Step 1: Reading RAW (5 -> 25%): pass 1, metering + black level ---- */
    progress(req, 1, 5);
    if (canceled(req)) {
        res.canceled = 1;
        goto cleanup;
    }
    int32_t ev = SLIDE_EV_Q16;
    {
        light_t L;
        int have_black = 0;
        int64_t log_sum = 0;
        int32_t log_n = 0;
        cell_starts(cs, meter_w, bw);
        uint16_t rs_lo, rs_hi;
        for (int oy = 0; oy < meter_h; oy += METER_STEP) {
            if (canceled(req)) {
                res.canceled = 1;
                goto cleanup;
            }
            rs_lo = (uint16_t)(((uint32_t)oy * (uint32_t)bh + (uint32_t)meter_h - 1u) / (uint32_t)meter_h);
            rs_hi = (uint16_t)(((uint32_t)(oy + 1) * (uint32_t)bh + (uint32_t)meter_h - 1u) / (uint32_t)meter_h);
            memset(meter, 0, sz_meter);
            for (int by = rs_lo; by < rs_hi; ++by) {
                for (int k = 0; k < 2; ++k) {
                    if (!src->read_row(src->ctx, 2 * (by0 + by) + k, raw_row)) {
                        res.err = MF_ERR_RAW;
                        goto cleanup;
                    }
                    add_row(meter, raw_row + 2 * bx0, cs, meter_w, METER_STEP, layout[k]);
                }
                if (!have_black) {
                    /* First estimate: rows above the picture, or the source's own default */
                    light_setup(&L, src, src->black_q4 ? src->black_q4(src->ctx) : src->black * 16);
                    have_black = 1;
                }
            }
            if (!req->film_slide) {
                for (int ox = 0, i = 0; ox < meter_w; ox += METER_STEP, ++i) {
                    uint32_t nb = (uint32_t)(rs_hi - rs_lo) * (uint32_t)(cs[ox + 1] - cs[ox]);
                    int32_t lin[3];
                    light_px(&L, meter + (size_t)i * 3u, nb, lin);
                    uint32_t l = (uint32_t)(LUMA_R_Q16 * lin[0] + LUMA_G_Q16 * lin[1] + LUMA_B_Q16 * lin[2]) >> 12;
                    if (l > 65536u) l = 65536u;
                    log_sum += ilog2_q16(l + LOG_FLOOR_Q16) - 16 * 65536;
                    log_n++;
                }
            }
            int pct1 = 5 + (20 * (oy + METER_STEP)) / meter_h;
            progress(req, 1, pct1 > 25 ? 25 : pct1);
        }
        if (!req->film_slide && log_n > 0) {
            int64_t mean = mf_sdiv64_32(log_sum, (uint32_t)log_n);
            int64_t e = (int64_t)LOG2_KEY_Q16 - mean;
            if (e < SCAN_EV_MIN) e = SCAN_EV_MIN;
            if (e > SCAN_EV_MAX) e = SCAN_EV_MAX;
            ev = (int32_t)e;
        }
    }
    {
        int64_t total = (int64_t)ev + req->film_ev_q16;
        if (total < TOTAL_EV_MIN) total = TOTAL_EV_MIN;
        if (total > TOTAL_EV_MAX) total = TOTAL_EV_MAX;
        ev = (int32_t)total;
    }
    /* Second check for a damaged scan: real PowerShot files clamp no sample at all, so more than
     * 0.1% clamped samples means broken data (e.g. a scan cut short), not a picture. Pass 1 stops at
     * the last metered row; the rows below it are checked again after pass 2 (see the last band). */
    const uint32_t clamp_limit = reader
        ? ((uint32_t)info.raw_w * (uint32_t)(info.crop_t + info.crop_h)) / 1000u : 0u;
    long clamped_pass1 = 0;
    if (reader) {
        clamped_pass1 = mf_cr2_reader_clamped(reader);
        if ((uint32_t)clamped_pass1 > clamp_limit) {
            res.err = MF_ERR_RAW;
            goto cleanup;
        }
    }
    res.ev_q16 = ev;
    const uint32_t k_q12 = exp2_gain_q12(ev);

    /* Final black: the masked columns beside the whole picture */
    light_t L;
    res.black_q4 = src->black_q4 ? src->black_q4(src->ctx) : src->black * 16;
    light_setup(&L, src, res.black_q4);
    if (src->rewind && !src->rewind(src->ctx)) {
        res.err = MF_ERR_RAW;
        goto cleanup;
    }

    /* Vignette over columns: 0.06 x^2 in Q12, x from -1 to 1 */
    for (int x = 0; x < out_w; ++x) vx[x] = (uint16_t)vignette_q12(x, out_w);
    cell_starts(cs, out_w, bw);

    if (in_ram) {
        jpg_start(jw, NULL, req->jpg_ram, req->jpg_ram_cap, out_w, out_h);
    } else {
        fp = fopen(tmp_path, "wb");
        if (!fp) {
            res.err = MF_ERR_SAVE;
            res.save_step = 1;
            goto cleanup;
        }
        tmp_created = 1;
        jpg_start(jw, fp, jpg_buf, sz_jbuf, out_w, out_h);
    }
    progress(req, 1, 25);

    /* ---- Steps 2 & 3: Developing + Streaming JPEG band by band (25% -> 85%) ---- */
    uint32_t mean_acc[3] = { 0, 0, 0 };
    int nbands = (out_h + band_h - 1) / band_h;
    for (int bi = 0; bi < nbands; ++bi) {
        if (canceled(req)) {
            res.canceled = 1;
            goto cleanup;
        }
        int oy0 = bi * band_h;
        int cur_h = (oy0 + band_h <= out_h) ? band_h : (out_h - oy0);
        memset(band_sums, 0, sz_sums);

        for (int y = 0; y < cur_h; ++y) {
            int oy = oy0 + y;
            int r0 = (int)(((uint32_t)oy * (uint32_t)bh + (uint32_t)out_h - 1u) / (uint32_t)out_h);
            int r1 = (int)(((uint32_t)(oy + 1) * (uint32_t)bh + (uint32_t)out_h - 1u) / (uint32_t)out_h);
            uint32_t *acc = band_sums + (size_t)y * (size_t)out_w * 3u;
            for (int by = r0; by < r1; ++by) {
                for (int k = 0; k < 2; ++k) {
                    if (!src->read_row(src->ctx, 2 * (by0 + by) + k, raw_row)) {
                        res.err = MF_ERR_RAW;
                        goto cleanup;
                    }
                    add_row(acc, raw_row + 2 * bx0, cs, out_w, 1, layout[k]);
                }
            }
            /* Row y of the print */
            int32_t vy = (int32_t)vignette_q12(oy, out_h);
            uint8_t *dst = band_rgb + (size_t)y * (size_t)out_w * 3u;
            for (int x = 0; x < out_w; ++x) {
                uint32_t nb = (uint32_t)(r1 - r0) * (uint32_t)(cs[x + 1] - cs[x]);
                int32_t lin[3];
                light_px(&L, acc + (size_t)x * 3u, nb, lin);
                uint32_t vf = (uint32_t)(4096 - vy - (int32_t)vx[x]);
                int place[3];
                for (int c = 0; c < 3; ++c) {
                    uint32_t l = ((uint32_t)lin[c] * k_q12) >> 12;              /* 5. exposure */
                    if (l > LIGHT_MAX) l = LIGHT_MAX;                           /*    cut at 16 */
                    l = (l * vf) >> 12;                                         /* 6. vignette */
                    uint32_t idx = l < 4096u ? l : 4096u + ((l - 4096u) >> 4);
                    place[c] = MF_CIN_PLACE[idx];                               /* 8. Cineon place */
                }
                mf_dev_lut_apply(lut, place[0], place[1], place[2], dst + (size_t)x * 3u);
                mean_acc[0] += dst[x * 3 + 0];
                mean_acc[1] += dst[x * 3 + 1];
                mean_acc[2] += dst[x * 3 + 2];
            }
        }

        if (g_band_hook) g_band_hook(g_band_ctx, band_rgb, out_w, oy0, cur_h);
        jpg_encode_band(jw, band_rgb, out_w, cur_h);
        if (jw->io_err) {
            res.err = in_ram ? MF_ERR_MEM : MF_ERR_SAVE;
            if (!in_ram) res.save_step = 2;
            goto cleanup;
        }
        int pct = 25 + ((bi + 1) * 60) / nbands;
        progress(req, (pct < 65) ? 2 : 3, pct);
    }
    /* Second check again, after the last band: pass 2 has decoded every picture row once, so its
     * own count (the reader's total less pass 1) is the whole picture's. Damage only in the bottom
     * rows gives E-RAW here; cleanup removes the .TMP and the saved print is not replaced. */
    if (reader && (uint32_t)(mf_cr2_reader_clamped(reader) - clamped_pass1) > clamp_limit) {
        res.err = MF_ERR_RAW;
        goto cleanup;
    }
    {
        uint32_t npx = (uint32_t)out_w * (uint32_t)out_h;
        for (int c = 0; c < 3; ++c) res.mean_rgb[c] = (int)((mean_acc[c] + npx / 2u) / npx);
    }

    /* Final cancel check BEFORE entering Step 4 Saving ("Nothing is saved" guarantee) */
    if (canceled(req)) {
        res.canceled = 1;
        goto cleanup;
    }

    /* ---- Step 4: Saving (85% -> 100%, keys locked, .JPG -> .OLD, .TMP -> .JPG, remove .OLD) ---- */
    if (req->on_enter_saving) req->on_enter_saving(req->cb_ctx, 90);
    int ok_finish = jpg_finish(jw);
    if (in_ram) {
        if (!ok_finish) res.err = MF_ERR_MEM;
        else if (!mf_write_file(req->out_jpg_path, req->jpg_ram, jw->pos)) {
            res.err = MF_ERR_SAVE;
            res.save_step = 6;
        }
        else {
            res.jpg_bytes = jw->pos;
            progress(req, 4, 100);
            res.err = MF_ERR_NONE;
        }
        goto cleanup;
    }
    int ok_close = (fclose(fp) == 0);
    fp = NULL;
    if (!ok_finish || !ok_close) {
        res.err = MF_ERR_SAVE;
        res.save_step = 3;
        goto cleanup;
    }

    int had_old = 0;
    if (file_exists_rb(req->out_jpg_path)) {
        remove(old_path);
        if (g_rename(req->out_jpg_path, old_path) != 0) {
            res.err = MF_ERR_SAVE;
            res.save_step = 4;
            goto cleanup;
        }
        had_old = 1;
    }

    if (g_rename(tmp_path, req->out_jpg_path) != 0) {
        if (had_old) {
            /* Restore the previous JPEG so neither old nor new is lost; if this fails too, the .OLD
             * stays and recover_old() puts it back at the start of the next develop. */
            g_rename(old_path, req->out_jpg_path);
        }
        res.err = MF_ERR_SAVE;
        res.save_step = 5;
        goto cleanup;
    }
    tmp_created = 0;
    if (had_old) {
        remove(old_path);
    }

    progress(req, 4, 100);
    res.err = MF_ERR_NONE;

cleanup:
    if (res.canceled) res.err = MF_ERR_NONE;
    if (fp) fclose(fp);
    if (tmp_created) remove(tmp_path);
    mf_mem_free(tracker, jw, sz_jw);
    mf_mem_free(tracker, jpg_buf, sz_jbuf);
    mf_mem_free(tracker, band_rgb, sz_rgb);
    mf_mem_free(tracker, lut, sz_lut);
    mf_mem_free(tracker, vx, sz_vx);
    mf_mem_free(tracker, cs, sz_cs);
    mf_mem_free(tracker, meter, sz_meter);
    mf_mem_free(tracker, band_sums, sz_sums);
    mf_mem_free(tracker, raw_row, sz_row);
    mf_cr2_reader_close(reader, tracker);
    res.peak_ram_bytes = tracker ? tracker->peak_bytes : 0;
    return res;
}
