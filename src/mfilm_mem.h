#ifndef MFILM_MEM_H
#define MFILM_MEM_H

#include <stddef.h>

/* Explicit memory tracker: enforces RAM budgets and proves 0-byte leaks.
 * On the camera, mf_mem_alloc maps to CHDK's malloc (ARAM -> EXMEM -> system), or, when an
 * arena is set, to one block the module borrowed from Canon's EXMEM (chdk/mfilm_mod.c). */
typedef struct {
    size_t budget_bytes;    /* Max allowed live working bytes (0 = unlimited) */
    size_t live_bytes;
    size_t peak_bytes;
    size_t alloc_count;
    size_t free_count;
    /* Arena (NULL: malloc / free). Buffers are cut from the start of the arena one after the
     * other (8-byte aligned); freeing the newest buffer gives its bytes back, so a develop that
     * frees in reverse order ends with arena_used == 0. */
    unsigned char *arena;
    size_t arena_size;
    size_t arena_used;
} mf_mem_tracker_t;

void  mf_mem_init(mf_mem_tracker_t *tr, size_t budget_bytes);
/* Take every later buffer from [base, base + size) instead of malloc. Call right after mf_mem_init. */
void  mf_mem_use_arena(mf_mem_tracker_t *tr, void *base, size_t size);
void *mf_mem_alloc(mf_mem_tracker_t *tr, size_t bytes);
void  mf_mem_free(mf_mem_tracker_t *tr, void *ptr, size_t bytes);

#endif /* MFILM_MEM_H */
