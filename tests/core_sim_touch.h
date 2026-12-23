/* The camera's program and data for the touch test (chdk/core/mf_touch.c): tests/core_sim.c makes them up,
 * as ck_sim_rom and ck_sim_data (tests/build_core_sim.sh renames them). */
#define SIM_ROM_BYTES   (1000 * 1024 + 40)
#define SIM_DATA_WORDS  70001
extern const char sim_rom[];
extern const unsigned sim_data[];
#define MF_ROM          sim_rom
#define MF_ROM_BYTES    SIM_ROM_BYTES
#define MF_DATA         ((const char *)sim_data)
#define MF_DATA_END     ((const char *)(sim_data + SIM_DATA_WORDS))
