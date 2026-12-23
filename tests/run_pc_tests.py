"""Compile and run the mfilm-chdk tests on a PC, then clean build/ and tests/out/ by default.

    python tests/run_pc_tests.py [--keep-artifacts]

1. tools/gen_tables.py --check: src/mfilm_tables.h matches its generator.
2. C core tests with GCC -Wall -Wextra -Werror -std=c99, linked WITHOUT -lm, then again under
   AddressSanitizer + UndefinedBehaviorSanitizer (leak check on, first error is fatal).
3. No floating point: every src/*.c compiles with -mgeneral-regs-only (x86 GCC rejects any float/double),
   and, when arm-none-eabi-gcc is installed, as soft-float objects for the three camera processor
   families (DIGIC 4 / 5 armv5te ARM code, DIGIC 6 Cortex-R4 Thumb-2, DIGIC 7 armv7-a Thumb-2) whose
   undefined symbols must include no soft-float helper (__aeabi_f*, __aeabi_d*, __aeabi_[u]i2f / i2d
   ...), no libm function and no 64-bit libgcc helper, and whose code has no VFP instruction (objdump).
4. Optional CHDK module: with CHDK_SRC set to a CHDK 1.7.0 source tree, chdk/build_flt.sh builds the
   real MFILM.FLT for each family into build/chdk/<family> and fails on any symbol CHDK does not
   export, any 64-bit helper, soft-float, libm or VFP instruction. Without CHDK_SRC this prints SKIP.
   With MFILM_EOS set to a clone of mfilm-canon-film-simulation as well, chdk/build_core.sh builds the
   G7 X Mark II core into build/core, and tests/core_sim.c runs that core here against a pretend camera
   (keys, screen, card, memory): with CHDK's allocator in the camera's 4 MB, turned on a second time on
   the same card, and under the sanitizers.
5. Optional real CR2 files (CC0 samples, never committed): set MF_CR2_DIR to a folder with any of
   G7X, G5X, G7X2, G16, G15, S110, G1X, SX50, G12, S95 (.CR2), and MF_LUT_PATH to a LOOKnn.LUT. Each
   is developed in Mode B and Mode C by tests/mf_dev_cli.c; results go to
   tests/out/real/results.json for the Python checks. With MFILM_DARKROOMS_DIR set to a Darkrooms
   checkout (app/ and lab/), the same files are also developed by Darkrooms for a colour comparison;
   without it that comparison prints SKIP. Without MF_CR2_DIR this step prints SKIP.
6. Python integration tests (Pillow, CHDK Lua probe, and the roll log read-back by Darkrooms rolls.py
   when MFILM_DARKROOMS_DIR is set). The Python used is MFILM_DARKROOMS_PYTHON, else the Darkrooms
   app/.venv, else the Python running this script (it needs Pillow).

On Windows the C steps run in WSL.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
OUT = ROOT / "tests" / "out"
REAL = OUT / "real"
DARKROOMS_ENV = "MFILM_DARKROOMS_DIR"   # a Darkrooms checkout with app/ and lab/ (optional)

SRC = [
    "src/mfilm_fmt.c",
    "src/mfilm_menu.c",
    "src/mfilm_roll.c",
    "src/mfilm_mem.c",
    "src/mfilm_cr2.c",
    "src/mfilm_dev_s.c",
]
C_TESTS = {
    "test_mfilm_core": SRC + ["tests/test_mfilm_core.c"],
}
CLI_SOURCES = ["src/mfilm_mem.c", "src/mfilm_cr2.c", "src/mfilm_dev_s.c", "tests/mf_dev_cli.c"]
CFLAGS = "-Wall -Wextra -Werror -std=c99"
# The camera processor families, with the instruction set chdk/build_flt.sh builds each in
ARM_TARGETS = {
    "d45": "-march=armv5te -mtune=arm946e-s -marm -mfloat-abi=soft -Os",    # G12, S95, G15, S110, G1 X, SX50 HS
    "d6": "-mcpu=cortex-r4 -mthumb -mfloat-abi=soft -Os",                   # G7 X, G5 X, G16
    "d7": "-march=armv7-a -mthumb -mfloat-abi=soft -Os",                    # G7 X Mark II
}
CR2_CAMERAS = ("G7X", "G5X", "G7X2", "G16", "G15", "S110", "G1X", "SX50", "G12", "S95")
# Soft-float helpers: __aeabi_f*/d* (arithmetic, compares, f2d, f2iz...) and the int -> float
# conversions __aeabi_i2f, ui2f, i2d, ui2d, l2f, ul2f, l2d, ul2d
FLOAT_OR_LIBM = re.compile(r"^(__aeabi_[fd]\w*|__aeabi_[iu]?[fd]2\w*|__aeabi_u?[il]2[fd]\w*|(pow|exp|exp2|log|log2|log10|sqrt|cos|sin|tan|floor|ceil|fabs|round|lround)f?)$")
# libgcc helpers CHDK does not export: 64-bit multiply / divide / shifts, Thumb-1 switch tables
# (the 32-bit division helpers __aeabi_[u]idiv[mod] are exported and allowed)
LIBGCC_64 = re.compile(r"^(__aeabi_(u?ldivmod|l\w+)|__(u?(div|mod)di3|mul\w*di3)|__gnu_thumb1_case_\w+)$")
FILMS_EV_Q16 = {"portra400": 19661}       # film EV in the Darkrooms film catalogue: portra400 ev = 0.3


def run(cmd, **kw):
    kw.setdefault("cwd", ROOT)
    r = subprocess.run(cmd, **kw)
    if r.returncode != 0:
        raise SystemExit(r.returncode)
    return r


def to_wsl_path(p: Path) -> str:
    s = str(p.resolve())
    if len(s) >= 2 and s[1] == ":":
        return f"/mnt/{s[0].lower()}/{s[3:].replace(os.sep, '/')}"
    return s.replace(os.sep, "/")


def use_wsl() -> bool:
    return os.name == "nt" and shutil.which("wsl") is not None


def sh(script: str, capture=False):
    """Run a POSIX shell script at the repository root (WSL on Windows)."""
    if use_wsl():
        cmd = ["wsl", "-e", "bash", "-lc", f"cd '{to_wsl_path(ROOT)}' && {script}"]
    else:
        cmd = ["bash", "-lc", script]
    return run(cmd, capture_output=capture, text=True if capture else None)


def host_path(p: Path) -> str:
    return to_wsl_path(p) if use_wsl() else str(p)


def check_tables():
    print("=== tools/gen_tables.py --check ===")
    run([sys.executable, "tools/gen_tables.py", "--check"])


def compile_and_run_c():
    BUILD.mkdir(parents=True, exist_ok=True)
    OUT.mkdir(parents=True, exist_ok=True)
    if os.name == "nt" and not use_wsl():
        raise SystemExit("WSL is required on Windows (GCC, sanitizers, arm-none-eabi-gcc).")
    for name, sources in C_TESTS.items():
        srcs = " ".join(sources)
        print(f"=== {name}: gcc {CFLAGS} -O2, no -lm ===")
        sh(f"gcc {CFLAGS} -O2 -Isrc {srcs} -o build/{name} && ./build/{name}")
        print(f"=== {name} under ASan + UBSan (leaks checked, first error fatal) ===")
        sh(f"gcc {CFLAGS} -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer "
           f"-Isrc {srcs} -o build/{name}_san && "
           f"ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 "
           f"./build/{name}_san")


def check_no_float():
    print("=== No floating point: gcc -mgeneral-regs-only on every src/*.c ===")
    sh(" && ".join(f"gcc {CFLAGS} -O2 -mgeneral-regs-only -Isrc -c {s} -o build/nofloat.o" for s in SRC)
       + " && echo 'OK: no float/double in src/'")

    has_arm = sh("command -v arm-none-eabi-gcc >/dev/null && echo yes || echo no", capture=True).stdout.strip()
    if has_arm != "yes":
        print("SKIP: arm-none-eabi-gcc not installed (camera soft-float check)")
        return
    for fam, flags in ARM_TARGETS.items():
        print(f"=== ARM camera build check ({fam}): arm-none-eabi-gcc {flags} ===")
        objs = []
        cmds = [f"mkdir -p build/arm/{fam}"]
        for s in SRC:
            o = f"build/arm/{fam}/" + Path(s).stem + ".o"
            objs.append(o)
            cmds.append(f"arm-none-eabi-gcc {CFLAGS} {flags} -Isrc -c {s} -o {o}")
        sh(" && ".join(cmds))
        undef = sh(f"arm-none-eabi-nm -u {' '.join(objs)}", capture=True).stdout
        names = sorted({ln.split()[-1] for ln in undef.splitlines() if ln.strip().startswith("U ")})
        print("undefined symbols:", " ".join(names))
        bad = [n for n in names if FLOAT_OR_LIBM.match(n)]
        if bad:
            raise SystemExit(f"FAIL: floating point / libm symbols in the {fam} objects: {bad}")
        bad = [n for n in names if LIBGCC_64.match(n)]
        if bad:
            raise SystemExit(f"FAIL: libgcc helpers CHDK does not export in the {fam} objects: {bad}")
        dis = sh(f"arm-none-eabi-objdump -d {' '.join(objs)}", capture=True).stdout
        vfp = sorted({f[2].split()[0] for f in (ln.split("\t") for ln in dis.splitlines())
                      if len(f) >= 3 and f[2][:1] == "v" and f[2][1:2].isalpha()})
        if vfp:
            raise SystemExit(f"FAIL: VFP instructions in the {fam} objects: {vfp}")
        print(f"OK ({fam}): no soft-float helper, no libm symbol, no 64-bit helper, no VFP instruction")
        print(sh(f"arm-none-eabi-size {' '.join(objs)}", capture=True).stdout, end="")


def chdk_module():
    chdk_src = os.environ.get("CHDK_SRC")
    if not chdk_src:
        print("SKIP: CHDK .flt module build (set CHDK_SRC to a CHDK 1.7.0 source tree, as a WSL path on Windows)")
        return
    print("=== CHDK 1.7.0 module: chdk/build_flt.sh -> build/chdk/{d45,d6,d7}/MFILM.FLT ===")
    sh(f"CHDK_SRC='{chdk_src}' bash chdk/build_flt.sh build/chdk")
    if not os.environ.get("MFILM_EOS"):
        print("SKIP: the G7 X Mark II core (set MFILM_EOS to a clone of mfilm-canon-film-simulation, as a WSL path on Windows)")
        return
    print("=== G7 X Mark II core: chdk/build_core.sh -> build/core/card ===")
    sh(f"CHDK_SRC='{chdk_src}' MFILM_EOS='{os.environ['MFILM_EOS']}' MF_CARD_DIR='{os.environ.get('MF_CARD_DIR', '')}' "
       "bash chdk/build_core.sh build/core")
    print("=== The core against a pretend camera (tests/core_sim.c) ===")
    sh("SIM_SAN= bash tests/build_core_sim.sh build/sim build/core && bash tests/build_core_sim.sh build/simsan build/core")
    go = "./build/{0}/core_sim build/{0}/card build/{0}/shots build/{0}/a.CR2 build/{0}/b.CR2"
    sh("for d in sim simsan simsharp simfour simtouch simtouch2 simother simdial simdialsan; do rm -rf build/$d/card build/$d/shots; mkdir -p build/$d/shots; cp -r build/core/card build/$d/card; done; "
       "(SIM_HEAP=pc " + go.format("simsan") + " && SIM_HEAP=pc ./build/simsan/core_sim build/simdialsan/card build/simdialsan/shots "
       "build/simsan/a.CR2 build/simsan/b.CR2 dial) > build/simsan/out.txt 2>&1 & "   # at the same time: they are the slowest
       "./build/sim/core_sim build/simdial/card build/simdial/shots build/sim/a.CR2 build/sim/b.CR2 dial && "
       "./build/sim/core_sim build/simsharp/card build/simsharp/shots build/sim/a.CR2 build/sim/b.CR2 sharp && "
       "SIM_EXMEM=4096 ./build/sim/core_sim build/simfour/card build/simfour/shots build/sim/a.CR2 build/sim/b.CR2 sharp && "
       "./build/sim/core_sim build/simother/card build/simother/shots build/sim/a.CR2 build/sim/b.CR2 other && "
       "./build/sim/core_sim build/simtouch/card build/simtouch/shots build/sim/a.CR2 build/sim/b.CR2 touch && "
       "./build/sim/core_sim build/simtouch2/card build/simtouch2/shots build/sim/a.CR2 build/sim/b.CR2 touch2 && "
       + go.format("sim") + " && " + go.format("sim") + " again; ok=$?; wait $! || ok=1; echo '--- under the sanitizers'; cat build/simsan/out.txt; exit $ok")


def darkrooms_dir():
    """The Darkrooms checkout from MFILM_DARKROOMS_DIR, or None when it is not set."""
    env = os.environ.get(DARKROOMS_ENV)
    if not env:
        return None
    p = Path(env)
    if not (p / "lab" / "darkroom.py").is_file() or not (p / "app" / "darkrooms" / "rolls.py").is_file():
        raise SystemExit(f"FAIL: {DARKROOMS_ENV}={env!r} has no lab/darkroom.py or app/darkrooms/rolls.py")
    return p


def python_for_tests():
    """MFILM_DARKROOMS_PYTHON, else the Darkrooms app virtual environment, else this Python."""
    env = os.environ.get("MFILM_DARKROOMS_PYTHON")
    if env:
        return env
    d = darkrooms_dir()
    if d:
        for venv_py in (d / "app" / ".venv" / "Scripts" / "python.exe", d / "app" / ".venv" / "bin" / "python"):
            if venv_py.is_file():
                return str(venv_py)
    return sys.executable


def real_cr2():
    cr2_dir = os.environ.get("MF_CR2_DIR")
    lut = os.environ.get("MF_LUT_PATH")
    if not cr2_dir or not lut:
        print("SKIP: real CR2 develop (set MF_CR2_DIR and MF_LUT_PATH to run it)")
        return
    cr2_dir, lut = Path(cr2_dir), Path(lut)
    film = os.environ.get("MF_FILM", "portra400")
    film_ev = FILMS_EV_Q16.get(film, 0)
    REAL.mkdir(parents=True, exist_ok=True)
    print("=== Real CR2 develop (tests/mf_dev_cli.c) ===")
    sh(f"gcc {CFLAGS} -O2 -Isrc {' '.join(CLI_SOURCES)} -o build/mf_dev_cli")
    results = []
    for cam in CR2_CAMERAS:
        src = cr2_dir / f"{cam}.CR2"
        if not src.is_file():
            print(f"SKIP: {src} missing")
            continue
        for mode in ("B", "C"):
            out = REAL / f"{cam}_{mode}.JPG"
            cmd = (f"./build/mf_dev_cli '{host_path(src)}' '{host_path(out)}' --lut '{host_path(lut)}' "
                   f"--mode {mode} --ev-q16 {film_ev}")
            argv = ["wsl", "-e", "bash", "-lc", f"cd '{to_wsl_path(ROOT)}' && /usr/bin/time -v {cmd}"] if use_wsl() \
                else ["bash", "-lc", f"/usr/bin/time -v {cmd}"]
            r = subprocess.run(argv, cwd=ROOT, capture_output=True, text=True)
            kv = dict(ln.split("=", 1) for ln in r.stdout.splitlines() if "=" in ln)
            rss = re.search(r"Maximum resident set size \(kbytes\): (\d+)", r.stderr)
            secs = re.search(r"Elapsed \(wall clock\) time.*: ([\d:.]+)", r.stderr)
            kv.update(camera=cam, mode_requested=mode, exit=r.returncode, jpg=str(out), lut=str(lut), film=film,
                      process_max_rss_kb=int(rss.group(1)) if rss else None, wall=secs.group(1) if secs else None,
                      jpg_bytes=out.stat().st_size if out.is_file() else 0)
            print(f"{cam} mode {mode}: err={kv.get('err')} out={kv.get('out')} peak_ram={kv.get('peak_ram_bytes')} B "
                  f"black_q4={kv.get('black_q4')} ev_q16={kv.get('ev_q16')} mean_rgb={kv.get('mean_rgb')} "
                  f"jpg={kv['jpg_bytes']} B wall={kv['wall']}")
            results.append(kv)

    d = darkrooms_dir()
    tables = lut.parent
    if d is None:
        print(f"SKIP: Darkrooms colour comparison ({DARKROOMS_ENV} not set; set it to a Darkrooms checkout "
              "with lab/darkroom.py to compare)")
    elif not (tables / "TABLES.txt").is_file():
        print(f"SKIP: Darkrooms colour comparison (no TABLES.txt next to {lut.name})")
    else:
        lab, py = d / "lab", python_for_tests()
        print("=== Darkrooms reference develop (no grain, half size) ===")
        for cam in CR2_CAMERAS:
            src = cr2_dir / f"{cam}.CR2"
            if src.is_file():
                ref = REAL / f"{cam}_darkrooms.png"
                run([py, "darkroom.py", str(src), "--film", film, "--tables", str(tables), "--no-grain", "--half",
                     "--out", str(ref)], cwd=lab)
                for kv in results:
                    if kv["camera"] == cam:
                        kv["darkrooms_ref"] = str(ref)
    (REAL / "results.json").write_text(json.dumps(results, indent=2), encoding="ascii")


def cleanup():
    for d in (BUILD, OUT):
        if d.exists():
            shutil.rmtree(d, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description="Compile and run mfilm-chdk PC tests.")
    ap.add_argument("--keep-artifacts", action="store_true", help="Keep build/ and tests/out/ after tests finish.")
    args = ap.parse_args()

    try:
        check_tables()
        compile_and_run_c()
        check_no_float()
        chdk_module()
        real_cr2()
        print("=== Python PC integration tests (JPEG + real CR2 + Darkrooms ROLL_001.TXT + CHDK Lua check) ===")
        py = python_for_tests()
        run([py, "-m", "unittest", "discover", "-s", "tests", "-p", "test_pc_integration.py", "-v"])
    finally:
        if not args.keep_artifacts:
            cleanup()


if __name__ == "__main__":
    main()
