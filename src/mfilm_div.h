#ifndef MFILM_DIV_H
#define MFILM_DIV_H

#include "mfilm_config.h"

/* 64-bit by 32-bit division without libgcc.
 * CHDK modules link with -nostdlib and the core does not export __aeabi_ldivmod or
 * __aeabi_uldivmod, so a plain 64-bit '/' would leave an unresolved import in the .flt.
 * Shift-subtract long division, constant shifts only (inline on Thumb-2). d == 0 returns 0. */
static inline uint64_t mf_udiv64_32(uint64_t n, uint32_t d) {
    if (d == 0u) return 0u;
    if ((n >> 32) == 0u) return (uint64_t)((uint32_t)n / d);
    uint64_t q = 0u, r = 0u;
    for (int i = 0; i < 64; ++i) {
        r = (r << 1) | (n >> 63);
        n <<= 1;
        q <<= 1;
        if (r >= d) {
            r -= d;
            q |= 1u;
        }
    }
    return q;
}

/* Signed 64-bit by positive 32-bit division, truncating toward zero like C '/'. */
static inline int64_t mf_sdiv64_32(int64_t n, uint32_t d) {
    if (n >= 0) return (int64_t)mf_udiv64_32((uint64_t)n, d);
    uint64_t q = mf_udiv64_32(0u - (uint64_t)n, d);
    return (int64_t)(0u - q);   /* negate in unsigned arithmetic: no signed overflow */
}

#endif /* MFILM_DIV_H */
