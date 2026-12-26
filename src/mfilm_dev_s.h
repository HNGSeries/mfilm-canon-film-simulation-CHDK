#ifndef MFILM_DEV_S_H
#define MFILM_DEV_S_H

#include "mfilm_config.h"
#include "mfilm_cr2.h"
#include "mfilm_mem.h"
#include "mfilm_raw.h"

/* Select v0 S developing mode (Mode B 720x480 or Mode C 540x360) from measured RAM.
 * sys_free_bytes is Canon's system heap free size (must stay >= MF_RAM_SYS_FLOOR 400 KB). */
mf_dev_mode_t mf_dev_pick_mode(size_t free_ram_bytes, size_t max_block_bytes, size_t sys_free_bytes);

/* Mode for a develop whose working buffers all come from one borrowed block of arena_bytes
 * (mf_mem_use_arena): Mode B or C by its size; the system heap must keep MF_RAM_SYS_FLOOR_BORROW. */
mf_dev_mode_t mf_dev_pick_mode_borrowed(size_t arena_bytes, size_t sys_free_bytes);

typedef struct {
    const char *cr2_path;       /* Source .CR2 file (read-only; never modified) */
    const char *out_jpg_path;   /* Final output JPEG path (8.3 sibling .TMP / .OLD atomic replace) */
    mf_size_t requested_size;   /* Must be MF_SIZE_S in v0 (M/L rejected with MF_ERR_DEV) */
    size_t free_ram_bytes;      /* Measured combined free RAM before starting */
    size_t max_block_bytes;     /* Measured largest free block before starting */
    size_t sys_free_bytes;      /* Measured Canon system heap free bytes (0 defaults to free_ram_bytes) */
    uint32_t free_card_kb;      /* Measured free SD card space in KB */
    int battery_pct;            /* 0..100 (negative: unknown, not checked) */
    /* RAW samples: NULL streams cr2_path through the built-in CR2 decoder (src/mfilm_cr2.c);
     * non-NULL is a caller-provided source (tests), and cr2_path is then only header-checked. */
    const mf_raw_source_t *raw_src;
    const char *lut_path;       /* Film table LOOKnn.LUT ("FOL1", 33^3 x 3); NULL: neutral print */
    int32_t film_ev_q16;        /* Film stock + photographer exposure, stops in Q16 (65536 = +1 EV) */
    int film_slide;             /* 1: slide film, the scanner adds a fixed +1 EV instead of metering */
    /* Keep the finished JPEG in this caller's buffer and write it once, straight to out_jpg_path, with
     * open / write / close: no .TMP, no .OLD, no rename() or remove(). For a camera whose firmware
     * crashes in rename (G7 X Mark II). A canceled or failed develop then leaves the card untouched;
     * power loss during the one write can damage the print (never the RAW). NULL: .TMP -> .JPG. */
    uint8_t *jpg_ram;
    size_t jpg_ram_cap;         /* MF_JPG_RAM_BYTES; too small ends with E-MEM */
    void *cb_ctx;
    void (*on_progress)(void *cb_ctx, int step, int percent);
    void (*on_enter_saving)(void *cb_ctx, int percent);
    int  (*should_cancel)(void *cb_ctx);    /* Checked during metering, before each band, and before Step 4 */
} mf_dev_request_t;

typedef struct {
    mf_err_t err;
    mf_dev_mode_t mode_used;
    int out_width;
    int out_height;
    size_t peak_ram_bytes;
    int canceled;
    int black_q4;               /* Black level used, 1/16 raw units */
    int32_t ev_q16;             /* Total exposure applied (scanner + film), stops in Q16 */
    int mean_rgb[3];            /* Mean of the written print, 8-bit R, G, B */
    size_t jpg_bytes;           /* size of the JPEG written from jpg_ram (0 without jpg_ram) */
    /* Which save step gave E-SAVE (0: none), for MFILM.LOG: 1 open .TMP, 2 write a band to .TMP,
     * 3 finish / close .TMP, 4 rename .JPG -> .OLD, 5 rename .TMP -> .JPG, 6 write .JPG from jpg_ram,
     * 7 the paths do not fit */
    int save_step;
    int lut_loaded;             /* 1: film table from lut_path, 0: neutral print fallback */
    /* 1: the CR2's model has no colour data in MF_CAMERAS, so the print uses an identity colour
     * matrix and RGGB (colours may be wrong). Set as soon as the CR2 header is read, also when the
     * develop then fails; 0 for a caller-provided raw_src. */
    int unknown_camera;
    char model[MF_CR2_MODEL_LEN];   /* IFD0 Model of the CR2 ("" for a caller-provided raw_src) */
} mf_dev_result_t;

/* Validate CR2 TIFF/CR magic header ("II*\0" or "MM\0*" + "CR" at offset 8). */
mf_err_t mf_validate_cr2_header(const char *cr2_path);

/* Build 8.3-compatible sibling path by replacing extension (e.g. MF_0101S.JPG -> MF_0101S.TMP). */
int mf_make_sibling_path(char *dst, size_t cap, const char *base_path, const char *new_ext);

/* Load a LOOKnn.LUT film table ("FOL1" + u32 look hash + 33^3 x 3 bytes) into lut (MF_LUT_BYTES).
 * NULL path fills the neutral print fallback. Returns MF_ERR_NONE or MF_ERR_DEV. */
mf_err_t mf_dev_load_lut(const char *lut_path, uint8_t *lut);

/* Tetrahedral film table lookup: places pr, pg, pb on the 33-point grid in 1/256 steps
 * (0 .. 32 * 256), result rounded to 8-bit RGB. */
void mf_dev_lut_apply(const uint8_t *lut, int pr, int pg, int pb, uint8_t out[3]);

/* The JPEG encoder's forward DCT on one 8 x 8 block in place (row-major, samples - 128 in), the
 * IJG "islow" integer algorithm: the result is 8x the orthonormal DCT (d[8 * v + u]). */
void mf_dev_fdct_islow(int32_t *d);

/* Test seam: replace rename() used by Step 4 and by .OLD recovery (NULL restores rename()). */
void mf_dev_set_rename_hook(int (*fn)(const char *from, const char *to));

/* Test seam: each band of the print (8-bit RGB, rows y0 .. y0 + rows - 1) just before it is
 * JPEG-encoded, to measure the encoder and the vignette. NULL (the default) turns it off. */
typedef void (*mf_dev_band_fn)(void *ctx, const uint8_t *rgb, int width, int y0, int rows);
void mf_dev_set_band_hook(mf_dev_band_fn fn, void *ctx);

/* Run the S pipeline and write a real Baseline JPEG atomically.
 * Integer only (no float, no libm). Two passes over the RAW: 1) metering + black level,
 * 2) develop band by band. A stale .OLD with no .JPG (power loss during Step 4) is restored first.
 * Guarantees 100% of tracked memory is freed before returning on every path.
 * A tracker with budget_bytes == 0 gets the working budget of the mode picked
 * (MF_RAM_MODE_B_WORK / MF_RAM_MODE_C_WORK); a CR2 that would need more ends with E-MEM.
 * A tracker with an arena (mf_mem_use_arena) picks the mode with mf_dev_pick_mode_borrowed from
 * the arena size and req->sys_free_bytes, instead of the measured free RAM.
 * A scan that ends early (a marker inside the picture data) or clamps more than 0.1% of the
 * decoded samples ends with E-RAW and no JPEG. */
mf_dev_result_t mf_dev_s_run(const mf_dev_request_t *req, mf_mem_tracker_t *tracker);

#endif /* MFILM_DEV_S_H */
