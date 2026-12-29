# Testing the old module, M-Film CHDK 0.1.2 Beta

> **There is a newer M-Film.** For the G7 X and G16 take [0.1.4 Full](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.4), for the G5 X, G15, S110, G1 X, SX50 HS, G12 and S95 [0.1.4 Beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.4-beta): the whole M-Film, started with one button, without CHDK's menus. Its guide is [POWERSHOTS.md](POWERSHOTS.md). This page is about the module in CHDK's menu that came before it. A G7 X Mark II with firmware 1.10 or 1.20 still has only this one.

Thank you for testing. **No camera has finished a develop with this module yet.** Testers of the version before it could open M-Film, load a film and count frames; then the develop stopped, on the S95 for lack of memory ([#2](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/2)) and on the G15 while saving ([#5](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/5)). This version has a fix for each, checked on a PC only. The log files and your notes are how we find out what happened, so please follow the steps in order and write down what you see.

> **PowerShot G7 X Mark II with firmware 1.01:** this guide is not for you. That camera has its own version, [0.1.4 Full](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.4), without CHDK's menus: [G7XMARKII-TEST.md](G7XMARKII-TEST.md).

## Contents

1. [Before you start](#1-before-you-start)
2. [Check your camera model and firmware](#2-check-your-camera-model-and-firmware)
3. [Install](#3-install)
4. [Run the probe script](#4-run-the-probe-script)
5. [Test steps, from least to most risky](#5-test-steps-from-least-to-most-risky)
6. [What to send us](#6-what-to-send-us)
7. [If something goes wrong](#7-if-something-goes-wrong)
8. [Uninstall](#8-uninstall)
9. [Known limits of this test build](#9-known-limits-of-this-test-build)

---

## 1. Before you start

- **Use a spare SD card.** Do not test on the card that holds pictures you care about.
- **Back up first.** If you must use a card that already has pictures, copy every file on it to your computer before you start, and check that the copy opens.
- **Charge the battery fully.** A develop step reads a whole RAW file and may take a while on older cameras.
- **You need:**
  - one of the ten supported cameras (table in section 2)
  - a computer with an SD card reader
  - a phone to take photos of the camera screen
  - about 30 minutes
- **Risk.** M-Film only *reads* your pictures. It writes only its own files: the `MFILM` folder, roll logs (`ROLL_nnn.TXT`) and developed prints. Still, this is untested software running inside the camera. It may hang or show errors. Use it at your own risk.

## 2. Check your camera model and firmware

M-Film needs **CHDK 1.7.0** ("trunk" / development build, "full" package) made for your exact camera **and** firmware version. This release was checked against CHDK 1.7.0 build 6358. The trunk page offers only its newest build, so you may get a later 1.7.0 build. A later 1.7.0 build should load the module, but that is not checked: if CHDK refuses to load M-Film, please report the CHDK build number you used. CHDK 1.6.x (the "stable" build) does **not** work: CHDK refuses to load this module there.

1. Find your firmware version. The CHDK wiki (chdk.fandom.com) explains how for each camera. A common way is the `ver.req` method described there.
2. Find your camera and firmware in this table. If your firmware is not listed, stop here and tell us in a report; do not try another camera's build.

| Camera | Firmware versions with a CHDK 1.7.0-6358 build | M-Film folder in the zip |
|---|---|---|
| G7 X | 100b, 100c, 100d | `DIGIC6_G7X_G5X_G16` |
| G7 X Mark II | 110b, 120a (CHDK marks 110b BETA and 120a ALPHA). **With 101a or 101b use [0.1.4 Full](G7XMARKII-TEST.md) instead** | `DIGIC7_G7XMARKII_FW110B_120A` |
| G5 X | 100c, 101a, 101b, 101c, 101d, 101e, 110a | `DIGIC6_G7X_G5X_G16` |
| G16 | 100h, 101a, 101b, 101c | `DIGIC6_G7X_G5X_G16` |
| G15 | 100b, 100e | `DIGIC4-5_G12_S95_G15_S110_G1X_SX50HS` |
| S110 | 101b, 102b, 103a | `DIGIC4-5_G12_S95_G15_S110_G1X_SX50HS` |
| G1 X | 100e, 100f, 100g, 101a | `DIGIC4-5_G12_S95_G15_S110_G1X_SX50HS` |
| SX50 HS | 100b, 100c | `DIGIC4-5_G12_S95_G15_S110_G1X_SX50HS` |
| G12 | 100c, 100e, 100f, 100g | `DIGIC4-5_G12_S95_G15_S110_G1X_SX50HS` |
| S95 | 100e, 100h, 100i, 100k | `DIGIC4-5_G12_S95_G15_S110_G1X_SX50HS` |

3. Write down: camera model, firmware version. You will need both for the report.

## 3. Install

### 3.1 Download

- M-Film test build: `mfilm-chdk-0.1.2-beta.zip` from the [v0.1.2-beta release page](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases/tag/v0.1.2-beta).
- Film looks (optional): `mfilm-chdk-0.1.2-beta-films.zip` from the same page (see section 3.3).
- Check the download. Each zip has a `.sha256` file next to it on the release page with its SHA-256. Inside each zip, `SHA256SUMS.txt` lists the SHA-256 of every file.
- CHDK 1.7.0, "full" package, for your camera and firmware: <https://mighty-hoernsche.de/trunk/>. Note the build number it shows (for example 6358); you will need it for the report.

### 3.2 Install CHDK

1. Install CHDK 1.7.0 on the spare card the way the CHDK documentation for your camera describes.
2. Turn the camera on and check that CHDK starts (you see the CHDK logo at start-up).

**Expected:** CHDK starts and its ALT mode works (press your camera's ALT button; `<ALT>` appears on the screen). On the G7 X Mark II the ALT button is the **Wi-Fi** button unless you changed it in the CHDK menu.

### 3.3 Copy M-Film to the card

1. Turn the camera off and put the card in your computer.
2. Open the zip and copy **everything inside your camera's folder** (see the table in section 2) to the top level (root) of the card. The `CHDK` folder merges with the one already there.
3. Check that the card now has:

```
CHDK/MODULES/MFILM.FLT
CHDK/SCRIPTS/MFILMPRB.LUA
```

**Film looks (optional).** The main zip has no film look tables, so every film develops as a neutral print. To test the looks, also copy the `MFILM` folder of `mfilm-chdk-0.1.2-beta-films.zip` to the root of the card. Afterwards the card also has `MFILM/LUT/LOOK00.LUT` to `MFILM/LUT/LOOK07.LUT`. The `INSTALL.txt` in that zip lists which film uses which table. A missing table gives a neutral print; a damaged one stops the develop with an error, so copy the files unchanged.

### 3.4 Camera settings

- Set image quality to **RAW** or **RAW + JPEG**. M-Film counts and develops Canon RAW (`.CR2`) files only. JPEG-only pictures and CHDK's own DNG files are not counted.
- Check that the camera clock is set correctly. Frame times in the roll log come from the picture files' dates.

## 4. Run the probe script

The probe is a small CHDK script (`MFILMPRB.LUA`). It only measures the camera (model, firmware, free memory) and writes a log. It does not change your pictures. Run it **twice**: once in Playback mode and once in Record (shooting) mode.

1. Enter CHDK ALT mode (your camera's ALT button).
2. Press **SET** to open the script menu, choose **Load script from file**, and pick `MFILMPRB.LUA`.
3. **Leave its settings as they are.** In particular, keep the test-roll option off (`t=0`). With `t=1` the script writes a dummy `ROLL_001.TXT` into your photo folder; if you turned it on by mistake, delete that file after testing (on a computer). On the G7 X Mark II the script never writes that file, even with `t=1`.
4. **Playback run:** switch the camera to Playback, and start the script with the shutter button while still in ALT mode. Wait until it ends.
5. **Record run:** switch the camera to shooting mode and run the script again the same way.

**Expected:**

- The script finishes without an error message and the camera keeps working.
- The card has `MFILM/PROBE.LOG`. Its first line shows the M-Film build, family, model, firmware and CHDK build. There is one block of results per run (two in total).

If the script shows an error or the camera hangs, stop here, take a photo of the screen, and send a report (section 6).

## 5. Test steps, from least to most risky

Do the steps in order. After each step, note **pass** or **fail**. If a step fails, take a photo of the screen, stop, and send a report. Do not continue to the riskier steps.

### Step 1: Open the M-Film menu

1. Enter ALT mode, press **MENU** (CHDK menu), then go to **Miscellaneous → Tools → M-Film**.
   If M-Film is somewhere else on your camera, note where you found it in your report.
2. Look at the Home screen.

**Expected:**

- M-Film opens and shows its Home screen.
- The bottom of the screen shows the build line, for example `M-Film 0.1.2 Beta d6 <build id>`. **Copy this line exactly into your report.**
- Pressing **MENU** closes M-Film and returns to CHDK.
- `MFILM/MFILM.LOG` now exists on the card, starting with a `START` line (M-Film build, camera, firmware, CHDK build).

**Fail if:** "module not found" or a load error, the camera hangs or restarts, or the screen is unreadable (wrong colours, garbage).

### Step 2: Load a film

1. Open M-Film (Step 1).
2. Choose **Load film**, pick any film, and choose **24** or **36** exposures.
3. Close M-Film with **MENU**.

**Expected:**

- M-Film confirms the loaded film and exposure count.
- A roll log `ROLL_nnn.TXT` appears in the photo folder (`DCIM/<folder>/`) next to your pictures. **G7 X Mark II:** it appears in `MFILM/ROLLS/` instead, and nothing new appears in `DCIM`.
- No existing picture is changed or deleted.

### Step 3: Shoot and check the frame count

1. With M-Film closed, take **3 to 5 RAW pictures**.
2. Open M-Film again.

**Expected:**

- The frame count is **not** shown while you shoot. This is normal in this build.
- When M-Film opens, every RAW picture taken since the film was loaded is added to the roll, up to the roll's exposures. The count on screen matches the number of RAW pictures you took.
- `MFILM.LOG` has a `SYNC` line for this.

**Note** the count on screen and the number of pictures you took.

### Step 4: Develop one frame at size S

1. In M-Film, go to **Darkroom**, pick the roll and one frame.
2. Develop it at size **S**. (Sizes M and L are locked and show "IN DEV"; this is expected.)
3. **Time it** with your phone, from pressing develop to seeing the result.

**Expected:**

- A progress indication, then the print is saved as `MFILM/PRINTS/Rnnn/MF_rrffS.JPG`.
- The print is 720 x 480 pixels, or 540 x 360 when the camera has little free memory. It is a 3:2 crop of the centre of the picture.
- The original `.CR2` file is unchanged (same size and date as before).
- If the size screen shows **"Unknown camera: colours may be wrong."**, the camera model in the RAW file is not one M-Film knows. The develop still runs. Please mention it in your report; after the develop, `MFILM.LOG` has a `W-CAMERA` line with the model.

**Fail if:** the camera hangs (a frame took about 2 minutes on a G15: wait at least 5 before you call it a hang), an error appears, or the JPG does not open on your computer.

If this works, develop **five frames in a row** and note any slowdown, errors or hangs.

### Step 5: Turn the camera off and on

1. Turn the camera off, wait 5 seconds, and turn it on again. Check that CHDK starts.
2. Take 2 more RAW pictures.
3. Open M-Film.

**Expected:**

- The loaded film is still there.
- The count goes up by 2 (as long as the roll is not full).
- Earlier prints and the roll log are still on the card.

### Step 6: Check the roll on a computer

Importing the roll into Darkrooms is optional and not part of this test: Darkrooms 0.3.1 and later reads RAW files of the G7 X, G5 X and G15, checked with sample files only, and no roll shot with this module has been tried in it. Check the roll log by hand:

1. Copy `DCIM/<folder>/ROLL_nnn.TXT` and the `.CR2` files from Steps 3 and 5 to your computer.
2. Open `ROLL_nnn.TXT` in a text editor.

**Expected:** it is plain text, lists the film you loaded and one line per frame, and the file names match the pictures you took.

## 6. What to send us

Open a [**Camera test report**](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/issues/new?template=camera-test-report.yml) issue on GitHub (a GitHub account is needed) and fill in the form. Attach these files from the card:

| File | What it is |
|---|---|
| `MFILM/PROBE.LOG` | from section 4 (both runs) |
| `MFILM/MFILM.LOG` | every M-Film session starts with a `START` line |
| `DCIM/<folder>/ROLL_nnn.TXT` | the roll log(s) |
| `MFILM/PRINTS/...` | one or two developed prints, if Step 4 worked |
| Photos of the screen | the Home screen with the build line, and any error or odd screen |

Also tell us:

- camera model and firmware version
- CHDK version and build number (from the CHDK start-up screen or the first line of the logs), especially if CHDK refused to load M-Film
- the M-Film build line from Step 1
- which steps passed and which failed
- for each failure: what you did, what you expected, and what happened
- the develop time from Step 4

Please do **not** attach `.CR2` files to a public issue unless you are happy to share those pictures publicly.

## 7. If something goes wrong

- **Camera hangs or does not respond:** take a photo of the screen, then take the battery out and put it back. Your pictures are not changed by M-Film; it only reads them.
- **Camera will not start with CHDK:** take the card out and start the camera without it. Then check the CHDK install on your computer.
- **Error message:** take a photo of it before you press anything.
- Then copy the log files (section 6) **before** you try again, so the next run does not hide what happened.

## 8. Uninstall

To remove M-Film and keep CHDK:

1. Turn the camera off and put the card in your computer.
2. Delete:
   - `CHDK/MODULES/MFILM.FLT`
   - `CHDK/SCRIPTS/MFILMPRB.LUA`
   - the `MFILM` folder (copy the logs off first if you have not sent them yet)
   - `ROLL_nnn.TXT` files in `DCIM/<folder>/` (plain text; safe to delete)

The optional film looks live in `MFILM/LUT`, inside the `MFILM` folder. To remove only the looks and keep M-Film, delete `MFILM/LUT`.

To remove CHDK too, follow the CHDK documentation for your camera (usually: format the card in the camera, or delete the CHDK files and turn off the card's boot setting).

## 9. Known limits of this test build

- No camera has finished a develop with it yet. It may hang or show errors.
- There is no live frame counter while you shoot; the count updates when M-Film opens.
- Only `.CR2` RAW files count as frames.
- A roll loaded with an older M-Film build is not counted automatically.
- Changing or formatting the card in the middle of a roll breaks the count for that roll.
- Frame times in the roll log come from the picture files' dates, so they depend on the camera clock.
- Only size S can be developed; M and L are locked ("IN DEV").
- A develop took about 2 minutes a frame on a G15; the other cameras have not been timed.
- Screen colours and button mapping are provisional and may look or feel wrong, especially on DIGIC 4/5 cameras.
- The module was checked on a PC against CHDK 1.7.0 build 6358 only. A later 1.7.0 build should load it, but that is not checked.
- Rolls shot with this module have not been tried in Darkrooms yet.

## Licence

M-Film CHDK is free software under the GNU General Public License, version 2 (see `LICENSE.txt` in the zip). CHDK is also GPL-2.0. The complete source code of this build is the tag [v0.1.2-beta](https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/tree/v0.1.2-beta) of this repository; the release page also offers it as "Source code" archives.

The optional film looks have their own licences: `LOOK00`, `LOOK02` and `LOOK03` are derived from spektrafilm and licensed CC BY-SA 4.0; the other five are M-Film's own (GPL-2.0). `LUT-NOTICE.txt` in the films zip gives the origin and licence of each file.
