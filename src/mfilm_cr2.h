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
 * Unsliced files (cr2_slice[0] == 0: G7 X, G5 X, G7 X Mark II, G16, G1 X, SX50 HS) stream the
 * sensor rows in order. Sliced files (G15 / S110: [1, 2128, 2032], G12 / S95: [1, 1848, 1896])
 * store the sensor in vertical strips, one after the other: slice 0 top to bottom, then slice 1.
 * A sensor row then takes one decoder cursor per slice, moving in step. Where each slice starts
 * in the scan is found once, by decoding the slices before it (the first row read pays for it);
 * the 32 KB file buffer is shared out between the cursors, so RAM stays the same. */

#define MF_CR2_MODEL_LEN 40

/* Widest sensor row (samples) and lossless JPEG row (lj_wide * lj_clrs) the reader accepts.
 * G7 X / G5 X store 5632; a header asking for more is rejected before any RAM is taken. */
#define MF_CR2_MAX_WIDTH 8192

/* Most strips in a sliced file (cr2_slice[0] + 1); every known PowerShot uses 2 */
#define MF_CR2_MAX_SLICES 4

typedef struct {
    char model[MF_CR2_MODEL_LEN];   /* IFD0 Model, e.g. "Canon PowerShot G7 X" */
    int known_camera;               /* 1 = colour data from MF_CAMERAS, 0 = identity matrix fallback */
    int raw_w, raw_h;               /* sensor samples as stored (5632 x 3710 on G7 X / G5 X) */
    int crop_l, crop_t;             /* active area (Canon SensorInfo), aligned to 2 x 2 Bayer blocks */
    int crop_w, crop_h;
    int ob_l, ob_r;                 /* masked columns used for the black level */
    int bits;                       /* sample precision: 12 (G7 X) or 14 (G5 X) */
    int white;                      /* (1 << bits) - 1 */
    int black_default;              /* the camera's nominal black (MF_CAMERAS), else 1 << (bits - 3) */
    int sliced;                     /* cr2_slice[0] != 0 */
    int slices[3];                  /* cr2_slice: strips before the last, their width, the last width */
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
 * layout the reader cannot stream (e.g. a sliced file with a predictor other than 1). */
mf_err_t mf_cr2_probe(const char *path, mf_cr2_info_t *info);

/* The 160 x 120 JPEG thumbnail Canon puts in every CR2 (IFD1), read whole into buf. Returns its
 * size, or 0 (no thumbnail, not a CR2, or larger than cap: Canon's are 5 .. 20 KB). */
size_t mf_cr2_thumb(const char *path, uint8_t *buf, size_t cap);

typedef struct mf_cr2_reader mf_cr2_reader_t;

/* Allocate the stream decoder through the tracker (the 32 KB file buffer, the Huffman tables and
 * a sensor row: ~50 KB on G7 X) and parse the Huffman tables. */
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
