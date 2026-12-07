#ifndef MFILM_MEM_H
#define MFILM_MEM_H

#include <stddef.h>

/* Explicit memory tracker: enforces RAM budgets and proves 0-byte leaks.
 * On the camera, mf_mem_alloc maps to CHDK's malloc (ARAM -> EXMEM -> system). */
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

#endif /* MFILM_MEM_H */
