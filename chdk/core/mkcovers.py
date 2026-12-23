"""The films' labels lying flat, for the look MLite:

    python3 mkcovers.py <sony art/canisters> [--preview out.png]

<sony art/canisters> is art/canisters of mfilm-sony-film-simulation (its liveries.py, render.py and fonts): the same
drawings the canisters on the shelf are made of (gencans.py of the film OS). As there, that code is not part of this
repository; it is run on a computer, and what it makes is kept in covers/FOSCOVER.BIN, which goes on the card.

FOSCOVER.BIN, little-endian:
  "FOSV", version (1), 0, count, width, height (u16 each), 0 (u32)
  count entries of 32 bytes: key[16], offset, size (u32, from the start of the file), the colour of the label's lower
      edge and the ink to write on it (RGB565, u16 each), 0 (u32)
  then each label: 32 colours (RGB565), and its pixels, row after row: a byte is a colour (bits 0-4) that comes
      1 + bits 5-7 times, and with all three of those set as often again as the byte after it says

Needs numpy and Pillow with raqm.
"""

import argparse
import struct
import sys
from collections import Counter
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
W, H = 230, 136                         # fos_lite.c's
COLOURS = 32
WHITE, BLACK = (255, 255, 255), (0, 0, 0)     # one of them reads on any colour, 4.5 to 1 at least


def plain(v):
    """Barlow has no black square: its box for a missing glyph showed on the CineStill labels"""
    if isinstance(v, str):
        return v.replace("\u25a0", "")
    if isinstance(v, (list, tuple)):
        return type(v)(plain(x) for x in v)
    return {k: plain(x) for k, x in v.items()} if isinstance(v, dict) else v


def flat(render, livery, w):
    """The label as it lies, the spool's knob to the right: its type reads across"""
    t = Image.fromarray((render.label_texture(plain(livery)) * 255).astype("uint8")).rotate(-90, expand=True)
    long = 1050
    h = round(long * render.FACE_U / render.BODY_H)
    rows = [min(render.SF - 1, int(render._sy((y + 0.5) / h))) for y in range(h)]
    return Image.fromarray(np.asarray(t)[rows]).resize((w, round(w * h / long)), Image.LANCZOS)


def luminance(c):
    lin = [v / 255 / 12.92 if v / 255 <= 0.04045 else ((v / 255 + 0.055) / 1.055) ** 2.4 for v in c]
    return 0.2126 * lin[0] + 0.7152 * lin[1] + 0.0722 * lin[2]


def contrast(a, b):
    a, b = sorted((luminance(a), luminance(b)), reverse=True)
    return (a + 0.05) / (b + 0.05)


def rgb565(c):
    r, g, b = (int(v) for v in c)
    return (r * 31 + 127) // 255 << 11 | (g * 63 + 127) // 255 << 5 | (b * 31 + 127) // 255


def runs(a):
    """The pixels as FOSCOVER.BIN has them"""
    a = a.reshape(-1)
    ends = np.concatenate([np.flatnonzero(np.diff(a)) + 1, [a.size]])
    out, at = bytearray(), 0
    for end in ends:
        n = int(end) - at
        while n:
            k = min(n, 8 + 255)
            out += bytes([a[at] | 7 << 5, k - 8]) if k >= 8 else bytes([a[at] | (k - 1) << 5])
            n -= k
        at = int(end)
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("art", type=Path)
    ap.add_argument("--preview", type=Path)
    a = ap.parse_args()
    sys.path.insert(0, str(a.art))
    import render                       # noqa: E402  (the Sony repository's)
    from liveries import LIVERIES       # noqa: E402

    entries, data, shown = [], bytearray(), []
    start = 16 + 32 * len(LIVERIES)
    for key, livery in LIVERIES.items():
        assert len(key) < 16, key
        big = flat(render, livery, 4 * W)
        px = np.asarray(big)
        # the colour most of its lower edge has, and black or white on it, whichever reads better
        low = px[px.shape[0] - 6:px.shape[0] - 1, W // 5:W * 14 // 5].reshape(-1, 3)
        edge = Counter(map(tuple, low.tolist())).most_common(1)[0][0]
        ink = max(WHITE, BLACK, key=lambda c: contrast(edge, c))
        assert contrast(edge, ink) >= 4.5, key
        q = big.resize((W, H), Image.LANCZOS).convert("RGB").quantize(COLOURS, Image.MEDIANCUT, kmeans=2, dither=Image.Dither.NONE)
        pal = (q.getpalette() + [0] * (3 * COLOURS))[:3 * COLOURS]
        body = struct.pack(f"<{COLOURS}H", *(rgb565(pal[i:i + 3]) for i in range(0, 3 * COLOURS, 3))) + runs(np.asarray(q))
        entries.append(struct.pack("<16sIIHHI", key.encode(), start + len(data), len(body), rgb565(edge), rgb565(ink), 0))
        data += body
        shown.append(q.convert("RGB"))
    out = HERE / "covers" / "FOSCOVER.BIN"
    out.write_bytes(struct.pack("<4sBBHHHI", b"FOSV", 1, 0, len(entries), W, H, 0) + b"".join(entries) + data)
    sizes = [struct.unpack_from("<I", e, 20)[0] for e in entries]
    print(f"{len(entries)} labels, {out.stat().st_size} bytes; the largest {max(sizes)}, {sum(sizes) // len(sizes)} on average")
    if a.preview:
        cols = 8
        sheet = Image.new("RGB", (cols * (W + 6), -(-len(shown) // cols) * (H + 6)))
        for i, im in enumerate(shown):
            sheet.paste(im, (i % cols * (W + 6), i // cols * (H + 6)))
        sheet.save(a.preview)


if __name__ == "__main__":
    main()
