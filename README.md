# M-Film CHDK (Darkrooms Compact, v0 prototype)

Camera-side software for **Canon PowerShot cameras running CHDK**, part of the M-Film project.
This repository is kept separate from the Canon EOS / Magic Lantern code and from Darkrooms Desktop.

> **Status: PC prototype only. Not tested on a camera.**
>
> - This private repository (`HNGSeries/mfilm-chdk`) holds the prototype: an architecture document, a CHDK Lua probe script, a C core that has been compiled and tested on a PC, and a CHDK 1.7.0 module (`MFILM.FLT`) that builds and links against the CHDK export list ([docs/chdk-module.md](docs/chdk-module.md)).
> - **No test has been run on a real PowerShot camera yet.** The module has never been loaded on a camera.
> - There is no release, tag, or downloadable build.
> - Licensed under the GNU General Public License, version 2 (GPLv2). See [LICENSE](LICENSE).

## Goal

Let a PowerShot user pick a film on the camera, shoot and count frames, keep a roll log, and develop the roll later in Darkrooms on a computer.

## v0 scope

- **Stability first.**
  - No animations, and menus switch screens immediately.
  - A progress number (`Step x of 4` and `%`) is shown only while developing and saving.
  - All buttons are locked during the save step.
- **On-camera development is limited to size S.**
  - Mode B gives `720 x 480`.
  - Mode C is a fallback that gives `540 x 360` when memory is short.
  - Sizes **M** and **L** are shown as `IN DEV` and cannot be selected.
- **Roll log.** v0 writes `ROLL_nnn.TXT` next to the photos in `DCIM`, in the format Darkrooms reads.
  - An existing roll file is never overwritten (stat() check; `O_EXCL` where available).
- **The original RAW file is never modified.**
  - The `.CR2` is opened read-only.
  - The developed JPEG is written to a temporary 8.3 file (`MF_0101S.TMP`), then swapped in through `.OLD` so that a failed rename does not lose the previous file.

## Target cameras (two candidates)

| | PowerShot G7 X | PowerShot G5 X |
|---|---|---|
| Processor | DIGIC 6 | DIGIC 6 |
| RAW | 12-bit `.CR2`, unsliced, RGGB | 14-bit `.CR2`, unsliced, RGGB |
| CHDK memory | No `EXMEM`; `ARAM` 136 KB | `EXMEM` 4 MB + `ARAM` 136 KB |
| Boot | `DISKBOOT.BIN` (FAT32 card) | `PS.FI2` or `DISKBOOT.BIN` |

Both cameras use the same Mode B memory budget. The G5 X has more spare memory. Free memory on either camera has not been measured yet.

Memory thresholds (one formula, shared by the docs, `src/mfilm_config.h` and `scripts/mfilm_probe.lua`):

| Mode | Free RAM inside the module | Free RAM in the probe (before the module loads; 120 KB reserved) | Largest free block | `system` heap |
|---|---:|---:|---:|---:|
| B (`720 x 480`) | >= 1,024 KB | >= 1,144 KB | >= 140 KB | >= 400 KB |
| C (`540 x 360`) | >= 768 KB | >= 888 KB | >= 110 KB | >= 400 KB |

Anything below Mode C is refused with `E-MEM`. Measured on a PC with real G7 X and G5 X `.CR2` files (5472 px active width, CR2 decoder included), a develop peaks at 365,533 B (357 KB) in Mode B and 257,173 B (251 KB) in Mode C. The built `MFILM.FLT` takes 51,532 B (about 50 KB) of RAM once loaded, inside the 120 KB the probe reserves for it.

Sliced `.CR2` files (for example from the G15) are rejected with `E-RAW` in v0.

## Repository layout

```text
.
├── chdk/
│   ├── mfilm_mod.c                   # CHDK 1.7.0 module glue: GUI mode, keys, card scans, develop task, module info
│   └── build_flt.sh                  # Builds MFILM.FLT against a CHDK source tree (CHDK_SRC) and checks its symbols
├── docs/
│   ├── architecture-s-prototype.md   # S development pipeline and the single RAM budget formula (G7 X vs G5 X)
│   └── chdk-module.md                # MFILM.FLT: build, size, symbols, card layout, screens, camera checks still open
├── scripts/
│   └── mfilm_probe.lua               # First CHDK Lua script: model / firmware / RAM / ARAM / EXMEM probe + optional ROLL_001.TXT test
├── src/
│   ├── mfilm_config.h                # Hardware constants, RAM budgets (Mode B/C), CFA, 7 color tokens, E-* error codes
│   ├── mfilm_menu.h / .c             # v0 screens S0-S11 drawn to the ux-spec wireframes (45 x 15 grid + colour tokens), film catalog, 0.5 s progress throttle
│   ├── mfilm_fmt.h / .c              # Bounded formatter (CHDK gives modules sprintf only, no snprintf)
│   ├── mfilm_div.h                   # 64-bit / 32-bit division without libgcc (CHDK exports no __aeabi_ldivmod)
│   ├── mfilm_cr2.h / .c              # Canon CR2 header probe + streaming lossless JPEG decoder (C99, no LibRaw/libjpeg)
│   ├── mfilm_dev_s.h / .c            # Size S develop: integer pipeline, film table, integer-DCT JPEG, atomic 8.3 save (.TMP/.OLD)
│   ├── mfilm_mem.h / .c              # Tracked allocator (RAM budget, zero-leak proof)
│   ├── mfilm_raw.h                   # Bayer row source interface (CR2 reader or test source)
│   ├── mfilm_tables.h                # Generated integer tables (Cineon place, log2/exp2, neutral print, camera colour)
│   └── mfilm_roll.h / .c             # ROLL_nnn.TXT writer (stat() check; O_EXCL where available) and reader
├── tests/
│   ├── test_mfilm_core.c             # C tests: screens vs wireframes, RAM, leaks, CR2 decoder (predictors 1..7), CFA colour, LUT, .OLD recovery, O_EXCL
│   ├── mf_dev_cli.c                  # PC command line: develop a real CR2 with a LOOKnn.LUT in Mode B or C and print the numbers
│   ├── test_pc_integration.py        # JPEG check, real CR2 check, Darkrooms rolls.py read-back, CHDK Lua check (no math.floor)
│   └── run_pc_tests.py               # Table check, WSL GCC without -lm, ASan/UBSan, no-float + ARM checks, optional .flt build, optional real CR2
├── tools/
│   └── gen_tables.py                 # Writes src/mfilm_tables.h (stdlib only); --check is part of the tests
├── .gitignore
└── LICENSE                           # GNU General Public License, version 2 (GPLv2)
```

## Running the PC tests

```powershell
python tests/run_pc_tests.py
```

- **Darkrooms location:** set `DARKROOMS_APP_DIR` to point at your Darkrooms app folder. If it is not set, the script looks in the default local location. If `rolls.py` cannot be found, the test **fails** and is not skipped silently.
- **Cleanup:** the script deletes `build/` and `tests/out/` when it finishes. Pass `--keep-artifacts` to keep them for inspection.
- **Real CR2 files (optional):** set `MF_CR2_DIR` to a folder holding `G7X.CR2`, `G5X.CR2` and `G15.CR2` (for example the CC0 samples from raw.pixls.us) and `MF_LUT_PATH` to a `LOOKnn.LUT`. Each file is developed in Mode B and Mode C, checked with Pillow, and compared with a Darkrooms develop when Darkrooms' `lab/darkroom.py` is found (`MF_DARKROOM_LAB`). Without these variables the step prints `SKIP`. Do not commit RAW files.
- **No floating point:** the tests link without `-lm`, compile `src/` with `-mgeneral-regs-only`, and, when `arm-none-eabi-gcc` is installed, build Cortex-R4 soft-float objects and fail on any soft-float or `libm` symbol.
- **CHDK module (optional):** set `CHDK_SRC` to a CHDK 1.7.0 source tree (a WSL path on Windows) to build `build/chdk/MFILM.FLT` with `chdk/build_flt.sh`. The step fails on any symbol CHDK does not export to modules, any 64-bit division helper, soft-float or `libm`. Without `CHDK_SRC` it prints `SKIP`. Keep the CHDK source outside this repository; it is never committed.

These tests run only on a PC.

## Warning for testers running `scripts/mfilm_probe.lua` on a camera

- **Default:** with the default `t=0`, the script only measures and logs to `A/MFILM/PROBE.LOG`. It does not write a roll file.
- **`t=1`:** the script creates a **dummy** `ROLL_001.TXT` with one test frame in the current image folder reported by `get_image_dir()` (it falls back to `A/DCIM/100CANON` if that call is unavailable).
  - If a `ROLL_001.TXT` already exists there, the script skips this step and does not overwrite it.
  - **Delete the dummy `ROLL_001.TXT` from the card after testing**, so it does not get mixed up with a real roll.
- Run the probe once in Playback mode and once in Record mode.

## Not yet tested on a camera

None of the following has been tested on real hardware. See the full list in [docs/architecture-s-prototype.md, section 7](docs/architecture-s-prototype.md#7-not-yet-tested-on-a-real-camera).

- Booting CHDK 1.7.0 and running `scripts/mfilm_probe.lua` to measure real free memory (`system`, `ARAM`, `EXMEM`) in Playback and Record mode.
- File behavior on DryOS: `O_EXCL` / `O_APPEND` and renaming `.TMP` / `.OLD` 8.3 files on a real SD card.
- Loading `MFILM.FLT` on a camera: the module builds and every import is on CHDK's export list, but it has never run. The `.CR2` decoder, integer pipeline and 3D film table are checked on a PC with real CC0 `.CR2` files only.
- The XIMR `360 x 240` display with the 32-color palette (the colour token mapping is provisional), button mapping (`ALT`, `MENU`, `SET`, dial), the develop task's priority and stack size, and the S0 frame counter outside `ALT` mode (not part of the module yet). See [docs/chdk-module.md](docs/chdk-module.md#not-yet-checked-on-a-camera).
- Gate C:
  - Develop five S frames in a row with no hang or memory leak.
  - Turn the camera off and on, then keep shooting.
  - Confirm the original `.CR2` files are unchanged.
  - Confirm Darkrooms shows the correct film name, frame number and image for every frame.

## Rules for this repository

- All project content is in English.
- No push to `main`, merge, or release without approval from the project owner.

## License

This project is licensed under the GNU General Public License, version 2 (GPLv2), the same license as CHDK. The full text is in [LICENSE](LICENSE).
