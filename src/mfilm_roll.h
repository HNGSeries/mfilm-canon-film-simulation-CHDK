#ifndef MFILM_ROLL_H
#define MFILM_ROLL_H

#include "mfilm_config.h"

/* The file a frame is: its RAW; on a camera that writes none (the IXUS 185, in the PowerShots' core), its JPEG */
#if defined(CAMERA_ixus185_elph185)
#define MF_FRAME_EXT ".JPG"
#else
#define MF_FRAME_EXT ".CR2"
#endif

/* Roll metadata written to ROLL_nnn.TXT (the roll log format Darkrooms reads) */
typedef struct {
    int roll_number;        /* 1..999 -> ROLL_001.TXT */
    char film_key[24];      /* Must match a Darkrooms film key, e.g. "portra400" */
    int exposures;          /* 24 or 36 */
    char loaded_at[24];     /* "YYYY-MM-DD HH:MM:SS" */
    char start_after[32];   /* N5 marker: newest picture on the card when the film was loaded,
                             * "100CANON/IMG_0123.CR2", "100CANON/-" (empty folder), "none" (no
                             * image folder); "" writes no marker (the roll is never synced) */
} mf_roll_header_t;

/* Write initial roll header to path using low-level open/write/close I/O. With a start_after
 * marker the header has one more comment line, "# shots after 100CANON/IMG_0123.CR2" (Darkrooms
 * skips comment lines). Fails with MF_ERR_LOG if the file already exists (stat() check, then
 * O_EXCL where supported). */
mf_err_t mf_roll_write_header(const char *log_path, const mf_roll_header_t *hdr);

/* Append one shot frame line ("1  IMG_0001.CR2  YYYY-MM-DD HH:MM:SS  f/2.8\n"). */
mf_err_t mf_roll_append_frame(const char *log_path, int frame_no, const char *filename,
                              const char *taken_at, const char *fstop_or_null);

/* Append "# in 762___01": the frame lines after it are pictures in A/DCIM/762___01. For a log that is
 * not kept beside its pictures (MF_ROLLS_IN_MFILM); Darkrooms skips comment lines. */
mf_err_t mf_roll_append_folder(const char *log_path, const char *folder);

/* Append rewind footer ("# rewound YYYY-MM-DD HH:MM:SS after N of M frames\n"). */
mf_err_t mf_roll_append_rewind(const char *log_path, const char *rewound_at,
                               int shot_count, int exposures);

/* What mf_roll_read finds in a ROLL_nnn.TXT */
#define MF_ROLL_LAST 5
typedef struct {
    int roll_number;
    char film_key[24];
    int exposures;
    int frame_count;        /* frame lines read */
    int rewound;            /* 1: "# rewound ..." footer present (the roll was ended) */
    int has_start;          /* 1: "# shots after ..." marker present (frames can be synced) */
    int start_key;          /* mf_dcim_key of the marker; -1 for "none" (every picture is newer) */
    char loaded_at[20];     /* "2026-12-23 09:15:15" */
    char folder[12];        /* the last "# in ..." folder, "" when there is none */
    struct {                /* the last frames, newest first; no 0: none */
        int no;
        char when[20];
        char fstop[8];      /* "2.8", "" when the log does not say */
    } last[MF_ROLL_LAST];
} mf_roll_info_t;

/* Called once per frame line, in file order. filename is the 8.3 name ("IMG_0101.CR2"). */
typedef void (*mf_roll_frame_fn)(void *ctx, int frame_no, const char *filename);

/* Read a roll log written by the functions above (fopen/fgets only, as CHDK exports them).
 * on_frame may be NULL. Returns MF_ERR_LOG when the file is missing or has no valid header. */
mf_err_t mf_roll_read(const char *log_path, mf_roll_info_t *info, mf_roll_frame_fn on_frame, void *ctx);

/* -------------------------------------------------------------------------
 * N5 frame sync: count the frames shot since the film was loaded, on the camera, without a PC.
 * Canon numbers pictures in order: folder 100..999 ("100CANON", "101_1210") and file 0001..9999
 * ("IMG_0123.CR2", "_MG_0123.CR2"). key = folder * 10000 + file, so a newer picture has a higher
 * key. Pictures with a key above the roll's marker, not yet in the roll log, are new frames.
 * ------------------------------------------------------------------------- */

/* Folder number of an image folder name ("100CANON" -> 100); -1 when it is not one ("CANONMSC") */
int mf_dcim_folder_num(const char *folder);

/* Picture key, folder * 10000 + file number; -1 when either name is not a Canon picture name.
 * file "-" (an empty folder in a marker) gives folder * 10000. */
int mf_dcim_key(const char *folder, const char *file);

/* Marker key of "100CANON/IMG_0123.CR2", "100CANON/-" or "none" (-1). Returns 0 when the text is
 * none of these (the roll is then not synced), 1 with *key set. */
int mf_dcim_marker_key(const char *marker, int *key);

#define MF_SYNC_MAX 40      /* more than the longest film (36 exposures) */

typedef struct {
    int key;
    char folder[16];
    char file[16];
} mf_sync_item_t;

typedef struct {
    int start_key;                  /* from mf_roll_info_t.start_key */
    int room;                       /* frames left on the roll, at most MF_SYNC_MAX */
    int known_n;
    char known[MF_SYNC_MAX][16];    /* file names already in the roll log */
    int known_dir[MF_SYNC_MAX];     /* and their folders' numbers, -1 where the log does not say */
    int n;
    mf_sync_item_t items[MF_SYNC_MAX];  /* new frames, oldest first */
} mf_roll_sync_t;

/* room = exposures - frames already logged (never below 0, at most MF_SYNC_MAX) */
void mf_roll_sync_init(mf_roll_sync_t *s, int start_key, int room);

/* A picture already in the roll log (mf_roll_read on_frame), which is never added twice. folder: mf_roll_info_t's
 * at that moment, "" when the log does not say. With it, IMG_0001 of a new folder is another picture than the
 * IMG_0001 before it (File Numbering > Auto Reset); without it any picture of that name is the known one. */
void mf_roll_sync_known(mf_roll_sync_t *s, const char *folder, const char *file);

/* 1 when folder can hold pictures newer than the marker (skip the others without reading them) */
int mf_roll_sync_folder_ok(const mf_roll_sync_t *s, const char *folder);

/* Offer one file of an image folder. Only CR2 files newer than the marker and not yet logged are
 * taken; when there are more than room, the oldest room ones are kept (the roll fills in order).
 * Returns 1 when the file is now in the list. */
int mf_roll_sync_offer(mf_roll_sync_t *s, const char *folder, const char *file);

/* Test seam: 0 simulates a DryOS build whose open() has no O_EXCL (stat() guard only). */
void mf_roll_set_excl_supported(int supported);

#endif /* MFILM_ROLL_H */
