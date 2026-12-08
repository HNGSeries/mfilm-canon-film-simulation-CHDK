#ifndef MFILM_RAW_H
#define MFILM_RAW_H

#include "mfilm_config.h"

/* Bayer RAW scanline provider for the size S pipeline.
 * Implemented by the CR2 stream reader (src/mfilm_cr2.c) or by a test provider on a PC.
 * All numbers are integers: the pipeline has no floating point. */
typedef struct {
    int width;              /* Active (cropped) width, even (5472 on G7 X / G5 X) */
    int height;             /* Active (cropped) height, even (3648 on G7 X / G5 X) */
    int bits;               /* 12 (G7 X) or 14 (G5 X) */
    int black;              /* Default black level in raw units (511 on G7 X, 2048 on G5 X) */
    int white;              /* White level (4095 on G7 X, 16383 on G5 X) */
    int wb_q12[3];          /* R, G, B white balance multipliers, Q12 (4096 = 1.0); all 0 -> 1.0 */
    int matrix_q12[3][3];   /* Camera RGB -> linear sRGB, Q12; all 0 -> identity */
    mf_cfa_t cfa;           /* Bayer CFA at the crop origin (GBRG on G15 / S110, RGGB on the others) */
    int cr2_sliced;         /* 0 = unsliced row-by-row (G7 X/G5 X), 1 = sliced CR2 (G15, S110, G12, S95); for reports */
    void *ctx;
    /* Fill row_buf[0..width-1] with active row y (0..height-1). Within one pass rows are requested
     * in increasing order. Returns 1 on OK, 0 on error. */
    int (*read_row)(void *ctx, int y, uint16_t *row_buf);
    /* Optional: start a new pass at row 0 (NULL when read_row is random access). Returns 1 on OK. */
    int (*rewind)(void *ctx);
    /* Optional: best measured black level so far in 1/16 raw units (NULL: black * 16). */
    int (*black_q4)(void *ctx);
} mf_raw_source_t;

#endif /* MFILM_RAW_H */
