"""Make MFILM/ART.BIN: the film canister pictures of the M-Film core screen (src/mfilm_ui.c).

    python tools/gen_art.py --masters DIR --out ART.BIN

DIR holds one RGBA picture per film key (portra400.png ...), the M-Film canister masters: canister on
the left, film leader on the right. Each film is stored in three sizes as RGB565 (little-endian) on
the screen's background colour. Layout: "MFA1", u32 entry count, then per entry u16 film, u16 size,
u16 w, u16 h, u32 offset. Film order is MF_FILMS in src/mfilm_menu.c. Needs Pillow.
"""

import argparse
import re
import struct
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
BG = (11, 11, 12)               # MF_UI_BG_* in src/mfilm_ui.h
CAN = (0, 0, 246, 410)          # the canister without its leader
SIZES = [((0, 0, 384, 410), 256), (CAN, 172), (CAN, 58)]     # crop, height


def film_keys():
    text = (ROOT / "src" / "mfilm_menu.c").read_text(encoding="utf-8")
    table = text[text.index("MF_FILMS[MF_FILM_COUNT] = {"):]
    return re.findall(r'\{ "(\w+)",', table[:table.index("};")])


def rgb565(im):
    out = bytearray()
    bayer = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b = px[x, y]
            if (r, g, b) != BG:         # the flat background stays exactly the screen's colour
                t = bayer[y & 3][x & 3]
                r, g, b = min(255, r + (t >> 1)), min(255, g + (t >> 2)), min(255, b + (t >> 1))
            out += struct.pack("<H", (r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3)
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--masters", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    entries, blobs = [], []
    keys = film_keys()
    off = 8 + 12 * len(keys) * len(SIZES)
    for film, key in enumerate(keys):
        master = Image.open(Path(a.masters) / f"{key}.png").convert("RGBA")
        for size, (crop, h) in enumerate(SIZES):
            im = master.crop(crop)
            w = round(im.width * h / im.height)
            flat = Image.new("RGBA", im.size, BG + (255,))
            flat.alpha_composite(im)
            data = rgb565(flat.convert("RGB").resize((w, h), Image.LANCZOS))
            entries.append(struct.pack("<HHHHI", film, size, w, h, off))
            blobs.append(data)
            off += len(data)
    Path(a.out).write_bytes(b"MFA1" + struct.pack("<I", len(entries)) + b"".join(entries) + b"".join(blobs))
    print(f"{a.out}: {len(keys)} films, {off} bytes")


if __name__ == "__main__":
    main()
