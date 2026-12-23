<div align="center">

<img src="docs/images/mfilm.png" width="112" alt="M-Film">

# M-Film CHDK

**Shoot your Canon PowerShot like a film camera.**

Camera-side software for **Canon PowerShot cameras running CHDK 1.7.0**, part of the M-Film project.<br>
Pick a film stock, log your roll as you shoot `.CR2` RAW, develop small JPEG prints on the camera, and keep every RAW untouched for **Darkrooms**.

[![Download v0.1.0-alpha.1](https://img.shields.io/badge/Download-v0.1.0--alpha.1-eca834?style=for-the-badge&labelColor=181614)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.0-alpha.1)
[![Send Test Report](https://img.shields.io/badge/Send-Test%20Report-181614?style=for-the-badge&logo=github&logoColor=eca834)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml)

[![Status: Alpha (PC-tested only)](https://img.shields.io/badge/status-alpha%20%C2%B7%20PC--tested%20only-c03030)](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.0-alpha.1)
[![CHDK 1.7.0](https://img.shields.io/badge/CHDK-1.7.0%20required-3b352f)](https://mighty-hoernsche.de/trunk/)
[![Cameras: 10](https://img.shields.io/badge/cameras-10%20PowerShots-3b352f)](#cameras)
[![Films: 8](https://img.shields.io/badge/films-8-3b352f)](#8-film-stocks)
[![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-3b352f)](LICENSE)

**English** · [ภาษาไทย](README.th.md) · [Help us test](#help-us-test) · [How it works](#how-it-works) · [Cameras](#cameras) · [8 Films](#8-film-stocks) · [v0 Scope](#v0-scope--limits) · [For Developers](#for-developers)

<br>

<img src="docs/images/menu-preview.gif" width="720" alt="M-Film CHDK menu simulation: loading a film roll and developing a Size S JPEG on camera">

</div>

> [!WARNING]
> **Pre-release test build — no PowerShot has finished a develop with it yet.**
> Everything in `v0.1.0-alpha.1` was built and checked on a PC only (using real `.CR2` files from all ten target PowerShot models).
> - **Use a spare SD card** and back up your photos first. M-Film opens `.CR2` files read-only and writes only its own files, but real-camera file behavior is still unchecked.
> - **Set Canon File Numbering to `Continuous`** so frame numbers do not collide across folders.
> - **Requires CHDK 1.7.0** ("full" trunk build). Checked against build **6358**; newer 1.7.0 builds should load the module (unverified). **CHDK 1.6.x will refuse the module.**

---

## How it works

```mermaid
flowchart LR
    A["1. Load film<br/>(CHDK ALT menu)"] --> B["2. Shoot RAW<br/>(Canon .CR2)"]
    B --> C["3. Open M-Film<br/>(sync roll & develop S)"]
    C --> D["4. Darkrooms on PC<br/>(coming after app-v0.3.0)"]
```

- **Stability first:** zero animations, instant screen switches, and numeric progress (`Step x of 4` and `%`) only during develop and save. All buttons lock while writing to the card.
- **Non-destructive:** your `.CR2` files are opened read-only. Developed JPEGs are saved to `MFILM/PRINTS/Rnnn/` via a temporary 8.3 file (`MF_0101S.TMP`) and atomically swapped through `.OLD`.
- **Standard roll log:** writes `ROLL_nnn.TXT` next to your photos in `DCIM` without ever overwriting an existing roll (`stat()` check; `O_EXCL` where available).
- **Optional film pack:** without the separate films zip, all eight film choices still work and produce neutral prints.

<p align="center">
  <img src="docs/images/ui-preview-strip.svg" width="100%" alt="M-Film CHDK on-camera UI preview: Home, Load Film, and Developing screens">
</p>

---

## Help us test

We do not own a PowerShot test camera yet. If you have one of the ten models below, a short spare-card test helps move it from **PC-only** to **verified on hardware**.

| Step | Action | What you need |
|---|---|---|
| **1. Download** | Get [v0.1.0-alpha.1](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.0-alpha.1) | `mfilm-chdk-0.1.0-alpha.1.zip` + optional `-films.zip` (SHA-256 checksums included) |
| **2. Install CHDK 1.7.0** | Install the **full** trunk package for your exact model & firmware | [CHDK 1.7.0 Trunk](https://mighty-hoernsche.de/trunk/) (1.6.x will not load `MFILM.FLT`) |
| **3. Follow the guide** | Run `MFILMPRB.LUA` (`t=0`) in Playback and Record mode first, then load `MFILM.FLT` for your DIGIC family | [docs/TESTING.md](docs/TESTING.md) |
| **4. Report back** | If a step fails, stop there and report the CHDK build number + logs | [Camera Test Report Form](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml) with `MFILM/MFILM.LOG`, `MFILM/PROBE.LOG`, and `ROLL_nnn.TXT` |

> [!NOTE]
> **About Darkrooms import:** the latest public Darkrooms desktop release (`app-v0.3.0`) cannot read compact-camera rolls yet, so outside testers can inspect `ROLL_nnn.TXT` in a text editor and skip Darkrooms import for now.

---

## Cameras

Ten Canon PowerShot models across three `MFILM.FLT` processor builds. Check your **exact model and firmware** against the [firmware and download-folder table](docs/TESTING.md#2-check-your-camera-model-and-firmware) before choosing a build.

| Camera | Processor | Build | Status & Risk | RAW & Print Area |
|---|---|---|---|---|
| **G7 X**, **G5 X** | DIGIC 6 | `d6` | 🧪 Needs tester · **Lower risk (start here)** | 12/14-bit `.CR2`, unsliced · full 3:2 |
| **G16** | DIGIC 6 | `d6` | 🧪 Needs tester · **Lower risk (start here)** | 12-bit `.CR2`, unsliced · centred 3:2 of 4:3 |
| **G15**, **S110** | DIGIC 5 | `d45` | 🧪 Needs tester · **Medium** (may run short of RAM) | 12-bit `.CR2`, sliced · centred 3:2 of 4:3 |
| **G1 X**, **SX50 HS** | DIGIC 5 | `d45` | 🧪 Needs tester · **Medium** (may run short of RAM) | 14/12-bit `.CR2`, unsliced · centred 3:2 of 4:3 |
| **G12**, **S95** | DIGIC 4 | `d45` | 🧪 Needs tester · **Higher risk** (tight RAM, slowest) | 12-bit `.CR2`, sliced · centred 3:2 of 4:3 |
| **G7 X Mark II** | DIGIC 7 | [core](#g7-x-mark-ii-m-film-without-chdks-menus) (or `d7`) | 🧪 **First camera runs, 2026-12-23**: loading a film, counting frames and developing worked, saving crashed (Canon's rename). Fixed by the core, which has not run on the camera yet. Do not use the `d7` module of `v0.1.0-alpha.1` on it | 14-bit `.CR2`, unsliced · full 3:2 |

<sub>Prints are always 3:2 in v0; on 4:3 sensors M-Film crops the centred 3:2 area and ignores camera aspect settings (1:1 / 16:9 / 4:3).</sub>

### G7 X Mark II: M-Film without CHDK's menus

<p align="center">
  <img src="docs/images/core-g7x2.png" width="100%" alt="The M-Film core on the G7 X Mark II: Home, New film, contact sheet, developing and a print">
</p>

The [M-Film core](chdk/core/README.md) turns a card into M-Film alone: turn the camera on, press **Wi-Fi**, and it is there. No CHDK menu, scripts or modules, JetBrains Mono with Nerd Font icons, thumbnails of your RAW files, and the print on the screen. Built from source with `chdk/build_core.sh` for firmware 1.01a / 1.01b; not in a release yet. Install and test steps: [docs/G7XMARKII-TEST.md](docs/G7XMARKII-TEST.md).

---

## 8 Film Stocks

Included in the optional `mfilm-chdk-0.1.0-alpha.1-films.zip` (unchanged copies of the look tables from M-Film EOS `v0.2.5`; see [scripts/release/LUT-NOTICE.txt](scripts/release/LUT-NOTICE.txt) and [scripts/release/INSTALL-FILMS.txt](scripts/release/INSTALL-FILMS.txt)):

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

## v0 Scope & Limits

- **On-camera develop is Size S only:** Mode B outputs `720 × 480`; Mode C falls back to `540 × 360` when memory is tight. Sizes **M** and **L** appear as `IN DEV` and cannot be selected.
- **Frame counting:** because a CHDK module runs only inside `ALT` mode, v0 adds new `.CR2` files shot since the film was loaded each time M-Film opens ([docs/chdk-module.md, section 3.1](docs/chdk-module.md#31-frame-counting-review-note-n5)). A live counter while shooting outside `ALT` mode is not part of the module yet.
- **No on-camera JPEG preview:** screen S10 shows the saved file name and size (`Open the JPEG on a computer to see it.`) to stay within RAM limits.

---

## For Developers

| Topic | Document |
|---|---|
| Module build, card layout, screens, release zips | [docs/chdk-module.md](docs/chdk-module.md) |
| Size S pipeline, RAM formula, PC results on all ten models | [docs/architecture-s-prototype.md](docs/architecture-s-prototype.md) |
| Step-by-step tester guide and firmware table | [docs/TESTING.md](docs/TESTING.md) |
| G7 X Mark II: install the M-Film core and test it | [docs/G7XMARKII-TEST.md](docs/G7XMARKII-TEST.md) |
| Pre-release changes and known limits | [docs/release-notes/v0.1.0-alpha.1.md](docs/release-notes/v0.1.0-alpha.1.md) |
| Release install instructions | [scripts/release/INSTALL.txt](scripts/release/INSTALL.txt) |

<details>
<summary><strong>Memory thresholds & PC measurements</strong></summary>
<br>

All cameras use the same Mode B memory budget. The G7 X and G5 X are the first cameras to test (details in [docs/architecture-s-prototype.md, section 5](docs/architecture-s-prototype.md#5-feasibility-comparison-powershot-g7-x-vs-powershot-g5-x)). Free memory has not been measured on any camera yet; the older DIGIC 4/5 cameras may have less than Mode B needs.

Memory thresholds (one formula, shared by the docs, `src/mfilm_config.h` and `scripts/mfilm_probe.lua`):

| Mode | Free RAM inside the module | Free RAM in the probe (before the module loads; 120 KB reserved) | Largest free block | `system` heap |
|---|---:|---:|---:|---:|
| B (`720 x 480`) | >= 1,024 KB | >= 1,144 KB | >= 140 KB | >= 400 KB |
| C (`540 x 360`) | >= 768 KB | >= 888 KB | >= 110 KB | >= 400 KB |

Anything below Mode C is refused with `E-MEM`. Measured on a PC with real `.CR2` files from all ten cameras (CR2 decoder included), a develop peaks at 366,237 B (358 KB) in Mode B and 257,877 B (252 KB) in Mode C, on the 5472 px wide G7 X, G5 X and G7 X Mark II. The release `MFILM.FLT` (GCC 10.3) takes 57,180 B (DIGIC 6), 57,468 B (DIGIC 7) or 71,804 B (DIGIC 4/5) of RAM once loaded, inside the 120 KB the probe reserves for it.

</details>

<details>
<summary><strong>Repository layout</strong></summary>
<br>

```text
.
├── chdk/
│   ├── mf_cam.h / .c                 # Camera side of M-Film: roll logs, card scans, develop task (module and core)
│   ├── mfilm_mod.c                   # CHDK 1.7.0 module glue: GUI mode, keys, module info
│   ├── core/                         # The M-Film core (G7 X Mark II): mf_core.c, chdk.patch, how it works
│   ├── build_core.sh                 # Builds the core: DISKBOOT.BIN, card folder and zip
│   └── build_flt.sh                  # Builds the three MFILM.FLT builds (d45, d6, d7) against a CHDK source tree (CHDK_SRC) and checks its symbols
├── docs/
│   ├── architecture-s-prototype.md   # S development pipeline, the single RAM budget formula, target cameras, PC results on all ten
│   ├── G7XMARKII-TEST.md             # G7 X Mark II: install the core, camera test
│   ├── chdk-module.md                # MFILM.FLT: build, size, symbols, card layout, screens, release zips, camera checks still open
│   ├── TESTING.md                    # Step-by-step guide for outside testers
│   ├── images/                       # README logo, menu simulation GIFs (EN/TH), and static UI preview strips (EN/TH)
│   └── release-notes/v0.1.0-alpha.1.md  # Notes for the v0.1.0-alpha.1 pre-release
├── scripts/
│   ├── mfilm_probe.lua               # First CHDK Lua script (shipped as MFILMPRB.LUA): model / firmware / RAM / ARAM / EXMEM probe + optional ROLL_001.TXT test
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
│   ├── mfilm_dev_s.h / .c            # Size S develop: integer pipeline, film table, integer-DCT JPEG, 8.3 save (.TMP/.OLD, or once from RAM)
│   ├── mfilm_ui.h / .c, mfilm_font.h  # The core's screens on a 720 x 480 canvas, JetBrains Mono + Nerd Font icons
│   ├── mfilm_art.h / .c              # Canister pictures from MFILM/ART.BIN
│   ├── mfilm_jpgdec.h / .c           # Baseline JPEG decoder: RAW thumbnails and prints on the screen
│   ├── mfilm_io.h                    # Writing a file on the camera and on a PC
│   ├── mfilm_mem.h / .c              # Tracked allocator (RAM budget, zero-leak proof)
│   ├── mfilm_raw.h                   # Bayer row source interface (CR2 reader or test source)
│   ├── mfilm_tables.h                # Generated integer tables (Cineon place, log2/exp2, neutral print, camera colour)
│   └── mfilm_roll.h / .c             # ROLL_nnn.TXT writer (stat() check; O_EXCL where available) and reader
├── tests/
│   ├── test_mfilm_core.c             # C tests: screens vs wireframes, RAM, leaks, CR2 decoder (predictors 1..7), CFA colour, LUT, .OLD recovery, O_EXCL
│   ├── test_mfilm_ui.c               # C tests of the core's screens, keys, JPEG decoder (damaged files too), canister file
│   ├── core_sim.c, build_core_sim.sh  # The whole core against a pretend camera
│   ├── mf_ui_shots.c                 # Draws every screen of the core as a picture
│   ├── mf_dev_cli.c                  # PC command line: develop a real CR2 with a LOOKnn.LUT in Mode B or C and print the numbers
│   ├── test_pc_integration.py        # JPEG check, real CR2 check, optional Darkrooms roll log read-back, CHDK Lua check (no math.floor)
│   └── run_pc_tests.py               # Table check, WSL GCC without -lm, ASan/UBSan, no-float + ARM checks, optional .flt build, optional real CR2
├── art/canisters/                    # Film canister pictures (8 films)
├── licenses/                         # Fonts and notices that go with the core
├── tools/
│   ├── gen_font.py                   # Writes src/mfilm_font.h
│   ├── gen_art.py                    # Writes MFILM/ART.BIN from art/canisters
│   └── gen_tables.py                 # Writes src/mfilm_tables.h (stdlib only); --check is part of the tests
├── .github/
│   └── ISSUE_TEMPLATE/camera-test-report.yml  # GitHub issue form for camera test reports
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
- **CHDK module (optional):** set `CHDK_SRC` to a CHDK 1.7.0 source tree (a WSL path on Windows) to build `build/chdk/d45/MFILM.FLT`, `build/chdk/d6/MFILM.FLT` and `build/chdk/d7/MFILM.FLT` with `chdk/build_flt.sh`. The step fails on any symbol CHDK does not export to modules, any 64-bit division helper, soft-float or `libm`. `chdk/build_core.sh` then builds the G7 X Mark II core, and with `MF_SIM_CR2` set to a `.CR2` file `tests/core_sim.c` runs it against a pretend camera. Without `CHDK_SRC` it prints `SKIP`. Keep the CHDK source outside this repository; it is never committed.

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

None of the following has been tested on real hardware. See the full list in [docs/architecture-s-prototype.md, section 7](docs/architecture-s-prototype.md#7-not-yet-tested-on-a-real-camera).

- Booting CHDK 1.7.0 and running `MFILMPRB.LUA` (`scripts/mfilm_probe.lua`) to measure real free memory (`system`, `ARAM`, `EXMEM`) in Playback and Record mode.
- File behavior on DryOS: `O_EXCL` / `O_APPEND` and renaming `.TMP` / `.OLD` 8.3 files on a real SD card.
- Loading `MFILM.FLT` on a camera: all three builds link and every import is on CHDK's export list, but none has run. The `.CR2` decoder, integer pipeline and 3D film table are checked on a PC with real CC0 `.CR2` files only. Speed on the older DIGIC 4/5 cameras is unknown.
- The `360 x 240` display on the 8-bit palette screens (DIGIC 4/5) and the RGBA screens (DIGIC 6/7) (the colour token mapping is provisional), button mapping (`ALT`, `MENU`, `SET`, dial), the develop task's priority and stack size, and frame counting ([docs/chdk-module.md, section 6](docs/chdk-module.md#6-not-yet-checked-on-a-camera)).
- Gate C:
  - Develop five S frames in a row with no hang or memory leak.
  - Turn the camera off and on, then keep shooting.
  - Confirm the original `.CR2` files are unchanged.
  - Confirm Darkrooms shows the correct film name, frame number and image for every frame (a team check: the latest public Darkrooms, `app-v0.3.0`, cannot read compact camera files yet, so outside testers skip it).

</details>

---

## Part of the M-Film Project

- **[M-Film (Canon EOS / Magic Lantern)](https://github.com/HNGSeries/mfilm-canon-film-simulation)** — separate repository for Canon EOS cameras running Magic Lantern.
- **[Darkrooms](https://github.com/HNGSeries/Darkrooms-app)** — desktop lab for full-resolution developing (compact-camera support coming after `app-v0.3.0`).

## Contributing & License

- Use English for code, on-camera menus, technical docs, issues, and PRs (`README.th.md` is provided alongside `README.md` for Thai readers).
- Pushing to `main`, merging, and releasing require approval from the project owner.
- Licensed under the **GNU General Public License, version 2 (GPLv2)**, the same license as CHDK. See [LICENSE](LICENSE).
- Film look tables `LOOK00.LUT`, `LOOK02.LUT`, and `LOOK03.LUT` are derived from [spektrafilm](https://github.com/andreavolpato/spektrafilm) under **CC BY-SA 4.0** (see [scripts/release/LUT-NOTICE.txt](scripts/release/LUT-NOTICE.txt)).
