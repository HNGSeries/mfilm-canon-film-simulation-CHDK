/* Canon's touch driver for chdk/core/mf_touch.c, as tests/core_sim.c plays it: sim_tp (tests/build_core_sim.sh
 * renames it to ck_sim_tp). */
#ifndef CORE_SIM_TOUCH_H
#define CORE_SIM_TOUCH_H
struct sim_tp { volatile unsigned char fingers; volatile int runs, canon, events; volatile unsigned short id; volatile short x, y; unsigned rom[4]; };
extern struct sim_tp sim_tp;
#define TP_FINGERS  sim_tp.fingers
#define TP_RUNS     sim_tp.runs
#define TP_ID       sim_tp.id
#define TP_X        sim_tp.x
#define TP_Y        sim_tp.y
#define TP_CANON    sim_tp.canon
#define TP_EVENTS   sim_tp.events
#define TP_ROM(at)  sim_tp.rom[(at) == 0xe04637a4 ? 0 : (at) == 0xe04637e8 ? 1 : (at) == 0xe013f970 ? 2 : 3]
#endif
