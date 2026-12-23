# G7 X Mark II camera test plan

The first run of M-Film CHDK on a **Canon PowerShot G7 X Mark II** (DIGIC 7). Nothing here has run on this camera yet. Do the steps in order, stop at the first failure, and keep `MFILM/MFILM.LOG`, `MFILM/PROBE.LOG` and a phone photo of the screen.

## What we know before the camera arrives

Checked against the CHDK trunk source (1.7.0, `platform/g7x2`, Feb 2026):

| Item | G7 X Mark II | What it means for M-Film |
|---|---|---|
| CHDK firmware builds | 101a, 101b (runs the 101a build), 110b: **BETA**. 120a: **ALPHA** | Canon calls them 1.0.1, 1.1.0 and 1.2.0. **Do not update Canon's firmware**: 1.2.0 is the least tested CHDK build and nobody on the CHDK forum has managed to roll this camera back. |
| Processor / OS | DIGIC 7, DryOS r58, Thumb-2 armv7-a | `d7` build, folder `DIGIC7_G7XMARKII` in the zip |
| RAM | CHDK uses ARAM (136 KB) and a 4 MB EXMEM heap on this camera | Expect Mode B (`720 x 480`) with plenty to spare. The S95 EXMEM borrow should never be needed. |
| RAW | Canon `.CR2`, 14-bit lossless, unsliced, active area `132,40 5472 x 3648`, black about 2048 | Already developed on a PC from a real G7 X Mark II CR2 (`architecture-s-prototype.md`, section 8). |
| Screen | CHDK bitmap 360 x 240 RGBA on the LCD, 480 x 270 on HDMI | Same grid M-Film draws. Test on the LCD, not HDMI. |
| Keys | Up, Down, Left, Right, SET, MENU, rear dial; no Erase button. ALT = **Wi-Fi** button by default (Playback or Video can be chosen in the CHDK menu) | M-Film uses only the arrows, SET, MENU and the dial. |
| Known CHDK problem | `platform/g7x2/notes.txt`: creating or deleting non-Canon files in the `A/DCIM` image folders may crash the camera (`fopen`/`fwrite`/`remove`; `open`/`write`/`close` appear safe) | The `d7` build writes **nothing** in `A/DCIM`: roll logs go to `A/MFILM/ROLLS/`. The probe never writes its test roll on this camera, even with `t=1`. M-Film only reads `.CR2` files in `DCIM`. |

## 0. Before you start

- An empty SD card of **32 GB or less**, formatted **in the camera**. No pictures you need on it.
- Battery fully charged. Camera clock set.
- Canon menu: image quality **RAW** or **RAW + JPEG**; *File Numbering* **Continuous**.
- Find the firmware version: take one **JPEG**, copy it to a computer unedited, and read the Canon EXIF tag *Firmware Revision* (`exiftool -FirmwareRevision IMG_0001.JPG`). `1.01 rev 1.00` is 101a, `1.01 rev 2.00` is 101b, `1.10 rev 2.00` is 110b, `1.20 rev 1.00` is 120a. Any other value: stop. The Canon menu may not show the version.

## 1. Install CHDK

1. On a computer, download the CHDK 1.7.0 **full** package for `g7x2` and your firmware from <https://mighty-hoernsche.de/trunk/> (101a and 101b → `101a`, 110b → `110b`, 120a → `120a`). Note the build number.
2. Unzip it to the root of the card. `PS.FI2` and the `CHDK` folder must be at the top level. Leave the card's lock switch **unlocked**.
3. With the camera off, turn it on with the **Playback** button (not ON/OFF), press **MENU**, go to the last item, *Firm Update...*, and confirm. If the item is missing, set the mode dial to **P** and try again. This only loads CHDK into RAM: Canon's firmware is not changed, and it must be repeated every time the camera is turned on. Making the card start CHDK by itself is for later.

**Pass:** the CHDK splash shows, and pressing **Wi-Fi** shows `<ALT>`. Press Wi-Fi again to leave ALT.

## 2. Copy M-Film

Copy everything inside `DIGIC7_G7XMARKII/` of the M-Film zip to the card root (`CHDK/MODULES/MFILM.FLT`, `CHDK/SCRIPTS/MFILMPRB.LUA`). Optional: the `MFILM/LUT/` folder of the films zip.

## 3. Probe (`MFILMPRB.LUA`, leave `t=0`)

Run it once in Playback and once in shooting mode (ALT → SET → *Load script from file* → `MFILMPRB.LUA`, then the shutter button).

**Pass:** no error, `MFILM/PROBE.LOG` has two blocks with `platform = g7x2`, your firmware, `s_verdict = MODE_B_STREAMING_720x480`, and nothing new in `DCIM`.

## 4. Open M-Film

ALT → MENU → *Miscellaneous Stuff* → *Tools* → *M-Film*.

**Pass:** the Home screen is readable (right colours, nothing cut off), the bottom line reads `M-Film 0.1.0-alpha.1 d7 <hash>`, MENU closes it, and `MFILM.LOG` starts with `START ... g7x2 <fw> CHDK 1.7.0-<build> rolls A/MFILM/ROLLS`.

## 5. Load a film

*Load film* → any film → 24 or 36.

**Pass:** `MFILM/ROLLS/ROLL_001.TXT` exists, **nothing new in `DCIM`**, and the camera keeps working when you leave ALT and take a picture.

## 6. Shoot, then open M-Film again

Take 3 RAW pictures outside ALT mode, then open M-Film.

**Pass:** the frame count on screen is 3, `ROLL_001.TXT` lists the three `IMG_nnnn.CR2` names, `MFILM.LOG` has a `SYNC` line.

## 7. Develop one frame (Size S)

*Darkroom* → the roll → one frame → S.

**Pass:** progress reaches 100 %, `MFILM/PRINTS/R001/MF_0101S.JPG` opens on a computer (720 x 480, colours sensible), `MFILM.LOG` has a `MEM` line and a result line. Note how many seconds it took.

## 8. Stress (only if 1 to 7 passed)

- Develop the same frame again (the old print is swapped out, no `.TMP` or `.OLD` left).
- Start a develop, press MENU (*Stop*), then SET: nothing saved, no `.TMP` left.
- Load a second film (SET *End and load*): roll 1 gets its `# rewound` footer, `ROLL_002.TXT` appears in `MFILM/ROLLS/`.
- Turn the camera off, load CHDK again (section 1, step 3), open M-Film: the roll in the camera is still roll 2.

## What to send back

`MFILM/MFILM.LOG`, `MFILM/PROBE.LOG`, `MFILM/ROLLS/*.TXT`, one print, the CHDK build number, the firmware version, and a photo of any screen that looks wrong. If the camera hangs: take the battery out, then copy the card before trying again.
