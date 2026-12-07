# Architecture and Memory Budget: Size S Development Prototype (`mfilm-chdk` v0)

- **Date:** 7 Dec 2026 · **Author:** Ken (Camera Engineer, MFilm)
- **Status:** designed and budget-checked on a PC (C test harness + ASan/UBSan). **RAM has not been measured and nothing has run on a real PowerShot camera yet.**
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

```text
[CR2 on SD (read-only)]
   │
   ├─ Step 1: Reading RAW (0% → 25%)
   │    Check the CR2 header + check cr2_sliced (return E-RAW for a sliced file) + delete stale .TMP
   │    Open the 8.3 temporary file (e.g. MF_0101S.TMP)
   │
   ├─ Step 2: Developing (25% → 65%)  [loop per band, BAND_H = 16 rows, 30 bands for a height of 480]
   │    Decode the RAW rows that fall in the band → box-filter demosaic by cfa (RGGB/GBRG) into band_sums
   │    → subtract black, apply WB/gain → LUT → band_rgb (should_cancel checked on every band)
   │
   ├─ Step 3: Making JPEG (65% → 85%) [runs in the same loop, band by band]
   │    Convert band_rgb to YCbCr → 8x8 DCT → Quantize → Huffman → out_buf (16 KB)
   │    → final should_cancel check before Step 4 (on Stop: delete .TMP and return to S5)
   │
   └─ Step 4: Saving (85% → 100%, all buttons locked)
        Write EOI, flush + close MF_0101S.TMP
        → if MF_0101S.JPG already exists: rename it to MF_0101S.OLD
        → rename MF_0101S.TMP to MF_0101S.JPG (on failure, rename .OLD back)
        → delete MF_0101S.OLD
```

### PC prototype limitations (before porting to a `.flt` module on a real camera)
- **`cr2_slice` and Bayer pattern (`cfa`):** checks of real `.CR2` files show that **the G7 X and G5 X are unsliced (`cr2_slice = [0, 0, 5632]`)** with an **RGGB** Bayer pattern, so they can be streamed row by row directly. **The G15 is sliced (`[1, 2128, 2032]`)** with a **GBRG** Bayer pattern. The code therefore has `cfa` and `cr2_sliced` fields in `mf_raw_source_t`, and in v0 it returns **`E-RAW`** for sliced files until a slice decoder is added.
- **LUT math and soft-float:** in the PC prototype, `apply_tone_lut()` reads only the diagonal of the LUT table (`33³`) to validate the memory layout (so colors do not yet fully match Darkrooms), and it still uses `powf` and a float DCT. Before compiling as a CHDK `.flt` module on DIGIC 6 (Cortex-R4, soft-float, and `libm` may not be linkable), these will be replaced with an integer 1D tone table + 3D tetrahedral LUT + integer DCT.

---

## 4. Memory budget per stage (one formula, shared by this document, `mfilm_config.h` and `mfilm_probe.lua`)

### 4.1 CHDK system heap floor
CHDK `malloc` allocates in the order `ARAM → EXMEM → system`. The **400 KB** safety floor must therefore be enforced on the **`system` heap only** (`sys_free >= 400 KB`). Working buffers may come from `ARAM`, `EXMEM` and `system` combined.

### 4.2 Mode B RAM budget (`720 × 480`, `BAND_H = 16`, real sensor width `5472 px`)

| Component / stage | Data structure and size | Bytes (B) | KB (KiB) |
|---|---|---:|---:|
| 1. One RAW row (`raw_row`) | `5472 × uint16_t` (real width of G7 X / G5 X) | 10,944 | **10.7 KB** |
| 2a. Demosaic band accumulator (`band_sums`) | `720 × 16 × 3 × uint32_t` | 138,240 | **135.0 KB** |
| 2b. Per-channel pixel counters (`band_cnts`) | `720 × 16 × 3 × uint16_t` | 69,120 | **67.5 KB** |
| 2c. Metering/halation grid (`glow_grid`) | `180 × 120 × float` | 86,400 | **84.4 KB** |
| 3. Film color table (`LOOKnn.LUT`) | `33³ × 3 B` | 107,811 | **105.3 KB** |
| 4a. Per-band RGB buffer (`band_rgb`) | `720 × 16 × 3 × uint8_t` | 34,560 | **33.8 KB** |
| 4b. JPEG write buffer + `jpg_writer_t` (moved from the stack to the heap tracker) | `16,384 B` + `sizeof(jpg_writer_t)` (`1,912 B`) | 18,296 | **17.9 KB** |
| **Total working RAM measured in the PC core at width 5472 (CR2 decoder not included)** | *(measured in `test_mfilm_core`: `465,371 B`)* | **465,371** | **454.5 KB** |
| 5. CR2 Lossless JPEG stream decoder (added when porting to the camera) | `io_buf` 32 KB + Huffman/slice 12 KB + previous scanline 11 KB + overhead 12 KB | ~68,608 | **~67.0 KB** |
| **Target working RAM on the real camera (Mode B)** | `PC core (454.5 KB) + CR2 decoder (~67 KB)` | **~533,979** | **~521.5 KB (budgeted as 534 KB)** |

### 4.3 One RAM threshold formula for all three places (`docs` / `mfilm_config.h` / `mfilm_probe.lua`)

| Mode (in v0) | Working RAM (incl. CR2 decoder) | System heap floor | Fragmentation margin | Threshold **inside the module** (`mfilm_config.h` / `mfilm_dev_s.c`) | Threshold **before loading the 120 KB `.flt` module** (`mfilm_probe.lua`) | Largest contiguous block (`max_block`) |
|---|---:|---:|---:|---:|---:|---:|
| **Mode B (`720 × 480`, `BAND_H=16`)** | 534 KB | 400 KB (`sys_free`) | 90 KB | **`≥ 1,024 KB`** | **`≥ 1,144 KB`** (`+120 KB`) | **≥ 140 KB** |
| **Mode C fallback (`540 × 360`, `BAND_H=8`, halation off)** | 300 KB *(PC core at 5472: ~229 KB)* | 400 KB (`sys_free`) | 68 KB | **`≥ 768 KB`** | **`≥ 888 KB`** (`+120 KB`) | **≥ 110 KB** |
| Safe refusal (`E-MEM`) | 0 KB | `< 400 KB` or total not reached | — | `< 768 KB` | `< 888 KB` | `< 110 KB` |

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

1. **`ROLL_nnn.TXT` (overwrite protection with `O_CREAT | O_EXCL`):** `src/mfilm_roll.c` always uses `O_EXCL`. If a log with the same roll number already exists, it returns `MF_ERR_LOG` (`E-LOG`) and leaves the old roll untouched. `scripts/mfilm_probe.lua` checks for the file first with `os.stat` / `io.open("rb")` and skips immediately if `ROLL_001.TXT` already exists.
2. **8.3 atomic replace for size S JPEGs:** outputs are kept in a separate folder, `A/MFILM/PRINTS/R001/MF_0101S.JPG`, away from the `.CR2` files in `DCIM/100CANON`. Data is written to `MF_0101S.TMP` and swapped in through `MF_0101S.OLD`, so no broken file is left and the old image is not lost if `rename` fails.
3. **Zero-leak policy:** every buffer, including `jpg_writer_t`, is allocated through `mf_mem_alloc` / `mf_mem_free` and fully released on every path (success, cancel, RAW read failure, OOM, file write failure).

---

## 7. Not yet tested on a real camera

Everything in this repository has been tested on a PC only. **None of the following has been tested on a real camera yet:**
1. **Real RAM values (`CAM-02`):** actual `free_size`, `free_block_max_size`, `ARAM`, `EXMEM` and `system` heap from `scripts/mfilm_probe.lua` in Playback and Record mode on the G7 X / G5 X.
2. **I/O behavior on DryOS:** `io.open(..., "a")` in CHDK Lua, `O_APPEND` / `O_EXCL`, and `rename()` of 8.3 `.TMP` / `.OLD` files on a real SD card.
3. **CR2 Lossless JPEG decoder and integer math on the camera:** replace the simulated Bayer data, `powf` and float DCT with a 12/14-bit CR2 decoder + 1D tone table + integer DCT + 3D tetrahedral LUT (and confirm the CHDK `.flt` does not need `libm`).
4. **XIMR `360 × 240` display and buttons (`CAM-03`):** mapping the 7 color tokens into the 32-color palette (contrast ≥ 4.5:1), redraws no more often than every 0.5 seconds, screens `S2–S5` / `S10`, the `MENU` button not clashing with the CHDK menu, and the CHDK task stack size.
5. **Gate C criteria (`CAM-04`–`CAM-07`):** develop 5 S frames in a row without hangs or RAM leaks, turn the camera off and on and keep shooting, original `.CR2` files unchanged, and the card imported into Darkrooms on the computer matching on every frame.
