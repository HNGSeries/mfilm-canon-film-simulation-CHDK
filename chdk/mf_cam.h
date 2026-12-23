#ifndef MF_CAM_H
#define MF_CAM_H

#include "mfilm_menu.h"

/* chdk/mf_cam.c: the camera side of M-Film, for the task that draws its screens (never called from
 * another task). */
extern mf_menu_state_t g_st;

/* One line per error / result in A/MFILM/MFILM.LOG: "2026-12-10 09:00:00 <what> <file> <a> <b>" */
void mf_cam_log(const char *what, const char *file, int a, int b);
void mf_cam_log_start(void);

/* Add the frames shot since the last call to the roll in the camera, then read that roll into g_st. */
void mf_cam_sync_roll(void);
void mf_cam_restore_roll(void);

/* Path of a CR2 in A/DCIM (1: found) and of a frame's size S print. */
int mf_cam_find_cr2(const char *file, char *path, size_t cap);
void mf_cam_print_path(char *buf, size_t cap, int roll, int frame);

/* One key: the menu takes it, then what it asks for is done here (roll logs, lists, develop).
 * Returns the menu's action; MF_ACT_CLOSE and MF_ACT_VIEW_PRINT are left to the caller. */
mf_action_t mf_cam_key(mf_key_t key);
extern mf_action_t (*mf_cam_key_fn)(mf_key_t key);     /* mf_menu_key on g_st unless changed */

/* Hand the develop task's progress and result to the menu; call it often. */
void mf_cam_poll(void);
int mf_cam_busy(void);          /* a develop runs, or its result was not taken yet */
int mf_cam_saving(void);        /* the print is being written to the card */
int mf_cam_task_live(void);     /* the develop task has not exited yet */
void mf_cam_release(void);      /* before unloading: give a borrowed EXMEM block back to Canon */

#endif /* MF_CAM_H */
