#ifndef MFILM_ART_H
#define MFILM_ART_H

#include "mfilm_ui.h"

/* MFILM/ART.BIN (tools/gen_art.py): canister pictures, read from the card when a screen needs one
 * and kept in fixed slots: 1 big, 2 small (the neighbours on S2) and every film's mini. */
#define MF_ART_BIG_BYTES    (256u * 256u * 2u)
#define MF_ART_SMALL_BYTES  (112u * 176u * 2u)
#define MF_ART_MINI_BYTES   (40u * 60u * 2u)
#define MF_ART_RAM_BYTES    (MF_ART_BIG_BYTES + 2u * MF_ART_SMALL_BYTES + MF_FILM_COUNT * MF_ART_MINI_BYTES)

typedef struct { uint16_t w, h; uint32_t off; } mf_art_entry_t;

typedef struct {
    const char *path;
    uint8_t *ram;               /* MF_ART_RAM_BYTES, 2-byte aligned */
    mf_art_entry_t dir[MF_FILM_COUNT][MF_ART_SIZES];
    int big_film, small_film[2], small_next;
    uint8_t mini_ok[MF_FILM_COUNT];
    int ok;
} mf_art_t;

/* Read the directory. Returns 1, or 0 when the file is missing or not an ART.BIN (mf_art_get then
 * always answers "no picture"). */
int mf_art_open(mf_art_t *a, const char *path, uint8_t *ram);

/* mf_ui_t.art; ctx is the mf_art_t. */
mf_pic_t mf_art_get(void *ctx, int film, mf_art_size_t size);

#endif /* MFILM_ART_H */
