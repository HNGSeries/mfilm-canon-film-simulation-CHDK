# M-Film core on the G7 X, G5 X, G16, G15, S110, G1 X, SX50 HS, G12 and S95

**M-Film 0.1.5**, [Full](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5) for the **G7 X**, the **G16** and the **G15**, [Beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5-beta) for the other six: the [M-Film core](../chdk/core/README.md) that the [G7 X Mark II](G7XMARKII-TEST.md) has, for nine more PowerShots: turn the camera on, press one button, and M-Film is there. There is no CHDK menu and no module. Nothing is written into the camera itself; everything is on the SD card.

> **G7 X, G16 and G15: Full.** Earlier versions have worked for their owners: on a G7 X with firmware 1.00d ([#11](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/11)), on two G16, with 1.01c ([#9](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/9)) and 1.01a ([#17](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/17)), and on a G15 with 1.00b ([#16](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/16)). 0.1.5 itself has not run on a camera yet.
>
> **The other six: Beta.** On an S110 the develop stopped with "Not enough memory" ([#10](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/10)); since 0.1.4 M-Film gets by with less, which no real S110 has confirmed yet. The others have only run on a computer that plays the part of the camera. Use a spare SD card and copy your pictures off it first.

## 1. Your camera

| Camera | Firmware | Opens M-Film | Second button | Prints | Looks (the first one at first) | Card |
|---|---|---|---|---|---|---|
| **G7 X** | 1.00b, 1.00c, 1.00d | **Wi-Fi** | **RING FUNC.** | PLAYBACK | Classic, MLite | FAT32, 32 GB or less |
| **G5 X** | 1.00c, 1.01a - 1.01e, 1.10a | **Wi-Fi** (on the side) | **DISP.** | PLAYBACK | Classic, MLite | FAT32, 32 GB or less |
| **G16** | 1.00h, 1.01a, 1.01b, 1.01c | **S** (shortcut) | **\*** | PLAYBACK | Classic, MLite | FAT32, 32 GB or less |
| **G15** | 1.00b, 1.00e | **S** | **\*** | PLAYBACK | MLite, Classic | FAT32, 32 GB or less |
| **S110** | 1.01b, 1.02b, 1.03a | **RING FUNC.**, while shooting | **RING FUNC.** | PLAYBACK | MLite, Classic | FAT32, 32 GB or less |
| **G1 X** | 1.00e, 1.00f, 1.00g, 1.01a | **S** | **\*** | PLAYBACK | MLite, Classic | FAT32, 32 GB or less |
| **SX50 HS** | 1.00b, 1.00c | **S** | **DISP.** | PLAYBACK | MLite, Classic | FAT32, 32 GB or less |
| **G12** | 1.00c, 1.00e, 1.00f, 1.00g | **S** | **DISP.** | **\*** | MLite, Classic | FAT16, 2 GB or less |
| **S95** | 1.00e, 1.00h, 1.00i, 1.00k | **S** | **DISP.** | PLAYBACK | MLite, Classic | FAT16, 2 GB or less |

Firmware version: take one **JPEG**, copy it to a computer unedited and read the Canon EXIF tag *Firmware Revision* (`exiftool -FirmwareRevision IMG_0001.JPG`). `1.00 rev 2.00` is 1.00b: the first number after *rev* is the letter's place in the alphabet, in hexadecimal (`b.00` is k). Do not update Canon's firmware for this.

## 2. Install

Each camera has a zip of its own, `MFilm-G7X-0.1.5-Full.zip`, `MFilm-G16-0.1.5-Full.zip` and `MFilm-G15-0.1.5-Full.zip` on [the page of the Full version](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5), `MFilm-<camera>-0.1.5-Beta.zip` for the others on [the Beta's](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.5-beta), and `INSTALL-MFILM.txt` in it has these steps in the camera's own words.

1. **Let the card start the camera** (once per card, and again after a format). Copy your pictures off the card and format it in the camera.
   - **G5 X, G15, S110, G1 X, SX50 HS, G12, S95**, as on the G7 X Mark II: copy `PS.FI2` from the CHDK 1.7.0 "full" package for your camera and firmware (<https://mighty-hoernsche.de/trunk/>) to the card. Card unlocked, turn the camera on with **PLAYBACK**, **MENU**, last item, *Firm Update...*, confirm. CHDK starts. Press its `<ALT>` button (**S**; G5 X: **Wi-Fi**; S110: **PLAYBACK**), **MENU**, *Miscellaneous Stuff* → *SD Card* → *Make Card Bootable...* → "Finished". Turn the camera off.
   - **G7 X and G16** have no *Firm Update...* file for CHDK. On Windows [CHIMP](https://github.com/CHDKUtil/CHIMP/releases/) puts CHDK on the card and makes it start the camera; for a Mac or Linux see [the CHDK wiki](https://chdk.fandom.com/wiki/Prepare_your_SD_card).
2. **Copy M-Film**: the `MFILM` folder of the zip, and the `DISKBOOT.BIN` out of the folder of your firmware, both to the top level of the card. To update: the same; rolls and prints stay.
3. Slide the card's lock switch to **LOCK**. That is what makes the camera start from the card. M-Film and Canon still save to it.
4. Canon's menu: image quality **RAW** or **RAW + JPEG**, *File Numbering* **Continuous**.
5. Turn the camera on. "M·FILM" and the button that opens it show in the corner for 3 seconds. Press that button.

**Back to a plain Canon camera:** unlock the card, or use another one.

**Only a lamp blinks:** it is the `DISKBOOT.BIN` of another firmware. Take the battery out, unlock the card and copy the right one.

**The camera starts as a plain Canon with the card locked:** step 1 did not finish, or the card is exFAT (or, for the G12 and the S95, FAT32).

## 3. Keys

Every button on the screen names its key. The amber one is always **SET**.

| Key | In M-Film | While shooting |
|---|---|---|
| The one that opens it | Closes M-Film from any page (asks first during a develop). S110: it is the second button here | Opens M-Film |
| **Half press**, **video** | Leaves for the camera at once | Canon |
| **SET** | The amber button: load, shoot, develop, view, yes | Winds the film on after a frame; opens the page of a finished roll. Otherwise Canon |
| **MENU** | Back; from the first page it closes M-Film | Canon |
| The second button | Frames on a roll, finish the roll, develop the marked rolls, delete (press twice). On Home: Settings | Canon |
| **PLAYBACK** (G12: **\***) | Prints; a sample of a film | M-Film's prints (Settings > Advanced > *PLAY shows prints only*, off: Canon's playback). The G12's is always Canon's |
| Rear dial, left, right, up, down | Move; change a setting; up and down on the films: the kind of film. Hold **down** on a film: star it | Canon |

Canon's playback: turn the camera on with the PLAYBACK button.

Two looks: Settings > **Look**. *Classic* is M-Film as on Canon EOS, *MLite* the lightest: one film's label at a time on black. Films, rolls and prints are the same in both.

## 4. Print size

| | G7 X, G5 X | G1 X | G16, G15, S110, SX50 HS | G12, S95 |
|---|---|---|---|---|
| **Small** (at first) | 720 x 480 | 720 x 480 | 720 x 480 | 720 x 480 |
| **Medium** | 1824 x 1216 | 1450 x 967 | 1333 x 888 | 1216 x 810 |
| **Large** | 2736 x 1824 | 2176 x 1450 | 2000 x 1333 | 1824 x 1216 |

How long a frame takes: a G15 took 18 s for a small one, 61 s for a medium and 109 s for a large one, a G16 20 to 23 s for a small one. For the others it is a guess until the first one is done. Canon's histogram and electronic level, if they are on, stay on the screen over the darkroom: put them away with **DISP.** before you open M-Film. On the G15 that probably makes the develop faster, too ([#16](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/16)). Prints are 3:2 like film: a 4:3 camera's are the middle of its picture.

## 5. What is not there

- **G7 X, G5 X: the touch screen.** M-Film has its keys only, and without a finger there are no *Touchable* and *Dial* looks. **You can help:** open M-Film, draw a finger slowly from the top left to the bottom right corner three times, close M-Film and send us `MFILM/MFILM.LOG`. What we need is in its `touch:` lines.
- **S95: colours in the viewfinder's strip.** The camera leaves no colours of its own free, so it is grey there. M-Film's pages are in full colour.
- **G16, G15, SX50 HS, G12, S95: dark corners.** Bent lines are put right in every print, on all nine; the darker corners at the wide end only on the others, because nobody has measured them for these lenses.

## 6. Test

Do the steps in order and stop at the first failure. If the camera hangs, take the battery out.

| # | Do | Pass |
|---|---|---|
| 1 | Turn the camera on | "M·FILM" and the button in the top left corner for 3 seconds; the camera works as usual |
| 2 | Press the button | Home: right colours, nothing cut off |
| 3 | **SET** (*Load film*), choose a film, **SET** | The film is loaded; `MFILM/ROLLS/ROLL_nnn.TXT` |
| 4 | Take a picture, **SET** to wind on, take another | The viewfinder's strip under LiveView; the frame count goes up; the camera focuses and shoots as usual |
| 5 | Open M-Film, **SET** (the roll), finish it, **SET** (*Develop now*) | The red light; the camera stays on; `MFILM/PRINTS/<day>/` holds JPEGs that open on a computer |
| 6 | Open M-Film, **PLAYBACK** (G12: **\***) | The prints |
| 7 | Off, on, open M-Film | The same roll, frame count and settings |
| 8 | Settings > *Look*: the other one, with steps 3 to 6 again | Everything is there; no "Not enough memory" |
| 9 | Settings > *Print size*: *Medium*, then *Large*, a frame of each | JPEGs of the sizes in section 4; note how long a frame takes |
| 10 | Shoot a video, zoom, Canon's menu, playback | All as on a plain Canon camera, in Canon's own colours |

Then send `MFILM/MFILM.LOG`, one print, and a photo of any screen that looks wrong: [camera test report](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml). In the log, `memory` lines say how much was left, `developed in` how long a frame took, `camera at developing` whether the camera was ready to shoot or playing pictures meanwhile, and the battery's voltage, and `the camera wrote` that Canon uses memory we thought was free: please send that one in any case.

## 7. IXUS 185 (ELPH 185): a test build, not released

The IXUS 185 writes **no RAW**, so M-Film develops its JPEGs (`chdk/core/fos_jsrc.inc`): a quarter of the picture each way, linear again, through the same film as a RAW. Built from CHDK's port `ixus185_elph185`, which is an early alpha (Canon firmware **1.00a** only).

| Firmware | Opens M-Film | Second button | Prints | Looks | Card |
|---|---|---|---|---|---|
| 1.00a | **Auto Zoom** (bottom left) | **Auto Zoom** ("A.ZOOM") | PLAYBACK | MLite, Classic | FAT32, 32 GB or less |

- Install as for the S110 (section 2): `PS.FI2`, *Firm Update...*, CHDK's `<ALT>` is **PLAYBACK**, *Make Card Bootable...*, then the zip, card locked. Canon's menu: the largest JPEG (L), finest quality; shoot in P.
- MENU on the first page closes M-Film; the movie button and a half press always leave for the camera.
- Prints are Small (720 x 480) only: a JPEG is already toned and clipped by the camera, there is nothing for a bigger print to gain.
- First run (2026-12-30, 22cc1e9 by its log): the greeting came up as a black box while Canon played a picture, then the camera hung and switched itself off. Since 89006cb, which does open, nothing of the camera's EXMEM is kept from the start (M-Film borrows 3 MB while it is open), solid colours are marked as Canon's own palette has them, and what may stop the camera is tried once: `MFILM/*.TRY` says what was begun, and a thing that did not come through is left alone the next time. The cause itself is not proven.
- It draws in Canon's own colours, so films' and prints' colours on the camera's screen are only near the real ones; the print files are right. Nobody knows yet where Canon loads its palette.
- 2026-12-30, 9dc9fb6: opens, loads a film, shoots and counts frames. Developing ended with "out of memory": the kinds of EXMEM have spaces after their names on this camera, so the block to borrow was not found, and Canon's heap has 1.9 MB in one piece where 2 MB are needed.
- Not known: whether the borrowed block is left alone by Canon, how long a frame takes.
- After a run, send `MFILM/MFILM.LOG`, `ROMLOG*.LOG` (Canon's own note of why it stopped) and a photo of the screen.
