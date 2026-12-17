#include "mfilm_mem.h"

#include <stdlib.h>
#include <string.h>

#define ARENA_ALIGN(n)  (((n) + 7u) & ~(size_t)7u)

void mf_mem_init(mf_mem_tracker_t *tr, size_t budget_bytes) {
    if (!tr) return;
    memset(tr, 0, sizeof(*tr));
    tr->budget_bytes = budget_bytes;
}

void mf_mem_use_arena(mf_mem_tracker_t *tr, void *base, size_t size) {
    if (!tr) return;
    /* Start on an 8-byte boundary; what is cut off the front is lost from the size */
    size_t skew = (8u - ((size_t)base & 7u)) & 7u;
    if (!base || size <= skew) {
        tr->arena = NULL;
        tr->arena_size = tr->arena_used = 0;
        return;
    }
    tr->arena = (unsigned char *)base + skew;
    tr->arena_size = (size - skew) & ~(size_t)7u;
    tr->arena_used = 0;
}

void *mf_mem_alloc(mf_mem_tracker_t *tr, size_t bytes) {
    if (bytes == 0) return NULL;
    if (tr && tr->budget_bytes > 0 && (tr->live_bytes + bytes) > tr->budget_bytes) {
        return NULL;
    }
    void *p;
    if (tr && tr->arena) {
        size_t need = ARENA_ALIGN(bytes);
        if (need < bytes || need > tr->arena_size - tr->arena_used) return NULL;
        p = tr->arena + tr->arena_used;
        tr->arena_used += need;
    } else {
        /* malloc + memset instead of calloc: CHDK exports malloc to modules, not calloc. */
        p = malloc((long)bytes);
        if (!p) return NULL;
    }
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
    if (tr && tr->arena) {
        /* The newest buffer goes back to the arena; an older one stays cut out until the
         * arena itself is given back (the develop frees in reverse order, so none does). */
        size_t need = ARENA_ALIGN(bytes);
        if ((unsigned char *)ptr + need == tr->arena + tr->arena_used) tr->arena_used -= need;
    } else {
        free(ptr);
    }
    if (tr) {
        tr->live_bytes = (tr->live_bytes >= bytes) ? (tr->live_bytes - bytes) : 0;
        tr->free_count++;
    }
}
