# The M-Film core (G7 X Mark II)

`chdk/build_core.sh` makes a `DISKBOOT.BIN` that is CHDK with everything but M-Film taken out. With the card set up once, the camera starts it by itself: turn the camera on, press **Wi-Fi**, and M-Film is there. There is no CHDK menu, `<ALT>` mode, script, module or settings file. The module for the other cameras (`chdk/build_flt.sh`, `MFILM.FLT`) is not changed by any of this.

Built for the PowerShot G7 X Mark II with firmware 1.01a / 1.01b (CHDK port `g7x2`, `101a`) only. How to put it on a card and test it: [docs/G7XMARKII-TEST.md](../../docs/G7XMARKII-TEST.md).

## What is kept from CHDK and what is gone

| Kept, built from CHDK's source | Gone |
|---|---|
| Loader and boot code (`loader/`, `platform/g7x2/sub/101a/boot.c`, stubs) | Main task, GUI, menus, OSD, fonts, languages, file browser, settings |
| Keyboard hook (`platform/g7x2/kbd.c`, `core/kbd_common.c`) | Scripts (Lua, uBASIC), all modules, games |
| The RGBA layer on top of Canon's screen (`platform/g7x2/lib.c`) | RAW / DNG, exposure overrides, bracketing, histogram, zebra |
| Memory (ARAM + EXMEM heaps) and file wrappers | USB remote, remote capture, PTP |

Canon's CaptSeq, ExpDrv and FileWrite tasks run as Canon made them: CHDK replaces them with copies for features M-Film does not have. The changes to CHDK's files are in `chdk.patch`, made on revision `3d8aa10` of <https://github.com/eoschdk/trunk>.

## How it works

- `mf_core.c` stands in for CHDK's `main.c`, `gui.c`, `kbd_process.c` and `conf.c`. `../mf_cam.c` (rolls, frames, develop task) is shared with the module.
- **Keys.** `kbd_process()` runs in Canon's keyboard task. While M-Film is closed only Wi-Fi is taken; every other key goes to Canon. While it is open Canon sees no key but the power button. A half press closes M-Film and goes to the camera at once. During a develop Wi-Fi and half press do nothing, MENU stops it.
- **Ready before the key.** Memory, the film pictures' index, the roll and the first canister are loaded at power-on, so Wi-Fi only draws.
- **Screen.** `src/mfilm_ui.c` draws on a 720 x 480 RGB565 canvas with JetBrains Mono and Nerd Font icons (`tools/gen_font.py`), halved into CHDK's 360 x 240 layer. `MFILM/ART.BIN` holds the canisters (`tools/gen_art.py`, from `art/canisters`); without it M-Film works without pictures.
- **Saving.** Canon's `RenameFile_Fut` crashes this camera (data abort, `ROMLOG` of 2026-12-23), so a print is kept in RAM until it is complete and then written once, straight to `MF_rrffS.JPG`, with `open` / `write` / `close`. The core never calls `rename` or `remove` and writes nothing in `A/DCIM`.
- **Power.** M-Film holds off Canon's power saving while open and closes itself after 3 minutes without a key.

## Build and check

```bash
CHDK_SRC=/path/to/chdk MF_LUT_DIR=/path/to/tables bash chdk/build_core.sh     # build/core/card and the zip
CHDK_SRC=/path/to/chdk MF_SIM_CR2=/path/to/any.CR2 python tests/run_pc_tests.py
```

`tests/core_sim.c` runs this core on a PC against a pretend camera: a folder as the card, a scripted keyboard, and the screen layer saved as pictures. It fails when a key goes to the wrong side, a print is wrong, or the core renames or deletes a file or writes in `A/DCIM`.

**Not run on a camera yet** (2026-12-23): starting from the card, the keyboard and screen code of the core, and Canon's tasks without CHDK's copies.
