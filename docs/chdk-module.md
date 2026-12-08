# M-Film CHDK module (`MFILM.FLT`)

- **Status:** builds against the CHDK 1.7.0 source and passes the symbol checks below. **It has never been loaded on a camera.**
- **Targets:** ten PowerShots, in three builds. CHDK refuses a module built for another `OPT_ARCHITECTURE`, so each processor family gets its own `MFILM.FLT` from the same source. Every build allows any platform (`ANY_PLATFORM_ALLOWED`).

| Build | Cameras | Code | CHDK flags (`arm_rules.inc`) |
|---|---|---|---|
| `d45` | G12, S95 (DIGIC 4); G15, S110, G1 X, SX50 HS (DIGIC 5) | ARM, ARMv5TE | `-marm -mtune=arm946e-s -march=armv5te -DOPT_ARCHITECTURE=GCC_EABI_THUMB -DCAM_DRAW_8BIT` |
| `d6` | G7 X, G5 X, G16 (DIGIC 6) | Thumb-2, Cortex-R4 | `-mthumb -march=armv7-r -DTHUMB_FW -DOPT_ARCHITECTURE=GCC_EABI_THUMB2 -DCAM_DRAW_RGBA` |
| `d7` | G7 X Mark II (DIGIC 7) | Thumb-2, ARMv7-A | `-mthumb -march=armv7-a -DTHUMB_FW -DOPT_ARCHITECTURE=GCC_EABI_THUMB2A -DCAM_DRAW_RGBA` |

- **Why `d45` is ARM code:** CHDK builds DIGIC 4/5 modules as Thumb-1 by default. In Thumb-1, GCC calls `__aeabi_lmul` for the 32 x 32 -> 64-bit products in the pipeline and `__gnu_thumb1_case_*` for `switch` tables. CHDK exports neither, so `elf2flt` refuses the module. ARM mode has those as plain instructions. CHDK itself links ARM-mode objects into modules (`modules/nothumb.c`), and `elf2flt` handles the ARM call relocations (`R_ARM_PC24`, `R_ARM_JUMP24`, `R_ARM_CALL`).
- **Screens:** all ten cameras draw in CHDK's 360 x 240 space; CHDK scales it to the real screen (960 x 270 with aspect correction on DIGIC 4/5). Colours come from CHDK's `chdk_colors[]` slots, so the same code draws on the 8-bit palette screens of DIGIC 4/5 and the RGBA screens of DIGIC 6/7.
- **G7 X Mark II:** CHDK's port for it is not a stable release. Read its forum thread before putting it on a camera.

## 1. Build

```bash
# CHDK source outside this repository (never committed), e.g. a temporary clone
CHDK_SRC=/path/to/chdk bash chdk/build_flt.sh                  # all three: build/chdk/{d45,d6,d7}/MFILM.FLT
CHDK_SRC=/path/to/chdk bash chdk/build_flt.sh build/chdk d6    # one build only
# or as part of the PC tests
CHDK_SRC=/path/to/chdk python tests/run_pc_tests.py             # on Windows: a WSL path in CHDK_SRC
```

`chdk/build_flt.sh` reads the CHDK tree only and writes everything into the output folder (`build/` is ignored by git). It accepts a CHDK tree checked out with Windows line endings.

1. Builds CHDK's host tools `elf2flt` (`tools/elf2flt`) and `makeexport` (`tools/makeexport.c`), once.
2. Generates `exportlist.inc` from `modules/module_exportlist.c` and `modules/module_exportlist.inc`: the symbols CHDK gives a module.
3. For each build, compiles `src/*.c` and `chdk/mfilm_mod.c` with `-DMF_TARGET_CHDK` against CHDK `include/std` (`-nostdinc`), with the flags of CHDK's `makefile_modules.inc` + `arm_rules.inc`: `-mlong-calls -DCHDK_MODULE_CODE -Os -fno-inline -fno-strict-aliasing -fno-schedule-insns2 -fno-tree-loop-distribute-patterns -fno-reorder-functions` and the family flags in the table above, plus `-mfloat-abi=soft -mgeneral-regs-only` for every file, the glue included, so any float use fails to compile.
4. Links like `modules/Makefile` (`-nostdlib`, relocatable, `tools/link-boot.ld`, `-Ttext 0x24`) and converts with `elf2flt`, which fails on any symbol not in the export list.
5. Checks the undefined symbols again: all must be in the export list; no 64-bit helper (`__aeabi_ldivmod`, `__aeabi_uldivmod`, `__aeabi_lmul`, `__aeabi_l*`, `__gnu_thumb1_case_*`); no soft-float (`__aeabi_f*`, `__aeabi_d*`, and the int-to-float conversions `__aeabi_i2f`, `ui2f`, `i2d`, `ui2d`, `l2f`, `l2d`...); no `libm`; and no VFP instruction in the disassembly (`arm-none-eabi-objdump -d`). The 32-bit division helpers (`__aeabi_idiv`, `__aeabi_uidiv`, `__aeabi_idivmod`, `__aeabi_uidivmod`) are allowed: CHDK exports them.

Compiler: `arm-none-eabi-gcc` 14.2.1. CHDK's own makefiles accept GCC 4, 5 and 8–11 only (`arm_rules.inc`); the script calls the compiler directly with the same flags, including the `-fno-tree-loop-distribute-patterns` that CHDK adds for GCC 10 and later. Whether a GCC 14 module behaves the same as a GCC 11 one is part of the camera check.

### Result (CHDK 1.7.0 from a temporary clone of the unofficial mirror `github.com/Anda2012/CHDK-V1.7`, 2026-12-08)

| Item | `d45` (DIGIC 4/5) | `d6` (DIGIC 6) | `d7` (DIGIC 7) |
|---|---:|---:|---:|
| `MFILM.FLT` file | 60,752 B | 47,748 B | 48,080 B |
| Code (`.text`) | 35,192 B | 22,184 B | 22,420 B |
| Read-only data + data (mostly the generated colour and curve tables) | 23,352 B | 23,272 B | 23,272 B |
| `.bss` (zeroed at load, not in the file) | 7,048 B | 7,048 B | 7,036 B |
| Relocations / import references | 371 / 86 | 408 / 78 | 408 / 90 |
| **RAM once loaded** (`malloc(reloc_start + bss_size)` in `module_load.c`) | **65,628 B** | **52,540 B** | **52,764 B** |
| Undefined symbols, all in the CHDK export list | 47 | 43 | 47 |
| 64-bit helpers / soft-float / `libm` / VFP instructions | none | none | none |

The 43 imports of every build: `CreateTask ExitTask GetCombinedMemInfo GetFreeCardSpaceKb GetMemInfo camera_screen chdk_colors close closedir draw_string draw_string_scaled exit_alt fclose fgets fopen fread free fseek fwrite get_batt_perc get_jogdial_direction get_localtime get_target_dir_name get_tick_count gui_set_mode kbd_get_autoclicked_key malloc memcmp memcpy memset mkdir open opendir readdir remove rename stat strchr strcmp strlen strncmp strrchr write`. `d45` and `d7` add the four 32-bit division helpers (`__aeabi_idiv`, `__aeabi_idivmod`, `__aeabi_uidiv`, `__aeabi_uidivmod`); Cortex-R4 divides in hardware. The ARM-mode `d45` code is about 13 KB larger than the Thumb-2 builds.

Before Gate C this build must be repeated with a GCC that CHDK supports and against the official CHDK 1.7.0 source, comparing the export list with the mirror's (Coco's review note N7). Use GCC 9, 10 or 11: on ARM, `-mgeneral-regs-only` needs GCC 9 or later, so CHDK's other compilers (GCC 4, 5 and 8) reject the flags.

A CHDK tree checked out on Windows with CRLF line ends builds the same module: the script drops the `\r` from every value it reads from CHDK's text files (checked: LF and CRLF clones give a byte-identical `MFILM.FLT`).

What had to change in the core for CHDK (and is also used on the PC, so the tests cover it):
- `snprintf` is not exported (only `sprintf`): `src/mfilm_fmt.c` is a small bounded formatter.
- `calloc` and `fgetc` are not exported: `malloc` + `memset`, and a one-byte `fread` for the film table's end check.
- `__aeabi_ldivmod` / `__aeabi_uldivmod` are not exported: `src/mfilm_div.h`.
- CHDK has no `stdint.h`, `fcntl.h` or `O_EXCL`: `mfilm_config.h` defines the fixed-size types exactly as CHDK's `flt.h` does, and the roll writer relies on its `stat()` check alone on the camera.

## 2. Install (planned)

Copy `MFILM.FLT` to `A/CHDK/MODULES/` and start it from the CHDK menu as a tool module (`MTYPE_TOOL`, name `M-Film`). Where CHDK 1.7.0 lists it, and the keys that open it, are to be confirmed on the camera.

## 3. Card layout used by the module

| What | Where |
|---|---|
| Roll log | `ROLL_nnn.TXT` in the image folder Canon writes to (`get_target_dir_name`, e.g. `A/DCIM/100CANON`), the format Darkrooms reads. Rolls are found in every `A/DCIM` folder. |
| RAW files | Looked up by name with `stat()` in every `A/DCIM` folder, however many (the PowerShots can make one per day); when the name is in more than one folder, the newest folder (highest name) wins. No folder list is kept. |
| Prints | `A/MFILM/PRINTS/Rnnn/MF_rrffS.JPG` (8.3; `rr` = roll number mod 100, `ff` = frame) |
| Film tables | `A/MFILM/LUT/LOOKnn.LUT`, `nn` from M-Film `TABLES.txt`. A missing table gives the neutral print. |
| Log | `A/MFILM/MFILM.LOG`: one line per develop result or error (time, code, file, then peak RAM and mode for a develop, or roll and frame for an error before it): also the S5/S6 checks `E-NOCR2`, `E-MEM`, `E-CARD`, `E-BATT` (`mf_menu_take_error`) |

The roll in the camera is the newest roll whose log has no `# rewound` footer. Loading a new film appends the footer to the old roll, then writes the new header.

## 4. Screens and film catalog

`src/mfilm_menu.c` draws S0–S11 to the `ux-spec.md` wireframes on the 45 × 15 grid, with a colour token for each cell (`mf_menu_render_frame`). The C tests compare whole rows with the wireframes. Choices the spec left open:

- **S4** with more than 8 rolls: the position line (`9-16 of 20`) is on row 12, under the note on row 11.
- **S4** film column: 12 characters wide (the wireframe has `Roll 012  Portra 400   14 fr`), so CineStill 800T shows as `Cine 800T` there; all other screens show the full name.
- **S5** with no frames in the roll: `No frames in this roll yet.` and `[MENU] Back`.
- **S10:** v0 shows the file info page (file name, size, `Open the JPEG on a computer to see it.`), because the module has no JPEG decoder and no spare RAM for a 360 × 240 picture. The preview layout is in the code (`preview_ok`) for a later build.
- **S11** `E-BATT` has no cause line; the spec gives only the action text.

Film catalog (v0, S2 order; EV and slide from Darkrooms `lab/films.py`):

| Key | Name | Process | Table | Film EV |
|---|---|---|---|---:|
| `portra400` | Portra 400 | C-41 | `LOOK00` | +0.3 |
| `gold200` | Gold 200 | C-41 | `LOOK03` | +0.2 |
| `ektar100` | Ektar 100 | C-41 | `LOOK02` | 0 |
| `superia400` | Superia 400 | C-41 | `LOOK04` | +0.1 |
| `hp5` | HP5 Plus | B&W | `LOOK06` | +0.2 |
| `trix400` | Tri-X 400 | B&W | `LOOK07` | 0 |
| `cinestill800t` | CineStill 800T | C-41 | `LOOK01` | 0 |
| `velvia50` | Velvia 50 | E-6 (slide) | `LOOK05` | -0.3 |

Colour tokens to CHDK palette slots (**provisional**, the real RGB values must be read on the camera and sent back to Mina, ux-spec.md 2.3):

| Token | CHDK colour |
|---|---|
| `BG` | `COLOR_BLACK` |
| `PANEL` | `COLOR_GREY_DK` |
| `TEXT` | `COLOR_WHITE` |
| `TEXT_DIM` | `COLOR_GREY_LT` |
| `DISABLED` | `COLOR_GREY` |
| `ACCENT` | `COLOR_YELLOW` |
| `ERROR` | `COLOR_RED` |

## 5. How the module runs

- **GUI:** a `gui_handler` (`GUI_MODE_MODULE`). Keys: Up, Down, Left, Right, SET, the rear dial (`get_jogdial_direction`), and MENU through the handler's menu-button callback, so MENU goes to M-Film, not to the CHDK menu.
- **Redraw:** `mf_menu_need_redraw` redraws at once on any screen or selection change, and redraws progress-only changes on S7/S7b at most every 500 ms (`get_tick_count`, wrap-safe). The 2x progress number uses `draw_string_scaled`.
- **S6:** entering it measures `GetCombinedMemInfo` (free and largest block), `GetMemInfo` (the Canon system heap alone, for the 400 KB floor), `GetFreeCardSpaceKb` and `get_batt_perc`, then calls `mf_menu_enter_size` → `mf_dev_pick_mode` → `mf_menu_set_dev_mode` (720 × 480 or 540 × 360). SET checks CR2 → memory → card → battery before anything starts.
- **Develop:** `mf_dev_s_run` runs in its own DryOS task (`CreateTask`, priority `0x1A` like CHDK's own module tasks in `dng.c` and `scrdump.c`; `0x19` is SpyTask's; 8 KB stack) so the GUI task keeps drawing. The task only writes step, percent, the saving flag and the result; the GUI task passes them to the menu (`mf_menu_dev_progress`). The tracker is given budget 0, so `mf_dev_s_run` holds the develop to the working budget of the mode it picks (534 KB Mode B, 300 KB Mode C).
- **One develop at a time:** the menu sets `dev_busy` when SET on S6 starts a develop and clears it only in `mf_menu_finish_dev`; SET on S6 does nothing while it is set, and the glue's `start_develop` refuses too (`w_busy`). MENU → S8 → SET sets the cancel flag (checked on every band and before Step 4) and keeps S7 on screen as `Stopping...` with every key locked until the task has really ended; then S5. A stop that comes during Step 4 shows S7b and the print is saved.
- **Opened again during a develop:** if CHDK leaves `ALT` mode while the task runs, the module stays loaded and `_run` calls `mf_menu_reopen`: the state is kept and S7 (or S7b) is shown with its progress; `mf_menu_init` and the roll restore only run when no develop is busy.
- **Unload:** `_module_can_unload` needs `g_running == 0`, no develop busy, and the task's own "ended" flag, which `dev_task` clears as its last step before `ExitTask()`. `g_running` is cleared only in `_module_exit_alt`, which CHDK calls from `exit_alt()` after leaving the module's GUI mode.

## 6. Not yet checked on a camera

1. Each of the three builds loads and starts from the CHDK menu (CHDK 1.7.0) on at least one of its cameras, and GCC 14 code behaves like CHDK's supported compilers. In particular: the ARM-mode `d45` build on a DIGIC 4 and a DIGIC 5 camera, and the `d7` build on the G7 X Mark II, whose CHDK port is not stable yet.
2. Real colours of the palette slots above and their contrast (≥ 4.5:1), on both the 8-bit palette screens (DIGIC 4/5) and the RGBA screens (DIGIC 6/7).
3. Keys: MENU stays with M-Film; autorepeat on Up/Down; the dial direction; what CHDK does with `ALT` while a develop runs (the spec wants ALT ignored then; the module can only keep itself loaded until the task ends).
4. Develop task: priority `0x1A` and the 8 KB stack, speed of two passes over a 10 to 20 MP RAW (DIGIC 4 is the slowest), `fopen`/`fseek`/`rename` on DryOS, and `MFILM.LOG`. The B1 lock (no second develop, reopen to S7, no unload under the task) and `exit_alt()` calling `_module_exit_alt` come from reading the CHDK source; they still need trying on the camera.
5. Free memory values (`GetMemInfo` as the Canon system heap) and `get_batt_perc` on these models. The DIGIC 4/5 cameras may have much less free RAM than Mode B needs.
6. **S0 frame counter:** counting frames and drawing the S0 box while shooting happens outside `ALT` mode, where a CHDK module does not run. It is not in this module yet; it needs a resident hook or a script and is still open. Until then Gate C `CAM-04` needs a test roll prepared on a PC (Coco's review note N5).
7. `readdir` / `stat` speed on cards with many image folders (the S4/S5 scans and the RAW lookup now check every folder) and nested `opendir` (folder list open while a folder is read) on DryOS.
