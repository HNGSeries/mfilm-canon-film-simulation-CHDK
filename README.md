<div align="center">

<img src="docs/images/mfilm.png" width="112" alt="M-Film">

# M-Film CHDK

**Shoot your Canon PowerShot like a film camera.**

M-Film on **Canon PowerShot** cameras: pick a film stock, shoot the roll, develop the prints on the camera, and keep every `.CR2` RAW untouched.

[![Download for G7 X Mark II: 0.1.2 Full](https://img.shields.io/badge/G7%20X%20Mark%20II-Download%200.1.2%20Full-eca834?style=for-the-badge&labelColor=181614)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2)
[![Download for other PowerShots: 0.1.2 Beta](https://img.shields.io/badge/Other%20PowerShots-0.1.2%20Beta-181614?style=for-the-badge&labelColor=181614)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta)

[![Send a test report](https://img.shields.io/badge/send-test%20report-3b352f?logo=github&logoColor=eca834)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml)
[![CHDK 1.7.0](https://img.shields.io/badge/CHDK-1.7.0%20required-3b352f)](https://mighty-hoernsche.de/trunk/)
[![Cameras: 10](https://img.shields.io/badge/cameras-10%20PowerShots-3b352f)](#cameras)
[![Films: 79 / 8](https://img.shields.io/badge/films-79%20%C2%B7%20Beta%208-3b352f)](#8-film-stocks)
[![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-3b352f)](LICENSE)

**English** · [ภาษาไทย](README.th.md) · [Which one?](#which-one-is-for-my-camera) · [G7 X Mark II](#g7-x-mark-ii-012-full) · [Other PowerShots](#other-powershots-012-beta) · [Cameras](#cameras) · [Beta limits](#limits-of-the-beta) · [For Developers](#for-developers)

<br>

<img src="docs/images/core-g7x2.png" width="100%" alt="M-Film on the G7 X Mark II, drawn on a PC. One row for each look, with home, the films and the darkroom: Touchable, Classic, Dial, MLite">

</div>

## Which one is for my camera?

| Camera | Version | What you get |
|---|---|---|
| **G7 X Mark II**, firmware 1.01 | [**0.1.2 Full**](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2) | Turn on, press Wi-Fi, M-Film is there. 79 films, touch, four looks, prints up to 2736 x 1824. Tried on a camera |
| **G7 X, G5 X, G16, G15, S110, G1 X, SX50 HS, G12, S95** | [**0.1.2 Beta**](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta) | A small module in CHDK's menu. 8 films, prints of 720 x 480. For testers: no camera has finished a develop with it yet |
| G7 X Mark II, firmware 1.10 or 1.20 | [0.1.2 Beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta) | The same module, not tried on a camera with this firmware |

The two are not interchangeable. Whichever you use, copy your pictures off the card first.

---

## G7 X Mark II: 0.1.2 Full

The [M-Film core](chdk/core/README.md) turns a card into M-Film alone. It is the M-Film of [Canon's EOS cameras](https://github.com/HNGSeries/mfilm-canon-film-simulation) (0.3.0): its darkroom, prints, animations, 79 films and 25 languages.

- **Four looks:** *Touchable*, with large buttons for a finger; *Classic*, the pages of the EOS cameras; *Dial*, one large dial for everything; *MLite*, the lightest, one film's label at a time. Keys, rings and a finger each do everything.
- **Prints:** Small (720 x 480), Medium (1824 x 1216) or Large (2736 x 1824), with the lens' bend and dark corners put right.
- **Not there:** CHDK's menu, scripts and modules. LiveView keeps Canon's colours; the film is in the print.

**Install:** a card of 32 GB or less, made bootable once with CHDK's `PS.FI2`, the zip copied onto it, its lock switch on LOCK. Every step, all keys and gestures: [docs/G7XMARKII-TEST.md](docs/G7XMARKII-TEST.md). Nothing is written into the camera: with the card unlocked it is a plain Canon again.

---

## Other PowerShots: 0.1.2 Beta

> [!WARNING]
> **For testers. No camera has finished a develop with the module yet.** With `v0.1.0-alpha.1`, testers on the S95 and the G15 opened M-Film, loaded a film and counted frames; the develop then stopped, on the S95 for lack of memory ([#2](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/2)), on the G15 while saving ([#5](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/5)). `0.1.2 Beta` has a fix for each, checked on a PC only.
> - **Use a spare SD card** and back up your photos first. M-Film opens `.CR2` files read-only and writes only its own files.
> - **Set Canon File Numbering to `Continuous`** so frame numbers do not collide across folders.
> - **Requires CHDK 1.7.0** ("full" trunk build). Checked against build **6358**; newer 1.7.0 builds should load the module (unverified). **CHDK 1.6.x will refuse the module.**

<p align="center">
  <img src="docs/images/menu-preview.gif" width="720" alt="M-Film CHDK menu simulation: loading a film roll and developing a Size S JPEG on camera">
</p>

### How it works

```mermaid
flowchart LR
    A["1. Load film<br/>(CHDK ALT menu)"] --> B["2. Shoot RAW<br/>(Canon .CR2)"]
    B --> C["3. Open M-Film<br/>(sync roll & develop S)"]
    C --> D["4. Darkrooms on PC<br/>(optional)"]
```

- **Stability first:** zero animations, instant screen switches, and numeric progress (`Step x of 4` and `%`) only during develop and save. All buttons lock while writing to the card.
- **Non-destructive:** your `.CR2` files are opened read-only. Developed JPEGs are saved to `MFILM/PRINTS/Rnnn/`, written once from memory; a camera with too little memory for that writes a temporary file (`MF_0101S.TMP`) and renames it.
- **Standard roll log:** writes `ROLL_nnn.TXT` next to your photos in `DCIM` without ever overwriting an existing roll (`stat()` check; `O_EXCL` where available).
- **Optional film pack:** without the separate films zip, all eight film choices still work and produce neutral prints.

<p align="center">
  <img src="docs/images/ui-preview-strip.svg" width="100%" alt="M-Film CHDK on-camera UI preview: Home, Load Film, and Developing screens">
</p>

### Help us test

If you have one of these cameras, a short spare-card test tells us more than anything we can do on a PC.

| Step | Action | What you need |
|---|---|---|
| **1. Download** | Get [0.1.2 Beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta) | `mfilm-chdk-0.1.2-beta.zip` + optional `-films.zip` (SHA-256 checksums included) |
| **2. Install CHDK 1.7.0** | Install the **full** trunk package for your exact model & firmware | [CHDK 1.7.0 Trunk](https://mighty-hoernsche.de/trunk/) (1.6.x will not load `MFILM.FLT`) |
| **3. Follow the guide** | Run `MFILMPRB.LUA` (`t=0`) in Playback and Record mode first, then load `MFILM.FLT` for your DIGIC family | [docs/TESTING.md](docs/TESTING.md) |
| **4. Report back** | If a step fails, stop there and report the CHDK build number + logs | [Camera Test Report Form](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml) with `MFILM/MFILM.LOG`, `MFILM/PROBE.LOG`, and `ROLL_nnn.TXT` |

> [!NOTE]
> **Darkrooms (optional):** version 0.3.1 and later reads RAW files of the G7 X, G5 X and G15, checked with sample files only. A roll shot with M-Film on a PowerShot has not been tried in it yet.

---

## Cameras

Ten Canon PowerShot models: the G7 X Mark II with its own version, the others with one of the `MFILM.FLT` builds of the Beta. Check your **exact model and firmware** against the [firmware and download-folder table](docs/TESTING.md#2-check-your-camera-model-and-firmware) before choosing a build.

| Camera | Processor | Build | Status & Risk | RAW & Print Area |
|---|---|---|---|---|
| **G7 X**, **G5 X** | DIGIC 6 | `d6` | 🧪 Needs tester · **Lower risk (start here)** | 12/14-bit `.CR2`, unsliced · full 3:2 |
| **G16** | DIGIC 6 | `d6` | 🧪 Needs tester · **Lower risk (start here)** | 12-bit `.CR2`, unsliced · centred 3:2 of 4:3 |
| **G15**, **S110** | DIGIC 5 | `d45` | 🧪 G15: loads a film and counts frames; saving a print failed, fixed in 0.1.2 Beta, not confirmed ([#5](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/5)). S110 needs a tester · **Medium** | 12-bit `.CR2`, sliced · centred 3:2 of 4:3 |
| **G1 X**, **SX50 HS** | DIGIC 5 | `d45` | 🧪 Needs tester · **Medium** (may run short of RAM) | 14/12-bit `.CR2`, unsliced · centred 3:2 of 4:3 |
| **G12**, **S95** | DIGIC 4 | `d45` | 🧪 S95: loads a film and counts frames; too little memory to develop, fixed in 0.1.2 Beta, not confirmed ([#2](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/2)). G12 needs a tester · **Higher risk** (tight RAM, slowest) | 12-bit `.CR2`, sliced · centred 3:2 of 4:3 |
| **G7 X Mark II** | DIGIC 7 | [0.1.2 Full](#g7-x-mark-ii-012-full); firmware 1.10b / 1.20a: `d7` | ✅ **Full, firmware 1.01**: rolls shot and developed on a camera (1.01b). Do not use the module of `v0.1.0-alpha.1` on this camera: it crashes while saving | 14-bit `.CR2`, unsliced · full 3:2 |

<sub>Prints are always 3:2; on 4:3 sensors M-Film crops the centred 3:2 area and ignores camera aspect settings (1:1 / 16:9 / 4:3).</sub>

---

## 8 Film Stocks

0.1.2 Full has [79 films](https://github.com/HNGSeries/mfilm-canon-film-simulation/blob/main/FILMS.md). The Beta has these 8, whose looks are in the optional `mfilm-chdk-0.1.2-beta-films.zip` (unchanged copies of the look tables from M-Film EOS `v0.2.5`; see [scripts/release/LUT-NOTICE.txt](scripts/release/LUT-NOTICE.txt) and [scripts/release/INSTALL-FILMS.txt](scripts/release/INSTALL-FILMS.txt)):

| Film | Process | Look File | Source & Licence |
|---|---|---|---|
| **Portra 400** | C-41 | `LOOK00.LUT` | [spektrafilm](https://github.com/andreavolpato/spektrafilm) (CC BY-SA 4.0) |
| **CineStill 800T** | C-41 | `LOOK01.LUT` | M-Film model (GPL-2.0) |
| **Ektar 100** | C-41 | `LOOK02.LUT` | [spektrafilm](https://github.com/andreavolpato/spektrafilm) (CC BY-SA 4.0) |
| **Gold 200** | C-41 | `LOOK03.LUT` | [spektrafilm](https://github.com/andreavolpato/spektrafilm) (CC BY-SA 4.0) |
| **Superia 400** | C-41 | `LOOK04.LUT` | M-Film model (GPL-2.0) |
| **Velvia 50** | E-6 | `LOOK05.LUT` | M-Film model (GPL-2.0) |
| **HP5 Plus** | B&W | `LOOK06.LUT` | M-Film model (GPL-2.0) |
| **Tri-X 400** | B&W | `LOOK07.LUT` | M-Film model (GPL-2.0) |

---

## Limits of the Beta

- **On-camera develop is Size S only:** Mode B outputs `720 × 480`; Mode C falls back to `540 × 360` when memory is tight. Sizes **M** and **L** appear as `IN DEV` and cannot be selected.
- **Frame counting:** because a CHDK module runs only inside `ALT` mode, it adds new `.CR2` files shot since the film was loaded each time M-Film opens ([docs/chdk-module.md, section 3.1](docs/chdk-module.md#31-frame-counting-review-note-n5)). A live counter while shooting outside `ALT` mode is not part of the module yet.
- **No on-camera JPEG preview:** screen S10 shows the saved file name and size (`Open the JPEG on a computer to see it.`) to stay within RAM limits.

---

## For Developers

| Topic | Document |
|---|---|
| Module build, card layout, screens, release zips | [docs/chdk-module.md](docs/chdk-module.md) |
| Size S pipeline, RAM formula, PC results on all ten models | [docs/architecture-s-prototype.md](docs/architecture-s-prototype.md) |
| Step-by-step tester guide and firmware table | [docs/TESTING.md](docs/TESTING.md) |
| G7 X Mark II: install the M-Film core and test it | [docs/G7XMARKII-TEST.md](docs/G7XMARKII-TEST.md) |
| The same core on the nine others, not released yet | [docs/POWERSHOTS.md](docs/POWERSHOTS.md) |
| Release notes | [0.1.2 Full](docs/release-notes/v0.1.2.md), [0.1.2 Beta](docs/release-notes/v0.1.2-beta.md), [0.1.0-alpha.1](docs/release-notes/v0.1.0-alpha.1.md) |
| Making a release | [.github/workflows/release.yml](.github/workflows/release.yml) |
| Install instructions in the zips | [The core](scripts/release/INSTALL-CORE.txt), [the module](scripts/release/INSTALL.txt) |

<details>
<summary><strong>Memory thresholds & PC measurements</strong></summary>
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
│   ├── TESTING.md                    # Step-by-step guide for outside testers
│   ├── images/                       # README logo, menu simulation GIFs (EN/TH), and static UI preview strips (EN/TH)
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
│   └── workflows/release.yml         # Tests and builds everything on GitHub; run by hand it publishes the two releases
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
<summary><strong>Warning for testers running <code>MFILMPRB.LUA</code> (<code>scripts/mfilm_probe.lua</code>)</strong></summary>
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

For the Beta's module (0.1.2 Full: [docs/G7XMARKII-TEST.md](docs/G7XMARKII-TEST.md)). Testers have loaded it, run the probe and counted frames on the S95 and the G15; the rest has not been tested on real hardware. See the full list in [docs/architecture-s-prototype.md, section 7](docs/architecture-s-prototype.md#7-not-yet-tested-on-a-real-camera).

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
