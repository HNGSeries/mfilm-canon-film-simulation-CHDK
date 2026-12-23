#ifndef FOS_LENS_H
#define FOS_LENS_H
#include <stdint.h>

/* What a compact camera's own lens does to a RAW file: at the wide end straight lines bow outwards and the
 * corners are dark, or black where the lens does not reach them. Canon's JPEG files and the screen have both
 * put right, so the darkroom's prints have too. */

#define LENS_STEPS 256

struct fos_lens {
    int on;
    /* by the square of the distance from the middle of the print, from 0 in the middle to LENS_STEPS in a corner: */
    uint16_t warp[LENS_STEPS + 2];      /* how far from the middle that point is in the RAW, to how far in the print; 32768 = 1 */
    uint16_t gain[LENS_STEPS + 2];      /* by how much it is brightened, 4096 = 1 */
};

/* The lens of this camera at a focal length (mm) and an f-number. 0: not known, the print is made as the RAW is. */
int fos_lens_set(struct fos_lens *l, const char *model, float focal, float fstop);

/* A picture of w x h put right as its rows come, from the top: put() takes the next row of the RAW's picture,
 * get() gives the next row of the print once ready() says that the rows it is made of are there. The rows still
 * needed are kept in a ring of fos_warp_rows() rows, 4 bytes a pixel. A row is 3 values a pixel, 65535 the most. */
struct fos_warp;
int fos_warp_rows(const struct fos_lens *l, int w, int h);
int fos_warp_bytes(int w);              /* what else it takes, beside the ring */
struct fos_warp *fos_warp_begin(void *mem, uint32_t *ring, int rows, const struct fos_lens *l, int w, int h, int black, int under);
int fos_warp_taken(const struct fos_warp *p);   /* rows */
void fos_warp_put(struct fos_warp *p, const uint16_t *row);
int fos_warp_ready(const struct fos_warp *p);
void fos_warp_get(struct fos_warp *p, uint16_t *row);

#endif
