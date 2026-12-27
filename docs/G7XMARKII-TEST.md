# G7 X Mark II: M-Film core, install and camera test

**M-Film 0.1.2 Full** ([download](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2)), the [M-Film core](../chdk/core/README.md) for the **Canon PowerShot G7 X Mark II**: turn the camera on, press **Wi-Fi**, and M-Film is there. It replaces the CHDK package and `MFILM.FLT` on this camera. Nothing is written into the camera itself; everything is on the SD card.

## What we know about the camera

| Item | G7 X Mark II | What it means for M-Film |
|---|---|---|
| Firmware | The core is built for 1.01a and 1.01b (CHDK's `101a` build). CHDK also has 110b (BETA) and 120a (ALPHA) | Other firmware needs its own build; the core refuses to start on it, and there is only the [Beta module](TESTING.md) for 110b and 120a. **Do not update Canon's firmware**: 1.2.0 is the least tested CHDK build and nobody on the CHDK forum has managed to roll this camera back. |
| Processor / OS | DIGIC 7, DryOS r58, Thumb-2 armv7-a | |
| RAM (measured 2026-12-23) | ARAM 136 KB, a 4 MB EXMEM heap, Canon's heap about 1,300 KB free | The film OS and its darkroom are fitted into 4 MB; medium and large prints are made from a second reading of the RAW file. A fifth is asked for, and was given (2026-12-23), for a darkroom as sharp as the rest |
| RAW | Canon `.CR2`, 14-bit lossless, active area `132,40 5472 x 3648`, black about 2048 | Decode, colour and JPEG worked on the camera (2026-12-23, build `baf697f`) |
| Canon's rename | `RenameFile_Fut` crashes with a data abort (`ROMLOG`, 2026-12-23): the module's develop turned the camera off at *Saving* | Prints are kept in memory until they are complete and written once, straight to `.JPG`. Nothing is renamed or deleted. |
| Files in `A/DCIM` | CHDK's `platform/g7x2/notes.txt`: creating or deleting non-Canon files there may crash the camera | M-Film only reads `.CR2` files in `DCIM`. Roll logs are in `A/MFILM/ROLLS/`. |

Firmware version: take one **JPEG**, copy it to a computer unedited and read the Canon EXIF tag *Firmware Revision* (`exiftool -FirmwareRevision IMG_0001.JPG`). `1.01 rev 1.00` is 101a, `1.01 rev 2.00` is 101b.

## 1. Make the card start by itself (once per card)

Needed again only after the card is formatted. Use a card of **32 GB or less**, formatted in the camera. Larger cards are normally exFAT, and CHDK does not start by itself from exFAT (CHDK wiki; `platform/g7x/notes.txt` for the G7 X), although *Firm Update...* still works: a larger card has to be formatted as FAT32 on a computer first.

1. Copy `PS.FI2` from the CHDK 1.7.0 package `g7x2` `101a` (<https://mighty-hoernsche.de/trunk/>) to the card root, lock switch **unlocked**. The rest of the package is not needed; CHDK then shows *ERROR: MISSING MODULES*, which does not matter here.
2. Turn the camera on with the **Playback** button, **MENU**, last item, *Firm Update...*, confirm. CHDK starts.
3. **Wi-Fi** (`<ALT>`), **MENU**, *Miscellaneous Stuff* → *SD Card* → *Make Card Bootable...* → "Finished". Turn the camera off.

## 2. Put M-Film on the card

1. Copy everything in `MFilm-G7X-Mark-II-0.1.2-Full.zip` (about 40 MB unpacked) to the card root. Replace `DISKBOOT.BIN` and let the `MFILM` folder merge with the one that is there: rolls and prints in it stay. From a core before the four looks it is enough to copy `DISKBOOT.BIN` and `MFILM/DATA/FOSCOVER.BIN`, the films' labels (without that file *MLite* writes the names on plain labels).
2. From an older core, `MFILM/ART.BIN` and `MFILM/LUT` can be deleted; so can a `CHDK` folder and CHDK's text files. `PS.FI2` may stay: it is what section 1 needs after a format.
3. Slide the card's lock switch to **LOCK**. That is what makes the camera start from the card. M-Film and Canon can still save to it; a computer cannot until it is unlocked.

**Back to a plain Canon camera:** unlock the card, or use another one. (Canon's own Wi-Fi button works then, too.)

**The camera starts as a plain Canon with the card locked:** the card is exFAT, or section 1 did not finish.

**The camera starts with its LED blinking and Wi-Fi opens nothing:** the `MFILM/DATA` folder is missing or was not copied whole.

## 3. Fingers and keys

Touch what you see: buttons, names, canisters, rows, prints. Whatever moves follows the finger, and goes on a little when you let go. Canon's menu > **Touch Operation** has to be on (*Standard* or *Sensitive*); with it off, M-Film has its keys only.

| Finger | *Touchable* | *Dial* | *Classic* | *MLite* |
|---|---|---|---|---|
| Tap | A row, a canister (the middle one: its sample), a kind of film, a setting, a print | A name on the dial brings it to the middle; pages, kinds of film, the choice of a setting, a print | A row, a canister, a setting, the keys' names at the bottom | A row, a kind of film, beside the label: the next film; the keys' names at the bottom; a roll's box |
| Drag, fling | The shelf sideways, up or down: another kind of film; lists and prints: scroll | The dial; the canister up or down: one film; prints and choices: scroll | The shelf as in *Touchable*; lists: row by row | Sideways: the next film; lists: scroll |
| Sideways elsewhere | On the sheet of prints: another roll | On the left part: the next page | | |

In every look, on a print or a sample: sideways is the next one, down is back, a tap is the bar at the bottom (*Classic*: the print or the sheet). Beside a question is no.

While M-Film is open Canon's own screens do not feel the finger; while you shoot, the screen is Canon's, with its touch focus and shutter.

Every button on the screen names its key. The amber one is always **SET**; **RING** is the button beside the lens ring.

| Key | In M-Film | While shooting |
|---|---|---|
| **Wi-Fi** | Closes M-Film from any page (asks first during a develop) | Opens M-Film |
| **Half press**, **video** | Leaves for the camera at once | Canon |
| **SET** | The amber button: load, shoot, develop, view, yes | Winds the film on after a frame; opens the page of a finished roll. Otherwise Canon |
| **MENU** | Back; from the first page it closes M-Film | Canon |
| **RING** button | The second button: frames on a roll, finish the roll, all rolls, develop the marked rolls, delete (press twice). On Home (not *Dial*): Settings | Canon |
| **PLAYBACK** | Prints; a sample of a film | M-Film's prints (Settings > Advanced > *PLAY shows prints only*, off: Canon's playback) |
| Rear dial, lens ring | *Dial*: turn the dial. Else: move; on the films the lens ring is the kind of film | Canon |
| Left, right | *Dial*: Film, Darkroom, Prints, Settings. Else: move, change a setting. On a roll in *Classic*'s darkroom: left deletes, right develops again (both ask) | Canon |
| Up, down | *Dial*: the kind of film, the next print, the choice of a setting. Else: move; on the films: the kind of film. Hold **down** on a film: star it | Canon |

Canon's playback with *PLAY shows prints only* on: turn the camera on with the Playback button.

Four looks: Settings > **Look**, the first setting. In this order:

| Look | What it is | To the next look |
|---|---|---|
| **Touchable** (at first) | Big buttons, made for a finger | Home, **RING**, **right** |
| **Classic** | M-Film as on Canon EOS | Home, **RING**, **right** |
| **Dial** | One big dial for everything | **right** three times (*Settings*), **down** |
| **MLite** | The lightest: one film's label at a time on black, next to no animation | Home, **RING**, **SET**: a list of all four |

A look changes the pages only: films, rolls, prints and the other settings stay.

## 4. Print size

Settings > **Print size**. It counts for what is developed from then on; prints that are there already stay as they are, until their roll is developed again.

| Size | Pixels | A frame | A roll of 36 |
|---|---|---|---|
| **Small** (at first) | 720 x 480 | about 15 s | about 9 min |
| **Medium** | 1824 x 1216 | about 40 s | about 25 min |
| **Large** | 2736 x 1824 | about 70 s | about 42 min |

Only *Small* has been timed on a camera. After the first frame of a size, M-Film goes by how long that one took. Prints of every size have the lens put right: straight lines are straight, and the corners are not dark at the wide end. Prints made before this version get that with *Develop again*.

## 5. Test

Canon menu: image quality **RAW** or **RAW + JPEG**, *File Numbering* **Continuous**. Do the steps in order and stop at the first failure. If the camera hangs, take the battery out.

| # | Do | Pass |
|---|---|---|
| 1 | Turn the camera on | "M·FILM  WI-FI" shows in the top left corner for 3 seconds; the camera works as usual |
| 2 | Press **Wi-Fi** | The aperture opens on the name, then Home with its large buttons: right colours, nothing cut off, moves smoothly |
| 3 | **SET** (*Load film*), turn the rear dial to a film, **SET** | The shelf moves smoothly, the film winds in; `MFILM/ROLLS/ROLL_nnn.TXT`; nothing new in `DCIM` |
| 4 | Take a picture, **SET** to wind on, take another | The viewfinder's strip under LiveView; the frame count goes up; the camera focuses and shoots as usual |
| 5 | **Wi-Fi**, **SET** (the roll), **RING** (*Finish roll*), **SET** (*Develop now*) | The red light, as sharp as the other screens; each print appears while it develops; the camera stays on; `MFILM/PRINTS/<day>/` holds JPEGs of the size set that open on a computer |
| 6 | **PLAYBACK** | The prints; **SET** the sheet |
| 7 | Develop another roll, **MENU** during it | It asks, then stops; the rest can be developed later |
| 8 | Off, on, **Wi-Fi** | The same roll, frame count and settings |
| 9 | Look at the left edge of the screen in M-Film | Nothing of the right edge there. *Sharp screen* is on by itself; Settings > Advanced > *Screen colour* turns it off |
| 10 | Look along the shelf, change the language, shoot and develop | The prints come out, whatever was open before |
| 11 | A finger: push the shelf, tap a canister beside, tap **Load**; in the darkroom tap a print, swipe to the next, swipe down | What is under the finger moves with it, a tap hits what it points at, also at the edges; after M-Film has closed, Canon's touch focus works as before |
| 12 | Settings > *Look*: *Classic*, *Dial* and *MLite*, each with steps 3 to 6 and 11 again (in *MLite* **SET** finishes the roll) | Everything loaded, shot and developed before is there; no "Not enough memory"; in *MLite* the right label with each film, and the strip that comes out of it when it is loaded. Settings > *About* says 0.1.2 Full in every look |
| 13 | Delete one picture of a roll in Canon's playback, then develop the roll | *1 frame could not be developed*; afterwards the roll is with the prints and does not wait any more |
| 14 | A picture with the lens at its widest, with straight lines near the edges; develop it | No black corners, straight lines, the corners about as light as the middle |
| 15 | Settings > *Print size*: *Medium*, then *Large*, a frame or two of each, one of them held upright | The JPEGs are 1824 x 1216 and 2736 x 1824, upright on a computer; note how long a frame takes |
| 16 | **MENU** during a *Large* print, **SET** | It stops; that frame waits, and comes out whole when it is developed again |
| 17 | Shoot a video, zoom, Canon's menu, playback | All as on a plain Canon camera |

## What to send back

`MFILM/MFILM.LOG`, one print, and a photo of any screen that looks wrong. In the log: `READY after` is how long after power-on M-Film was ready, `film os: ... a second` how smooth it ran, `memory` lines how much was left, `dev: lens at` which lens values a print was put right with, `developed in` how long a frame took, `SCREEN` lines describe Canon's screen layer, `touch` how many fingers M-Film felt and whether Canon's touch driver runs.
