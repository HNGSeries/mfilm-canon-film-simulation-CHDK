/* The parts of the pretend camera (tests/core_sim.c) that need CHDK's own headers: camera_info, and
 * CHDK's memory allocator, which the G7 X Mark II's 4 MB of EXMEM and 136 KB of ARAM are handed out by. */

#include "platform.h"
#include "camera_info.h"
#include "modes.h"
#include "stdlib.h"
#include "string.h"

_cam_info camera_info = { .platform = "g7x2", .platformsub = "101a", .build_number = "sim", .build_svnrev = "0" };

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
