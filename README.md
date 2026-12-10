# M-Film CHDK (Darkrooms Compact, v0 prototype)

Camera-side software for **Canon PowerShot cameras running CHDK**, part of the M-Film project.
This repository is kept separate from the Canon EOS / Magic Lantern code and from Darkrooms Desktop.

## Help us test

**We have no test camera, so this build has never run on a real one.** If you own one of the cameras below, you can help by trying the test release and sending us the log files.

| Camera | Module build | Risk |
|---|---|---|
| G7 X, G5 X, G16 | `DIGIC6` | lower: start here |
| G15, S110, G1 X, SX50 HS | `DIGIC4-5` | medium: may run short of memory |
| G12, S95 | `DIGIC4-5` | higher: likely short of memory, slowest |
| G7 X Mark II | `DIGIC7` | experimental: CHDK itself is not stable on this camera |

1. **Get the test release:** [v0.1.0-alpha.1](https://github.com/HNGSeries/mfilm-chdk/releases/tag/v0.1.0-alpha.1) (`mfilm-chdk-0.1.0-alpha.1.zip`, plus the optional film looks in `mfilm-chdk-0.1.0-alpha.1-films.zip`).
2. **Install CHDK 1.7.0** ("full" package) for your camera and firmware from <https://mighty-hoernsche.de/trunk/>. This release was checked against CHDK 1.7.0 build 6358. The trunk page offers only its newest build, so you may get a later 1.7.0 build. A later 1.7.0 build should load the module, but that is not checked: if CHDK refuses to load M-Film, please report the CHDK build number. CHDK 1.6.x will not load the module.
3. **Follow [docs/TESTING.md](docs/TESTING.md)** step by step.
4. **Send a report** with the [camera test report form](https://github.com/HNGSeries/mfilm-chdk/issues/new?template=camera-test-report.yml) and attach `MFILM/MFILM.LOG`, `MFILM/PROBE.LOG` and your `ROLL_nnn.TXT` files.

Please use a spare SD card and copy your pictures off it first. M-Film opens your `.CR2` files read-only and writes only its own files, but this has only been checked on a PC.
> **Status: pre-release [v0.1.0-alpha.1](https://github.com/HNGSeries/mfilm-chdk/releases/tag/v0.1.0-alpha.1), a test build for outside testers. It has never run on a real camera.**
>
> - The release has two zips, built by `scripts/make_release.sh`. The main zip has one `MFILM.FLT` per processor family, the probe script, an install guide ([scripts/release/INSTALL.txt](scripts/release/INSTALL.txt)) and SHA-256 sums. The optional films zip has the eight film look tables ([scripts/release/INSTALL-FILMS.txt](scripts/release/INSTALL-FILMS.txt), [scripts/release/LUT-NOTICE.txt](scripts/release/LUT-NOTICE.txt)).
> - It needs CHDK 1.7.0. It was checked against CHDK 1.7.0 build 6358; a later 1.7.0 build should load it but is not checked, so testers report the CHDK build number if CHDK refuses the module. CHDK 1.6.x refuses the module.
> - **No test has been run on a real PowerShot camera yet.** The module has never been loaded on a camera. Everything below was built and checked on a PC only: the C core with its tests, and the CHDK 1.7.0 module, which builds and links against the CHDK export list and the official 1.7.0-6358 binaries ([docs/chdk-module.md](docs/chdk-module.md)).
> - Testers send back `A/MFILM/MFILM.LOG`, `A/MFILM/PROBE.LOG` and the `ROLL_nnn.TXT` roll logs. Both `.LOG` files give the build id (version, family, git short hash) on their first line for each session, and `MFILM.LOG` also names the camera, its firmware and the CHDK build.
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

## Target cameras (ten PowerShots, three module builds)

| Camera | Processor | `MFILM.FLT` build | RAW | Print area |
|---|---|---|---|---|
| G7 X | DIGIC 6 | `d6` | 12-bit `.CR2`, unsliced | full 3:2 frame |
| G5 X | DIGIC 6 | `d6` | 14-bit `.CR2`, unsliced | full 3:2 frame |
| G16 | DIGIC 6 | `d6` | 12-bit `.CR2`, unsliced | centred 3:2 part of the 4:3 frame |
| G7 X Mark II | DIGIC 7 | `d7` | 14-bit `.CR2`, unsliced | full 3:2 frame |
| G15, S110 | DIGIC 5 | `d45` | 12-bit `.CR2`, sliced | centred 3:2 part of the 4:3 frame |
| G1 X | DIGIC 5 | `d45` | 14-bit `.CR2`, unsliced | centred 3:2 part of the 4:3 frame |
| SX50 HS | DIGIC 5 | `d45` | 12-bit `.CR2`, unsliced | centred 3:2 part of the 4:3 frame |
| G12, S95 | DIGIC 4 | `d45` | 12-bit `.CR2`, sliced | centred 3:2 part of the 4:3 frame |

All cameras use the same Mode B memory budget. The G7 X and G5 X are the first cameras to test (details in [docs/architecture-s-prototype.md, section 5](docs/architecture-s-prototype.md)). The CHDK port for the G7 X Mark II is not yet stable. Free memory has not been measured on any camera yet; the older DIGIC 4/5 cameras may have less than Mode B needs.

Memory thresholds (one formula, shared by the docs, `src/mfilm_config.h` and `scripts/mfilm_probe.lua`):

| Mode | Free RAM inside the module | Free RAM in the probe (before the module loads; 120 KB reserved) | Largest free block | `system` heap |
|---|---:|---:|---:|---:|
| B (`720 x 480`) | >= 1,024 KB | >= 1,144 KB | >= 140 KB | >= 400 KB |
| C (`540 x 360`) | >= 768 KB | >= 888 KB | >= 110 KB | >= 400 KB |

Anything below Mode C is refused with `E-MEM`. Measured on a PC with real `.CR2` files from all ten cameras (CR2 decoder included), a develop peaks at 366,237 B (358 KB) in Mode B and 257,877 B (252 KB) in Mode C, on the 5472 px wide G7 X, G5 X and G7 X Mark II. The release `MFILM.FLT` (GCC 10.3) takes 57,180 B (DIGIC 6), 57,468 B (DIGIC 7) or 71,804 B (DIGIC 4/5) of RAM once loaded, inside the 120 KB the probe reserves for it.

The print is always 3:2. A 4:3 sensor gives its centred 3:2 part; the camera's own 1:1 / 16:9 / 4:3 aspect setting is not followed in v0.

## Repository layout

```text
.
├── chdk/
│   ├── mfilm_mod.c                   # CHDK 1.7.0 module glue: GUI mode, keys, card scans, develop task, module info
│   └── build_flt.sh                  # Builds the three MFILM.FLT builds (d45, d6, d7) against a CHDK source tree (CHDK_SRC) and checks their symbols
├── docs/
│   ├── architecture-s-prototype.md   # S development pipeline, the single RAM budget formula, target cameras, PC results on all ten
│   ├── chdk-module.md                # MFILM.FLT: build, size, symbols, card layout, screens, release zips, camera checks still open
│   ├── TESTING.md                    # Step-by-step guide for outside testers
│   └── release-notes/v0.1.0-alpha.1.md  # Notes for the v0.1.0-alpha.1 pre-release
├── scripts/
│   ├── mfilm_probe.lua               # First CHDK Lua script: model / firmware / RAM / ARAM / EXMEM probe + optional ROLL_001.TXT test
│   ├── make_release.sh               # Builds the release zips (never committed): main zip and optional film looks zip
│   └── release/
│       ├── INSTALL.txt               # Install and report guide for testers (template, filled in by make_release.sh)
│       ├── INSTALL-FILMS.txt         # How to add and remove the film looks (template for the films zip)
│       └── LUT-NOTICE.txt            # Origin, licence and SHA-256 of each film look table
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
│   ├── test_pc_integration.py        # JPEG check, real CR2 check, optional Darkrooms roll log read-back, CHDK Lua check (no math.floor)
│   └── run_pc_tests.py               # Table check, WSL GCC without -lm, ASan/UBSan, no-float + ARM checks, optional .flt build, optional real CR2
├── tools/
│   └── gen_tables.py                 # Writes src/mfilm_tables.h (stdlib only); --check is part of the tests
├── .github/
│   └── ISSUE_TEMPLATE/camera-test-report.yml  # GitHub issue form for camera test reports
├── .gitignore
└── LICENSE                           # GNU General Public License, version 2 (GPLv2)
```

## Running the PC tests

```powershell
python tests/run_pc_tests.py
```

- **Darkrooms comparison (optional):** set `MFILM_DARKROOMS_DIR` to a Darkrooms checkout (the folder with `app/` and `lab/`). The tests then read the roll logs back with Darkrooms and, with real CR2 files, compare colours with a Darkrooms develop. Without the variable these checks are skipped and the reason is printed; a variable that points to the wrong folder fails. The tests use the Python in `MFILM_DARKROOMS_PYTHON`, else the Darkrooms `app/.venv`, else the Python that runs the script (it needs Pillow).
- **Cleanup:** the script deletes `build/` and `tests/out/` when it finishes. Pass `--keep-artifacts` to keep them for inspection.
- **Real CR2 files (optional):** set `MF_CR2_DIR` to a folder holding `G7X.CR2`, `G5X.CR2`, `G7X2.CR2`, `G16.CR2`, `G15.CR2`, `S110.CR2`, `G1X.CR2`, `SX50.CR2`, `G12.CR2` and `S95.CR2` (for example the CC0 samples from raw.pixls.us) and `MF_LUT_PATH` to a `LOOKnn.LUT`. Each file is developed in Mode B and Mode C, checked with Pillow, and compared with a Darkrooms develop when `MFILM_DARKROOMS_DIR` is set and a `TABLES.txt` lies next to the LUT. Without these variables the step prints `SKIP`. Do not commit RAW files.
- **No floating point:** the tests link without `-lm`, compile `src/` with `-mgeneral-regs-only`, and, when `arm-none-eabi-gcc` is installed, build soft-float objects for the three camera families (DIGIC 4/5, 6 and 7) and fail on any soft-float or `libm` symbol.
- **CHDK module (optional):** set `CHDK_SRC` to a CHDK 1.7.0 source tree (a WSL path on Windows) to build `build/chdk/d45/MFILM.FLT`, `build/chdk/d6/MFILM.FLT` and `build/chdk/d7/MFILM.FLT` with `chdk/build_flt.sh`. The step fails on any symbol CHDK does not export to modules, any 64-bit division helper, soft-float or `libm`. Without `CHDK_SRC` it prints `SKIP`. Keep the CHDK source outside this repository; it is never committed.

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
- Loading `MFILM.FLT` on a camera: all three builds link and every import is on CHDK's export list, but none has run. The `.CR2` decoder, integer pipeline and 3D film table are checked on a PC with real CC0 `.CR2` files only. Speed on the older DIGIC 4/5 cameras is unknown.
- The `360 x 240` display on the 8-bit palette screens (DIGIC 4/5) and the RGBA screens (DIGIC 6/7) (the colour token mapping is provisional), button mapping (`ALT`, `MENU`, `SET`, dial), the develop task's priority and stack size, and frame counting: v0 adds the RAW files shot since the film was loaded each time M-Film opens ([docs/chdk-module.md, section 3.1](docs/chdk-module.md#31-frame-counting-review-note-n5)); a live counter while shooting outside `ALT` mode is not part of the module yet. See [docs/chdk-module.md](docs/chdk-module.md#not-yet-checked-on-a-camera).
- Gate C:
  - Develop five S frames in a row with no hang or memory leak.
  - Turn the camera off and on, then keep shooting.
  - Confirm the original `.CR2` files are unchanged.
  - Confirm Darkrooms shows the correct film name, frame number and image for every frame (a team check: the latest public Darkrooms, app-v0.3.0, cannot read compact camera files yet, so outside testers skip it).

## Rules for this repository

- All project content is in English.
- No push to `main`, merge, or release without approval from the project owner.

## License

This project is licensed under the GNU General Public License, version 2 (GPLv2), the same license as CHDK. The full text is in [LICENSE](LICENSE).
