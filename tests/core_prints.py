"""The G7 X Mark II darkroom's prints, looked at on a PC:

    python tests/core_prints.py OUT_DIR CORE_DIR

CORE_DIR is the folder chdk/build_core.sh built the core in. The darkroom is made twice from its sources: as an EOS
camera has it, with all of a bigger print's sums in memory, and as this core has it, which reads the RAW file a second
time (chdk/core/fos_big.inc). Both develop the same made-up RAW files:

- without a lens: the same picture, in each size, landscape and portrait;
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
W, H = 2736, 1824                       # of the made-up scenes; a large print
FILM = "portra400"
# focal length, f-number: Lensfun's a, b, c (distortion, ptlens) and k1, k2, k3 (vignetting, pa) of
# "Canon G7 X & compatibles" there. The second is between those that were measured.
LENS = {(8.8, 1.8): ((0.03872, -0.15563, 0.02544), (-0.2553, -0.117, -0.7056)),
        (11.3, 4.0): ((0.0126008, -0.0591835, -0.02309), (-0.19287, 0.33748, -0.69218))}


def chart(u, v):
    """The scene at u, v (half the picture's height is 1), linear: a grid, a diagonal, some colour."""
    def line(t, step, wide):
        return np.clip((wide - np.abs(t - np.round(t / step) * step)) / (2 / H) + .5, 0, 1)

    g = np.full(u.shape + (3,), .18, np.float32) * (1 + .3 * np.sin(u * 3) * np.cos(v * 4))[..., None]
    blue = ((np.floor(u * 4) + np.floor(v * 4)) % 7 == 0)[..., None]
    g = np.where(blue, g * np.array([.4, 1.1, 1.6], np.float32), g)
    grid = np.maximum(line(u, .25, .006), line(v, .25, .006))[..., None]
    g = g * (1 - grid) + np.array([.75, .70, .6], np.float32) * grid
    d = np.clip((.004 - np.abs(v - u / 1.5)) / (2 / H) + .5, 0, 1)[..., None]
    return g * (1 - d) + np.array([.6, .05, .05], np.float32) * d


def scene(path, lens=None):
    """The chart as a picture (PFM), or as the lens puts it on the sensor."""
    y, x = np.mgrid[0:H, 0:W].astype(np.float64)
    x, y = (x + .5 - W / 2) / (H / 2), (y + .5 - H / 2) / (H / 2)
    if lens:
        (a, b, c), k = lens
        r = np.linspace(0, 2.6, 20001)                          # on the print, and where on the sensor that is
        on = r * (a * r ** 3 + b * r * r + c * r + 1 - a - b - c)
        n = int(np.argmax(np.diff(on) <= 0)) or len(on)
        far = np.hypot(x, y)
        back = np.interp(far, on[:n], r[:n]) / np.maximum(far, 1e-9)
        q = far * far / 3.25                                    # 1 in a corner
        g = chart(x * back, y * back) * np.clip(1 + k[0] * q + k[1] * q * q + k[2] * q ** 3, 0, None)[..., None]
    else:
        g = chart(x, y)
    with open(path, "wb") as f:
        f.write(b"PF\n%d %d\n-1.0\n" % (W, H))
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


def main():
    out, core = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    tables = core / "card" / "MFILM" / "DARKROOM"
    build(out, core / "filmos" / "ml-dev" / "filmos")
    scene(out / "straight.pfm")
    made = {"plain": ["straight", []], "turned": ["straight", ["--turn", "6"]]}
    for i, ((mm, f), lens) in enumerate(LENS.items()):
        scene(out / f"lens{i}.pfm", lens)
        made[f"lens{i}"] = [f"lens{i}", ["--lens", f"{mm},{f}"]]
    together([[out / "mkcr2", out / f"{n}.CR2", "--g7x2", "--wb", "2.0,1.6", "--image", out / f"{p}.pfm", *o] for n, (p, o) in made.items()],
             stdout=subprocess.DEVNULL)

    bad = 0

    def check(what, ours, theirs, most, mean, n):
        nonlocal bad
        if ours.shape != theirs.shape:
            bad += 1
            print(f"FAIL  {what}: {ours.shape[1]} x {ours.shape[0]}, not {theirs.shape[1]} x {theirs.shape[0]}")
            return
        d = np.abs(means(ours, n) - means(theirs, n))
        ok = d.max() <= most and d.mean() <= mean
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'}  {what}: {ours.shape[1]} x {ours.shape[0]}, off by {d.mean():.2f} of 255, {d.max():.1f} at most")

    todo = [(program, raw, size) for raw in made for size in "SML" for program in (("eos", "core") if raw in ("plain", "turned") else ("core",))]
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        prints = dict(zip(todo, pool.map(lambda job: develop(out, tables, *job), todo)))
    for size in "SML":                  # the exposure is worked out from other means: a rounding away
        check(f"{size}, landscape", prints["core", "plain", size], prints["eos", "plain", size], 14, .6, 1)
        # the grain lies as the sensor does: 8 x 8 pixels at a time
        check(f"{size}, portrait", prints["core", "turned", size], prints["eos", "turned", size], 8, 1, 8)
        for i, (mm, f) in enumerate(LENS):
            check(f"{size}, the lens at {mm} mm, f/{f}", prints["core", f"lens{i}", size], prints["eos", "plain", size], 25, 1.5, 4)
    if bad:
        raise SystemExit(f"core_prints: {bad} of them FAILED")
    print("core_prints: all prints are as they should be")


if __name__ == "__main__":
    main()
