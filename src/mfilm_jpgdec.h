#ifndef MFILM_JPGDEC_H
#define MFILM_JPGDEC_H

#include "mfilm_config.h"

/* A small baseline JPEG decoder for the M-Film core screen: the 160 x 120 thumbnail every CR2
 * carries, and M-Film's own size S prints. Integer only, no malloc, never reads or writes outside
 * the buffers it is given, whatever the file holds. Not supported (returns 0): progressive,
 * arithmetic coding, 12-bit, grey or CMYK pictures, sampling other than 1x1, 2x1 and 2x2 luma. */

#define MF_RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

typedef struct {
    uint8_t  look_len[256];     /* codes of up to 8 bits: length (0: longer) and symbol */
    uint8_t  look_sym[256];
    int32_t  maxcode[17];       /* largest code of each length, -1: none */
    int32_t  valoff[17];
    uint8_t  vals[256];
    int      ok;
} mf_jd_huff_t;

typedef struct {
    const uint8_t *p, *end;
    uint32_t bitbuf;
    int bitcnt;
    int hit_marker, pad;        /* pad: zero bytes made up after the end of the scan */
    int width, height;
    uint8_t  qt[4][64];         /* in zigzag order */
    uint8_t  qt_ok[4];
    mf_jd_huff_t dc[2], ac[2];
    int comp_id[3], comp_h[3], comp_v[3], comp_q[3], comp_dc[3], comp_ac[3];
    int prev_dc[3];
    int restart;
    int32_t  coef[64];
    uint8_t  y[4][64], cb[64], cr[64];
} mf_jpgdec_t;

/* Width and height of a baseline JPEG this decoder can read. Returns 1, or 0. */
int mf_jpg_info(mf_jpgdec_t *d, const uint8_t *data, size_t size, int *width, int *height);

/* Decode into out (RGB565, `stride` pixels a row, at least width x height). cap_w / cap_h: the room
 * in out; a larger picture returns 0. dither 1: 4 x 4 ordered dither (smooth skies in 16 bits).
 * A file that ends early keeps what was decoded and returns 0. */
int mf_jpg_decode(mf_jpgdec_t *d, const uint8_t *data, size_t size, uint16_t *out, int stride,
                  int cap_w, int cap_h, int dither);

/* One 8-bit RGB pixel to RGB565 with the same dither, for pictures that do not come from a JPEG. */
uint16_t mf_dither565(int r, int g, int b, int x, int y);

/* Shrink the window sx, sy, sw x sh of an RGB565 picture into dw x dh by averaging (dw <= sw, dh <= sh). */
void mf_shrink565(const uint16_t *src, int sstride, int sx, int sy, int sw, int sh,
                  uint16_t *dst, int dstride, int dw, int dh);

#endif /* MFILM_JPGDEC_H */
