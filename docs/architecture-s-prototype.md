# Architecture and Memory Budget: Size S Development Prototype (`mfilm-chdk` v0)

- **Date:** 7 Dec 2026 · **Author:** the M-Film team
- **Status:** built and checked on a PC (C test harness + ASan/UBSan, real CC0 `.CR2` samples, ARM soft-float build check). **Camera RAM has not been measured and nothing has run on a real PowerShot camera yet.**
- **Team references:** the M-Film UX/UI spec (`ux-spec.md` v0.1) and QA plan (`test-plan.md` v0.1), not in this repository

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
   │    a stale .TMP is deleted, then 1) CR2 header probe (E-NOCR2 / E-RAW)
   │    2) RAM 3) card 4) battery
   │
   ├─ Step 1: Reading RAW (5% → 25%)  [pass 1 over the RAW]
   │    Stream-decode the lossless JPEG row by row. Meter a virtual 720 x 480 print on every 4th
   │    row and column (log-average luminance brought to 0.11, -2..+3.5 EV;
   │    slide film: +1 EV), and measure the black level from the masked columns left of the picture.
   │
   ├─ Step 2: Developing (25% → 65%)  [pass 2, loop per band, BAND_H = 16 rows, 30 bands for 480]
   │    Rewind the decoder. The print is the centred 3:2 part of the picture (a 4:3 sensor loses a
   │    band at the top and bottom instead of being squeezed; passes 1 and 2 both use it).
   │    Each output pixel = box mean of the 2 x 2 Bayer blocks that fall in it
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
- **Active area:** Canon's `SensorInfo` crop aligned to whole `2 x 2` Bayer blocks, e.g. `132,40 5472 x 3648` on the G7 X, G5 X and G7 X Mark II, `128,36 4000 x 2998` on the G15 and S110 (all ten in section 8). The raw row width also comes from `SensorInfo`, as LibRaw reads it (the G16 writes a `cr2_slice` of `[0, 0, 4176]` for its 4192-sample rows). Bit depth comes from `SOF3` (12 or 14), white = `2^bits - 1`, CFA at the crop from the camera table (GBRG on the G15 and S110, RGGB on the others).
- **Black level:** mean of the masked columns `4 .. crop_l/2` over the picture rows (rows above the picture for the first estimate). On every CC0 sample it is within 0.3 of LibRaw's value (section 8). Falls back to the camera's nominal black from the table (`2^(bits-3)` for a camera not in it) if the measurement is out of range (light leaking into the mask).
- **Decoding:** a 32 KB file buffer, a bit reader that removes `FF 00` stuffing and stops at markers, Huffman tables with a 9-bit fast lookup and a canonical slow path, predictors 1..7 (ITU T.81; predictors 2..7 keep the previous JPEG row), `SSSS = 16` as `-32768`, and LibRaw's table rule (component `c` takes table `c` or the last one defined). JPEG rows are joined into sensor rows, so one JPEG row per sensor row (G7 X / G5 X: `2816 x 3710`, 2 components) and other layouts both work. Only the active rows are copied out; nothing larger than one sensor row is held.
- **Sliced files** (G15 and S110: `cr2_slice = [1, 2128, 2032]`; G12 and S95: `[1, 1848, 1896]`): the lossless JPEG stores the sensor as vertical strips, each strip top to bottom, one after the other. The reader keeps one decoder cursor per strip (bit position, Huffman state, left-hand predictor) and builds each sensor row from a piece of every strip. Strip starts are found on the first pass by decoding forward once and saving each cursor where its strip begins; the 32 KB file buffer is shared between the cursors. Predictor 1 is required (every Canon file uses it), since it carries no state from the row above. Headers with a strip width that is not whole JPEG columns, a total width other than `SensorInfo`'s, or more strips than `MF_CR2_MAX_SLICES` are refused with `E-RAW`. Reader RAM: 47,056 B (G12 / S95) to 47,888 B (G15 / S110).
- **Damaged or oversized files:**
  - A header asking for a sensor row or a lossless JPEG row wider than 8192 samples (`MF_CR2_MAX_WIDTH`; G7 X / G5 X store 5632) is refused with `E-RAW` before any allocation. The `cr2_slice` width is computed in unsigned 32-bit, so no value from the file can overflow.
  - A marker inside the picture data (a scan cut short and closed with `FF D9`) stops the decode with `E-RAW`: the zero bits the reader adds after a marker are counted, and a code that reaches into them fails the read.
  - More than 0.1% clamped samples (the real files have none) also gives `E-RAW`. This is checked after pass 1 and again after the last band of pass 2, on pass 2's own count: pass 1 stops at the last metered row (picture row 3625 of 3648 on the G7 X), so damage only in the bottom rows is first seen in pass 2. Either way no JPEG is written: the `.TMP` is removed and a print already saved under the same name is kept.
  - Limit: lossless JPEG has no checksum. A flipped bit that still decodes, and clamps only a few samples, gives a print with wrong colours that is not detected (dcraw and LibRaw cannot tell either). Damage below the 0.1% line also passes, by design.
  - With no budget from the caller (the camera module), the develop is held to the working budget of its mode (534 KB / 300 KB).
- **Colour per camera** (`MF_CAMERAS` in `src/mfilm_tables.h`): camera RGB → linear sRGB matrix and daylight balance in Q12, computed from the Adobe XYZ → camera matrices LibRaw carries, exactly as LibRaw's `cam_xyz_coeff()` does. An unknown model gets an identity matrix and a generic balance.

### 3.2 Film table (`LOOKnn.LUT`)
- The real M-Film table format: `"FOL1"` + `u32` look hash + `33³ × 3` bytes (red fastest), indexed by Cineon log code, 107,819 bytes in total. `mf_dev_load_lut()` reads it from the card into the 107,811-byte table buffer and refuses a wrong magic or size with `E-DEV`.
- Lookup is the same integer tetrahedral interpolation as `fos_dev.c` `lut_apply()` at grid places in 1/256 of a step from `MF_CIN_PLACE` (Cineon `685 + 300 log10(x)` precomputed for linear light up to 16.0).
- With no table path, a neutral print over Cineon code (`MF_PLAIN_PRINT`) is used.

### 3.3 Integer exposure, tone and JPEG
- Scanner metering uses `log2` / `exp2` tables in Q16 (`MF_LOG2_Q16`, `MF_EXP2_Q16`); all light values are Q12 (`4096 = 1.0`), cut at 16.0.
- The JPEG encoder uses the IJG `jfdctint` "islow" integer DCT (13-bit constants) and 16-bit fixed-point YCbCr. Its work blocks live in `jpg_writer_t` on the tracked heap, not on the CHDK task stack.

### 3.4 Checks that there is no floating point
`tests/run_pc_tests.py` (1) links the tests **without `-lm`**, (2) compiles every `src/*.c` with `gcc -mgeneral-regs-only` (any `float`/`double` is a compile error), and (3) compiles every `src/*.c` with `arm-none-eabi-gcc -mfloat-abi=soft -Os` for each of the three camera families (DIGIC 4/5 ARM code `-march=armv5te`, DIGIC 6 `-mthumb -march=armv7-r`, DIGIC 7 `-mthumb -march=armv7-a`) and fails if `nm -u` lists a soft-float helper (`__aeabi_f*`, `__aeabi_d*`) or a `libm` function. No `libgcc` helper is left: CHDK links modules with `-nostdlib` and exports only a few 32-bit helpers (`modules/module_exportlist.inc`), not `__aeabi_ldivmod` / `__aeabi_uldivmod`, so the two 64-bit divisions (the metering mean and the black level mean) use `mf_udiv64_32` / `mf_sdiv64_32` from `src/mfilm_div.h` (shift-subtract, checked against native division on 20,000 random pairs). 32-bit divisions use the Cortex-R4 hardware divide on DIGIC 6 (`-march=armv7-r`) and the CHDK-exported `__aeabi_idiv` / `__aeabi_uidiv` (and `mod`) helpers on DIGIC 4/5 and 7. With `CHDK_SRC` set, `chdk/build_flt.sh` checks the same on the real module: see [chdk-module.md](chdk-module.md).

Camera object code size in the real DIGIC 6 module build (`arm-none-eabi-size`, CHDK module flags `-Os -fno-inline -mthumb -march=armv7-r -mlong-calls`, text incl. read-only data): `mfilm_dev_s.o` **24,847 B** (of which ~17 KB are the generated tables), `mfilm_menu.o` 9,259 B (+2,052 B bss), `mfilm_cr2.o` 5,572 B, `mfilm_roll.o` 1,074 B, `mfilm_fmt.o` 625 B, `mfilm_mem.o` 148 B, glue `chdk/mfilm_mod.o` 3,760 B (+104 B data, +4,976 B bss). The DIGIC 7 build is within 200 B of these; the DIGIC 4/5 build is ARM code and larger (`mfilm_dev_s.o` 28,751 B, `mfilm_menu.o` 12,443 B, `mfilm_cr2.o` 8,468 B, glue 5,660 B).

### 3.5 Not in v0 (documented differences from Darkrooms)
- **Halation** (the glow round highlights), **grain** and **frame clip** are skipped.
- **Orientation** is read but ignored: prints are landscape.
- **Aspect ratio:** the print is always 3:2. A 4:3 sensor gives its centred 3:2 part, whatever aspect was set in the camera (LibRaw crops the same way for a G12 file shot at 3:2). A 1:1 or 16:9 setting is not followed yet.
- Darkrooms prints its half-size base (`2736 × 1824`) through the table and then scales; the camera bins to `720 × 480` first and prints that. On the ten CC0 samples with Portra 400 the mean colour agrees within about 1 level per channel on the 3:2 sensors (within 5 on the 4:3 ones, mostly exposure) and the mean absolute difference is 2.1 to 5.9 levels out of 255 (see section 8).
- No lens correction: the G7 X wide-angle corners are as dark in the print as in the RAW.

---

## 4. Memory budget per stage (one formula, shared by this document, `mfilm_config.h` and `mfilm_probe.lua`)

### 4.1 CHDK system heap floor
CHDK `malloc` allocates in the order `ARAM → EXMEM → system`. The **400 KB** safety floor must therefore be enforced on the **`system` heap only** (`sys_free >= 400 KB`). Working buffers may come from `ARAM`, `EXMEM` and `system` combined.

A rule of the form `sys_free >= 400 KB + (budget - free ARAM/EXMEM)` adds nothing to the thresholds in 4.3: with combined free = `sys_free` + ARAM/EXMEM free, it is the same as `combined free >= 400 KB + budget` (934 KB Mode B, 700 KB Mode C), which the `1,024 KB` / `768 KB` thresholds already require. What the thresholds cannot see is fragmentation: when no single ARAM/EXMEM block fits a buffer, that one allocation comes from the system heap even though the total looks fine. This can only be measured on a camera, so the module logs it instead: `MFILM.LOG` gets a `MEM sys-free-kb <start> <lowest>` line after every develop (Canon system heap free at the start and the lowest value the GUI task saw while it ran). A lowest value near or under 400 KB on a camera is the sign to tighten the rule.

### 4.2 Mode B RAM budget (`720 × 480`, `BAND_H = 16`, real sensor width `5472 px`)

All numbers below are tracked allocations measured on the PC while developing the real CC0 `.CR2` samples (G7 X 12-bit, G5 X 14-bit and G7 X Mark II 14-bit give the same figures; the other seven PowerShots have narrower sensors and peak 4.5 to 7.5 KB lower, see section 8). Every buffer is allocated once per develop and freed on every path.

| Component / stage | Data structure and size | Mode B bytes | Mode C bytes |
|---|---|---:|---:|
| 1a. CR2 decoder file buffer (`io`) | 32 KB | 32,768 | 32,768 |
| 1b. CR2 decoder sensor row (`raw_row`) | `5632 × uint16_t` | 11,264 | 11,264 |
| 1c. CR2 decoder state, 4 Huffman tables, strip cursors | `struct mf_cr2_reader` | 6,800 | 6,800 |
| 2a. Active row (`row`) | `5472 × uint16_t` | 10,944 | 10,944 |
| 2b. Band accumulator (`band_sums`), the largest block in Mode B | `out_w × BAND_H × 3 × uint32_t` | 138,240 | 51,840 |
| 2c. Metering row, cell starts, vignette | `180 × 3 × uint32_t` + `721 × uint16_t` + `out_w × uint16_t` | 5,042 | 4,682 |
| 3. Film table (`LOOKnn.LUT`), the largest block in Mode C | `33³ × 3 B` | 107,811 | 107,811 |
| 4a. Band RGB (`band_rgb`) | `out_w × BAND_H × 3 × uint8_t` | 34,560 | 12,960 |
| 4b. JPEG write buffer + `jpg_writer_t` (with its integer DCT blocks) | `16,384 B` + `2,424 B` | 18,808 | 18,808 |
| **Measured peak working RAM (real CR2, decoder included)** | | **366,237 (358 KB)** | **257,877 (252 KB)** |
| Budget | | 534 KB | 300 KB |

The pixel counters (`band_cnts`, 67.5 KB) and the float halation grid (84.4 KB) of the earlier prototype are gone: counts follow from the block geometry, and halation is not in v0. The whole process (code, C library and buffers) peaked at a resident size of about 2.2 MB on the PC, which confirms that no full-frame buffer exists.

### 4.3 One RAM threshold formula for all three places (`docs` / `mfilm_config.h` / `mfilm_probe.lua`)

| Mode (in v0) | Working RAM (incl. CR2 decoder) | System heap floor | Fragmentation margin | Threshold **inside the module** (`mfilm_config.h` / `mfilm_dev_s.c`) | Threshold **before loading the 120 KB `.flt` module** (`mfilm_probe.lua`) | Largest contiguous block (`max_block`) |
|---|---:|---:|---:|---:|---:|---:|
| **Mode B (`720 × 480`, `BAND_H=16`)** | 534 KB *(measured: 358 KB)* | 400 KB (`sys_free`) | 90 KB | **`≥ 1,024 KB`** | **`≥ 1,144 KB`** (`+120 KB`) | **≥ 140 KB** |
| **Mode C fallback (`540 × 360`, `BAND_H=8`, halation off)** | 300 KB *(measured: 252 KB)* | 400 KB (`sys_free`) | 68 KB | **`≥ 768 KB`** | **`≥ 888 KB`** (`+120 KB`) | **≥ 110 KB** |
| Safe refusal (`E-MEM`) | 0 KB | `< 400 KB` or total not reached | — | `< 768 KB` | `< 888 KB` | `< 110 KB` |

The `+120 KB` reserved for the module in the probe is kept. The built `MFILM.FLT` measures **57,180 B** (DIGIC 6), **57,468 B** (DIGIC 7) and **71,804 B** (DIGIC 4/5, ARM code) resident once loaded with the release toolchain (GCC 10.3; `malloc(reloc_start + bss)` in CHDK `module_load.c`; the DIGIC 6 build is header 36 B + code 24,388 B + read-only data and data 23,568 B + bss 9,188 B), so at least 49 KB of the reservation is left for the develop task stack (8 KB), CHDK's temporary relocation buffer and anything the camera measurement shows. Lowering the reservation should wait for real free-memory numbers from the camera (`CAM-02`).

### 4.4 Borrowed EXMEM when the system heap is too small (issue #2, S95)

The first camera report (S95 1.00H, CHDK 1.7.0-6358) measured **378 KB** free in the Canon system heap with no ARAM and no CHDK EXMEM pool (the official S95 build has neither), so every develop ended with `E-MEM` before it started: the heap alone is under the 400 KB floor, and once the 73 KB DIGIC 4 module is loaded about 305 KB is left, too little to take even Mode C's 252 KB out of it.

When `mf_dev_pick_mode` gives `NONE`, the module (`chdk/mfilm_mod.c`) now borrows **one block of `MF_RAM_BORROW_BYTES` (542 KB = Mode B budget + 8 KB)** from Canon's EXMEM pool for the length of one develop, the same way CHDK's own `file_shelter` module keeps files across a reboot:

- **Which memory:** `exmem_alloc_uncached` with the first free type of `EXMEM_FIRMUP` (used only by a firmware update) and `EXMEM_FAMODE`, found by name with `get_exmem_type_name` / `get_exmem_type_status` and taken only when its status length is 0 (nobody holds it). All four functions and `dcache_clean_all` are in the CHDK 1.7.0 module export list. A type that is held, or a block shorter than asked for, is given back and the develop ends with `E-MEM` as before.
- **Cache:** the block comes as an uncached address; the develop works on its cached view (`ADR_TO_CACHED`, `camera_info.cam_uncached_bit`) for speed. The data cache is cleaned right after the block is taken and again before it goes back (`exmem_free_uncached`), as `include/exmem.h` asks.
- **Allocator:** `mf_mem_use_arena` makes the tracker cut every buffer from the block (8-byte aligned) instead of calling `malloc`; the develop frees in reverse order, so the block is empty again at the end (`test_borrowed_exmem_arena` checks this, and that the print is byte-identical to a heap develop).
- **Mode and floor:** `mf_dev_pick_mode_borrowed` picks Mode B for a block of at least 534 KB (Mode C from 300 KB). The system heap then only carries file I/O, so it needs `MF_RAM_SYS_FLOOR_BORROW` = **128 KB** instead of 400 KB. The probe script's verdict for this case is `TRY_BORROWED_EXMEM_720x480` (system heap `>= 248 KB` = 128 KB + 120 KB module reservation); Lua cannot see the EXMEM types, so `MFILM.LOG` is the proof: a `MEM EXMEM_FIRMUP <KB> 0` line when the block is taken.
- **When it is given back:** as soon as the GUI task takes the develop's result (`poll_develop`), when `CreateTask` fails, and in the module's unloader as a last guard. The block is never held between develops.
- **Not yet checked on a camera:** that `EXMEM_FIRMUP` is free and large enough in Playback on the S95, and how much faster the cached view is than the uncached one.

*(Note: single-pass Mode A for `720×480`, ~2.3 MB, has been removed from v0. If it is developed in a later build for the G5 X, it must require `max_block >= 2,048 KB` and `free_total >= 2,867 KB`.)*

---

## 5. Feasibility comparison: PowerShot G7 X vs PowerShot G5 X

| Topic | PowerShot G7 X (`g7x`) | PowerShot G5 X (`g5x`) | Impact on the size S prototype (v0) |
|---|---|---|---|
| **Chip / sensor / CR2** | DIGIC 6 · 1" 20 MP (`5632×3710`, active `5472×3648`) · **12-bit CR2, unsliced, RGGB** | DIGIC 6 · 1" 20 MP (`5632×3710`, active `5472×3648`) · **14-bit CR2, unsliced, RGGB** | Both unsliced; both can be streamed row by row the same way |
| **Memory in CHDK** | **No EXMEM** · `ARAM` **136 KB** · Canon `system` heap expected ~1.5–2.5 MB *(never measured)* | **`EXMEM` 4 MB** + `ARAM` **136 KB** | Both use **Mode B (`1,024 KB` in-module / `1,144 KB` probe)**; the G5 X has much more headroom |
| **CHDK 1.7.0 port status** | **STABLE**, 3 firmware versions (`100b, 100c, 100d`) · most community testing | **STABLE**, 7 firmware versions (`100c..110a`) · more flicker with Face+Tracking AF enabled | The G7 X port is more mature; the G5 X is safer on RAM |
| **Boot / ALT button** | Boot card with `DISKBOOT.BIN` (FAT32), ALT = PLAY (`VIDEO`/`WIFI` can be used instead) | Supports `PS.FI2` + `DISKBOOT.BIN`, separate `CONNECT` button as ALT | The G5 X is easier for day-one testing and does not take over `PLAY` |

### 5.1 The other eight PowerShots

The same develop code reads all of them; only the `MFILM.FLT` build differs ([chdk-module.md](chdk-module.md)). RAW details below are from the CC0 samples; free memory in CHDK has not been measured on any of them.

| Camera | Processor | `MFILM.FLT` build | Canon crop (left,top size) | RAW | Black (measured) |
|---|---|---|---|---|---|
| G7 X Mark II | DIGIC 7 | `d7` | `132,40 5472 x 3648` (3:2) | 14-bit, unsliced | 2048.0 |
| G16 | DIGIC 6 | `d6` | `132,40 4000 x 3000` (4:3) | 12-bit, unsliced | 127.1 |
| G15 | DIGIC 5 | `d45` | `128,36 4000 x 2998` (4:3) | 12-bit, sliced | 128.0 |
| S110 | DIGIC 5 | `d45` | `128,36 4000 x 2998` (4:3) | 12-bit, sliced | 128.0 |
| G1 X | DIGIC 5 | `d45` | `108,76 4352 x 3264` (4:3) | 14-bit, unsliced | 512.3 |
| SX50 HS | DIGIC 5 | `d45` | `132,40 4000 x 3000` (4:3) | 12-bit, unsliced | 128.0 |
| G12 | DIGIC 4 | `d45` | `72,24 3648 x 2736` (4:3) | 12-bit, sliced | 128.0 |
| S95 | DIGIC 4 | `d45` | `72,24 3648 x 2736` (4:3) | 12-bit, sliced | 128.3 |

The 4:3 cameras print their centred 3:2 part (section 3.5). The DIGIC 4/5 cameras are older and slower than the DIGIC 6 ones, and they may have less free RAM than Mode B needs; both are to be measured on the camera.

---

## 6. File handling and data safety

1. **`ROLL_nnn.TXT` (overwrite protection):** `src/mfilm_roll.c` first checks the path with `stat()` (DryOS may not honour `O_EXCL`), then opens with `O_CREAT | O_EXCL` where the platform has it. If a log with the same roll number already exists, it returns `MF_ERR_LOG` (`E-LOG`) and leaves the old roll untouched; a test simulates a platform without `O_EXCL`. `scripts/mfilm_probe.lua` checks for the file first with `os.stat` / `io.open("rb")` and skips immediately if `ROLL_001.TXT` already exists.
2. **8.3 atomic replace for size S JPEGs:** outputs are kept in a separate folder, `A/MFILM/PRINTS/R001/MF_0101S.JPG`, away from the `.CR2` files in `DCIM/100CANON`. Data is written to `MF_0101S.TMP` and swapped in through `MF_0101S.OLD`, so no broken file is left and the old image is not lost if `rename` fails. If the power goes between the two renames, only `MF_0101S.OLD` is left; the next develop renames it back to `MF_0101S.JPG` before anything else. A test replaces `rename()` with one that fails to prove both paths.
   **One write from RAM (since the G15 report, issue #5):** a camera whose Canon system heap holds Mode B *and* a 384 KB buffer (`MF_JPG_RAM_BYTES`) next to it keeps the whole print in that buffer and writes it once, with `open` / `write` / `close`, straight to `MF_0101S.JPG`: no `.TMP`, no `.OLD`, no `rename()`, no `remove()`. Canon's rename crashed the G7 X Mark II, and the G15's first develop ended with `E-SAVE` at the save. A camera with less heap (the S95) still takes the `.TMP` path above. `MFILM.LOG` says which way was used (`SAVE ram <bytes> 0` or `SAVE rename 0 0`) and, on `E-SAVE`, which step failed: `SAVE step <n> <1 from RAM / 0 .TMP>` with n = 1 open `.TMP`, 2 write a band, 3 finish / close `.TMP`, 4 rename `.JPG` → `.OLD`, 5 rename `.TMP` → `.JPG`, 6 write `.JPG` from RAM, 7 path too long.
3. **Zero-leak policy:** every buffer, including `jpg_writer_t`, is allocated through `mf_mem_alloc` / `mf_mem_free` and fully released on every path (success, cancel, RAW read failure, OOM, file write failure).

---

## 7. Not yet tested on a real camera

Everything in this repository has been tested on a PC only. **None of the following has been tested on a real camera yet:**
1. **Real RAM values (`CAM-02`):** actual `free_size`, `free_block_max_size`, `ARAM`, `EXMEM` and `system` heap from `scripts/mfilm_probe.lua` in Playback and Record mode on the G7 X / G5 X and on every other PowerShot before it is used (the DIGIC 4/5 cameras may have less free RAM than Mode B needs).
2. **I/O behavior on DryOS:** `io.open(..., "a")` in CHDK Lua, `O_APPEND` / `O_EXCL`, and `rename()` of 8.3 `.TMP` / `.OLD` files on a real SD card.
3. **CR2 decoder and integer pipeline on the camera:** the decoder, integer pipeline and film table are done and checked on a PC with real CC0 `.CR2` files from raw.pixls.us (all ten PowerShots, sliced and unsliced, section 8), and they now build into three real CHDK 1.7.0 modules (`MFILM.FLT` for DIGIC 4/5, 6 and 7, every import on the CHDK export list, no `libgcc` helper), but no module has been loaded on a camera yet: speed (two passes over the RAW, slowest on DIGIC 4/5), free RAM on DIGIC 4/5 and `fopen`/`fseek` behaviour on DryOS are still to be checked.
4. **XIMR `360 × 240` display and buttons (`CAM-03`):** all screens `S1–S11` are drawn to the `ux-spec.md` wireframes and checked cell by cell on the PC, and progress redraws are throttled to 0.5 s; still to be checked on the camera: the 7 colour tokens in the real palette (contrast ≥ 4.5:1, the mapping in [chdk-module.md](chdk-module.md) is provisional), the `MENU` button not clashing with the CHDK menu, `S10` (v0 shows the file info page), and the develop task's priority and stack size.
5. **Gate C criteria (`CAM-04`–`CAM-07`):** develop 5 S frames in a row without hangs or RAM leaks, turn the camera off and on and keep shooting, original `.CR2` files unchanged, and the card imported into Darkrooms on the computer matching on every frame.

---

## 8. PC results on real CC0 CR2 files

Samples from raw.pixls.us (CC0), one per camera: `CANON_G7X_IMG_6738.CR2` (G7 X), `IMG_2240.CR2` (G5 X), `IMG_0166.CR2` (G7 X Mark II), `IMG_0963.CR2` (G16), `2016-04-28_IMG_1712.CR2` (G15), `IMG_1218.CR2` (S110), `IMG_0004.CR2` (G1 X), `IMG_4059.CR2` (SX50 HS), `2017_09_20_img_1146.cr2` (G12), `img_1866.cr2` (S95). They are used only for testing and are not stored in the repository. Film table: `LOOK00.LUT` (Portra 400, film EV +0.3 as in the Darkrooms film catalogue). Run with `MF_CR2_DIR` and `MF_LUT_PATH` set (see the README).

**Decoder:** on all ten files, every sample of the full sensor (masked areas included) is identical to LibRaw's `raw_image` (rawpy, LibRaw 0.22), on pass 1 and again after the rewind for pass 2, with no clamped sample. The black level is within 0.3 of LibRaw's.

| Camera | RAW | Canon crop | Peak RAM, Mode B / C | Black (LibRaw) | Exposure (scanner + film) | Mean RGB, Mode B | Mean RGB, Darkrooms | Mean abs. difference | JPEG, Mode B |
|---|---|---|---:|---:|---:|---|---|---:|---:|
| G7 X | 12-bit | `132,40 5472x3648` | 366,237 / 257,877 B | 511.1 (511.15) | +0.848 EV | 112, 114, 104 | 111.8, 113.6, 104.1 | 2.1 | 35,244 B |
| G5 X | 14-bit | `132,40 5472x3648` | 366,237 / 257,877 B | 2048.9 (2048.92) | +1.099 EV | 100, 113, 109 | 99.7, 112.1, 108.2 | 5.6 | 100,909 B |
| G7 X Mark II | 14-bit | `132,40 5472x3648` | 366,237 / 257,877 B | 2048.0 (2048.02) | +1.120 EV | 116, 104, 88 | 116.3, 104.1, 88.5 | 2.7 | 43,845 B |
| G16 | 12-bit | `132,40 4000x3000` | 360,413 / 252,053 B | 127.0 (127.05) | +0.117 EV | 113, 111, 106 | 108.6, 106.9, 102.4 | 5.8 | 62,797 B |
| G15 | 12-bit, sliced | `128,36 4000x2998` | 360,349 / 251,989 B | 128.0 (128.01) | -0.747 EV | 93, 113, 122 | 92.8, 112.3, 120.9 | 5.1 | 72,899 B |
| S110 | 12-bit, sliced | `128,36 4000x2998` | 360,349 / 251,989 B | 128.0 (128.00) | -0.170 EV | 117, 115, 114 | 116.9, 115.4, 114.1 | 4.2 | 57,409 B |
| G1 X | 14-bit | `108,76 4352x3264` | 361,725 / 253,365 B | 512.2 (512.26) | +0.205 EV | 94, 120, 126 | 90.2, 116.6, 123.7 | 5.9 | 65,010 B |
| SX50 HS | 12-bit | `132,40 4000x3000` | 360,381 / 252,021 B | 128.0 (128.00) | -0.311 EV | 100, 113, 122 | 101.8, 114.7, 124.6 | 3.7 | 58,819 B |
| G12 | 12-bit, sliced | `72,24 3648x2736` | 358,813 / 250,453 B | 128.0 (128.00) | +1.110 EV | 101, 123, 132 | 100.6, 122.9, 132.2 | 4.4 | 60,627 B |
| S95 | 12-bit, sliced | `72,24 3648x2736` | 358,813 / 250,453 B | 128.2 (128.28) | +0.397 EV | 91, 118, 128 | 92.2, 118.2, 128.3 | 2.8 | 30,539 B |

Every develop ends `OK` in both modes with no leak, every JPEG opens in Pillow at the expected size, and its decoded mean matches the develop's own mean within 3 levels. Mode C gives the same means within 1 level. The Darkrooms columns are Darkrooms' `--no-grain --half` print, cut to its centred 3:2 part like the camera print and scaled down with a box filter; it still includes halation, which the camera skips. On the 4:3 cameras Darkrooms meters its whole frame and M-Film only the 3:2 print, which explains most of the 3 to 5 level brightness difference on the G16 and G1 X (the colour balance agrees within about 1 level once the brightness is matched). The tests allow 4 levels per channel for a 3:2 sensor, 6 for a cropped one, and a mean absolute difference under 10.
