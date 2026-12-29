#ifndef MFILM_CONFIG_H
#define MFILM_CONFIG_H

#include <stddef.h>
#if defined(MF_TARGET_CHDK)
/* CHDK module build (-nostdinc, CHDK include/std): CHDK ships no stdint.h. These typedefs
 * match CHDK modules/flt.h exactly, so both headers can be included in one unit. */
typedef signed char         int8_t;
typedef unsigned char       uint8_t;
typedef short               int16_t;
typedef unsigned short      uint16_t;
typedef int                 int32_t;
typedef unsigned int        uint32_t;
typedef long long           int64_t;
typedef unsigned long long  uint64_t;
#else
#include <stdint.h>
#endif

/* -------------------------------------------------------------------------
 * M-Film CHDK (Darkrooms Compact) v0 — Hardware & Memory Configuration
 * Isolated from Canon EOS / Magic Lantern.
 * ------------------------------------------------------------------------- */

/* One number for every camera. M-Film's own build (chdk/core) is Full or Beta, as chdk/core/cameras.py has it for
 * the camera, and chdk/build_core.sh says so; the module for CHDK's menu is a beta. scripts/mfilm_probe.lua says
 * the module's too. */
#define MF_VERSION_NUM          "0.1.4"
#define MF_VERSION_STR          MF_VERSION_NUM " Beta"
#ifdef MF_STAGE
#define MF_VERSION_CORE         MF_VERSION_NUM " " MF_STAGE
#endif

/* Set by chdk/build_flt.sh: CHDK processor family ("d45", "d6", "d7") and the git short hash the
 * module was built from ("-dirty" when the tree had changes). PC builds keep these defaults. */
#ifndef MF_BUILD_FAMILY
#define MF_BUILD_FAMILY         "pc"
#endif
#ifndef MF_GIT_HASH
#define MF_GIT_HASH             "nogit"
#endif
/* "0.1.4 Beta d6 0df514b": on the Home screen and in the first MFILM.LOG line of each session */
#define MF_BUILD_ID             MF_VERSION_STR " " MF_BUILD_FAMILY " " MF_GIT_HASH

/* Display grid (UX spec v0.1: CHDK XIMR 360x240, 8x16 font) */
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
#define MF_S_BAND_H             16      /* Multiple of 8 (Baseline JPEG MCU) */

#define MF_S_FALLBACK_WIDTH     540
#define MF_S_FALLBACK_HEIGHT    360
#define MF_S_FALLBACK_BAND_H    8       /* Multiple of 8 (Baseline JPEG MCU) */

/* Bayer CFA pattern at crop origin */
typedef enum {
    MF_CFA_RGGB = 0,        /* PowerShot G7 X, G5 X, G7 X Mark II, G16, G1 X, SX50 HS, G12, S95 */
    MF_CFA_GBRG = 1,        /* PowerShot G15, S110 */
    MF_CFA_GRBG = 2,
    MF_CFA_BGGR = 3
} mf_cfa_t;

/* Film 3D LUT dimensions (compatible with M-Film FOL1 33^3 LOOKnn.LUT) */
#define MF_LUT_GRID             33
#define MF_LUT_BYTES            (MF_LUT_GRID * MF_LUT_GRID * MF_LUT_GRID * 3) /* 107,811 B */

/* Unified v0 RAM budget formula (see docs/architecture-s-prototype.md §4):
 * - Canon system heap floor: 400 KB (CHDK malloc draws ARAM -> EXMEM -> system).
 * - Mode B (streaming 720x480): 534 KB working + 400 KB floor + 90 KB margin = 1024 KB in-module
 *   (pre-load probe adds +120 KB for unloaded .flt -> 1144 KB).
 * - Mode C (fallback 540x360):  300 KB working + 400 KB floor + 68 KB margin =  768 KB in-module
 *   (pre-load probe adds +120 KB for unloaded .flt ->  888 KB).
 * Mode A (single-pass ~2.3 MB) is deferred out of v0; v0 runs Mode B on both G7 X and G5 X. */
#define MF_RAM_MODE_B_WORK      (534u * 1024u)      /* working RAM budget, Mode B */
#define MF_RAM_MODE_C_WORK      (300u * 1024u)      /* working RAM budget, Mode C */
#define MF_RAM_MODULE_BYTES     (120u * 1024u)
#define MF_RAM_SYS_FLOOR        (400u * 1024u)
#define MF_RAM_MODE_B_MIN       (1024u * 1024u)
#define MF_RAM_MODE_C_MIN       (768u * 1024u)
#define MF_RAM_MODE_B_MAXBLK    (140u * 1024u)      /* Largest single buffer in Mode B (~135 KB) */
#define MF_RAM_MODE_C_MAXBLK    (110u * 1024u)      /* Largest single buffer in Mode C (~106 KB LUT) */

/* Borrowed EXMEM (docs/architecture-s-prototype.md 4.4): when the Canon system heap is too small
 * for Mode B / C (S95: 378 KB free before the module is loaded), the module borrows one block
 * from Canon's EXMEM pool for the length of a develop and takes every working buffer from it.
 * The system heap then only carries file I/O, so it needs a much lower floor than 400 KB. */
#define MF_RAM_BORROW_BYTES     (MF_RAM_MODE_B_WORK + 8u * 1024u)  /* Mode B budget + alignment */
#define MF_RAM_SYS_FLOOR_BORROW (128u * 1024u)

/* RAM for a whole size S JPEG (mf_dev_request_t.jpg_ram). A real print is 60-150 KB; pure colour noise
 * at 720 x 480, the worst case in the tests, stays below this too. */
#define MF_JPG_RAM_BYTES        (384u * 1024u)

/* Pre-flight storage & battery safety thresholds */
#define MF_CARD_MIN_FREE_KB     2048u               /* >= 2 MB free on SD before developing S */
#define MF_BATT_MIN_PCT         10                  /* < 10% refuses develop with E-BATT */

/* Developing RAM execution mode (v0: Mode B primary, Mode C fallback) */
typedef enum {
    MF_DEV_MODE_NONE = 0,
    MF_DEV_MODE_B_STREAMING_S = 1,
    MF_DEV_MODE_C_FALLBACK_S_LITE = 2
} mf_dev_mode_t;

/* 7-color palette tokens (UX spec §2.3, mapped to CHDK 32-color palette on camera) */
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

/* Error codes (UX spec §6: exactly 8 codes) */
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
