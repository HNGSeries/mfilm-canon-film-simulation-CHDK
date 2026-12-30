"""The PowerShots the M-Film core is built for: what the build has to know of each.
What the code has to know (keys, screen, names) is in mf_camera.h.

    python cameras.py                      their names, for build_core.sh
    python cameras.py g15 fw               the firmwares to build
    python cameras.py g15 folder 100b      the folder in its zip with DISKBOOT.BIN for this one
    python cameras.py g15 zip              the camera in the zip's name
    python cameras.py g15 stage            Full or Beta

stage   Full once somebody has loaded, shot and developed a roll with it on that camera; Beta if it is not said
fw      CHDK's ports to build: the firmware each is for, and all others it works on as well
screen  rgba: a layer of colours of its own (DIGIC 6); palette: 8 bits a pixel, in the camera's palette
exmem   the memory M-Film takes at start and keeps, beside Canon's heap: how much it asks for first (less if
        the camera gives less: core/memmgmt.c in chdk.patch), and how much at its upper end is Canon's for
        filming, whatever the camera says ("skip", from CHDK's own ports). core_inside: M-Film itself is in
        it, too, as Canon's heap is too small. Then the address is fixed by this size, and there is no less.
keys    KEYS_MASK2, where CHDK's is not right for us: the keys the camera does not see while M-Film has them.
        PLAYBACK has to be one of them, and the power button none
ram     one past the end of the camera's memory
jpeg    it writes no RAW: a frame is Canon's JPEG
palette_control  where Canon is told to load its palette, where CHDK's port does not have it
"""
import sys

MB = 0x100000
D4_SKIP = 0x2F7600              # platform/g12, sx30
D5_SKIP = 0x679800              # platform/sx50hs, sx40hs

CAMERAS = {
    "g7x2": dict(name="G7X-Mark-II", stage="Full", fw={"101a": ["101a", "101b"]}, screen="rgba"),        # all of it in chdk.patch
    "g7x": dict(name="G7X", stage="Full", fw={"100b": ["100b"], "100c": ["100c"], "100d": ["100d"]}, screen="rgba",
                exmem=dict(size=5 * MB, skip=0)),
    "g5x": dict(name="G5X", fw={"100c": ["100c"], "101a": ["101a"], "101b": ["101b", "101c"], "101d": ["101d", "101e", "110a"]},
                screen="rgba", exmem=dict(size=5 * MB, skip=0)),
    "g16": dict(name="G16", stage="Full", fw={"100h": ["100h"], "101a": ["101a"], "101b": ["101b"], "101c": ["101c"]},
                screen="rgba", exmem=dict(size=5 * MB, skip=0)),
    "g15": dict(name="G15", fw={"100b": ["100b"], "100e": ["100e"]}, screen="palette",
                keys=(0x000C8800, 0x000C8000), exmem=dict(size=3 * MB, skip=D5_SKIP)),
    "s110": dict(name="S110", fw={"101b": ["101b"], "102b": ["102b"], "103a": ["103a"]}, screen="palette",
                 exmem=dict(size=3 * MB, skip=D5_SKIP)),
    "g1x": dict(name="G1X", fw={"100e": ["100e"], "100f": ["100f"], "100g": ["100g"], "101a": ["101a"]}, screen="palette",
                keys=(0x000C0000, 0x000C8000), exmem=dict(size=3 * MB, skip=D5_SKIP)),
    "sx50hs": dict(name="SX50-HS", fw={"100b": ["100b"], "100c": ["100c"]}, screen="palette",
                   keys=(0x0000C000, 0x0000D000), exmem=dict(size=3 * MB, skip=D5_SKIP)),
    "g12": dict(name="G12", fw={"100c": ["100c"], "100e": ["100e"], "100f": ["100f"], "100g": ["100g"]}, screen="palette",
                ram=0x8000000, exmem=dict(size=4 * MB, skip=D4_SKIP, core_inside=True)),
    "s95": dict(name="S95", fw={"100e": ["100e"], "100h": ["100h"], "100i": ["100i"], "100k": ["100k"]}, screen="palette",
                ram=0x8000000, exmem=dict(size=4 * MB, skip=D4_SKIP, core_inside=True)),
    # No RAW at all: its frames are Canon's JPEGs (jpeg=1). CHDK's port is an early alpha, for 1.00a only, and no
    # port of CHDK's takes EXMEM on a DIGIC 4+ IXUS, and the first M-Film that did hung the camera (or something else
    # did, as it played a picture). So the core is in Canon's heap and nothing is taken at start; what a develop needs is
    # borrowed while M-Film is open (MF_BORROW in mf_camera.h).
    "ixus185_elph185": dict(name="IXUS-185", fw={"100a": ["100a"]}, screen="palette", jpeg=1, palette_control=0x5FEC),
}



def written(fw):
    """101b -> 1.01b, as Canon writes it"""
    return f"{fw[0]}.{fw[1:]}"


def folder(cam, fw):
    return "Firmware " + " ".join(written(f) for f in CAMERAS[cam]["fw"][fw])


if __name__ == "__main__":
    if len(sys.argv) < 3:
        print(*CAMERAS)
    elif sys.argv[2] == "newest":           # one firmware of each camera, as build_core.sh takes them
        print(*(f"{cam}:{list(c['fw'])[-1]}" for cam, c in CAMERAS.items()))
    elif sys.argv[2] == "fw":
        print(*CAMERAS[sys.argv[1]]["fw"])
    elif sys.argv[2] == "zip":
        print(CAMERAS[sys.argv[1]]["name"])
    elif sys.argv[2] == "stage":
        print(CAMERAS[sys.argv[1]].get("stage", "Beta"))
    elif sys.argv[2] == "folder":
        print(folder(sys.argv[1], sys.argv[3]))
