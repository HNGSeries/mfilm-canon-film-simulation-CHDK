/* PC command line around the camera's S develop, for checks on real CR2 files.
 *
 *   mf_dev_cli IN.CR2 OUT.JPG [--lut LOOKnn.LUT] [--mode B|C] [--ev-q16 N] [--slide]
 *
 * Prints key=value lines (the CR2 header as read, and the develop result) and exits 0 when the
 * develop returned OK. The RAM tracker holds the develop to the Mode B (534 KB) or Mode C (300 KB)
 * working budget, the same numbers as on the camera. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mfilm_cr2.h"
#include "mfilm_dev_s.h"

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s IN.CR2 OUT.JPG [--lut LOOKnn.LUT] [--mode B|C] [--ev-q16 N] [--slide]\n", argv[0]);
        return 2;
    }
    const char *lut = NULL;
    char mode = 'B';
    long ev = 0;
    int slide = 0;
    for (int i = 3; i < argc; ++i) {
        if (!strcmp(argv[i], "--lut") && i + 1 < argc) lut = argv[++i];
        else if (!strcmp(argv[i], "--mode") && i + 1 < argc) mode = argv[++i][0];
        else if (!strcmp(argv[i], "--ev-q16") && i + 1 < argc) ev = strtol(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--slide")) slide = 1;
        else { fprintf(stderr, "unknown argument: %s\n", argv[i]); return 2; }
    }

    mf_cr2_info_t info;
    mf_err_t perr = mf_cr2_probe(argv[1], &info);
    printf("probe=%s\n", mf_err_code(perr));
    if (perr == MF_ERR_NONE) {
        printf("model=%s\nknown_camera=%d\nraw=%dx%d\ncrop=%d,%d %dx%d\nbits=%d\nwhite=%d\n", info.model,
               info.known_camera, info.raw_w, info.raw_h, info.crop_l, info.crop_t, info.crop_w, info.crop_h,
               info.bits, info.white);
        printf("sliced=%d\nslices=%d,%d,%d\ncfa=%d\nwb_q12=%d,%d,%d\nwb_from_camera=%d\n", info.sliced,
               info.slices[0], info.slices[1], info.slices[2], (int)info.cfa, info.wb_q12[0], info.wb_q12[1],
               info.wb_q12[2], info.wb_from_camera);
        printf("ljpeg=%dx%d clrs=%d psv=%d pt=%d\n", info.lj_wide, info.lj_high, info.lj_clrs, info.lj_psv, info.lj_pt);
    }

    mf_mem_tracker_t tr;
    mf_dev_request_t req;
    memset(&req, 0, sizeof(req));
    req.cr2_path = argv[1];
    req.out_jpg_path = argv[2];
    req.requested_size = MF_SIZE_S;
    if (mode == 'C') {
        mf_mem_init(&tr, 300u * 1024u);
        req.free_ram_bytes = 850u * 1024u;
        req.max_block_bytes = 120u * 1024u;
        req.sys_free_bytes = 850u * 1024u;
    } else {
        mf_mem_init(&tr, 534u * 1024u);
        req.free_ram_bytes = 1536u * 1024u;
        req.max_block_bytes = 512u * 1024u;
        req.sys_free_bytes = 1536u * 1024u;
    }
    req.free_card_kb = 1u << 20;
    req.battery_pct = 100;
    req.lut_path = lut;
    req.film_ev_q16 = (int32_t)ev;
    req.film_slide = slide;

    mf_dev_result_t r = mf_dev_s_run(&req, &tr);
    char mode_used = r.mode_used == MF_DEV_MODE_C_FALLBACK_S_LITE ? 'C'
                   : r.mode_used == MF_DEV_MODE_B_STREAMING_S ? 'B' : '-';
    printf("err=%s\nmode=%c\nout=%dx%d\npeak_ram_bytes=%zu\nlive_bytes=%zu\nallocs=%zu\nfrees=%zu\n",
           mf_err_code(r.err), mode_used, r.out_width, r.out_height, tr.peak_bytes, tr.live_bytes,
           tr.alloc_count, tr.free_count);
    printf("black_q4=%d\nev_q16=%ld\nmean_rgb=%d,%d,%d\nlut_loaded=%d\n", r.black_q4, (long)r.ev_q16,
           r.mean_rgb[0], r.mean_rgb[1], r.mean_rgb[2], r.lut_loaded);
    return (r.err == MF_ERR_NONE && tr.live_bytes == 0 && tr.alloc_count == tr.free_count) ? 0 : 1;
}
