#ifndef MFILM_DEV_S_H
#define MFILM_DEV_S_H

#include "mfilm_config.h"

/* Explicit memory tracker to enforce RAM budgets and prove 0-byte leaks. */
typedef struct {
    size_t budget_bytes;    /* Max allowed live working bytes (0 = unlimited) */
    size_t live_bytes;
    size_t peak_bytes;
    size_t alloc_count;
    size_t free_count;
} mf_mem_tracker_t;

void  mf_mem_init(mf_mem_tracker_t *tr, size_t budget_bytes);
void *mf_mem_alloc(mf_mem_tracker_t *tr, size_t bytes);
void  mf_mem_free(mf_mem_tracker_t *tr, void *ptr, size_t bytes);

/* Select v0 S developing mode (Mode B 720x480 or Mode C 540x360) from measured RAM.
 * sys_free_bytes is Canon's system heap free size (must stay >= MF_RAM_SYS_FLOOR 400 KB). */
mf_dev_mode_t mf_dev_pick_mode(size_t free_ram_bytes, size_t max_block_bytes, size_t sys_free_bytes);

/* Bayer RAW scanline provider (implemented by CR2 stream decoder on camera, or test provider on PC). */
typedef struct {
    int width;              /* Active sensor width (e.g. 5472 on G7 X / G5 X) */
    int height;             /* Active sensor height (e.g. 3648 on G7 X / G5 X) */
    int bits;               /* 12 (G7 X) or 14 (G5 X) */
    int black;              /* Optical black level (e.g. 511 on G7 X, 2048 on G5 X) */
    int white;              /* White level (e.g. 4095 on G7 X, 16383 on G5 X) */
    float wb_r;             /* Red WB multiplier relative to green */
    float wb_b;             /* Blue WB multiplier relative to green */
    mf_cfa_t cfa;           /* Bayer CFA pattern at crop origin (RGGB for G7 X/G5 X, GBRG for G15) */
    int cr2_sliced;         /* 0 = unsliced row-by-row (G7 X/G5 X), 1 = sliced CR2 (e.g. G15 -> E-RAW in v0) */
    void *ctx;
    /* Fill row_buf[0..width-1] for sensor row y (0..height-1). Returns 1 on OK, 0 on error. */
    int (*read_row)(void *ctx, int y, uint16_t *row_buf);
} mf_raw_source_t;

typedef struct {
    const char *cr2_path;       /* Source .CR2 file (opened read-only for header check; never modified) */
    const char *out_jpg_path;   /* Final output JPEG path (8.3 sibling .TMP / .OLD atomic replace) */
    mf_size_t requested_size;   /* Must be MF_SIZE_S in v0 (M/L rejected with MF_ERR_DEV) */
    size_t free_ram_bytes;      /* Measured combined free RAM before starting */
    size_t max_block_bytes;     /* Measured largest free block before starting */
    size_t sys_free_bytes;      /* Measured Canon system heap free bytes (0 defaults to free_ram_bytes) */
    uint32_t free_card_kb;      /* Measured free SD card space in KB */
    int battery_pct;            /* 0..100 */
    const mf_raw_source_t *raw_src;
    void *cb_ctx;
    void (*on_progress)(void *cb_ctx, int step, int percent);
    void (*on_enter_saving)(void *cb_ctx, int percent);
    int  (*should_cancel)(void *cb_ctx);    /* Checked before and after bands, and before Step 4 */
} mf_dev_request_t;

typedef struct {
    mf_err_t err;
    mf_dev_mode_t mode_used;
    int out_width;
    int out_height;
    size_t peak_ram_bytes;
    int canceled;
} mf_dev_result_t;

/* Validate CR2 TIFF/CR magic header ("II*\0" or "MM\0*" + "CR" at offset 8). */
mf_err_t mf_validate_cr2_header(const char *cr2_path);

/* Build 8.3-compatible sibling path by replacing extension (e.g. MF_0101S.JPG -> MF_0101S.TMP). */
int mf_make_sibling_path(char *dst, size_t cap, const char *base_path, const char *new_ext);

/* Run the band-buffered S prototype pipeline and write a real Baseline JPEG atomically.
 * Guarantees 100% of tracked memory is freed before returning on every path. */
mf_dev_result_t mf_dev_s_run(const mf_dev_request_t *req, mf_mem_tracker_t *tracker);

#endif /* MFILM_DEV_S_H */
