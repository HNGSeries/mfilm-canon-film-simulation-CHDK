# M-Film CHDK module (`MFILM.FLT`)

- **Status:** the old module. Since [0.1.3 Beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.3-beta) the nine cameras have the [M-Film core](../chdk/core/README.md) in its place; it is still built and tested with every change, and only a G7 X Mark II with firmware 1.10 or 1.20 has nothing newer. Last released as `v0.1.2-beta`, a test build for outside testers (zips from `scripts/make_release.sh`; testing guide in [TESTING.md](TESTING.md)). Builds against the CHDK 1.7.0 source and passes the symbol checks below, and every import is in the official CHDK 1.7.0-6358 binaries. On cameras, `v0.1.0-alpha.1`: it loads, takes a film and counts frames on the S95 (develop stopped with `E-MEM`, issue #2), the G15 (stopped at saving after about 2 minutes, issue #5) and the G7 X Mark II (crashed at saving, 2026-12-23; that camera now has its own build, the [M-Film core](../chdk/core/README.md)). `v0.1.2-beta` borrows memory on the S95 and writes the print once on the others; neither has been tried on a camera.
- **CHDK needed:** CHDK 1.7.0 ("trunk", <https://mighty-hoernsche.de/trunk/>). This release was checked against build 6358. The trunk page offers only its newest build; a later 1.7.0 build should load the module but is not checked, so testers report the build number if CHDK refuses the module. The module asks for `CAM_INFO_VERSION` {5,0}; CHDK 1.6.x has {3,0} and refuses to load it.
- **Targets:** ten PowerShots, in three builds. CHDK refuses a module built for another `OPT_ARCHITECTURE`, so each processor family gets its own `MFILM.FLT` from the same source. Every build allows any platform (`ANY_PLATFORM_ALLOWED`).

| Build | Cameras | Code | CHDK flags (`arm_rules.inc`) |
|---|---|---|---|
| `d45` | G12, S95 (DIGIC 4); G15, S110, G1 X, SX50 HS (DIGIC 5) | ARM, ARMv5TE | `-marm -mtune=arm946e-s -march=armv5te -DOPT_ARCHITECTURE=GCC_EABI_THUMB -DCAM_DRAW_8BIT` |
| `d6` | G7 X, G5 X, G16 (DIGIC 6) | Thumb-2, Cortex-R4 | `-mthumb -march=armv7-r -DTHUMB_FW -DOPT_ARCHITECTURE=GCC_EABI_THUMB2 -DCAM_DRAW_RGBA` |
| `d7` | G7 X Mark II (DIGIC 7) | Thumb-2, ARMv7-A | `-mthumb -march=armv7-a -DTHUMB_FW -DOPT_ARCHITECTURE=GCC_EABI_THUMB2A -DCAM_DRAW_RGBA` |

- **Why `d45` is ARM code:** CHDK builds DIGIC 4/5 modules as Thumb-1 by default. In Thumb-1, GCC calls `__aeabi_lmul` for the 32 x 32 -> 64-bit products in the pipeline and `__gnu_thumb1_case_*` for `switch` tables. CHDK exports neither, so `elf2flt` refuses the module. ARM mode has those as plain instructions. CHDK itself links ARM-mode objects into modules (`modules/nothumb.c`), and `elf2flt` handles the ARM call relocations (`R_ARM_PC24`, `R_ARM_JUMP24`, `R_ARM_CALL`).
- **Screens:** all ten cameras draw in CHDK's 360 x 240 space; CHDK scales it to the real screen (960 x 270 with aspect correction on DIGIC 4/5). Colours come from CHDK's `chdk_colors[]` slots, so the same code draws on the 8-bit palette screens of DIGIC 4/5 and the RGBA screens of DIGIC 6/7.
- **G7 X Mark II:** CHDK's port for it is not a stable release (CHDK's `camera_list.csv`: 101a, 101b, 110b BETA, 120a ALPHA; 101b runs the 101a build). Read its forum thread before putting it on a camera. Its port notes say creating or deleting non-Canon files in the `A/DCIM` image folders may crash the camera, so the `d7` build keeps roll logs in `A/MFILM/ROLLS` and the probe never writes its test roll there. CHDK's ALT button on this camera defaults to the **Wi-Fi** button (Playback or Video can be chosen in the CHDK menu). Camera test plan: [G7XMARKII-TEST.md](G7XMARKII-TEST.md).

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

Compiler: CHDK's own makefiles accept GCC 4, 5 and 8–11 only (`arm_rules.inc`), and on ARM `-mgeneral-regs-only` needs GCC 9 or later, so the release is built with GCC 9 to 11 (`scripts/make_release.sh` refuses any other). The script calls the compiler directly with CHDK's flags, including the `-fno-tree-loop-distribute-patterns` that CHDK adds for GCC 10 and later. The PC tests may use a newer GCC (14.2.1 in WSL Ubuntu) for the same checks.

### Release build (review note N7, 2026-12-10)

- **Compiler:** GNU Arm Embedded Toolchain 10.3-2021.10 (`arm-none-eabi-gcc 10.3.1 20210824`), the Arm Linux x86_64 tarball, SHA-256 `97dbb4f019ad1650b732faffcc881689cedc14e2b7ee863d390e0a41ef16c9a3`.
- **CHDK source:** the official CHDK SVN asks for a login from here, so the source is a temporary clone of the unofficial mirror `github.com/Anda2012/CHDK-V1.7` at `11994c3` (one snapshot commit, `BUILD_NUMBER` 1.7.0, no SVN revision recorded).
- **Checked against the official CHDK binaries:** the official 1.7.0-6358 "full" builds for the S95 (DIGIC 4), S110 (DIGIC 5), G7 X (DIGIC 6) and G7 X Mark II (DIGIC 7), and the 1.6.1-6355 builds for the same four cameras, were unpacked and their `DISKBOOT.BIN` decoded. Every import of all three builds (the export hash of each symbol, as `makeexport` computes it) is in each official core. The official modules use the same FLT format (revision 10, `ModuleInfo` magic `0x023703e5`, 60 bytes) and the same architecture codes as ours (`0x2` DIGIC 4/5, `0x12` DIGIC 6, `0x22` DIGIC 7). They declare `CAM_INFO_VERSION` {5,0} in 1.7.0-6358 and {3,0} in 1.6.1-6355.

| Item | `d45` (DIGIC 4/5) | `d6` (DIGIC 6) | `d7` (DIGIC 7) |
|---|---:|---:|---:|
| `MFILM.FLT` file | 65,228 B | 50,508 B | 50,888 B |
| Code (`.text`) | 39,000 B | 24,388 B | 24,668 B |
| Read-only data + data (mostly the generated colour and curve tables) | 23,568 B | 23,568 B | 23,568 B |
| `.bss` (zeroed at load, not in the file) | 9,200 B | 9,188 B | 9,196 B |
| Relocations / import references | 461 / 97 | 451 / 89 | 451 / 101 |
| **RAM once loaded** (`malloc(reloc_start + bss_size)` in `module_load.c`) | **71,804 B** | **57,180 B** | **57,468 B** |
| Undefined symbols, all in the CHDK export list | 49 | 45 | 49 |
| 64-bit helpers / soft-float / `libm` / VFP instructions | none | none | none |

The 45 imports of every build: `CreateTask ExitTask GetCombinedMemInfo GetFreeCardSpaceKb GetMemInfo camera_info camera_screen chdk_colors close closedir draw_string draw_string_scaled exit_alt fclose fgets fopen fread free fseek fwrite get_batt_perc get_jogdial_direction get_localtime get_target_dir_name get_tick_count gui_set_mode kbd_get_autoclicked_key localtime malloc memcmp memcpy memset mkdir open opendir readdir remove rename stat strchr strcmp strlen strncmp strrchr write`. `d45` and `d7` add the four 32-bit division helpers (`__aeabi_idiv`, `__aeabi_idivmod`, `__aeabi_uidiv`, `__aeabi_uidivmod`); Cortex-R4 divides in hardware. The ARM-mode `d45` code is about 14 KB larger than the Thumb-2 builds.

A CHDK tree checked out on Windows with CRLF line ends builds the same module: the script drops the `\r` from every value it reads from CHDK's text files (checked: LF and CRLF clones give a byte-identical `MFILM.FLT`).

What had to change in the core for CHDK (and is also used on the PC, so the tests cover it):
- `snprintf` is not exported (only `sprintf`): `src/mfilm_fmt.c` is a small bounded formatter.
- `calloc` and `fgetc` are not exported: `malloc` + `memset`, and a one-byte `fread` for the film table's end check.
- `__aeabi_ldivmod` / `__aeabi_uldivmod` are not exported: `src/mfilm_div.h`.
- CHDK has no `stdint.h`, `fcntl.h` or `O_EXCL`: `mfilm_config.h` defines the fixed-size types exactly as CHDK's `flt.h` does, and the roll writer relies on its `stat()` check alone on the camera.

## 2. Install and release zip

- **Install:** CHDK 1.7.0 on the card, then `MFILM.FLT` of the camera's family in `A/CHDK/MODULES/`. CHDK lists tool modules (`MTYPE_TOOL`, name `M-Film`) under ALT → MENU → Miscellaneous → Tools (`core/gui.c`, `create_module_menu`, reads `A/CHDK/MODULES`). This path comes from the CHDK source; the testers on the S95 and the G15 opened M-Film there.
- **Build id:** the Home screen (row 13) and the first line of every `MFILM.LOG` session show `M-Film <version> <family> <git short hash>`, for example `M-Film 0.1.2 Beta d6 1a2b3c4`. `chdk/build_flt.sh` takes the hash from `MF_GIT_HASH` or from git (`-dirty` with uncommitted changes); `nogit` without either. The probe writes the same version and hash in the first `PROBE.LOG` line.
- **Release zip:** `scripts/make_release.sh` (run in Linux or WSL) builds the three families with the toolchain first in `PATH` and stages one folder per family, laid out like the card root:

```text
mfilm-chdk-<version>/
  DIGIC4-5_G12_S95_G15_S110_G1X_SX50HS/CHDK/MODULES/MFILM.FLT   (d45)
                                       CHDK/SCRIPTS/MFILMPRB.LUA (probe, build hash filled in)
  DIGIC6_G7X_G5X_G16/...                                          (d6)
  DIGIC7_G7XMARKII_FW110B_120A/...                                (d7, for the firmware the core is not built for)
  INSTALL.txt      from scripts/release/INSTALL.txt
  LICENSE.txt
  SHA256SUMS.txt   SHA-256 of every file above
```

  The zip gets a `.zip.sha256` file next to it, and every entry has the same time stamp (`SOURCE_DATE_EPOCH`), so the same commit and toolchain give the same zip. A source archive (`MF_SOURCE_ARCHIVE`) is only added when asked for; without it `INSTALL.txt` points to the source at the release tag.

  The main zip never has film tables. With `MF_LUT_DIR` (the unpacked `mfilm-0.2.5-tables.zip` release asset of `HNGSeries/mfilm-canon-film-simulation`) the script also builds `mfilm-chdk-<version>-films.zip`: `MFILM/LUT/LOOK00.LUT` … `LOOK07.LUT`, `LUT-NOTICE.txt` (from `scripts/release/LUT-NOTICE.txt`: origin, licence and SHA-256 of each table; the script refuses a table whose SHA-256 differs), `INSTALL.txt` (from `scripts/release/INSTALL-FILMS.txt`: how to add and remove the tables), `LICENSE.txt`, spektrafilm's `SPEKTRAFILM_LICENSE.txt` and `SPEKTRAFILM_CHANGELOG.txt`, and `SHA256SUMS.txt`. `LOOK00`, `LOOK02` and `LOOK03` are derived from spektrafilm (CC BY-SA 4.0); the other five are M-Film's own (GPL-2.0). The zips and the `.FLT` and `.LUT` files are never committed.

```bash
PATH=/path/to/gcc-arm-none-eabi-10.3-2021.10/bin:$PATH \
CHDK_SRC=/path/to/chdk MF_GIT_HASH=$(git rev-parse --short=7 HEAD) bash scripts/make_release.sh
```

## 3. Card layout used by the module

| What | Where |
|---|---|
| Roll log | `ROLL_nnn.TXT` in the image folder Canon writes to (`get_target_dir_name`, e.g. `A/DCIM/100CANON`), the format Darkrooms reads. Rolls are found in every `A/DCIM` folder. **`d7` (G7 X Mark II):** `A/MFILM/ROLLS/ROLL_nnn.TXT` instead, and nothing of M-Film's is written in `A/DCIM` (build flag `MF_ROLLS_IN_MFILM`, set by `chdk/build_flt.sh`): CHDK's port notes for that camera (`platform/g7x2/notes.txt`) say creating or deleting non-Canon files in the DCIM image folders may crash it. The `START` line ends with `rolls DCIM` or `rolls A/MFILM/ROLLS`. |
| RAW files | Looked up by name with `stat()` in every `A/DCIM` folder, however many (the PowerShots can make one per day); when the name is in more than one folder, the newest folder (highest name) wins. No folder list is kept. |
| Prints | `A/MFILM/PRINTS/Rnnn/MF_rrffS.JPG` (8.3; `rr` = roll number mod 100, `ff` = frame) |
| Film tables | `A/MFILM/LUT/LOOKnn.LUT`, `nn` from M-Film `TABLES.txt`. A missing table gives the neutral print. |
| Log | `A/MFILM/MFILM.LOG`: a `START` line each time the module opens (time, build id, CHDK `platform` and `platformsub` = camera and firmware, CHDK `build_number`-`build_svnrev`), a `SYNC` line when frames were added (roll log path, frames before, frames added), then for each develop a `W-CAMERA` line when the CR2's model has no colour data (`unknown camera "<model>"` and the file; the print then uses an identity colour matrix and RGGB), a `MEM sys-free-kb` line (Canon system heap free in KB at the start of the develop and the lowest value seen while it ran, sampled by the GUI task on each redraw call, so a short dip between samples can be missed), and one line per develop result or error (time, code, file, then peak RAM and mode for a develop, or roll and frame for an error before it): also the S5/S6 checks `E-NOCR2`, `E-MEM`, `E-CARD`, `E-BATT` (`mf_menu_take_error`) |

The roll in the camera is the newest roll whose log has no `# rewound` footer. Loading a new film appends the footer to the old roll, then writes the new header.

### 3.1 Frame counting (review note N5)

A CHDK module only runs while it is open in `ALT` mode, so it cannot count frames as they are shot. v0 counts them the next time M-Film opens:

1. **Load film** writes `# shots after <FOLDER>/<FILE>` under the roll header: the newest picture in the highest-numbered `DCIM` folder at that moment (`<FOLDER>/-` when that folder is empty, `none` when there is no `DCIM` folder). Darkrooms skips `#` lines.
2. **Each time M-Film opens** (not when it comes back to a running develop), `sync_roll` takes the roll in the camera. When its header has the marker and the roll is not full, every `.CR2` in the `DCIM` folders whose number is above the marker's (folder number × 10000 + file number) and that is not in the roll yet is added, oldest first, up to the roll's exposures (at most 40 per open). The frame time is the file's modification time (`stat` → `localtime`). One `SYNC` line goes to `MFILM.LOG`.
3. Only `.CR2` counts. JPEG-only pictures and CHDK DNG files do not. A roll written by an older build (no marker) is never synced. Changing or formatting the card during a roll breaks the count, because file numbers start again.

`src/mfilm_roll.c` holds the marker and ordering logic (`mf_dcim_key`, `mf_roll_sync_*`) and the C tests cover it, including a three-shot roll filled over two opens; `chdk/mfilm_mod.c` only walks the folders and appends.

## 4. Screens and film catalog

`src/mfilm_menu.c` draws S0–S11 to the `ux-spec.md` wireframes on the 45 × 15 grid, with a colour token for each cell (`mf_menu_render_frame`). The C tests compare whole rows with the wireframes. Choices the spec left open:

- **S4** with more than 8 rolls: the position line (`9-16 of 20`) is on row 12, under the note on row 11.
- **S4** film column: 12 characters wide (the wireframe has `Roll 012  Portra 400   14 fr`), so CineStill 800T shows as `Cine 800T` there; all other screens show the full name.
- **S5** with no frames in the roll: `No frames in this roll yet.` and `[MENU] Back`.
- **S10:** v0 shows the file info page (file name, size, `Open the JPEG on a computer to see it.`), because the module has no JPEG decoder and no spare RAM for a 360 × 240 picture. The preview layout is in the code (`preview_ok`) for a later build.
- **S11** `E-BATT` has no cause line; the spec gives only the action text.

Film catalog (v0, S2 order; EV and slide flag from the Darkrooms film catalogue):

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

Colour tokens to CHDK palette slots (**provisional**, the real RGB values must be read on the camera and sent back to the UX spec, ux-spec.md 2.3):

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
- **S6:** entering it measures `GetCombinedMemInfo` (free and largest block), `GetMemInfo` (the Canon system heap alone, for the 400 KB floor), `GetFreeCardSpaceKb` and `get_batt_perc`, then calls `mf_menu_enter_size` → `mf_dev_pick_mode` → `mf_menu_set_dev_mode` (720 × 480 or 540 × 360). When the heap is too small (`NONE`) but an EXMEM type the module may borrow is free, the mode comes from `mf_dev_pick_mode_borrowed` instead, and SET borrows that block for the develop (architecture-s-prototype.md 4.4). It also reads the selected frame's CR2 header (`mf_cr2_probe`); when the model has no colour data, row 9 shows `Unknown camera: colours may be wrong.` (`mf_menu_set_unknown_camera`). SET checks CR2 → memory → card → battery before anything starts.
- **Develop:** `mf_dev_s_run` runs in its own DryOS task (`CreateTask`, priority `0x1A` like CHDK's own module tasks in `dng.c` and `scrdump.c`; `0x19` is SpyTask's; 8 KB stack) so the GUI task keeps drawing. The task only writes step, percent, the saving flag and the result; the GUI task passes them to the menu (`mf_menu_dev_progress`). The tracker is given budget 0, so `mf_dev_s_run` holds the develop to the working budget of the mode it picks (534 KB Mode B, 300 KB Mode C).
- **One develop at a time:** the menu sets `dev_busy` when SET on S6 starts a develop and clears it only in `mf_menu_finish_dev`; SET on S6 does nothing while it is set, and the glue's `start_develop` refuses too (`w_busy`). MENU → S8 → SET sets the cancel flag (checked on every band and before Step 4) and keeps S7 on screen as `Stopping...` with every key locked until the task has really ended; then S5. A stop that comes during Step 4 shows S7b and the print is saved.
- **Opened again during a develop:** if CHDK leaves `ALT` mode while the task runs, the module stays loaded and `_run` calls `mf_menu_reopen`: the state is kept and S7 (or S7b) is shown with its progress; `mf_menu_init` and the roll restore only run when no develop is busy.
- **Unload:** `_module_can_unload` needs `g_running == 0`, no develop busy, and the task's own "ended" flag, which `dev_task` clears as its last step before `ExitTask()`. `g_running` is cleared only in `_module_exit_alt`, which CHDK calls from `exit_alt()` after leaving the module's GUI mode.

## 6. Not yet checked on a camera

1. Each of the three builds loads and starts from the CHDK menu (CHDK 1.7.0-6358) on at least one of its cameras, and 1.6.x refuses it with a version message rather than crashing. In particular: the ARM-mode `d45` build on a DIGIC 4 and a DIGIC 5 camera, and the `d7` build on the G7 X Mark II, whose CHDK port is not stable yet.
2. Real colours of the palette slots above and their contrast (≥ 4.5:1), on both the 8-bit palette screens (DIGIC 4/5) and the RGBA screens (DIGIC 6/7).
3. Keys: MENU stays with M-Film; autorepeat on Up/Down; the dial direction; what CHDK does with `ALT` while a develop runs (the spec wants ALT ignored then; the module can only keep itself loaded until the task ends).
4. Develop task: priority `0x1A` and the 8 KB stack, speed of two passes over a 10 to 20 MP RAW (DIGIC 4 is the slowest), `fopen`/`fseek`/`rename` on DryOS, and `MFILM.LOG`. The B1 lock (no second develop, reopen to S7, no unload under the task) and `exit_alt()` calling `_module_exit_alt` come from reading the CHDK source; they still need trying on the camera.
5. Free memory values (`GetMemInfo` as the Canon system heap) and `get_batt_perc` on these models. The DIGIC 4/5 cameras may have much less free RAM than Mode B needs.
6. **Frame counting (section 3.1):** the marker and the sync on a real card: file numbers across a new `DCIM` folder, `stat` modification times and their time zone against the camera clock, the time a sync takes on a card with many pictures, and `camera_info.platform` / `platformsub` in the `START` line. A live S0 counter while shooting is still open: it needs a resident hook or a script.
7. `readdir` / `stat` speed on cards with many image folders (the S4/S5 scans and the RAW lookup now check every folder) and nested `opendir` (folder list open while a folder is read) on DryOS.
