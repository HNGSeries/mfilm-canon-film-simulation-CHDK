<div align="center">

<img src="docs/images/mfilm.png" width="112" alt="M-Film">

# M-Film CHDK

**Shoot your Canon PowerShot like a film camera.**

M-Film on **Canon PowerShot** cameras: pick a film stock, shoot the roll, develop the prints on the camera, and keep every `.CR2` RAW untouched.

[![Download for G7 X Mark II, G7 X, G16 and G15: 0.1.5 Full](https://img.shields.io/badge/G7%20X%20Mark%20II%20%C2%B7%20G7%20X%20%C2%B7%20G16%20%C2%B7%20G15-Download%200.1.5%20Full-eca834?style=for-the-badge&labelColor=181614)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5)
[![Download for other PowerShots: 0.1.5 Beta](https://img.shields.io/badge/Other%20PowerShots-0.1.5%20Beta-181614?style=for-the-badge&labelColor=181614)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5-beta)

[![Send a test report](https://img.shields.io/badge/send-test%20report-3b352f?logo=github&logoColor=eca834)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml)
[![CHDK 1.7.0](https://img.shields.io/badge/CHDK-1.7.0%20required-3b352f)](https://mighty-hoernsche.de/trunk/)
[![Cameras: 10](https://img.shields.io/badge/cameras-10%20PowerShots-3b352f)](#cameras)
[![Films: 79](https://img.shields.io/badge/films-79-3b352f)](https://github.com/HNGSeries/mfilm-canon-film-simulation/blob/main/FILMS.md)
[![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-3b352f)](LICENSE)

**English** · [ภาษาไทย](README.th.md) · [Which one?](#which-one-is-for-my-camera) · [Full](#g7-x-mark-ii-g7-x-g16-and-g15-015-full) · [Other PowerShots](#other-powershots-015-beta) · [Cameras](#cameras) · [The old module](#the-old-module) · [For Developers](#for-developers)

<br>

<img src="docs/images/core-g7x2.png" width="100%" alt="M-Film on the G7 X Mark II, drawn on a PC. One row for each look, with home, the films and the darkroom: Touchable, Classic, Dial, MLite">

</div>

## Which one is for my camera?

| Camera | Version | What you get |
|---|---|---|
| **G7 X Mark II**, firmware 1.01 | [**0.1.5 Full**](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5) | Turn on, press Wi-Fi, M-Film is there. 79 films, touch, four looks, prints up to 2736 x 1824. Tried on a camera (0.1.2 Full) |
| **G7 X**, **G16** and **G15** | [**0.1.5 Full**](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5) | The same M-Film, with the buttons: 79 films, two looks, three print sizes. Tried on a camera (0.1.3 and 0.1.4) |
| **G5 X, S110, G1 X, SX50 HS, G12, S95** | [**0.1.5 Beta**](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5-beta) | The same M-Film: turn on, press one button. 79 films, two looks, three print sizes. For testers: these six wait for a camera it works on |
| G7 X Mark II, firmware 1.10 or 1.20 | [0.1.2 Beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta) | [The old module](#the-old-module) in CHDK's menu, not tried on a camera with this firmware |

Each camera has a zip of its own, and it starts on that camera only. Whichever you use, copy your pictures off the card first.

---

## G7 X Mark II, G7 X, G16 and G15: 0.1.5 Full

The [M-Film core](chdk/core/README.md) turns a card into M-Film alone. It is the M-Film of [Canon's EOS cameras](https://github.com/HNGSeries/mfilm-canon-film-simulation) (0.3.0): its darkroom, prints, animations, 79 films and 25 languages.

### G7 X Mark II

- **Four looks:** *Touchable*, with large buttons for a finger; *Classic*, the pages of the EOS cameras; *Dial*, one large dial for everything; *MLite*, the lightest, one film's label at a time. Keys, rings and a finger each do everything.
- **Prints:** Small (720 x 480), Medium (1824 x 1216) or Large (2736 x 1824), with the lens' bend and dark corners put right.
- **Not there:** CHDK's menu, scripts and modules. LiveView keeps Canon's colours; the film is in the print.

**Install:** a card of 32 GB or less, made bootable once with CHDK's `PS.FI2`, the zip copied onto it, its lock switch on LOCK. Every step, all keys and gestures: [docs/G7XMARKII-TEST.md](docs/G7XMARKII-TEST.md). Nothing is written into the camera: with the card unlocked it is a plain Canon again.

### G7 X, G16 and G15

Tried by their owners: the G7 X with firmware 1.00d ([#11](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/11)), the G16 with 1.01c ([#9](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/9)) and 1.01a ([#17](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/17)), the G15 with 1.00b ([#16](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/16)). They loaded films, shot, developed in the camera up to *Large*, and found the roll as it was after turning the camera off and on.

- **The same** darkroom, prints, animations, 79 films and 25 languages as on the G7 X Mark II, and the lens put right in every print.
- **Two looks:** *Classic*, which the G7 X and G16 start with, and *MLite*, the G15's first. Change it in Settings > Look.
- **G7 X: buttons only.** M-Film can not feel its touch screen yet. [One log from such a camera](docs/POWERSHOTS.md#5-what-is-not-there) is enough to add it.

**Install:** a card of 32 GB or less, made bootable once with CHIMP on Windows (G15: with CHDK's `PS.FI2`), the zip with your camera's name copied onto it, its lock switch on LOCK. Every step and all keys: [docs/POWERSHOTS.md](docs/POWERSHOTS.md).

---

## Other PowerShots: 0.1.5 Beta

> [!WARNING]
> **For testers: G5 X, S110, G1 X, SX50 HS, G12 and S95.** On an S110 the develop of 0.1.3 Beta stopped with "Not enough memory" ([#10](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/10)); since 0.1.4 M-Film gets by with less memory, which no real S110 has confirmed yet. The others have only been tested on a computer that plays the part of the camera. Use a spare SD card and copy your pictures off it first. M-Film only reads your `.CR2` files.

<img src="docs/images/core-nine.png" width="100%" alt="M-Film on the nine other PowerShots, drawn on a PC: home, the films, the darkroom and the settings. Above in the look Classic, below in MLite">

- **The same as on the G7 X Mark II:** darkroom, prints, animations, 79 films, 25 languages, and the lens put right in every print.
- **Two looks:** *Classic*, the pages of the EOS cameras, and *MLite*, the lightest. The G5 X starts with *Classic*, the older ones with *MLite*. Change it in Settings > Look.
- **Not there yet:** the touch screen of the G5 X. [One log from such a camera](docs/POWERSHOTS.md#5-what-is-not-there) is enough to add it.

**Install:** a card of 32 GB or less (G12, S95: 2 GB or less) made bootable once with CHDK, the zip with your camera's name copied onto it, its lock switch on LOCK. Every step and all keys: [docs/POWERSHOTS.md](docs/POWERSHOTS.md). Nothing is written into the camera: with the card unlocked it is a plain Canon again.

### Help us test

If you have one of these cameras, a short test on a spare card tells us more than anything we can do on a PC. Go through [the list](docs/POWERSHOTS.md#6-test) and send `MFILM/MFILM.LOG` from the card with the [camera test report form](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml), whether it worked or not.

> [!NOTE]
> **Darkrooms (optional):** version 0.3.1 and later reads RAW files of the G7 X, G5 X and G15, checked with sample files only. A roll shot with M-Film on a PowerShot has not been tried in it yet.

---

## Cameras

Look up your **exact model and firmware**; each `DISKBOOT.BIN` is for the firmware named here. How to find yours: [docs/POWERSHOTS.md](docs/POWERSHOTS.md#1-your-camera).

| Camera | Firmware | Opens with | Looks | Largest print | Version | Tried on a camera |
|---|---|---|---|---|---|---|
| **G7 X Mark II** | 1.01a, 1.01b | Wi-Fi | Touchable, Classic, Dial, MLite | 2736 x 1824 | **Full** | ✅ **Yes** (1.01b) |
| **G7 X** | 1.00b, 1.00c, 1.00d | Wi-Fi | Classic, MLite | 2736 x 1824 | **Full** | ✅ **Yes** (1.00d, [#11](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/11)); no touch yet |
| **G5 X** | 1.00c, 1.01a - 1.01e, 1.10a | Wi-Fi | Classic, MLite | 2736 x 1824 | Beta | 🧪 Needs a tester |
| **G16** | 1.00h, 1.01a, 1.01b, 1.01c | S | Classic, MLite | 2000 x 1333 | **Full** | ✅ **Yes** (1.01c, [#9](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/9); 1.01a, [#17](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/17)) |
| **G15** | 1.00b, 1.00e | S | MLite, Classic | 2000 x 1333 | **Full** | ✅ **Yes** (1.00b, [#16](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/16)) |
| **S110** | 1.01b, 1.02b, 1.03a | RING FUNC. | MLite, Classic | 2000 x 1333 | Beta | 🧪 "Not enough memory" to develop in 0.1.3; needs less since 0.1.4, not confirmed ([#10](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/10)) |
| **G1 X** | 1.00e, 1.00f, 1.00g, 1.01a | S | MLite, Classic | 2176 x 1450 | Beta | 🧪 Needs a tester |
| **SX50 HS** | 1.00b, 1.00c | S | MLite, Classic | 2000 x 1333 | Beta | 🧪 Needs a tester |
| **G12** | 1.00c, 1.00e, 1.00f, 1.00g | S | MLite, Classic | 1824 x 1216 | Beta | 🧪 Needs a tester |
| **S95** | 1.00e, 1.00h, 1.00i, 1.00k | S | MLite, Classic | 1824 x 1216 | Beta | 🧪 Old module only: too little memory to develop ([#2](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/2)) |

<sub>Prints are always 3:2, like film; from a 4:3 sensor M-Film takes the middle of the picture. Only `.CR2` files count.</sub>

---

## The old module

Up to [0.1.2 Beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta) the nine cameras had a small module, `MFILM.FLT`, inside CHDK 1.7.0's own menu: 8 films, prints of 720 x 480. The M-Film above takes its place. The module is still the only one for a **G7 X Mark II with firmware 1.10 or 1.20**, where nobody has tried it.

No camera has finished a develop with it: with `v0.1.0-alpha.1`, testers on the S95 and the G15 loaded a film and counted frames, and the develop then stopped, on the S95 for lack of memory ([#2](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/2)), on the G15 while saving ([#5](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/5)). Its guide: [docs/TESTING.md](docs/TESTING.md). How it works: [docs/chdk-module.md](docs/chdk-module.md).

---

## For Developers

| Topic | Document |
|---|---|
| The old module: build, card layout, screens, zips | [docs/chdk-module.md](docs/chdk-module.md) |
| The old module: size S pipeline, RAM formula, PC results on all ten models | [docs/architecture-s-prototype.md](docs/architecture-s-prototype.md) |
| The old module: step-by-step tester guide | [docs/TESTING.md](docs/TESTING.md) |
| The M-Film core: what is in it, how it is built | [chdk/core/README.md](chdk/core/README.md) |
| G7 X Mark II: install the M-Film core and test it | [docs/G7XMARKII-TEST.md](docs/G7XMARKII-TEST.md) |
| The same core on the other nine: install and test | [docs/POWERSHOTS.md](docs/POWERSHOTS.md) |
| Release notes | [0.1.5 Full](docs/release-notes/v0.1.5.md), [0.1.5 Beta](docs/release-notes/v0.1.5-beta.md), [0.1.4 Full](docs/release-notes/v0.1.4.md), [0.1.4 Beta](docs/release-notes/v0.1.4-beta.md), [0.1.3 Beta](docs/release-notes/v0.1.3-beta.md), [0.1.2 Full](docs/release-notes/v0.1.2.md), [0.1.2 Beta](docs/release-notes/v0.1.2-beta.md), [0.1.0-alpha.1](docs/release-notes/v0.1.0-alpha.1.md) |
| Making a release | [.github/workflows/release.yml](.github/workflows/release.yml) |
| Install instructions in the zips | [The core](scripts/release/INSTALL-CORE.txt), [the module](scripts/release/INSTALL.txt) |

<details>
<summary><strong>The old module: memory thresholds & PC measurements</strong></summary>
<br>

All cameras use the same Mode B memory budget. The G7 X and G5 X are the first cameras to test (details in [docs/architecture-s-prototype.md, section 5](docs/architecture-s-prototype.md#5-feasibility-comparison-powershot-g7-x-vs-powershot-g5-x)). Measured on cameras: 2,492 KB of Canon's heap free on the G15, 378 KB on the S95, which therefore borrows a block for each develop ([section 4.4](docs/architecture-s-prototype.md)).

Memory thresholds (one formula, shared by the docs, `src/mfilm_config.h` and `scripts/mfilm_probe.lua`):

| Mode | Free RAM inside the module | Free RAM in the probe (before the module loads; 120 KB reserved) | Largest free block | `system` heap |
|---|---:|---:|---:|---:|
| B (`720 x 480`) | >= 1,024 KB | >= 1,144 KB | >= 140 KB | >= 400 KB |
| C (`540 x 360`) | >= 768 KB | >= 888 KB | >= 110 KB | >= 400 KB |

Anything below Mode C borrows memory from Canon for one develop, or is refused with `E-MEM`. Measured on a PC with real `.CR2` files from all ten cameras (CR2 decoder included), a develop peaks at 366,237 B (358 KB) in Mode B and 257,877 B (252 KB) in Mode C, on the 5472 px wide G7 X, G5 X and G7 X Mark II. The release `MFILM.FLT` (GCC 10.3) takes 57,180 B (DIGIC 6), 57,468 B (DIGIC 7) or 71,804 B (DIGIC 4/5) of RAM once loaded, inside the 120 KB the probe reserves for it.

</details>

<details>
<summary><strong>Repository layout</strong></summary>
<br>

```text
.
├── chdk/
│   ├── mfilm_mod.c                   # CHDK 1.7.0 module glue: GUI mode, keys, card scans, develop task, module info
│   ├── core/                         # The M-Film core: the film OS of M-Film for Canon on ten PowerShots, how it works
│   ├── build_core.sh                 # Builds the core: DISKBOOT.BIN, card folder and zip of each camera
│   └── build_flt.sh                  # Builds the three MFILM.FLT builds (d45, d6, d7) against a CHDK source tree (CHDK_SRC) and checks its symbols
├── docs/
│   ├── architecture-s-prototype.md   # S development pipeline, the single RAM budget formula, target cameras, PC results on all ten
│   ├── G7XMARKII-TEST.md             # G7 X Mark II: install the core, camera test
│   ├── POWERSHOTS.md                 # The nine others: the same
│   ├── chdk-module.md                # MFILM.FLT: build, size, symbols, card layout, screens, release zips, camera checks still open
│   ├── TESTING.md                    # The old module: step-by-step guide for outside testers
│   ├── images/                       # README logo, pictures of the core and of the old module
│   └── release-notes/                # What each release's page says: v<version>.md
├── scripts/
│   ├── mfilm_probe.lua               # First CHDK Lua script (shipped as MFILMPRB.LUA): model / firmware / RAM / ARAM / EXMEM probe + optional ROLL_001.TXT test
│   ├── make_release.sh               # Builds the release zips (never committed): main zip and optional film looks zip
│   └── release/
│       ├── INSTALL-CORE.txt          # Install guide in the core's zips (template) ...
│       ├── install_text.py           # ... and what is different on each camera; build_core.sh calls it
│       ├── INSTALL.txt               # Install and report guide for testers (template, filled in by make_release.sh)
│       ├── INSTALL-FILMS.txt         # How to add and remove the film looks (template for the films zip)
│       └── LUT-NOTICE.txt            # Origin, licence and SHA-256 of each film look table
├── src/
│   ├── mfilm_config.h                # Hardware constants, RAM budgets (Mode B/C), CFA, 7 color tokens, E-* error codes
│   ├── mfilm_menu.h / .c             # v0 screens S0-S11 drawn to the ux-spec wireframes (45 x 15 grid + colour tokens), film catalog, 0.5 s progress throttle
│   ├── mfilm_fmt.h / .c              # Bounded formatter (CHDK gives modules sprintf only, no snprintf)
│   ├── mfilm_div.h                   # 64-bit / 32-bit division without libgcc (CHDK exports no __aeabi_ldivmod)
│   ├── mfilm_cr2.h / .c              # Canon CR2 header probe + streaming lossless JPEG decoder (C99, no LibRaw/libjpeg)
│   ├── mfilm_dev_s.h / .c            # Size S develop: integer pipeline, film table, integer-DCT JPEG, 8.3 save (.TMP/.OLD, or once from RAM)
│   ├── mfilm_io.h                    # Writing a file on the camera and on a PC
│   ├── mfilm_mem.h / .c              # Tracked allocator (RAM budget, zero-leak proof)
│   ├── mfilm_raw.h                   # Bayer row source interface (CR2 reader or test source)
│   ├── mfilm_tables.h                # Generated integer tables (Cineon place, log2/exp2, neutral print, camera colour)
│   └── mfilm_roll.h / .c             # ROLL_nnn.TXT writer (stat() check; O_EXCL where available) and reader
├── tests/
│   ├── test_mfilm_core.c             # C tests: screens vs wireframes, RAM, leaks, CR2 decoder (predictors 1..7), CFA colour, LUT, .OLD recovery, O_EXCL
│   ├── core_sim.c, core_sim_ck.c, build_core_sim.sh, run_core_sim.sh  # The whole core against a pretend camera, each of the ten
│   ├── core_prints.py                # The core's prints against the EOS darkroom's, and against a chart taken through each lens
│   ├── mf_dev_cli.c                  # PC command line: develop a real CR2 with a LOOKnn.LUT in Mode B or C and print the numbers
│   ├── test_pc_integration.py        # JPEG check, real CR2 check, optional Darkrooms roll log read-back, CHDK Lua check (no math.floor)
│   └── run_pc_tests.py               # Table check, WSL GCC without -lm, ASan/UBSan, no-float + ARM checks, optional .flt build, optional real CR2
├── licenses/                         # The notice that goes with the core
├── tools/
│   ├── gen_lens.py                   # Writes chdk/core/fos_lenses.h from Lensfun's compact-canon.xml
│   └── gen_tables.py                 # Writes src/mfilm_tables.h (stdlib only); --check is part of the tests
├── .github/
│   ├── ISSUE_TEMPLATE/camera-test-report.yml  # GitHub issue form for camera test reports
│   └── workflows/release.yml         # Tests and builds everything on GitHub; run by hand it publishes a release
├── .gitignore
├── LICENSE                           # GNU General Public License, version 2 (GPLv2)
├── README.md
└── README.th.md
```

</details>

<details>
<summary><strong>Running the PC tests & building MFILM.FLT</strong></summary>
<br>

```powershell
python tests/run_pc_tests.py
```

- **Darkrooms comparison (optional):** set `MFILM_DARKROOMS_DIR` to a Darkrooms checkout (the folder with `app/` and `lab/`). The tests then read the roll logs back with Darkrooms and, with real CR2 files, compare colours with a Darkrooms develop. Without the variable these checks are skipped and the reason is printed; a variable that points to the wrong folder fails. The tests use the Python in `MFILM_DARKROOMS_PYTHON`, else the Darkrooms `app/.venv`, else the Python that runs the script (it needs Pillow).
- **Cleanup:** the script deletes `build/` and `tests/out/` when it finishes. Pass `--keep-artifacts` to keep them for inspection.
- **Real CR2 files (optional):** set `MF_CR2_DIR` to a folder holding `G7X.CR2`, `G5X.CR2`, `G7X2.CR2`, `G16.CR2`, `G15.CR2`, `S110.CR2`, `G1X.CR2`, `SX50.CR2`, `G12.CR2` and `S95.CR2` (for example the CC0 samples from raw.pixls.us) and `MF_LUT_PATH` to a `LOOKnn.LUT`. Each file is developed in Mode B and Mode C, checked with Pillow, and compared with a Darkrooms develop when `MFILM_DARKROOMS_DIR` is set and a `TABLES.txt` lies next to the LUT. Without these variables the step prints `SKIP`. Do not commit RAW files.
- **No floating point:** the tests link without `-lm`, compile `src/` with `-mgeneral-regs-only`, and, when `arm-none-eabi-gcc` is installed, build soft-float objects for the three camera families (DIGIC 4/5, 6 and 7) and fail on any soft-float or `libm` symbol.
- **CHDK module (optional):** set `CHDK_SRC` to a CHDK 1.7.0 source tree (a WSL path on Windows) to build `build/chdk/d45/MFILM.FLT`, `build/chdk/d6/MFILM.FLT` and `build/chdk/d7/MFILM.FLT` with `chdk/build_flt.sh`. The step fails on any symbol CHDK does not export to modules, any 64-bit division helper, soft-float or `libm`. With `MFILM_EOS` set to a clone of `mfilm-canon-film-simulation`, `chdk/build_core.sh` then builds the G7 X Mark II core and `tests/core_sim.c` runs it against a pretend camera. Without `CHDK_SRC` it prints `SKIP`. Keep the CHDK source outside this repository; it is never committed.

These tests run only on a PC.

</details>

<details>
<summary><strong>The old module: warning for testers running <code>MFILMPRB.LUA</code> (<code>scripts/mfilm_probe.lua</code>)</strong></summary>
<br>

- **Default (`t=0`):** the script only measures and logs to `A/MFILM/PROBE.LOG`. It does not write a roll file.
- **`t=1`:** the script creates a **dummy** `ROLL_001.TXT` with one test frame in the current image folder reported by `get_image_dir()` (it falls back to `A/DCIM/100CANON` if that call is unavailable).
  - If a `ROLL_001.TXT` already exists there, the script skips this step and does not overwrite it.
  - **Delete the dummy `ROLL_001.TXT` from the card after testing**, so it does not get mixed up with a real roll.
- Run the probe once in Playback mode and once in Record mode.

</details>

<details>
<summary><strong>Not yet tested on real camera hardware (Gate C checklist)</strong></summary>
<br>

For the old module (the M-Film core: [docs/G7XMARKII-TEST.md](docs/G7XMARKII-TEST.md) and [docs/POWERSHOTS.md](docs/POWERSHOTS.md)). Testers have loaded it, run the probe and counted frames on the S95 and the G15; the rest has not been tested on real hardware. See the full list in [docs/architecture-s-prototype.md, section 7](docs/architecture-s-prototype.md#7-not-yet-tested-on-a-real-camera).

- Running `MFILMPRB.LUA` (`scripts/mfilm_probe.lua`) on the other cameras to measure real free memory (`system`, `ARAM`, `EXMEM`) in Playback and Record mode.
- File behavior on DryOS: `O_EXCL` / `O_APPEND` and renaming `.TMP` / `.OLD` 8.3 files on a real SD card.
- Loading `MFILM.FLT` on a DIGIC 6 camera: that build links and every import is on CHDK's export list, but it has not run. The `.CR2` decoder, integer pipeline and 3D film table are checked on a PC with real CC0 `.CR2` files only. Speed on the older DIGIC 4/5 cameras is unknown.
- The `360 x 240` display on the 8-bit palette screens (DIGIC 4/5) and the RGBA screens (DIGIC 6/7) (the colour token mapping is provisional), button mapping (`ALT`, `MENU`, `SET`, dial), the develop task's priority and stack size, and frame counting ([docs/chdk-module.md, section 6](docs/chdk-module.md#6-not-yet-checked-on-a-camera)).
- Gate C:
  - Develop five S frames in a row with no hang or memory leak.
  - Turn the camera off and on, then keep shooting.
  - Confirm the original `.CR2` files are unchanged.
  - Confirm Darkrooms shows the correct film name, frame number and image for every frame.

</details>

---

## Part of the M-Film Project

- **[M-Film (Canon EOS / Magic Lantern)](https://github.com/HNGSeries/mfilm-canon-film-simulation)** — separate repository for Canon EOS cameras running Magic Lantern.
- **[Darkrooms](https://github.com/HNGSeries/Darkrooms-app)** — desktop lab for full-resolution developing (0.3.1 and later reads RAW files of the G7 X, G5 X and G15).

## Contributing & License

- Use English for code, on-camera menus, technical docs, issues, and PRs (`README.th.md` is provided alongside `README.md` for Thai readers).
- Pushing to `main`, merging, and releasing require approval from the project owner.
- Licensed under the **GNU General Public License, version 2 (GPLv2)**, the same license as CHDK. See [LICENSE](LICENSE).
- Film look tables `LOOK00.LUT`, `LOOK02.LUT`, and `LOOK03.LUT` are derived from [spektrafilm](https://github.com/andreavolpato/spektrafilm) under **CC BY-SA 4.0** (see [scripts/release/LUT-NOTICE.txt](scripts/release/LUT-NOTICE.txt)).
