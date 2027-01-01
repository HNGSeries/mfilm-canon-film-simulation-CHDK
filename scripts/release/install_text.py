#!/usr/bin/env python3
"""INSTALL-MFILM.txt for one PowerShot: INSTALL-CORE.txt with what is different on each camera.

    python install_text.py <camera> <version> <git hash> <file to write>

chdk/build_core.sh puts it on the camera's card. The cameras are those of chdk/core/cameras.py."""
import re
import sys
import textwrap
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "chdk" / "core"))
from cameras import CAMERAS, folder, written                    # noqa: E402

RELEASES = "https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/releases"
S_KEY = "the S (shortcut) button"
RING = "RING FUNC."

# name      as Canon writes it
# key       what the note at power-on calls the button that opens M-Film, and what to call it here
# alt       the button that opens CHDK's own menu in CHDK's own build, in section 2
# second    the button that does the second thing of every page; prints: the one for the prints, if not PLAYBACK
# fat16     it is from before 2011, and starts from FAT16 cards only
# fi2       CHDK's build of it has a PS.FI2, for Canon's "Firm Update..."
# tried     the firmware, or more than one, that testers have said M-Film works with on a real one
# secs      a small print: measured on the G7 X Mark II, G16 and G15, a guess for the others (MF_MS_S in mf_camera.h)
# jpeg      it writes no RAW: M-Film develops its JPEGs, the small print only (cameras.py, MF_FRAME_JPEG)
CAMERA = {
    "g7x2": dict(name="PowerShot G7 X Mark II", key=("WI-FI", "Wi-Fi"), alt="Wi-Fi", second="the button beside the lens ring (\"RING\" on the screen)", secs=15),
    "g7x": dict(name="PowerShot G7 X", key=("WI-FI", "the Wi-Fi button"), second=f"{RING} (\"RING\" on the screen)", secs=15, fi2=False, tried="100d"),
    "g5x": dict(name="PowerShot G5 X", key=("WI-FI", "the Wi-Fi button, on the side below HDMI"), alt="the Wi-Fi button", second="DISP.", secs=15),
    "g16": dict(name="PowerShot G16", key=("S", S_KEY), second="*", secs=21, fi2=False, tried="101a 101c"),
    "g15": dict(name="PowerShot G15", key=("S", S_KEY), alt=S_KEY, second="*", secs=18, tried="100b"),
    "s110": dict(name="PowerShot S110", key=("RING", RING), alt="the PLAYBACK button", second=f"{RING} (\"RING\" on the screen)", secs=11),
    "g1x": dict(name="PowerShot G1 X", key=("S", S_KEY), alt=S_KEY, second="*", secs=12),
    "sx50hs": dict(name="PowerShot SX50 HS", key=("S", S_KEY), alt=S_KEY, second="DISP.", secs=11),
    "g12": dict(name="PowerShot G12", key=("S", S_KEY), alt=S_KEY, second="DISP.", prints="*", secs=13, fat16=True),
    "s95": dict(name="PowerShot S95", key=("S", S_KEY), alt=S_KEY, second="DISP.", secs=13, fat16=True),
    "ixus185_elph185": dict(name="IXUS 185", key=("A.ZOOM", "the Auto Zoom button"), alt="the PLAYBACK button",
                            second="the Auto Zoom button (\"A.ZOOM\" on the screen)", secs=20, jpeg=True),
}


def fill(text, first="", rest=""):
    return textwrap.fill(" ".join(text.split()), 76, initial_indent=first, subsequent_indent=rest,
                         break_long_words=False, break_on_hyphens=False)


def item(text, mark="- "):
    return fill(text, mark, " " * len(mark))


def defines(cam):
    """what mf_camera.h says of the camera"""
    s = (HERE.parents[1] / "chdk/core/mf_camera.h").read_text(encoding="utf-8")
    block = re.search(rf"^#(?:el)?(?:if|se)\b.*\bCAMERA_{cam}\b(.*?)^#e", s, re.S | re.M).group(1)
    return dict(re.findall(r"^#define (\w+)\s+(.*?)\s*(?:/\*.*)?$", block, re.M))


def revision(fw):
    """101b -> 1.01 rev 2.00, as ExifTool has it (the number is hexadecimal)"""
    return f"{fw[0]}.{fw[1:3]} rev {ord(fw[3]) - 96:x}.00"


def values(cam, version, git):
    c, build = CAMERA[cam], CAMERAS[cam]
    stage = build["stage"] if "stage" in build else "Beta"
    all_fw = [f for fw in build["fw"].values() for f in fw]
    several = len(build["fw"]) > 1
    h = defines(cam)
    lite_first, touch = h["MF_KIND"] == "CAMERA_LOW_RAM", h["MF_TOUCH"] == "1"
    v = {"VERSION": version, "STAGE": stage, "GIT": git, "NAME": c["name"],
         "START": item(f'Turn the camera on. "M-FILM {c["key"][0]}" shows for 3 seconds. Press {c["key"][1].rstrip(".")}.', "e) "),
         "SOURCE": git if re.fullmatch("[0-9a-f]{7,40}", git) else "main"}      # as it was when this was built
    v["LINE"] = "=" * len(f"M-Film {version} {stage} (build {git}) for the Canon {c['name']}")

    if stage == "Full":
        v["BETA"] = "" if "tried" not in c or len(all_fw) == 1 else "\n" + fill(
            f"It has worked on a real {c['name'].replace('PowerShot ', '')} with firmware {' and '.join(written(f) for f in c['tried'].split())}. Every other build for it is the same "
            "M-Film, tested on a computer only.") + "\n"
    else:
        v["BETA"] = "\n" + fill(
            f"THIS IS A BETA. It has run on a computer that plays the part of the {c['name'].replace('PowerShot ', '')}; nobody has said yet that it works on a real one. "
            "Use a spare SD card, copy your pictures off it first, and use it at your own risk. The log file below is how we see what happened.") + "\n"
    v["ONLY"] = {"g7x2": " with firmware 1.01 (1.01a or 1.01b)."}.get(cam, " with firmware " + (
        ", ".join(written(f) for f in all_fw[:-1]) + " or " if len(all_fw) > 1 else "") + f"{written(all_fw[-1])}.")
    v["OTHERS"] = " Other PowerShots have\na zip of their own:\n\n    " + RELEASES if cam != "g7x2" else (
        " Other PowerShots have\na zip of their own; for a G7 X Mark II with firmware 1.10 or 1.20 there is only\nM-Film 0.1.2 Beta:\n\n    "
        + RELEASES + "\n    " + RELEASES + "/tag/v0.1.2-beta")

    if c.get("fat16"):
        v["CARD"] = item("A card of 2 GB or less (plain SD, not SDHC), formatted in the camera (FAT16). This camera is from before 2011: it does not "
                         "start from a FAT32 card, which is what it makes of a larger one. A 4 GB card works only when a computer has "
                         "formatted it as FAT16 (Windows: format E: /FS:FAT /A:64K, with the card's letter for E:).")
    else:
        v["CARD"] = item("A card of 32 GB or less, formatted in the camera (FAT32). The camera does not start from a larger card, which is normally exFAT.")
    revs = ", ".join(f"{revision(f)} is {written(f)}" for f in all_fw)
    never = "Do NOT update the camera's firmware for this" + (": nobody is known to have gone back to 1.01." if cam == "g7x2" else ".")
    v["FIRMWARE"] = "\n".join([
        item("The firmware version: take a JPEG, copy it to a computer unedited, and read the Canon EXIF tag \"Firmware Revision\", for example with ExifTool:"),
        "      exiftool -FirmwareRevision IMG_0001.JPG", fill(f"{revs}. {never}", "  ", "  ")])

    if c.get("fi2", True):
        fw = "101a" if cam == "g7x2" else None
        pack = (f'firmware "{fw}" (it is the one for 1.01b too)' if fw else "your firmware")
        v["BOOT"] = "\n".join([
            item(f'Get the CHDK 1.7.0 "full" package for "{cam}", {pack}: https://mighty-hoernsche.de/trunk/ '
                 "Copy only its file PS.FI2 to the top level of the card. Card UNLOCKED.", "a) "),
            item('Turn the camera on with the PLAYBACK button. MENU, last item, "Firm Update...", confirm. CHDK starts. (It may say '
                 '"MISSING MODULES": that does not matter.)', "b) "),
            item(f'Press {c["alt"]}, then MENU > Miscellaneous Stuff > SD Card > Make Card Bootable... until it says "Finished". Turn the camera off.', "c) ")])
    else:
        v["BOOT"] = "\n".join([
            fill(f"CHDK has no \"Firm Update...\" file for this camera, so a computer has to do it. Card UNLOCKED."),
            item("Windows: CHIMP, https://github.com/CHDKUtil/CHIMP/releases/ Put CHDK for your camera and firmware on the card with it: that makes "
                 "the card one that starts the camera, too.", "a) "),
            item("Mac and Linux, or by hand: \"bootable SD card\", FAT32, on https://chdk.fandom.com/wiki/Prepare_your_SD_card", "b) "),
            item("Try it: the lock switch on LOCK, turn the camera on. CHDK's picture shows. Turn the camera off, switch back to UNLOCKED.", "c) ")])

    if several:
        some = folder(cam, list(build["fw"])[0])
        v["COPY"] = "\n".join([
            item("Copy the MFILM folder of this zip to the top level of the card. To update: the same; replace the files. Rolls and prints stay.", "a) "),
            item(f'Open the folder of your firmware in this zip ("{some}" ...) and copy the DISKBOOT.BIN in it to the top level of the card'
                 + (", in place of CHDK's" if not c.get("fi2", True) else "") + ". Afterwards DISKBOOT.BIN and the MFILM folder lie there side by side.", "b) ")])
        v["BLINKS"] = item("Does only a lamp blink? Then it is the DISKBOOT.BIN of another firmware. Nothing has happened: take the battery out, "
                           "unlock the card and copy the right one.", "   ") + "\n"
    else:
        v["COPY"] = "\n".join([
            item("Copy everything in this zip to the top level of the card. Afterwards DISKBOOT.BIN and the MFILM folder lie there, not in a folder of their own.", "a) "),
            item("To update: the same; replace the files. Rolls and prints stay.", "b) ")])
        v["BLINKS"] = ""
    canon = ", Touch Operation on" if touch else ""
    if c.get("jpeg"):
        v["MENU"] = item(f"Canon's menu: the largest JPEG (L) at the finest quality, File Numbering Continuous{canon}. This camera writes "
                         "no RAW: M-Film develops its JPEGs. Shoot in P.", "d) ")
        v["DEVELOP"] = item("Load a film, shoot, then Darkroom > develop. Prints are JPEG files in MFILM/PRINTS/<day>/ on the card. Your own "
                            "pictures are only read.")
        v["SIZES"] = item(f"Prints are Small (720 x 480), about {c['secs']} s a frame. A JPEG gives less to work with than a RAW: "
                          "no Medium or Large here, and bright skies stay as the camera clipped them.")
    else:
        v["MENU"] = item(f"Canon's menu: image quality RAW or RAW + JPEG, File Numbering Continuous{canon}. Shoot in P, Tv, Av or M.", "d) ")
        v["DEVELOP"] = item("Load a film, shoot, then Darkroom > develop. Prints are JPEG files in MFILM/PRINTS/<day>/ on the card. Your RAW "
                            "files are only read.")
        v["SIZES"] = item(f"Settings > Print size: Small (about {c['secs']} s a frame), Medium, Large.")
    v["FINGER"] = "; a finger does the same" if touch else ""
    keys = f"SET does what is amber, MENU goes back, {c['second']} is the second button, {c.get('prints', 'PLAYBACK')} shows the prints."
    if cam == "s110":
        keys += f" {RING} opens M-Film only while the camera is ready to shoot; MENU on the first page closes it."
    if cam == "ixus185_elph185":            # one button opens M-Film and is the second button in it, as on the S110
        keys += " MENU on the first page closes M-Film."
    else:
        keys += f" {c['key'][0].replace('WI-FI', 'Wi-Fi')} opens and closes M-Film."
    v["KEYS"] = item(keys)
    v["LOOKS"] = "Touchable, Classic, Dial, MLite" if touch else "MLite (the lightest) or Classic" if lite_first else "Classic or MLite (the lightest)"
    guide = "G7XMARKII-TEST.md" if cam == "g7x2" else "POWERSHOTS.md"
    v["GUIDE"] = ("All keys and gestures, and what to do when something does not work:" if touch else "All keys, and what to do when something does not work:"
                  ) + f"\n    https://github.com/HNGSeries/mfilm-canon-film-simulation-CHDK/blob/{v['SOURCE']}/docs/{guide}"
    v["REPORT"] = ""
    if "MF_TP_CODE" in h:
        v["REPORT"] = "\n\n" + fill("M-Film can not feel the touch screen of this camera yet. You can help: open M-Film, draw a finger slowly from the top left "
                                    "to the bottom right corner three times, close M-Film, and send us MFILM.LOG. The numbers we need are in it.")
    return v


def text(cam, version, git):
    s = (HERE / "INSTALL-CORE.txt").read_text(encoding="utf-8")
    for k, to in values(cam, version, git).items():
        assert f"@{k}@" in s, k
        s = s.replace(f"@{k}@", to)
    assert not re.search(r"@[A-Z]+@", s), re.search(r"@[A-Z]+@", s).group()
    return s


if __name__ == "__main__":
    cam, version, git, out = sys.argv[1:]
    Path(out).write_bytes(text(cam, version, git).replace("\n", "\r\n").encode("ascii"))
