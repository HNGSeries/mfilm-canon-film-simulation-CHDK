/* The parts of the pretend camera (tests/core_sim.c) that need CHDK's own headers: camera_info, and
 * CHDK's memory allocator, which its EXMEM and ARAM are handed out by. */

#include "platform.h"
#include "camera_info.h"
#include "modes.h"
#include "stdlib.h"
#include "string.h"

_cam_info camera_info = { .platform = PLATFORM, .platformsub = "101a", .build_number = "sim", .build_svnrev = "0" };

static int mode_rec = 1, mode_video, mode_m;
void sim_set_mode(int rec, int video, int manual) { mode_rec = rec; mode_video = video; mode_m = manual; }
int mode_get(void) {
    camera_info.state.mode_rec = mode_rec;
    camera_info.state.mode_video = mode_video;
    camera_info.state.mode_shooting = mode_m ? MODE_M : MODE_P;
    return 0;
}
int canon_menu_active;
void sim_canon_menu(int open) { canon_menu_active = (int)&canon_menu_active - (open ? 0 : 4); }

/* core/suba.c */
extern void *suba_init(void *heap, unsigned size, unsigned mincell, char *name);
extern void *suba_alloc(void *heap, unsigned size, unsigned zero);
extern int suba_free(void *heap, void *p);
extern void suba_getmeminfo(void *heap, int *allocated_size, int *allocated_peak, int *allocated_count, int *free_size, int *free_block_max_size,
                            int *free_block_count);

#ifdef __SANITIZE_ADDRESS__
/* For AddressSanitizer CHDK's allocator is one block of memory that belongs to it. So it is told of every piece: what
 * nobody has asked for, or has given back, is not to be touched, not even between two pieces. suba.c itself is built
 * without the sanitizer, and its functions are called real_... (build_core_sim.sh). */
extern void __asan_poison_memory_region(const volatile void *p, unsigned long size);
extern void __asan_unpoison_memory_region(const volatile void *p, unsigned long size);
extern void *real_suba_init(void *heap, unsigned size, unsigned mincell, char *name);
extern void *real_suba_alloc(void *heap, unsigned size, unsigned zero);
extern int real_suba_free(void *heap, void *p);
void *suba_init(void *heap, unsigned size, unsigned mincell, char *name) {
    void *h = real_suba_init(heap, size, mincell, name);
    __asan_poison_memory_region(heap, size);
    return h;
}
void *suba_alloc(void *heap, unsigned size, unsigned zero) {
    void *p = real_suba_alloc(heap, size, zero);
    if (p) __asan_unpoison_memory_region(p, size);
    return p;
}
__attribute__((no_sanitize_address)) int suba_free(void *heap, void *p) {
    unsigned size = ((unsigned *)p)[-1] - 8;    /* its size there is with these 8 bytes before it (cell_hdr) */
    int r = real_suba_free(heap, p);
    __asan_poison_memory_region(p, size);
    return r;
}
#endif

static struct { char *at; int size; void *heap; } area[2];

void sim_heap(int i, void *mem, int size) {
    area[i].at = mem;
    area[i].size = size;
    area[i].heap = suba_init(mem, size, 8, "sim");
}
void *sim_heap_alloc(int size) {
    for (int i = 0; i < 2; ++i) {
        void *p = suba_alloc(area[i].heap, size, 0);
        if (p) return p;
    }
    return NULL;
}
int sim_heap_free(void *p) {
    for (int i = 0; i < 2; ++i)
        if ((char *)p >= area[i].at && (char *)p < area[i].at + area[i].size) {
            suba_free(area[i].heap, p);
            return 1;
        }
    return 0;
}
void sim_heap_info(int i, int *used, int *peak, int *free, int *largest) {
    int count, blocks;
    suba_getmeminfo(area[i].heap, used, peak, &count, free, largest, &blocks);
}
