"""The PowerShot darkroom's prints, looked at on a PC:

    python tests/core_prints.py OUT_DIR CORE_DIR [camera ...]

CORE_DIR is the folder chdk/build_core.sh built the core in. The darkroom is made twice from its sources: as an EOS
camera has it, with all of a bigger print's sums in memory, and as this core has it, which reads the RAW file a second
time (chdk/core/fos_big.inc), a strip of the sensor at a time where the camera writes it so. Both develop the same
made-up RAW files, in every size:

- without a lens: the same picture, landscape and portrait;
- a chart of straight lines, as the camera's lens puts it on the sensor: the print is that of the chart itself, with
  its lines straight and its corners as light. The lens is modelled here again, from the numbers of the Lensfun
  database, and not with the core's own code (fos_lens.c).
Needs numpy and Pillow."""

import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image, ImageOps

ROOT = Path(__file__).resolve().parents[1]
FILM = "portra400"
# What is developed: the camera, the EXIF's orientation, and the lens: focal length, f-number, Lensfun's a, b, c
# (distortion, ptlens) and k1, k2, k3 (vignetting, pa) of that camera there. The G7 X Mark II's 11.3 mm is between those
# that were measured. The G15, S110, G12 and S95 write strips; the G7 X's 12 bits lie in rows, as the SX50 HS's do.
CASES = [("G7 X Mark II", 1), ("G7 X Mark II", 6), ("G7 X", 3), ("G5 X", 1), ("G16", 1), ("G15", 1), ("G15", 6), ("G12", 1), ("G12", 8), ("S95", 3),
         ("G7 X Mark II", 1, 8.8, 1.8, (0.03872, -0.15563, 0.02544), (-0.2553, -0.117, -0.7056)),
         ("G7 X Mark II", 1, 11.3, 4.0, (0.0126008, -0.0591835, -0.02309), (-0.19287, 0.33748, -0.69218)),
         ("G16", 1, 6.1, 1.8, (0.02662, -0.08597, 0.00168)),
         ("G15", 1, 6.1, 1.8, (0.022578, -0.081031, 0.011077)),
         ("S110", 1, 5.2, 8.0, (0.02413, -0.13243, 0.04812), (-0.88, 0.7319, -0.5745)),
         ("G1 X", 1, 15.1, 2.8, (0.02381, -0.08242, -0.01669), (-0.9308, 1.81, -1.6679)),
         ("G7 X", 1, 36.8, 2.8, (0, 0.00625, 0), (-0.1704, -0.2258, 0.0705)),
         ("SX50 HS", 1, 4.3, 3.4, (0.11315, -0.35673, 0.20756)),
         ("S95", 1, 6.0, 2.0, (0.01786, -0.08833, 0.00128))]
WIDE = ("G7 X Mark II", "G7 X", "G5 X")          # their sensors are 3:2; a 4:3 one's print is its middle


def chart(u, v, px):
    """The scene at u, v (half the print's height is 1), linear: a grid, a diagonal, some colour. px: a pixel's size there"""
    def line(t, step, wide):
        return np.clip((wide - np.abs(t - np.round(t / step) * step)) / px + .5, 0, 1)

    g = np.full(u.shape + (3,), .18, np.float32) * (1 + .3 * np.sin(u * 3) * np.cos(v * 4))[..., None]
    blue = ((np.floor(u * 4) + np.floor(v * 4)) % 7 == 0)[..., None]
    g = np.where(blue, g * np.array([.4, 1.1, 1.6], np.float32), g)
    grid = np.maximum(line(u, .25, .006), line(v, .25, .006))[..., None]
    g = g * (1 - grid) + np.array([.75, .70, .6], np.float32) * grid
    d = np.clip((.004 - np.abs(v - u / 1.5)) / px + .5, 0, 1)[..., None]
    return g * (1 - d) + np.array([.6, .05, .05], np.float32) * d


def scene(path, camera, lens=None, straight=None):
    """The chart as the sensor has it (PFM): as the print, or as the lens puts it there, or (straight) as that lens's
    print shows it, which is what fills the frame."""
    ratio, print_h = (3 / 2, 1) if camera in WIDE else (4 / 3, 8 / 9)
    h = 1824 if camera in WIDE else 1500
    w = round(h * ratio)
    y, x = np.mgrid[0:h, 0:w].astype(np.float64)
    x, y = (x + .5 - w / 2) / (h / 2), (y + .5 - h / 2) / (h / 2)       # half the sensor's height is 1, as Lensfun has it
    px = 2 / h / print_h

    def on_sensor(r, abc):
        a, b, c = abc
        return r * (a * r ** 3 + b * r * r + c * r + 1 - a - b - c)

    if straight:
        # the biggest picture of which no edge leaves the frame
        t = np.linspace(0, 1, 200)
        ex, ey = print_h * np.concatenate([1.5 * t, 0 * t + 1.5]), print_h * np.concatenate([0 * t + 1, t])
        far, lo, hi = np.hypot(ex, ey), .5, 1.5
        for _ in range(40):
            k = (lo + hi) / 2
            m = on_sensor(far * k, straight[0]) / far
            lo, hi = (k, hi) if (ex * m <= 1.5 * print_h).all() and (ey * m <= print_h).all() else (lo, k)
        g = chart(x * lo / print_h, y * lo / print_h, px * lo)
    elif lens:
        r = np.linspace(0, 2.6, 20001)                          # on the print, and where on the sensor that is
        on = on_sensor(r, lens[0])
        n = int(np.argmax(np.diff(on) <= 0)) or len(on)
        far = np.hypot(x, y)
        back = np.interp(far, on[:n], r[:n]) / np.maximum(far, 1e-9) / print_h
        g = chart(x * back, y * back, px)
        if len(lens) > 1:
            q, k = far * far / (ratio * ratio + 1), lens[1]     # 1 in a corner
            g *= np.clip(1 + k[0] * q + k[1] * q * q + k[2] * q ** 3, 0, None)[..., None]
    else:
        g = chart(x / print_h, y / print_h, px)
    with open(path, "wb") as f:
        f.write(b"PF\n%d %d\n-1.0\n" % (w, h))
        f.write(g[::-1].astype("<f4").tobytes())


def build(out, fos):
    core, sim = ROOT / "chdk" / "core", fos / "sim"
    parts = [sim / "films.c"] + [fos / f"fos_{n}.c" for n in ("dev", "print", "looks", "film", "gfx", "jpeg")]
    opts = ["gcc", "-std=gnu99", "-O2", "-w", "-DFOS_DEV_TEST", f"-I{fos}", f"-I{sim}", f"-I{core}"]
    ours = opts + ["-DFOS_LOWMEM", "-DFOS_POWERSHOT"]
    (out / "core.c").write_text('#include "devtest.c"\n'
                                "void *fos_port_spare(int size) { return fos_port_alloc(size); }\n"
                                "int fos_port_close(void *f) { return !f || fclose(f) == 0; }\n", encoding="ascii")
    jobs = [["gcc", "-O2", "-w", "-o", out / "mkcr2", sim / "tools" / "mkcr2.c", "-lm"],
            opts + ["-o", out / "eos", sim / "devtest.c", sim / "port_files.c", *parts, "-lm"],
            opts + ["-Dfos_port_close=its_close", "-c", sim / "port_files.c", "-o", out / "files.o"]]
    together(jobs)
    together([ours + ["-g", "-fsanitize=address,undefined", "-fno-sanitize=alignment", "-o", out / "core", out / "core.c",
                      out / "files.o", *parts, core / "fos_lens.c", "-lm"]])


def together(jobs, **kw):
    running = [subprocess.Popen([str(a) for a in j], **kw) for j in jobs]
    if any([p.wait() for p in running]):
        raise SystemExit("FAIL: a program could not be made or run")


def develop(out, tables, program, raw, size):
    """A CR2 file developed: its JPEG with its top up, and the print for the screen"""
    name = out / f"{program}-{raw}-{size}"
    env = dict(os.environ, FOS_LUT_DIR=str(tables), FOS_STAMP="1", FOS_SIZE=str("SML".index(size)), FOS_JPEG=f"{name}.jpg")
    with open(f"{name}.log", "w", encoding="utf-8") as log:
        r = subprocess.run([str(out / program), "-f", FILM, str(out / f"{raw}.CR2"), f"{name}.FOP", f"{name}.ppm"], cwd=out, env=env, stdout=log, stderr=log)
    if r.returncode:
        raise SystemExit(f"FAIL: {name}\n" + Path(f"{name}.log").read_text(encoding="utf-8")[-2000:])
    return np.asarray(ImageOps.exif_transpose(Image.open(f"{name}.jpg")).convert("RGB")).astype(int)


def means(a, n=8):
    h, w = a.shape[0] // n, a.shape[1] // n
    return a[:h * n, :w * n].reshape(h, n, w, n, 3).mean((1, 3))


def case(out, tables, n, camera, turn, focal=0, fstop=0, *lens):
    """One of CASES: (what, ours, theirs) for each size"""
    raws = {"core": f"{n}", "eos": f"{n}-straight" if lens else f"{n}"}
    for program, raw in raws.items() if lens else [("core", raws["core"])]:
        scene(out / f"{raw}.pfm", camera, lens if program == "core" else None, lens if program == "eos" else None)
        exif = ["--lens", f"{focal},{fstop}"] if program == "core" and lens else []
        subprocess.run([out / "mkcr2", out / f"{raw}.CR2", "--powershot", camera, "--wb", "2.0,1.6", "--image", out / f"{raw}.pfm",
                        "--turn", str(turn), *exif], check=True, stderr=subprocess.DEVNULL)
        (out / f"{raw}.pfm").unlink()
    about = f"{camera}, " + (f"the lens at {focal} mm, f/{fstop}" if lens else {1: "landscape", 3: "upside down"}.get(turn, "portrait"))
    return [(f"{about}, {size}", *(develop(out, tables, program, raw, size) for program, raw in raws.items())) for size in "SML"]


def main():
    out, core = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    tables = next((core / "cards").glob("*/MFILM/DARKROOM"))
    build(out, core / "filmos" / "ml-dev" / "filmos")
    cases = [c for c in CASES if not sys.argv[3:] or c[0] in sys.argv[3:]]
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        done = list(pool.map(lambda c: case(out, tables, *c), *[[(i, *c) for i, c in enumerate(cases)]]))
    bad = 0
    for c, prints in zip(cases, done):
        # the exposure is worked out from other means: a rounding away. The grain lies as the sensor does: 8 x 8 pixels at a time
        most, mean, n = (25, 1.5, 4) if len(c) > 2 else (14, .6, 1) if c[1] == 1 else (8, 1, 8)
        for what, ours, theirs in prints:
            if ours.shape != theirs.shape:
                bad += 1
                print(f"FAIL  {what}: {ours.shape[1]} x {ours.shape[0]}, not {theirs.shape[1]} x {theirs.shape[0]}")
                continue
            d = np.abs(means(ours, n) - means(theirs, n))
            ok = d.max() <= most and d.mean() <= mean
            bad += not ok
            print(f"{'ok  ' if ok else 'FAIL'}  {what}: {ours.shape[1]} x {ours.shape[0]}, off by {d.mean():.2f} of 255, {d.max():.1f} at most")
    if bad:
        raise SystemExit(f"core_prints: {bad} of them FAILED")
    print("core_prints: all prints are as they should be")


if __name__ == "__main__":
    main()
