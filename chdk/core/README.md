# The M-Film core (G7 X Mark II)

`chdk/build_core.sh` makes a `DISKBOOT.BIN` with two things in it: the parts of CHDK that start the camera's own code and read its keys, screen and card, and the **film OS** of [M-Film for Canon](https://github.com/HNGSeries/mfilm-canon-film-simulation) (EOS), version 0.3.0. So the darkroom, the prints, the films' colours, the canisters, 79 films and 25 languages are the same program as on an EOS camera. There are four looks to choose from (below): the EOS camera's own pages, and three made for this kind of camera. With the card set up once, the camera starts it by itself: turn the camera on, press **Wi-Fi**, and M-Film is there. There is no CHDK menu, `<ALT>` mode, script, module or settings file. The module for the other cameras (`chdk/build_flt.sh`, `MFILM.FLT`) is not changed by any of this.

Built for the PowerShot G7 X Mark II with firmware 1.01a / 1.01b (CHDK port `g7x2`, `101a`) only. How to put it on a card, the keys and the camera test: [docs/G7XMARKII-TEST.md](../../docs/G7XMARKII-TEST.md).

## What is in it

| From | Kept | Gone |
|---|---|---|
| CHDK, revision `3d8aa10` of <https://github.com/eoschdk/trunk> | Loader and boot code, stubs, keyboard hook, the RGBA layer on Canon's screen, memory (ARAM + EXMEM heaps) and file wrappers | Main task, GUI, menus, OSD, fonts, file browser, settings, scripts, modules, RAW / DNG, exposure overrides, USB remote, PTP |
| M-Film for Canon, revision `47b0a57` | The whole film OS (`ml-dev/filmos/fos_*.c`) and its data | Everything that talks to Magic Lantern |

Canon's CaptSeq, ExpDrv and FileWrite tasks run as Canon made them: CHDK replaces them with copies for features M-Film does not have.

| File | |
|---|---|
| `mf_core.c` | Stands in for CHDK's main task and GUI: keys, when M-Film opens and closes, the viewfinder over LiveView |
| `mf_port.c` | What the film OS asks of a camera (`fos_port_*`): memory, files, settings, sound, log |
| `mf_screen.c` | The film OS's 720 x 480 picture onto Canon's screen |
| `mf_rolls.c` | The roll in the camera: frames counted from new `.CR2` files, roll logs in `MFILM/ROLLS` |
| `mf_libc.c` | The few C library functions neither Canon nor CHDK has |
| `fos_home.inc`, `fos_room.inc` | The look *Touchable*: Home, the roll, settings (in `fos_pages.c`) and the darkroom (in `fos_dark.c`) with large rows and buttons. The shelf's layout is in `filmos.patch`. *MLite*'s developing and prints are here too |
| `fos_eos.h`, `fos_eos_pages.c`, `fos_eos_dark.c` | The look *Classic*: the film OS's own pages, compiled a second time under other names as they are on an EOS camera, and what a finger does on them |
| `fos_big.inc` | In the darkroom (`fos_dev.c`): the lens put right in the prints, and prints bigger than the screen's from a second reading of the RAW file |
| `fos_lens.h`, `fos_lens.c` | The camera's lens: how it bends and darkens a picture, and a picture put right as its rows come |
| `fos_dial.c` | The look *Dial*: films, darkroom, prints, settings and developing around one large dial |
| `fos_lite.c` | The look *MLite*: the film's label, Home, the roll, the darkroom's list, the settings |
| `covers/FOSCOVER.BIN`, `mkcovers.py` | The 79 labels *MLite* shows, 230 x 136 with 32 colours each, and the script that makes them from M-Film's drawings of the canisters |
| `mf_touch.c` | The touch screen: where the first finger is, taken from Canon's driver |
| `fos_touch.c` | Used by all looks: which there are and in what order, what a finger does (taps, what it moves, how that comes to rest), buttons, the sheet that asks, canisters kept for the dial, text in lines |
| `fos_tfont.c`, `mktfont.py` | The larger letters (Barlow, SIL OFL, as in the film OS), and the script that makes them |
| `chdk.patch`, `filmos.patch` | The changes to the two sources above |

## The four looks

Settings > **Look** changes between them at once, and it is remembered. All use M-Film's own colours and do the same things.

- **Touchable**: Home, the shelf with its canisters and the darkroom, with buttons large enough for a finger.
- **Classic**: M-Film's pages as they are on an EOS camera.
- **Dial**: what is chosen is on the left, and a large dial on the right goes through the films, the rolls, the prints and the settings.
- **MLite**: plain black. A film is its label, lying flat in the middle of the screen as in the window of a film camera's back; sideways is the next one, and the kinds of film are along the top. No canisters, no second screen for backgrounds, no fades: it needs one label (81 KB) beside the picture itself. The row the keys are on is amber all over with black letters (a thin line beside it was not seen on the camera). When a film is loaded its label moves aside and the strip is pulled out of it, tongue first, until frame 1 is in place: 1.3 s of filled rectangles, and **SET** or **MENU** skips it.

Which are there and which comes first is the camera's (`fos_port_kind`, `ui_look_at` in `fos_touch.c`): one with a touch screen has *Touchable*, Classic, Dial, MLite; one with very little memory, built with `-DMF_CAMERA_KIND=CAMERA_LOW_RAM`, has *MLite*, Classic, Dial. The numbers the settings file keeps are not the places in that order and never change. **MLite is not enough for M-Film on a camera with little memory:** such a camera still needs a core of its own, and a darkroom that fits.

Rules *Touchable*, *Dial* and *MLite* were checked against (2026-12-23, with the ui-ux-pro-max checklist): no text under 20 px but in pictures, no English text cut short, targets of at least 78 px with 14 px between the main ones, contrast of at least 4.5:1, one amber button to a page, which is always **SET**, the key's name on every button, nothing that only a swipe can do, and what cannot be undone asked a second time. `tests/core_sim.c` checks the first two on every page it goes through.

**A finger or the keys**, whichever is nearer: each does everything. What can be touched is told where it is drawn (`ui_button`, `ui_spot`), so the two are never apart, and what is drawn over it takes the finger. A button does what its key does, when the finger is lifted on it. What moves (the dial, the shelf, lists, prints) stays under the finger, slows down after it, and stops at a touch. The gestures are in [the camera's guide](../../docs/G7XMARKII-TEST.md).

## What this camera made different

- **Memory.** CHDK takes 4 MB on this camera (its EXMEM), where an EOS camera has tens; `chdk.patch` asks for 5, and takes the 4 if they are not given. `filmos.patch` adds `FOS_LOWMEM`: the darkroom needs 2 MB in one piece, spare screens are given back before a develop and drawn again after it, and the contact sheet is made in the darkroom's own memory. Those 2 MB, the lab, are taken when the camera starts and never given back (`mf_port.c`): with everything in one heap, a language's file that came to lie in the middle left 3 MB free and no piece above 1.6 MB, and nothing could be developed (camera, 2026-12-23). The sharp screen's 1.35 MB are taken next, out of the fifth megabyte, so that the darkroom is as sharp as the rest. With 4 MB there is no room for that: the sharp screen is then in the lab, and off while a roll develops. While nothing is developed, the lab holds what the film OS keeps only to save time (`fos_port_spare`). `chdk.patch` makes CHDK's allocator take the smallest free piece that fits. At least 500 KB of Canon's heap are always left to Canon.
- **Prints.** Settings > *Print size*: Small (720 x 480), Medium (1824 x 1216) or Large (2736 x 1824). An EOS camera keeps all of a bigger print's sums in memory until the exposure and the glow of the picture are known, 13 MB for a medium one and 30 MB for a large one. Here the small print is made first and gives both; then the RAW file is read a second time, and the rows of the bigger print are finished and written 16 at a time, in the lab. It is the same picture, but a portrait one lies in its file as the sensor does, and the file says which way is up (EXIF orientation). About 15, 42 and 70 seconds a frame; only the first has been timed on a camera. There is no zooming into a print here: the screen shows the small one.
- **The lens.** Canon's JPEG files and its screen have the lens put right, its RAW files have not: at the wide end lines bow outwards by 9 %, and the corners are dark or black. `fos_lens.c` bends the picture back, brightens what is dark by up to 2.5 times, and leaves out what the lens did not cover, in prints of every size, from the focal length and the f-number in the RAW file. The figures for this lens are those of the [Lensfun](https://lensfun.github.io) database. Coloured edges, up to 4 pixels in the corners of a large print, are left as they are.
- **Saving.** Canon's `RenameFile_Fut` crashes this camera (data abort, `ROMLOG` of 2026-12-23), so a print is kept in memory until it is complete and then written once with `open` / `write` / `close`. The core never calls `rename` or `remove`, and writes nothing in `A/DCIM`. "Delete" in the darkroom empties a print's file; RAW files are deleted in Canon's playback.
- **Pictures that are gone.** Canon's playback deletes RAW files, and M-Film is not told. A roll is developed once everything of it that could be developed was; its contact sheet keeps how many prints that made. *Develop again* clears the prints first, so it is refused when one of them has no RAW file any more to be made from, and the question before prints are deleted then says that they are the only ones. The darkroom lists the 48 newest rolls (`FOS_MAX_ROLLS`).
- **Switched off in M-Film.** The camera's button stops everything at once, so a changed setting is written 1.2 s after the last change, not when M-Film closes. The roll's log is written at each frame.
- **Screen.** M-Film gives the camera a layer of its own at the full 720 x 480, as Canon's own is (`SCREEN` in the log of 2026-12-23). Its address has to be a multiple of 256: at one of 64, the camera showed the picture 16 pixels too far to the right. With Settings > Advanced > Screen colour > *Sharp screen* off, and on HDMI, it is CHDK's layer of 360 x 240, doubled each way by the camera. The layer is in M-Film's own memory: `umalloc` is Canon's heap, which has not the 1.35 MB.
- **LiveView keeps Canon's colours**: there is no known way to change them on this camera. The film is in the print.
- **Touch.** CHDK has none on this camera. Canon's driver keeps how many fingers there are and where the first one is in the camera's memory, in 720 x 480; `mf_touch.c` reads that every 10 ms and calls nothing of Canon's. One word there is Canon's switch for its own screens, which M-Film holds off while it is open, and changes only when no finger is on the screen. The addresses are those of firmware 1.01a and 1.01b, found with a test on a camera (2026-12-23; the test is in this file's history); four words of the camera's program are compared first, and with another firmware, or with *Touch Operation* off in Canon's menu, M-Film has its keys only.
- **ISO.** Loading a film does not change the camera's ISO. Settings > *Film ISO: Locked* does; that call has not been tried on this camera, so it is off.
- **Not there**, because the camera has nothing to match: lens profiles of adapted lenses, orientation, exposure simulation, flash, the camera's language, hiding Canon's graphics.

## Build and check

```bash
export CHDK_SRC=/path/to/chdk MFILM_EOS=/path/to/mfilm-canon-film-simulation
export MF_CARD_DIR=/path/to/unpacked/M-Film-EOSM-release     # film tables and sample photographs
bash chdk/build_core.sh          # build/core/card and the zip
python tests/run_pc_tests.py     # that, and the core against a pretend camera
```

`tests/core_sim.c` runs this core on a PC against a pretend camera: a folder as the card, a scripted keyboard, CHDK's allocator in heaps as large as the camera's (5 MB, and 4 MB for a camera that gives no more), and the screen saved as pictures. It shoots, develops and deletes a whole roll in each look, by keys and by finger, goes from look to look, turns the camera off and on, develops medium and large prints and stops one half way, opens cards whose RAW files have been deleted or moved, that hold 70 rolls or are full, and fails when a key goes to the wrong side, a print is wrong, memory runs out, or the core renames or deletes a file or writes in `A/DCIM`. `tests/core_prints.py` compares the prints with those of the EOS darkroom, and a chart taken through the lens with the chart itself.

**On a camera** (2026-12-23, firmware 1.01b, build `cefd35a`): starts from the card, ready 1.7 s after power-on, 34 frames a second, a roll of 8 frames shot and developed in 14 to 20 s each. The sharp screen works there since build `d8f1347`, a little slower. Build `4088756`: two more rolls developed, 12 to 15 s a frame, 32 to 39 frames a second. Build `03c548b` (2026-12-27): prints with the lens put right, no black corners any more. **Not reported from there yet:** how long medium and large prints take, every look with a finger, *Film ISO: Locked*, video.
