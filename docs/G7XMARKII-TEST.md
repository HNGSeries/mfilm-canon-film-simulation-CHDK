# G7 X Mark II: M-Film core, install and camera test

The **M-Film core** ([chdk/core](../chdk/core/README.md)) for the **Canon PowerShot G7 X Mark II**: turn the camera on, press **Wi-Fi**, and M-Film is there. It replaces the CHDK package and `MFILM.FLT` on this camera. Nothing is written into the camera itself; everything is on the SD card.

## What we know about the camera

| Item | G7 X Mark II | What it means for M-Film |
|---|---|---|
| Firmware | The core is built for 1.01a and 1.01b (CHDK's `101a` build). CHDK also has 110b (BETA) and 120a (ALPHA) | Other firmware needs its own build; the core refuses to start on it. **Do not update Canon's firmware**: 1.2.0 is the least tested CHDK build and nobody on the CHDK forum has managed to roll this camera back. |
| Processor / OS | DIGIC 7, DryOS r58, Thumb-2 armv7-a | |
| RAM (measured 2026-12-23) | ARAM 136 KB, a 4 MB EXMEM heap, Canon's heap about 1,300 KB free | Small prints (`720 x 480`); the film OS and its darkroom are fitted into 4 MB. A fifth is asked for, for a darkroom as sharp as the rest (not tried on the camera yet) |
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

1. Copy everything in `MFilm-G7X2-core-<hash>.zip` (about 40 MB unpacked) to the card root. Replace `DISKBOOT.BIN` and let the `MFILM` folder merge with the one that is there: rolls and prints in it stay.
2. From an older core, `MFILM/ART.BIN` and `MFILM/LUT` can be deleted; so can a `CHDK` folder and CHDK's text files. `PS.FI2` may stay: it is what section 1 needs after a format.
3. Slide the card's lock switch to **LOCK**. That is what makes the camera start from the card. M-Film and Canon can still save to it; a computer cannot until it is unlocked.

**Back to a plain Canon camera:** unlock the card, or use another one. (Canon's own Wi-Fi button works then, too.)

**The camera starts as a plain Canon with the card locked:** the card is exFAT, or section 1 did not finish.

**The camera starts with its LED blinking and Wi-Fi opens nothing:** the `MFILM/DATA` folder is missing or was not copied whole.

## 3. Fingers and keys

Touch what you see: buttons, names, canisters, rows, prints. Whatever moves follows the finger, and goes on a little when you let go. Canon's menu > **Touch Operation** has to be on (*Standard* or *Sensitive*); with it off, M-Film has its keys only.

| Finger | *Dial* | *Classic* |
|---|---|---|
| Tap | A name on the dial brings it to the middle; the pages at the bottom, the kinds of film at the top, the choice of a setting, a print | A row, a canister (the middle one: its sample photograph), a kind of film, a setting (a switch turns, the others open their choices), a print |
| Drag, fling | The dial; the canister up or down: one film; the prints and choices: scroll | The shelf sideways, up or down: another kind of film; lists and prints: scroll |
| Sideways on the left part | The next page | On the sheet of prints: another roll |
| On a print or a sample, both looks | Sideways: the next one. Down: back. Tap: the bar at the bottom | The same |
| On a question, both looks | Beside it: no | The same |

While M-Film is open Canon's own screens do not feel the finger; while you shoot, the screen is Canon's, with its touch focus and shutter.


Every button on the screen names its key. The amber one is always **SET**; **RING** is the button beside the lens ring.

| Key | In M-Film | While shooting |
|---|---|---|
| **Wi-Fi** | Closes M-Film from any page (asks first during a develop) | Opens M-Film |
| **Half press**, **video** | Leaves for the camera at once | Canon |
| **SET** | The amber button: load, shoot, develop, view, yes | Winds the film on after a frame; opens the page of a finished roll. Otherwise Canon |
| **MENU** | Back; from the first page it closes M-Film | Canon |
| **RING** button | The second button: frames on a roll, finish the roll, all rolls, delete (press twice). In *Classic* from Home: Settings | Canon |
| **PLAYBACK** | Prints; a sample of a film | M-Film's prints (Settings > Advanced > *PLAY shows prints only*, off: Canon's playback) |
| Rear dial, lens ring | *Dial*: turn the dial. *Classic*: move, zoom | Canon |
| Left, right | *Dial*: Film, Darkroom, Prints, Settings. *Classic*: move; left on Home: the roll in the camera | Canon |
| Up, down | *Dial*: the kind of film, the next print, the choice of a setting. *Classic*: move. Hold **down** on a film: star it | Canon |

Canon's playback with *PLAY shows prints only* on: turn the camera on with the Playback button.

Two looks: Settings > **Look**, *Dial* or *Classic*.

- To *Classic*: **right** three times (Settings; *Look* is the first), **SET**.
- Back to *Dial*: on Home **RING** (Settings), **SET** on *Look*.

## 4. Test

Canon menu: image quality **RAW** or **RAW + JPEG**, *File Numbering* **Continuous**. Do the steps in order and stop at the first failure. If the camera hangs, take the battery out.

| # | Do | Pass |
|---|---|---|
| 1 | Turn the camera on | "M·FILM  WI-FI" shows in the top left corner for 3 seconds; the camera works as usual |
| 2 | Press **Wi-Fi** | The aperture opens on the name, then the films beside the dial: right colours, nothing cut off, moves smoothly |
| 3 | Turn the rear dial or the lens ring to a film, **SET** | The canister changes with the name, the film winds in; `MFILM/ROLLS/ROLL_nnn.TXT`; nothing new in `DCIM` |
| 4 | Take a picture, **SET** to wind on, take another | The viewfinder's strip under LiveView; the frame count goes up; the camera focuses and shoots as usual |
| 5 | **Wi-Fi**, **RING** twice (*Finish roll*), **right** (*Darkroom*), **SET** (*Develop*) | The red light, as sharp as the other screens; each print appears while it develops; the camera stays on; `MFILM/PRINTS/<day>/` holds 720 x 480 JPEGs that open on a computer |
| 6 | **PLAYBACK** | The prints; **SET** the sheet, lens ring zooms |
| 7 | Develop another roll, **MENU** during it | It asks, then stops; the rest can be developed later |
| 8 | Off, on, **Wi-Fi** | The same roll, frame count and settings |
| 9 | Look at the left edge of the screen in M-Film | Nothing of the right edge there. *Sharp screen* is on by itself; Settings > Advanced > *Screen colour* turns it off |
| 10 | Look along the shelf, change the language, shoot and develop | The prints come out, whatever was open before |
| 11 | A finger: turn the dial, tap a name, tap **Load**; in the darkroom tap a print, swipe to the next, swipe down | What is under the finger moves with it, a tap hits what it points at, also at the edges; after **Shoot**, Canon's touch focus works as before |
| 12 | Settings > *Look*: *Classic*. Steps 3 to 6 and 11 again | Home, the shelf and the darkroom with large buttons; everything loaded, shot and developed before is there |
| 13 | Shoot a video, zoom, Canon's menu, playback | All as on a plain Canon camera |

## What to send back

`MFILM/MFILM.LOG`, one print, and a photo of any screen that looks wrong. In the log: `READY after` is how long after power-on M-Film was ready, `film os: ... a second` how smooth it ran, `memory` lines how much was left, `SCREEN` lines describe Canon's screen layer, `touch` how many fingers M-Film felt and whether Canon's touch driver runs.
