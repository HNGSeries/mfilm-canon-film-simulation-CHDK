#include "mfilm_mem.h"

#include <stdlib.h>
#include <string.h>

void mf_mem_init(mf_mem_tracker_t *tr, size_t budget_bytes) {
    if (!tr) return;
    memset(tr, 0, sizeof(*tr));
    tr->budget_bytes = budget_bytes;
}

void *mf_mem_alloc(mf_mem_tracker_t *tr, size_t bytes) {
    if (bytes == 0) return NULL;
    if (tr && tr->budget_bytes > 0 && (tr->live_bytes + bytes) > tr->budget_bytes) {
        return NULL;
    }
    /* malloc + memset instead of calloc: CHDK exports malloc to modules, not calloc. */
    void *p = malloc((long)bytes);
    if (!p) return NULL;
    memset(p, 0, (int)bytes);
    if (tr) {
        tr->live_bytes += bytes;
        if (tr->live_bytes > tr->peak_bytes) tr->peak_bytes = tr->live_bytes;
        tr->alloc_count++;
    }
    return p;
}

void mf_mem_free(mf_mem_tracker_t *tr, void *ptr, size_t bytes) {
    if (!ptr) return;
    free(ptr);
    if (tr) {
        tr->live_bytes = (tr->live_bytes >= bytes) ? (tr->live_bytes - bytes) : 0;
        tr->free_count++;
    }
}
