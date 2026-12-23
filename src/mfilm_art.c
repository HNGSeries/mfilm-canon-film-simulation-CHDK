#include "mfilm_art.h"

#include <stdio.h>
#include <string.h>

static uint32_t rd32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static const uint32_t ROOM[MF_ART_SIZES] = { MF_ART_BIG_BYTES, MF_ART_SMALL_BYTES, MF_ART_MINI_BYTES };

int mf_art_open(mf_art_t *a, const char *path, uint8_t *ram) {
    memset(a, 0, sizeof(*a));
    a->path = path;
    a->ram = ram;
    a->big_film = a->small_film[0] = a->small_film[1] = -1;
    if (!ram) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint8_t b[12];
    int ok = fread(b, 1, 8, f) == 8 && memcmp(b, "MFA1", 4) == 0;
    uint32_t n = ok ? rd32(b + 4) : 0;
    if (n > 256) n = 0;
    for (uint32_t i = 0; i < n; ++i) {
        if (fread(b, 1, 12, f) != 12) { ok = 0; break; }
        int film = rd16(b), size = rd16(b + 2);
        mf_art_entry_t e = { rd16(b + 4), rd16(b + 6), rd32(b + 8) };
        if (film >= MF_FILM_COUNT || size >= MF_ART_SIZES) continue;
        if (!e.w || !e.h || (uint32_t)e.w * e.h * 2u > ROOM[size]) continue;
        a->dir[film][size] = e;
    }
    fclose(f);
    a->ok = ok && n > 0;
    return a->ok;
}

static int load(const mf_art_t *a, const mf_art_entry_t *e, uint8_t *dst) {
    FILE *f = fopen(a->path, "rb");
    if (!f) return 0;
    size_t len = (size_t)e->w * e->h * 2u;
    int ok = fseek(f, (long)e->off, SEEK_SET) == 0 && (size_t)fread(dst, 1, (long)len, f) == len;
    fclose(f);
    return ok;
}

mf_pic_t mf_art_get(void *ctx, int film, mf_art_size_t size) {
    mf_art_t *a = (mf_art_t *)ctx;
    mf_pic_t none = { NULL, 0, 0 };
    if (!a || !a->ok || film < 0 || film >= MF_FILM_COUNT) return none;
    const mf_art_entry_t *e = &a->dir[film][size];
    if (!e->w) return none;
    uint8_t *dst;
    if (size == MF_ART_BIG) {
        dst = a->ram;
        if (a->big_film != film) {
            a->big_film = -1;
            if (!load(a, e, dst)) return none;
            a->big_film = film;
        }
    } else if (size == MF_ART_SMALL) {
        int s = a->small_film[0] == film ? 0 : (a->small_film[1] == film ? 1 : -1);
        if (s < 0) {
            s = a->small_next;
            a->small_next = !s;
            a->small_film[s] = -1;
            if (!load(a, e, a->ram + MF_ART_BIG_BYTES + (size_t)s * MF_ART_SMALL_BYTES)) return none;
            a->small_film[s] = film;
        }
        dst = a->ram + MF_ART_BIG_BYTES + (size_t)s * MF_ART_SMALL_BYTES;
    } else {
        dst = a->ram + MF_ART_BIG_BYTES + 2u * MF_ART_SMALL_BYTES + (size_t)film * MF_ART_MINI_BYTES;
        if (!a->mini_ok[film]) {
            if (!load(a, e, dst)) return none;
            a->mini_ok[film] = 1;
        }
    }
    mf_pic_t p = { (const uint16_t *)(const void *)dst, e->w, e->h };
    return p;
}
