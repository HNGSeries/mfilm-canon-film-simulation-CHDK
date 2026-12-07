# Architecture and Memory Budget: Size S Development Prototype (`mfilm-chdk` v0)

- **Date:** 7 Dec 2026 · **Author:** Ken (Camera Engineer, MFilm)
- **Status:** built and checked on a PC (C test harness + ASan/UBSan, real CC0 `.CR2` samples, ARM soft-float build check). **Camera RAM has not been measured and nothing has run on a real PowerShot camera yet.**
- **Team references:** Mina's UX/UI spec (`ux-spec.md` v0.1) · Bugy's QA plan (`test-plan.md` v0.1)

---

## 1. Goals and constraints of the first test build (v0)

1. **Fully separate from EOS / Magic Lantern:** this code and repository target CHDK on Canon PowerShot cameras and do not depend on Magic Lantern headers or its memory allocator.
2. **Stability first, no animations:** screens change instantly in a single redraw. The UI uses a `45 × 15` text grid (`8 × 16` px font on the CHDK XIMR `360 × 240` display) and 7 color tokens from the 32-color palette. A progress number (`Step x of 4` and `%`) is shown only on the develop wait screen (`S7`) and the saving screen (`S7b`).
3. **On-camera development is size S only:** screen `S6` shows the resolution of the actual RAM mode (`720 × 480` in Mode B, or `540 × 360` in the Mode C fallback). `M` and `L` show an `IN DEV` (in development) label; the cursor skips them and `SET` cannot select them.
4. **Never touch the original RAW and never leave a broken file:** the `.CR2` is opened read-only. A stale `.TMP` is deleted before starting. Output goes to an 8.3 temporary file (`MF_0101S.TMP`) and is then swapped in safely (`MF_0101S.JPG → .OLD`, `.TMP → .JPG`, delete `.OLD`; on failure `.OLD` is restored). All buttons are locked during the save step (`Step 4 of 4`).
5. **Pre-flight check order follows `ux-spec.md` §6:** `1) CR2 (E-NOCR2 / E-RAW) → 2) RAM (E-MEM) → 3) card (E-CARD) → 4) battery (E-BATT)`.

---

## 2. Why the existing EOS developer (`fos_dev.c`) cannot be ported as is

In `mfilm-canon-film-simulation` (`fos_dev.c` on Magic Lantern), the size S developer (`720 × 480`) allocates whole-image buffers at once, because EOS cameras have 15–30 MB of free shoot buffer:
- `sums` (`720 × 480 × 3 × uint32_t`): **4,147,200 B (4.05 MB)**
- `rgb` (`720 × 480 × 3 × uint8_t`): **1,036,800 B (1.01 MB)**
- Module + several UI screen buffers + preview/plate: **~1.5 – 2.1 MB**
- **Original total:** **~5.6 – 7.2 MB** → **over budget on the G7 X (no EXMEM) and over the 4 MB EXMEM of the G5 X**

---

## 3. RAM-saving size S pipeline (Streaming Band-Buffered)

v0 uses **Mode B (Streaming Band-Buffered)** as the main mode on both the G7 X and G5 X. It processes one **band** of **`BAND_H = 16` output rows** at a time (a multiple of 8, matching the Baseline JPEG MCU), feeds it to the JPEG encoder, writes it to SD immediately, and then reuses the same band buffers. *(Single-pass Mode A, ~2.3 MB, was removed from v0 to reduce complexity. If it is added later for the G5 X, it must require a real `max_block >= 2 MB`.)*

The whole pipeline is **integer only**: no `float`, no `double`, no `libm` (checked by the test runner, see 3.4). Every constant that needs `log10`, `pow` or `exp` is computed once on a PC by `tools/gen_tables.py` into `src/mfilm_tables.h`.

```text
[CR2 on SD (read-only)]
   │
   ├─ Pre-flight: .OLD with no .JPG (power loss in an earlier Step 4) is renamed back to .JPG,
   │    a stale .TMP is deleted, then 1) CR2 header probe (E-NOCR2 / E-RAW, sliced -> E-RAW)
   │    2) RAM 3) card 4) battery
   │
   ├─ Step 1: Reading RAW (5% → 25%)  [pass 1 over the RAW]
   │    Stream-decode the lossless JPEG row by row. Meter a virtual 720 x 480 print on every 4th
   │    row and column (Darkrooms' scanner_ev: log-average luminance brought to 0.11, -2..+3.5 EV;
   │    slide film: +1 EV), and measure the black level from the masked columns left of the picture.
   │
   ├─ Step 2: Developing (25% → 65%)  [pass 2, loop per band, BAND_H = 16 rows, 30 bands for 480]
   │    Rewind the decoder. Each output pixel = box mean of the 2 x 2 Bayer blocks that fall in it
   │    (cfa RGGB/GBRG/...) → subtract black → white balance → clip at 1.0 → camera matrix
   │    → exposure (scanner + film EV) → vignette → Cineon place → 33^3 tetrahedral film table
   │    (should_cancel checked during metering and on every band)
   │
   ├─ Step 3: Making JPEG (65% → 85%) [same loop, band by band]
   │    RGB → YCbCr (16-bit fixed point) → integer 8x8 DCT (IJG islow) → quantize → Huffman
   │    → out_buf (16 KB) → final should_cancel check before Step 4 (on Stop: delete .TMP, back to S5)
   │
   └─ Step 4: Saving (85% → 100%, all buttons locked)
        Write EOI, flush + close MF_0101S.TMP
        → if MF_0101S.JPG already exists: rename it to MF_0101S.OLD
        → rename MF_0101S.TMP to MF_0101S.JPG (on failure, rename .OLD back; if that fails too,
          the .OLD is restored at the start of the next develop)
        → delete MF_0101S.OLD
```

### 3.1 CR2 stream decoder (`src/mfilm_cr2.c`, C99, no LibRaw, no libjpeg)
- **Header probe (`mf_cr2_probe`, small reads, no heap):** TIFF IFD0 (Model, Orientation) → Exif IFD → Canon maker note: `SensorInfo` (`0x00E0`, active area) and `ColorData` (`0x4001`, as-shot white balance at index 71 for the 5120-value PowerShot block, 63 otherwise, used only if plausible, else the camera's daylight balance) → raw IFD #3: strip offset/length and `cr2_slice` (`0xC640`) → lossless JPEG markers `SOF3` (precision, size, components) and `SOS` (predictor, point transform). sRAW/mRAW and lossy JPEG are refused with `E-RAW`.
- **Active area:** Canon's `SensorInfo` crop aligned to whole `2 x 2` Bayer blocks: `132,40 5472 x 3648` on the G7 X and G5 X. Bit depth comes from `SOF3` (12 or 14), white = `2^bits - 1`, CFA at the crop from the camera table.
- **Black level:** mean of the masked columns `4 .. crop_l/2` over the picture rows (rows above the picture for the first estimate). Measured on the CC0 samples: **511.1** (G7 X, LibRaw 511) and **2048.9** (G5 X, LibRaw 2048-2049). Falls back to `2^(bits-3)` if the measurement is out of range (light leaking into the mask).
- **Decoding:** a 32 KB file buffer, a bit reader that removes `FF 00` stuffing and stops at markers, Huffman tables with a 9-bit fast lookup and a canonical slow path, predictors 1..7 (ITU T.81; predictors 2..7 keep the previous JPEG row), `SSSS = 16` as `-32768`, and LibRaw's table rule (component `c` takes table `c` or the last one defined). JPEG rows are joined into sensor rows, so one JPEG row per sensor row (G7 X / G5 X: `2816 x 3710`, 2 components) and other layouts both work. Only the active rows are copied out; nothing larger than one sensor row is held.
- **Sliced files** (PowerShot G15, `cr2_slice = [1, 2128, 2032]`) are read by the probe (`sliced = 1`) and refused with **`E-RAW`** before any allocation. A slice decoder is out of scope for v0.
- **Damaged or oversized files:**
  - A header asking for a sensor row or a lossless JPEG row wider than 8192 samples (`MF_CR2_MAX_WIDTH`; G7 X / G5 X store 5632) is refused with `E-RAW` before any allocation. The `cr2_slice` width is computed in unsigned 32-bit, so no value from the file can overflow.
  - A marker inside the picture data (a scan cut short and closed with `FF D9`) stops the decode with `E-RAW`: the zero bits the reader adds after a marker are counted, and a code that reaches into them fails the read.
  - After pass 1, more than 0.1% clamped samples (the real files have none) also gives `E-RAW`. Either way no JPEG is written.
  - With no budget from the caller (the camera module), the develop is held to the working budget of its mode (534 KB / 300 KB).
- **Colour per camera** (`MF_CAMERAS` in `src/mfilm_tables.h`): camera RGB → linear sRGB matrix and daylight balance in Q12, computed from the Adobe XYZ → camera matrices LibRaw carries, exactly as LibRaw's `cam_xyz_coeff()` does. An unknown model gets an identity matrix and a generic balance.

### 3.2 Film table (`LOOKnn.LUT`)
- The real M-Film table format: `"FOL1"` + `u32` look hash + `33³ × 3` bytes (red fastest), indexed by Cineon log code, 107,819 bytes in total. `mf_dev_load_lut()` reads it from the card into the 107,811-byte table buffer and refuses a wrong magic or size with `E-DEV`.
- Lookup is the same integer tetrahedral interpolation as `fos_dev.c` `lut_apply()` and Darkrooms' `_through_table()`, at grid places in 1/256 of a step from `MF_CIN_PLACE` (Cineon `685 + 300 log10(x)` precomputed for linear light up to 16.0).
- With no table path, a neutral print over Cineon code (`MF_PLAIN_PRINT`) is used.

### 3.3 Integer exposure, tone and JPEG
- Scanner metering uses `log2` / `exp2` tables in Q16 (`MF_LOG2_Q16`, `MF_EXP2_Q16`); all light values are Q12 (`4096 = 1.0`), cut at 16.0 like Darkrooms.
- The JPEG encoder uses the IJG `jfdctint` "islow" integer DCT (13-bit constants) and 16-bit fixed-point YCbCr. Its work blocks live in `jpg_writer_t` on the tracked heap, not on the CHDK task stack.

### 3.4 Checks that there is no floating point
`tests/run_pc_tests.py` (1) links the tests **without `-lm`**, (2) compiles every `src/*.c` with `gcc -mgeneral-regs-only` (any `float`/`double` is a compile error), and (3) compiles every `src/*.c` with `arm-none-eabi-gcc -mcpu=cortex-r4 -mthumb -mfloat-abi=soft -Os` and fails if `nm -u` lists a soft-float helper (`__aeabi_f*`, `__aeabi_d*`) or a `libm` function. No `libgcc` helper is left: CHDK links modules with `-nostdlib` and exports only a few 32-bit helpers (`modules/module_exportlist.inc`), not `__aeabi_ldivmod` / `__aeabi_uldivmod`, so the two 64-bit divisions (the metering mean and the black level mean) use `mf_udiv64_32` / `mf_sdiv64_32` from `src/mfilm_div.h` (shift-subtract, checked against native division on 20,000 random pairs). 32-bit divisions use the Cortex-R4 hardware divide (`-march=armv7-r`). With `CHDK_SRC` set, `chdk/build_flt.sh` checks the same on the real module: see [chdk-module.md](chdk-module.md).

Camera object code size in the real module build (`arm-none-eabi-size`, CHDK module flags `-Os -fno-inline -mthumb -march=armv7-r -mlong-calls`, text incl. read-only data): `mfilm_dev_s.o` **24,675 B** (of which ~17 KB are the generated tables), `mfilm_menu.o` 8,964 B (+2,052 B bss), `mfilm_cr2.o` 4,609 B, `mfilm_roll.o` 1,026 B, `mfilm_fmt.o` 625 B, `mfilm_mem.o` 148 B, glue `chdk/mfilm_mod.o` 3,631 B (+5,096 B bss).

### 3.5 Not in v0 (documented differences from Darkrooms)
- **Halation** (the glow round highlights), **grain** and **frame clip** are skipped.
- **Orientation** is read but ignored: prints are landscape.
- Darkrooms prints its half-size base (`2736 × 1824`) through the table and then scales; the camera bins to `720 × 480` first and prints that. On the CC0 samples with Portra 400 the mean colour agrees within about 1 level per channel and the mean absolute difference is 2.1 (G7 X) and 5.6 (G5 X) levels out of 255 (see section 8).
- No lens correction: the G7 X wide-angle corners are as dark in the print as in the RAW.

---

## 4. Memory budget per stage (one formula, shared by this document, `mfilm_config.h` and `mfilm_probe.lua`)

### 4.1 CHDK system heap floor
CHDK `malloc` allocates in the order `ARAM → EXMEM → system`. The **400 KB** safety floor must therefore be enforced on the **`system` heap only** (`sys_free >= 400 KB`). Working buffers may come from `ARAM`, `EXMEM` and `system` combined.

### 4.2 Mode B RAM budget (`720 × 480`, `BAND_H = 16`, real sensor width `5472 px`)

All numbers below are tracked allocations measured on the PC while developing the real CC0 `.CR2` samples (G7 X 12-bit and G5 X 14-bit give the same figures). Every buffer is allocated once per develop and freed on every path.

| Component / stage | Data structure and size | Mode B bytes | Mode C bytes |
|---|---|---:|---:|
| 1a. CR2 decoder file buffer (`io`) | 32 KB | 32,768 | 32,768 |
| 1b. CR2 decoder sensor row (`raw_row`) | `5632 × uint16_t` | 11,264 | 11,264 |
| 1c. CR2 decoder state + 4 Huffman tables | `struct mf_cr2_reader` | 6,088 | 6,088 |
| 2a. Active row (`row`) | `5472 × uint16_t` | 10,944 | 10,944 |
| 2b. Band accumulator (`band_sums`), the largest block in Mode B | `out_w × BAND_H × 3 × uint32_t` | 138,240 | 51,840 |
| 2c. Metering row, cell starts, vignette | `180 × 3 × uint32_t` + `721 × uint16_t` + `out_w × uint16_t` | 5,042 | 4,682 |
| 3. Film table (`LOOKnn.LUT`), the largest block in Mode C | `33³ × 3 B` | 107,811 | 107,811 |
| 4a. Band RGB (`band_rgb`) | `out_w × BAND_H × 3 × uint8_t` | 34,560 | 12,960 |
| 4b. JPEG write buffer + `jpg_writer_t` (with its integer DCT blocks) | `16,384 B` + `2,424 B` | 18,808 | 18,808 |
| **Measured peak working RAM (real CR2, decoder included)** | | **365,533 (357 KB)** | **257,173 (251 KB)** |
| Budget | | 534 KB | 300 KB |

The pixel counters (`band_cnts`, 67.5 KB) and the float halation grid (84.4 KB) of the earlier prototype are gone: counts follow from the block geometry, and halation is not in v0. The whole process (code, C library and buffers) peaked at a resident size of about 2.2 MB on the PC, which confirms that no full-frame buffer exists.

### 4.3 One RAM threshold formula for all three places (`docs` / `mfilm_config.h` / `mfilm_probe.lua`)

| Mode (in v0) | Working RAM (incl. CR2 decoder) | System heap floor | Fragmentation margin | Threshold **inside the module** (`mfilm_config.h` / `mfilm_dev_s.c`) | Threshold **before loading the 120 KB `.flt` module** (`mfilm_probe.lua`) | Largest contiguous block (`max_block`) |
|---|---:|---:|---:|---:|---:|---:|
| **Mode B (`720 × 480`, `BAND_H=16`)** | 534 KB *(measured: 357 KB)* | 400 KB (`sys_free`) | 90 KB | **`≥ 1,024 KB`** | **`≥ 1,144 KB`** (`+120 KB`) | **≥ 140 KB** |
| **Mode C fallback (`540 × 360`, `BAND_H=8`, halation off)** | 300 KB *(measured: 251 KB)* | 400 KB (`sys_free`) | 68 KB | **`≥ 768 KB`** | **`≥ 888 KB`** (`+120 KB`) | **≥ 110 KB** |
| Safe refusal (`E-MEM`) | 0 KB | `< 400 KB` or total not reached | — | `< 768 KB` | `< 888 KB` | `< 110 KB` |

The `+120 KB` reserved for the module in the probe is kept. The built `MFILM.FLT` measures **51,532 B resident** once loaded (`malloc(reloc_start + bss)` in CHDK `module_load.c`: header 36 B + code 21,644 B + read-only data and data 22,812 B + bss 7,040 B), so about 69 KB of the reservation is left for the develop task stack (8 KB), CHDK's temporary relocation buffer and anything the camera measurement shows. Lowering the reservation should wait for real free-memory numbers from the camera (`CAM-02`).

*(Note: single-pass Mode A for `720×480`, ~2.3 MB, has been removed from v0. If it is developed in a later build for the G5 X, it must require `max_block >= 2,048 KB` and `free_total >= 2,867 KB`.)*

---

## 5. Feasibility comparison: PowerShot G7 X vs PowerShot G5 X

| Topic | PowerShot G7 X (`g7x`) | PowerShot G5 X (`g5x`) | Impact on the size S prototype (v0) |
|---|---|---|---|
| **Chip / sensor / CR2** | DIGIC 6 · 1" 20 MP (`5632×3710`, active `5472×3648`) · **12-bit CR2, unsliced, RGGB** | DIGIC 6 · 1" 20 MP (`5632×3710`, active `5472×3648`) · **14-bit CR2, unsliced, RGGB** | Both unsliced; both can be streamed row by row the same way |
| **Memory in CHDK** | **No EXMEM** · `ARAM` **136 KB** · Canon `system` heap expected ~1.5–2.5 MB *(never measured)* | **`EXMEM` 4 MB** + `ARAM` **136 KB** | Both use **Mode B (`1,024 KB` in-module / `1,144 KB` probe)**; the G5 X has much more headroom |
| **CHDK 1.7.0 port status** | **STABLE**, 3 firmware versions (`100b, 100c, 100d`) · most community testing | **STABLE**, 7 firmware versions (`100c..110a`) · more flicker with Face+Tracking AF enabled | The G7 X port is more mature; the G5 X is safer on RAM |
| **Boot / ALT button** | Boot card with `DISKBOOT.BIN` (FAT32), ALT = PLAY (`VIDEO`/`WIFI` can be used instead) | Supports `PS.FI2` + `DISKBOOT.BIN`, separate `CONNECT` button as ALT | The G5 X is easier for day-one testing and does not take over `PLAY` |

---

## 6. File handling and data safety

1. **`ROLL_nnn.TXT` (overwrite protection):** `src/mfilm_roll.c` first checks the path with `stat()` (DryOS may not honour `O_EXCL`), then opens with `O_CREAT | O_EXCL` where the platform has it. If a log with the same roll number already exists, it returns `MF_ERR_LOG` (`E-LOG`) and leaves the old roll untouched; a test simulates a platform without `O_EXCL`. `scripts/mfilm_probe.lua` checks for the file first with `os.stat` / `io.open("rb")` and skips immediately if `ROLL_001.TXT` already exists.
2. **8.3 atomic replace for size S JPEGs:** outputs are kept in a separate folder, `A/MFILM/PRINTS/R001/MF_0101S.JPG`, away from the `.CR2` files in `DCIM/100CANON`. Data is written to `MF_0101S.TMP` and swapped in through `MF_0101S.OLD`, so no broken file is left and the old image is not lost if `rename` fails. If the power goes between the two renames, only `MF_0101S.OLD` is left; the next develop renames it back to `MF_0101S.JPG` before anything else. A test replaces `rename()` with one that fails to prove both paths.
3. **Zero-leak policy:** every buffer, including `jpg_writer_t`, is allocated through `mf_mem_alloc` / `mf_mem_free` and fully released on every path (success, cancel, RAW read failure, OOM, file write failure).

---

## 7. Not yet tested on a real camera

Everything in this repository has been tested on a PC only. **None of the following has been tested on a real camera yet:**
1. **Real RAM values (`CAM-02`):** actual `free_size`, `free_block_max_size`, `ARAM`, `EXMEM` and `system` heap from `scripts/mfilm_probe.lua` in Playback and Record mode on the G7 X / G5 X.
2. **I/O behavior on DryOS:** `io.open(..., "a")` in CHDK Lua, `O_APPEND` / `O_EXCL`, and `rename()` of 8.3 `.TMP` / `.OLD` files on a real SD card.
3. **CR2 decoder and integer pipeline on the camera:** the decoder, integer pipeline and film table are done and checked on a PC with real CC0 `.CR2` files from raw.pixls.us (G7 X 12-bit, G5 X 14-bit, G15 sliced → `E-RAW`), and they now build into a real CHDK 1.7.0 module (`MFILM.FLT`, every import on the CHDK export list, no `libgcc` helper), but the module has never been loaded on a camera: speed on DIGIC 6 (two passes over the RAW) and `fopen`/`fseek` behaviour on DryOS are still to be checked.
4. **XIMR `360 × 240` display and buttons (`CAM-03`):** all screens `S1–S11` are drawn to the `ux-spec.md` wireframes and checked cell by cell on the PC, and progress redraws are throttled to 0.5 s; still to be checked on the camera: the 7 colour tokens in the real palette (contrast ≥ 4.5:1, the mapping in [chdk-module.md](chdk-module.md) is provisional), the `MENU` button not clashing with the CHDK menu, `S10` (v0 shows the file info page), and the develop task's priority and stack size.
5. **Gate C criteria (`CAM-04`–`CAM-07`):** develop 5 S frames in a row without hangs or RAM leaks, turn the camera off and on and keep shooting, original `.CR2` files unchanged, and the card imported into Darkrooms on the computer matching on every frame.

---

## 8. PC results on real CC0 CR2 files

Samples from raw.pixls.us (CC0): `CANON_G7X_IMG_6738.CR2` (G7 X), `IMG_2240.CR2` (G5 X), `2016-04-28_IMG_1712.CR2` (G15). They are used only for testing and are not stored in the repository. Film table: `LOOK00.LUT` (Portra 400, film EV +0.3 as in Darkrooms `films.py`). Run with `MF_CR2_DIR` and `MF_LUT_PATH` set (see the README).

| File | Mode | Output | Peak working RAM | Black | Exposure (scanner + film) | Mean RGB (camera) | Mean RGB (Darkrooms, same scale) | JPEG |
|---|---|---|---:|---:|---:|---|---|---:|
| G7X 12-bit | B | 720 × 480 | 365,533 B | 511.1 | +0.848 EV (Darkrooms +0.843) | 112, 114, 104 | 111.8, 113.6, 104.1 | 35,244 B |
| G7X 12-bit | C | 540 × 360 | 257,173 B | 511.1 | +0.848 EV | 112, 114, 104 | 111.6, 113.4, 103.9 | 21,617 B |
| G5X 14-bit | B | 720 × 480 | 365,533 B | 2048.9 | +1.098 EV (Darkrooms +1.093) | 100, 113, 109 | 99.7, 112.1, 108.2 | 100,909 B |
| G5X 14-bit | C | 540 × 360 | 257,173 B | 2048.9 | +1.098 EV | 101, 113, 109 | 99.5, 111.9, 108.0 | 62,045 B |
| G15 (sliced) | — | `E-RAW` | 0 B (refused before any allocation) | — | — | — | — | none |

Every JPEG opens in Pillow at the expected size, and its decoded mean matches the develop's own mean within 3 levels. The Darkrooms column is Darkrooms' `--no-grain --half` print scaled down with a box filter; it still includes halation, which the camera skips.
