#ifndef MFILM_ROLL_H
#define MFILM_ROLL_H

#include "mfilm_config.h"

/* Roll metadata written to ROLL_nnn.TXT (format compatible with Darkrooms rolls.py) */
typedef struct {
    int roll_number;        /* 1..999 -> ROLL_001.TXT */
    char film_key[24];      /* Must match Darkrooms films.py key, e.g. "portra400" */
    int exposures;          /* 24 or 36 */
    char loaded_at[24];     /* "YYYY-MM-DD HH:MM:SS" */
} mf_roll_header_t;

/* Write initial roll header to path using low-level open/write/close I/O.
 * Fails with MF_ERR_LOG if the file already exists (stat() check, then O_EXCL where supported). */
mf_err_t mf_roll_write_header(const char *log_path, const mf_roll_header_t *hdr);

/* Append one shot frame line ("1  IMG_0001.CR2  YYYY-MM-DD HH:MM:SS  f/2.8\n"). */
mf_err_t mf_roll_append_frame(const char *log_path, int frame_no, const char *filename,
                              const char *taken_at, const char *fstop_or_null);

/* Append rewind footer ("# rewound YYYY-MM-DD HH:MM:SS after N of M frames\n"). */
mf_err_t mf_roll_append_rewind(const char *log_path, const char *rewound_at,
                               int shot_count, int exposures);

/* Test seam: 0 simulates a DryOS build whose open() has no O_EXCL (stat() guard only). */
void mf_roll_set_excl_supported(int supported);

#endif /* MFILM_ROLL_H */
