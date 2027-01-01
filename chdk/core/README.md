# The M-Film core

`chdk/build_core.sh` makes a `DISKBOOT.BIN` with two things in it: the parts of CHDK that start the camera's own code and read its keys, screen and card, and the **film OS** of [M-Film for Canon](https://github.com/HNGSeries/mfilm-canon-film-simulation) (EOS), version 0.3.0. So the darkroom, the prints, the films' colours, the canisters, 79 films and 25 languages are the same program as on an EOS camera. There are four looks to choose from (below): the EOS camera's own pages, and three made for this kind of camera. With the card set up once, the camera starts it by itself: turn the camera on, press **Wi-Fi**, and M-Film is there. There is no CHDK menu, `<ALT>` mode, script, module or settings file. The module for CHDK's own menu (`chdk/build_flt.sh`, `MFILM.FLT`) is not changed by any of this.

Built for ten PowerShots. It was made on the **G7 X Mark II** (firmware 1.01a / 1.01b, CHDK port `g7x2`, `101a`), and most of this page is about that camera: how to put it on a card, the keys and the camera test are in [docs/G7XMARKII-TEST.md](../../docs/G7XMARKII-TEST.md). The other nine are the G7 X, G5 X, G16, G15, S110, G1 X, SX50 HS, G12 and S95: [what is different on them](#the-other-nine), and [their guide](../../docs/POWERSHOTS.md). **Nobody has tried it on one of those nine yet.**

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
| `mf_screen.c` | The film OS's 720 x 480 picture onto Canon's screen: `mf_screen32.inc` where CHDK has a layer in true colours (DIGIC 6 and 7), `mf_screen8.inc` where there is Canon's own screen only, 8 bits a pixel (DIGIC 4 and 5) |
| `mf_camera.h`, `cameras.py` | The ten cameras: what the code has to know of each (keys, looks, screen), and what the build has to |
| `port.py` | The changes in CHDK's port of a camera, by rules, for the nine that `chdk.patch` says nothing of |
| `mf_rolls.c` | The roll in the camera: frames counted from new `.CR2` files, roll logs in `MFILM/ROLLS` |
| `mf_libc.c` | The few C library functions neither Canon nor CHDK has |
| `fos_home.inc`, `fos_room.inc` | The look *Touchable*: Home, the roll, settings (in `fos_pages.c`) and the darkroom (in `fos_dark.c`) with large rows and buttons. The shelf's layout is in `filmos.patch`. *MLite*'s developing and prints are here too |
| `fos_eos.h`, `fos_eos_pages.c`, `fos_eos_dark.c` | The look *Classic*: the film OS's own pages, compiled a second time under other names as they are on an EOS camera, and what a finger does on them |
| `fos_big.inc` | In the darkroom (`fos_dev.c`): the lens put right in the prints, and prints bigger than the screen's from a second reading of the RAW file |
| `fos_lens.h`, `fos_lens.c`, `fos_lenses.h` | The camera's lens: how it bends and darkens a picture, and a picture put right as its rows come. The figures of all ten lenses are Lensfun's (`tools/gen_lens.py`) |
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

Which are there and which comes first is the camera's (`MF_KIND` in `mf_camera.h`, `ui_look_at` in `fos_touch.c`): one whose touch screen M-Film can read has *Touchable*, Classic, Dial, MLite. All others have two: *Classic* and MLite, or, on an old and slow one, *MLite* and Classic; Touchable and Dial are not even in their program, which is 77 KB smaller for it. The numbers the settings file keeps are not the places in that order and never change.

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

## The other nine

| | G7 X | G5 X | G16 | G15 | S110 | G1 X | SX50 HS | G12 | S95 |
|---|---|---|---|---|---|---|---|---|---|
| Processor, DryOS | DIGIC 6, r55 | DIGIC 6, r58 | DIGIC 6, r52 | DIGIC 5, r51 | DIGIC 5, r51 | DIGIC 5, r49 | DIGIC 5, r51 | DIGIC 4, r45 | DIGIC 4, r45 |
| Screen | layer | layer | layer | palette | palette | palette | palette | palette | palette |
| Asked for beside Canon's memory | 5 MB | 5 MB | 5 MB | 3 MB | 3 MB | 3 MB | 3 MB | 4 MB, the core in it | 4 MB, the core in it |
| Looks, the first one first | Classic, MLite | Classic, MLite | Classic, MLite | MLite, Classic | MLite, Classic | MLite, Classic | MLite, Classic | MLite, Classic | MLite, Classic |
| RAW: bits, picture (3:2) | 12, 5472 x 3648 | 14, 5472 x 3648 | 12, 4000 x 2666 | 12, 4000 x 2666 | 12, 4000 x 2666 | 14, 4352 x 2902 | 12, 4000 x 2666 | 12, 3648 x 2432 | 12, 3648 x 2432 |
| Medium, Large | 1824 x 1216, 2736 x 1824 | the same | 1333 x 888, 2000 x 1333 | the same | the same | 1450 x 967, 2176 x 1450 | as the G16 | 1216 x 810, 1824 x 1216 | the same |
| Dark corners put right | yes | yes | no | no | yes | yes | no | no | no |

- **Canon's screen of 8 bits a pixel** (`mf_screen8.inc`). While M-Film is open it takes Canon's palette for its own colours, and gives it back at the end. Two of the picture's rows make one of the screen's 240. The viewfinder is drawn among Canon's signs with the 14 numbers Canon leaves free, those CHDK uses for its menus. The S95 has none, as far as anybody knows: there it is drawn in the nearest of Canon's own colours, so its figures are grey and not red. Canon draws over it when something of its own changes; a few pixels are looked at all the time, and the rows drawn again.
- **3 or 4 MB in all.** On these six the picture is drawn straight on the copy of the screen, so that there are not two of them (337 KB), and the shelf's canisters are in the lab. While a roll develops, the *Classic* darkroom's background is not kept but drawn where it is wanted: on these six, and on the other four too, for the G7 X had too little of Canon's memory left with it kept (CHDK #11). The most that a develop takes is 3.4 MB. At its upper end Canon's film buffers are left alone (`skip` in `cameras.py`, from CHDK's own ports). M-Film marks both ends of the memory it takes, and stops with a line in the log if the camera has written into it.
- **The G12's and the S95's own heap** is too small for the core: it is loaded into the 4 MB itself.
- **A 4:3 sensor** gives 3:2 prints, like film: the middle of the picture.
- **RAW files in strips** (G15, S110, G12, S95): Canon writes the picture in two or three upright strips, one after the other. For the bigger prints, which are made 16 rows at a time, each strip is read with a buffer of its own.
- **ARMv5** (DIGIC 4 and 5) does not read a word from an odd address and does not say so. `tests/core_sim.c` has the sanitizer look for it.
- **Touch: G7 X and G5 X.** Where the driver keeps the fingers is not known there, so they have their keys only. CHDK knows where the driver is; M-Film reads the addresses of its variables there, looks at them while it is open and writes in the log which of them change (`mf_touch.c`). One log of a finger drawn across the screen is enough to fill in the rest, and then both can have all four looks. The S110 has a touch screen, too, and is not looked at: it is one of the slow ones.
- **The keys** are in `mf_camera.h`. The S110 has no button to spare, so **RING FUNC.** opens M-Film, but only while the camera is ready to shoot: in Canon's playback it is the trash button.
- **Firmware.** One `DISKBOOT.BIN` for each that CHDK has a port of, 30 in all. The wrong one only blinks.
- **IXUS 185** (`ixus185_elph185`, a test build that no release has): it writes no RAW, so a frame is its JPEG. `fos_jsrc.inc` (in the film OS by `filmos.patch`, `FOS_JSRC`) reads a baseline JPEG a quarter of the size each way: of each 8 x 8 block's 64 coefficients it adds up the 25 that make the means of its four 4 x 4 quarters exactly, then YCbCr to RGB, Canon's tone curve taken out (`js_scene`: without that the film's comes on top of it), and the 3:2 middle summed into the print's pixels as a RAW's are. Then the film as usual, Small prints only (`FS_SIZE` is not shown). `palette_control` is not in CHDK's port, and the place where the other DIGIC 4+ IXUS have it does nothing for the screen (tried on the camera): so M-Film leaves the palette alone and draws in Canon's own colours (`MF_PALETTE_CANON`, `mf_screen8.inc`), photographs mixed from them, and saves the palette to `MFILM/PALETTEn.BIN`. Its LCD has 320 x 240 points: the letters are the EOS 1100D's larger ones (`FOS_BIGUI`), and pixels are taken two and two. The core is in Canon's heap and takes no EXMEM at start (`MF_BORROW`): `mf_lab_borrow()` has a block of a kind Canon does not use while M-Film is open, and `mf_lab_return()` gives it back. `MF_TEST_LOG` (`mf_try`) keeps what stopped the camera once from doing it again, and saves Canon's crash log to `A/ROMLOGnn.LOG`. `tests/mkjpeg.py` makes the pretend camera's pictures. [docs/POWERSHOTS.md](../../docs/POWERSHOTS.md#7-ixus-185-elph-185-a-test-build-not-released).

## Build and check

```bash
export CHDK_SRC=/path/to/chdk MFILM_EOS=/path/to/mfilm-canon-film-simulation
export MF_CARD_DIR=/path/to/unpacked/M-Film-EOSM-release     # film tables and sample photographs
bash chdk/build_core.sh          # the G7 X Mark II: build/core/cards/g7x2 and the zip
bash chdk/build_core.sh build/core all         # all ten, a zip for each
bash chdk/build_core.sh build/core g15:100b    # one firmware of one camera
python tests/run_pc_tests.py     # all ten, one firmware of each, and the core against pretend cameras
```

`tests/core_sim.c` runs this core on a PC against a pretend camera, any of the ten: a folder as the card, a scripted keyboard, CHDK's allocator in heaps as large as the camera's (5 MB, and 4 MB for a camera that gives no more; 3 or 4 MB for the six with Canon's screen), Canon's palettes and signs, and the screen saved as pictures. It shoots, develops and deletes a whole roll in each look, by keys and by finger, goes from look to look, turns the camera off and on, develops medium and large prints and stops one half way, opens cards whose RAW files have been deleted or moved, that hold 70 rolls or are full, and fails when a key goes to the wrong side, a print is wrong, memory runs out, or the core renames or deletes a file or writes in `A/DCIM`. `tests/core_prints.py` compares the prints with those of the EOS darkroom, and a chart taken through the lens with the chart itself.

**On a camera** (2026-12-23, firmware 1.01b, build `cefd35a`): starts from the card, ready 1.7 s after power-on, 34 frames a second, a roll of 8 frames shot and developed in 14 to 20 s each. The sharp screen works there since build `d8f1347`, a little slower. Build `4088756`: two more rolls developed, 12 to 15 s a frame, 32 to 39 frames a second. Build `03c548b` (2026-12-27): prints with the lens put right, no black corners any more. **Not reported from there yet:** how long medium and large prints take, every look with a finger, *Film ISO: Locked*, video.
