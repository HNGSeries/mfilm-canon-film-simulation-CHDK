#ifndef MFILM_CR2_H
#define MFILM_CR2_H

#include "mfilm_config.h"
#include "mfilm_mem.h"
#include "mfilm_raw.h"

/* Canon CR2 reader for the size S pipeline (C99, no LibRaw, no libjpeg, no floating point).
 *
 * mf_cr2_probe() walks the TIFF header (IFD0, Exif IFD, Canon maker note, raw IFD #3) and the
 * lossless JPEG header with a few small reads and no heap. mf_cr2_reader_open() then decodes the
 * lossless JPEG (SOF3, DHT, predictors 1..7) as a stream, one sensor row at a time, through a
 * 32 KB file buffer: the whole RAW is never held in RAM.
 *
 * v0 supports unsliced CR2 files only (cr2_slice[0] == 0: PowerShot G7 X, G5 X). Sliced files
 * (PowerShot G15: [1, 2128, 2032]) are reported with sliced = 1 and rejected with MF_ERR_RAW. */

#define MF_CR2_MODEL_LEN 40

/* Widest sensor row (samples) and lossless JPEG row (lj_wide * lj_clrs) the reader accepts.
 * G7 X / G5 X store 5632; a header asking for more is rejected before any RAM is taken. */
#define MF_CR2_MAX_WIDTH 8192

typedef struct {
    char model[MF_CR2_MODEL_LEN];   /* IFD0 Model, e.g. "Canon PowerShot G7 X" */
    int known_camera;               /* 1 = colour data from MF_CAMERAS, 0 = identity matrix fallback */
    int raw_w, raw_h;               /* sensor samples as stored (5632 x 3710 on G7 X / G5 X) */
    int crop_l, crop_t;             /* active area (Canon SensorInfo), aligned to 2 x 2 Bayer blocks */
    int crop_w, crop_h;
    int ob_l, ob_r;                 /* masked columns used for the black level */
    int bits;                       /* sample precision: 12 (G7 X) or 14 (G5 X) */
    int white;                      /* (1 << bits) - 1 */
    int black_default;              /* 1 << (bits - 3): 512 at 12-bit, 2048 at 14-bit */
    int sliced;                     /* cr2_slice[0] != 0 */
    int slices[3];
    int orientation;                /* IFD0 Orientation (v0 develops landscape only) */
    mf_cfa_t cfa;                   /* Bayer CFA at (crop_l, crop_t) */
    int wb_q12[3];                  /* R, G, B multipliers, Q12 */
    int wb_from_camera;             /* 1 = as shot (maker note), 0 = daylight */
    int matrix_q12[3][3];           /* camera RGB -> linear sRGB, Q12 */
    /* lossless JPEG */
    uint32_t ljpeg_off, ljpeg_end;  /* RAW strip in the file */
    int lj_wide, lj_high, lj_clrs;  /* SOF3 */
    int lj_psv, lj_pt;              /* predictor selection value, point transform (SOS) */
} mf_cr2_info_t;

/* Parse a CR2 header. MF_ERR_NOCR2: missing/unreadable; MF_ERR_RAW: not a CR2, sRAW/mRAW, or a
 * layout v0 cannot stream. A sliced file returns MF_ERR_NONE with info->sliced = 1 (the caller
 * decides; the S pipeline answers MF_ERR_RAW). */
mf_err_t mf_cr2_probe(const char *path, mf_cr2_info_t *info);

typedef struct mf_cr2_reader mf_cr2_reader_t;

/* Allocate the stream decoder through the tracker (~50 KB) and parse the Huffman tables. */
mf_err_t mf_cr2_reader_open(mf_cr2_reader_t **out, const char *path, const mf_cr2_info_t *info,
                            mf_mem_tracker_t *tr);
void mf_cr2_reader_close(mf_cr2_reader_t *r, mf_mem_tracker_t *tr);

/* Size of the decoder's tracked allocations, for RAM budget reports. */
size_t mf_cr2_reader_bytes(const mf_cr2_reader_t *r);

/* Fill an mf_raw_source_t that streams the active area of the open reader. */
void mf_cr2_bind_source(mf_raw_source_t *src, mf_cr2_reader_t *r, const mf_cr2_info_t *info);

/* Decoder statistics (for tests): samples that overflowed the precision and were clamped. */
long mf_cr2_reader_clamped(const mf_cr2_reader_t *r);

#endif /* MFILM_CR2_H */
