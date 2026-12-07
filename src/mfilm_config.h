#ifndef MFILM_CONFIG_H
#define MFILM_CONFIG_H

#include <stddef.h>
#include <stdint.h>

/* -------------------------------------------------------------------------
 * M-Film CHDK (Darkrooms Compact) v0 — Hardware & Memory Configuration
 * Isolated from Canon EOS / Magic Lantern.
 * ------------------------------------------------------------------------- */

#define MF_VERSION_STR          "0.1.0-proto"

/* Display grid (Mina ux-spec.md v0.1: CHDK XIMR 360x240, 8x16 font) */
#define MF_SCREEN_W             360
#define MF_SCREEN_H             240
#define MF_GRID_COLS            45
#define MF_GRID_ROWS            15

/* Output sizes (v0: ONLY Size S is enabled; M and L are locked IN DEV) */
typedef enum {
    MF_SIZE_S = 0,
    MF_SIZE_M = 1,
    MF_SIZE_L = 2,
    MF_SIZE_COUNT = 3
} mf_size_t;

#define MF_S_WIDTH              720
#define MF_S_HEIGHT             480
#define MF_S_BAND_H             16      /* Matches Baseline JPEG MCU multiple */

#define MF_S_FALLBACK_WIDTH     540
#define MF_S_FALLBACK_HEIGHT    360
#define MF_S_FALLBACK_BAND_H    8

/* Film 3D LUT dimensions (compatible with M-Film FOL1 33^3 LOOKnn.LUT) */
#define MF_LUT_GRID             33
#define MF_LUT_BYTES            (MF_LUT_GRID * MF_LUT_GRID * MF_LUT_GRID * 3) /* 107,811 B */

/* Memory budget thresholds in bytes (see docs/architecture-s-prototype.md) */
#define MF_RAM_SAFETY_FLOOR     (400u * 1024u)      /* CHDK Canon heap safety floor */
#define MF_RAM_MODE_A_MIN       (2867u * 1024u)     /* >= 2.80 MB: single-pass 720x480 (G5 X EXMEM) */
#define MF_RAM_MODE_B_MIN       (1126u * 1024u)     /* >= 1.10 MB: streaming 720x480 (G7 X primary) */
#define MF_RAM_MODE_C_MIN       (870u * 1024u)      /* >= 0.85 MB: low-RAM fallback 540x360 */
#define MF_RAM_MODE_B_MAXBLK    (140u * 1024u)      /* Largest single buffer in Mode B (~135 KB) */
#define MF_RAM_MODE_C_MAXBLK    (110u * 1024u)      /* Largest single buffer in Mode C (~106 KB LUT) */

/* Pre-flight storage & battery safety thresholds */
#define MF_CARD_MIN_FREE_KB     2048u               /* >= 2 MB free on SD before developing S */
#define MF_BATT_MIN_PCT         10                  /* < 10% refuses develop with E-BATT */

/* Developing RAM execution mode */
typedef enum {
    MF_DEV_MODE_NONE = 0,
    MF_DEV_MODE_A_SINGLE_PASS = 1,
    MF_DEV_MODE_B_STREAMING_S = 2,
    MF_DEV_MODE_C_FALLBACK_S_LITE = 3
} mf_dev_mode_t;

/* 7-color palette tokens (Mina ux-spec.md §2.3, mapped to CHDK 32-color palette on camera) */
typedef enum {
    MF_COL_BG = 0,          /* #000000 */
    MF_COL_PANEL = 1,       /* #202020 */
    MF_COL_TEXT = 2,        /* #FFFFFF */
    MF_COL_TEXT_DIM = 3,    /* #A0A0A0 */
    MF_COL_DISABLED = 4,    /* #606060 */
    MF_COL_ACCENT = 5,      /* #F0A020 */
    MF_COL_ERROR = 6,       /* #C03030 */
    MF_COL_COUNT = 7
} mf_color_t;

/* Error codes (Mina ux-spec.md §6 — exact 8 codes) */
typedef enum {
    MF_ERR_NONE = 0,
    MF_ERR_MEM  = 1,        /* E-MEM  */
    MF_ERR_CARD = 2,        /* E-CARD */
    MF_ERR_NOCR2 = 3,       /* E-NOCR2 */
    MF_ERR_RAW  = 4,        /* E-RAW  */
    MF_ERR_DEV  = 5,        /* E-DEV  */
    MF_ERR_SAVE = 6,        /* E-SAVE */
    MF_ERR_LOG  = 7,        /* E-LOG  */
    MF_ERR_BATT = 8         /* E-BATT */
} mf_err_t;

static inline const char *mf_err_code(mf_err_t err) {
    switch (err) {
        case MF_ERR_MEM:   return "E-MEM";
        case MF_ERR_CARD:  return "E-CARD";
        case MF_ERR_NOCR2: return "E-NOCR2";
        case MF_ERR_RAW:   return "E-RAW";
        case MF_ERR_DEV:   return "E-DEV";
        case MF_ERR_SAVE:  return "E-SAVE";
        case MF_ERR_LOG:   return "E-LOG";
        case MF_ERR_BATT:  return "E-BATT";
        default:           return "OK";
    }
}

static inline int mf_size_is_enabled(mf_size_t sz) {
    return sz == MF_SIZE_S;
}

static inline const char *mf_size_status_tag(mf_size_t sz) {
    return (sz == MF_SIZE_S) ? "" : "IN DEV";
}

#endif /* MFILM_CONFIG_H */
