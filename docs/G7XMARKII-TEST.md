# G7 X Mark II: M-Film core, install and camera test

The **M-Film core** ([chdk/core](../chdk/core/README.md)) for the **Canon PowerShot G7 X Mark II**: turn the camera on, press **Wi-Fi**, and M-Film is there. It replaces the CHDK package and `MFILM.FLT` on this camera. Nothing is written into the camera itself; everything is on the SD card.

## What we know about the camera

| Item | G7 X Mark II | What it means for M-Film |
|---|---|---|
| Firmware | The core is built for 1.01a and 1.01b (CHDK's `101a` build). CHDK also has 110b (BETA) and 120a (ALPHA) | Other firmware needs its own build; the core refuses to start on it. **Do not update Canon's firmware**: 1.2.0 is the least tested CHDK build and nobody on the CHDK forum has managed to roll this camera back. |
| Processor / OS | DIGIC 7, DryOS r58, Thumb-2 armv7-a | |
| RAM (measured 2026-12-23) | ARAM 136 KB, a 4 MB EXMEM heap, Canon's heap about 1,300 KB free | Mode B (`720 x 480`) with plenty to spare |
| RAW | Canon `.CR2`, 14-bit lossless, active area `132,40 5472 x 3648`, black about 2048 | Decode, colour and JPEG worked on the camera (2026-12-23, build `baf697f`) |
| Canon's rename | `RenameFile_Fut` crashes with a data abort (`ROMLOG`, 2026-12-23): the module's develop turned the camera off at *Saving* | Prints are written once, straight to `.JPG`. Nothing is renamed or deleted. |
| Files in `A/DCIM` | CHDK's `platform/g7x2/notes.txt`: creating or deleting non-Canon files there may crash the camera | M-Film only reads `.CR2` files in `DCIM`. Roll logs are in `A/MFILM/ROLLS/`. |

Firmware version: take one **JPEG**, copy it to a computer unedited and read the Canon EXIF tag *Firmware Revision* (`exiftool -FirmwareRevision IMG_0001.JPG`). `1.01 rev 1.00` is 101a, `1.01 rev 2.00` is 101b.

## 1. Make the card start by itself (once per card)

Needed again only after the card is formatted. Use a card of **32 GB or less**, formatted in the camera. Larger cards are normally exFAT, and CHDK does not start by itself from exFAT (CHDK wiki; `platform/g7x/notes.txt` for the G7 X), although *Firm Update...* still works: a larger card has to be formatted as FAT32 on a computer first.

1. Copy `PS.FI2` from the CHDK 1.7.0 package `g7x2` `101a` (<https://mighty-hoernsche.de/trunk/>) to the card root, lock switch **unlocked**. The rest of the package is not needed; CHDK then shows *ERROR: MISSING MODULES*, which does not matter here.
2. Turn the camera on with the **Playback** button, **MENU**, last item, *Firm Update...*, confirm. CHDK starts.
3. **Wi-Fi** (`<ALT>`), **MENU**, *Miscellaneous Stuff* → *SD Card* → *Make Card Bootable...* → "Finished". Turn the camera off.

## 2. Put M-Film on the card

1. Copy everything in `MFilm-G7X2-core-<hash>.zip` to the card root and replace `DISKBOOT.BIN`.
2. A `CHDK` folder and CHDK's text files from before can be deleted. `PS.FI2` may stay: it is what section 1 needs after a format.
3. Slide the card's lock switch to **LOCK**. That is what makes the camera start from the card. M-Film and Canon can still save to it; a computer cannot until it is unlocked.

**Back to a plain Canon camera:** unlock the card, or use another one. (Canon's own Wi-Fi button works then, too.)

**The camera starts as a plain Canon with the card locked:** the card is exFAT, or section 1 did not finish.

## 3. Test

Canon menu: image quality **RAW** or **RAW + JPEG**, *File Numbering* **Continuous**. Do the steps in order and stop at the first failure. If the camera hangs, take the battery out.

| # | Do | Pass |
|---|---|---|
| 1 | Turn the camera on | "M-Film: press Wi-Fi" shows in the top left corner for 3 seconds; the camera works as usual |
| 2 | Press **Wi-Fi** | Home at once, right colours, nothing cut off; the build id at the bottom |
| 3 | *New film*, arrows, **SET** | `MFILM/ROLLS/ROLL_nnn.TXT`; nothing new in `DCIM` |
| 4 | Half press the shutter, take 3 pictures | M-Film closes by itself and the camera focuses and shoots |
| 5 | **Wi-Fi**, *Darkroom*, the roll | Three frames with pictures |
| 6 | A frame, **SET** | The print appears while it develops, then *Saved*; the camera stays on; `MF_rrffS.JPG` (720 x 480) opens on a computer |
| 7 | The same frame again, **SET** | The print, full screen |
| 8 | Develop, **MENU** (*Stop*), **SET** | Back to the contact sheet, no file for that frame |
| 9 | Develop five frames in a row | No hang; `MFILM.LOG` has five `OK` lines |
| 10 | Off, on, **Wi-Fi** | The same roll and frame count |
| 11 | Shoot a video, play pictures, zoom, menu | All as on a plain Canon camera |

## What to send back

`MFILM/MFILM.LOG`, one print, and a photo of any screen that looks wrong. In the log: `READY ms` is how long after power-on M-Film was ready, `TIME develop-ms` how long a develop took, `SCREEN` lines describe Canon's screen layer for a sharper M-Film screen later.
