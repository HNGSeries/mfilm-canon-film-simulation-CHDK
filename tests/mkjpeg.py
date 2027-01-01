#!/usr/bin/env python3
"""A made-up picture as a camera that writes no RAW writes it (the IXUS 185): a baseline JPEG of 5152 x 3864,
4:2:2, with Exif (the camera's name, orientation), for tests/core_sim.c and tests/jsrc_check.py.

    python mkjpeg.py OUT.JPG [--portrait] [--restart] [--size W H] [--sampling 422|420|444] [--grey]

The scene is the street of mkcr2 --scene street, as an sRGB picture: sky, sun, houses, a road, and a chart of
grey and colour patches in the middle, so that what the darkroom makes of it can be measured."""
import argparse
import numpy as np
from PIL import Image

ap = argparse.ArgumentParser()
ap.add_argument("out")
ap.add_argument("--portrait", action="store_true", help="held upright: Exif orientation 6")
ap.add_argument("--restart", action="store_true", help="restart markers every MCU row")
ap.add_argument("--size", nargs=2, type=int, default=[5152, 3864])
ap.add_argument("--sampling", default="422")
ap.add_argument("--grey", action="store_true")
ap.add_argument("--quality", type=int, default=92)
a = ap.parse_args()
w, h = a.size

y, x = np.mgrid[0:h, 0:w].astype(np.float32)
u, v = x / w, y / h
img = np.zeros((h, w, 3), np.float32)
# sky: blue at the top, paler at the horizon
img[..., 0] = 0.35 + 0.45 * v
img[..., 1] = 0.55 + 0.30 * v
img[..., 2] = 0.95 - 0.10 * v
sun = (u - 0.25) ** 2 + ((v - 0.22) * h / w) ** 2 < 0.04 ** 2
img[sun] = [1.0, 0.97, 0.88]
# houses
for i in range(8):
    x0, x1 = i / 8 + 0.01, (i + 1) / 8 - 0.01
    top = 0.38 + 0.12 * ((i * 37) % 5) / 5
    m = (u > x0) & (u < x1) & (v > top) & (v < 0.75)
    c = [[0.75, 0.35, 0.25], [0.85, 0.80, 0.65], [0.35, 0.45, 0.55], [0.95, 0.90, 0.85]][i % 4]
    img[m] = c
    win = m & (((x * 40 / w) % 1) < 0.4) & (((y * 30 / h) % 1) < 0.45)
    img[win] = [0.15, 0.18, 0.22]
# road
road = v >= 0.75
img[road] = np.stack([0.22 + 0.05 * v[road], 0.21 + 0.05 * v[road], 0.23 + 0.05 * v[road]], -1)
# a chart: 6 greys and 6 colours, in the middle
patches = [(0.95,) * 3, (0.7,) * 3, (0.46,) * 3, (0.28,) * 3, (0.14,) * 3, (0.04,) * 3,
           (0.8, 0.2, 0.2), (0.2, 0.7, 0.25), (0.2, 0.3, 0.85), (0.9, 0.85, 0.2), (0.85, 0.3, 0.8), (0.2, 0.8, 0.85)]
for k, c in enumerate(patches):
    px, py = 0.35 + (k % 6) * 0.05, 0.55 + (k // 6) * 0.07
    m = (u > px) & (u < px + 0.045) & (v > py) & (v < py + 0.06)
    img[m] = c
# some fine detail: grass at the bottom edge
img[v > 0.95] *= (0.8 + 0.4 * ((x[v > 0.95] * 7 % 3) > 1))[:, None]
img = np.clip(img, 0, 1)
srgb = np.where(img <= 0.0031308, img * 12.92, 1.055 * img ** (1 / 2.4) - 0.055)
pic = Image.fromarray((srgb * 255 + 0.5).astype(np.uint8))
if a.grey:
    pic = pic.convert("L")
exif = Image.Exif()
exif[0x010F] = "Canon"
exif[0x0110] = "Canon IXUS 185"
exif[0x0112] = 6 if a.portrait else 1
opts = dict(quality=a.quality, exif=exif.tobytes())
if not a.grey:
    opts["subsampling"] = {"444": 0, "422": 1, "420": 2}[a.sampling]
if a.restart:
    opts["restart_marker_rows"] = 1
pic.save(a.out, "JPEG", **opts)
