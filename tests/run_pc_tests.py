"""Compile and run the mfilm-chdk C core test harness (including ASan/UBSan on GCC/WSL)
and Python integration tests on PC, then clean build/ and tests/out/ by default.

Usage:
    python tests/run_pc_tests.py [--keep-artifacts]
"""

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
OUT = ROOT / "tests" / "out"
VCVARS = Path(r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat")
DARKROOMS_VENV_PY = Path(r"D:\Claude\darkrooms\app\.venv\Scripts\python.exe")

C_SOURCES = [
    "src/mfilm_menu.c",
    "src/mfilm_roll.c",
    "src/mfilm_dev_s.c",
    "tests/test_mfilm_core.c",
]


def run(cmd, **kw):
    r = subprocess.run(cmd, cwd=ROOT, **kw)
    if r.returncode != 0:
        raise SystemExit(r.returncode)


def to_wsl_path(p: Path) -> str:
    s = str(p.resolve())
    if len(s) >= 2 and s[1] == ":":
        return f"/mnt/{s[0].lower()}/{s[3:].replace(os.sep, '/')}"
    return s.replace(os.sep, "/")


def compile_and_run_c():
    BUILD.mkdir(parents=True, exist_ok=True)
    OUT.mkdir(parents=True, exist_ok=True)

    if os.name == "nt" and shutil.which("wsl"):
        wsl_root = to_wsl_path(ROOT)
        srcs = " ".join(C_SOURCES)
        print("=== Compiling & running C core test harness via WSL GCC (-Wall -Wextra -Werror -std=c99) ===")
        cmd = (
            f"cd '{wsl_root}' && "
            f"gcc -Wall -Wextra -Werror -std=c99 -O2 -Isrc {srcs} -lm -o build/test_mfilm_core && "
            f"./build/test_mfilm_core && "
            f"echo '=== Running ASan + UBSan pass via WSL GCC ===' && "
            f"gcc -Wall -Wextra -Werror -std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer "
            f"-Isrc {srcs} -lm -o build/test_mfilm_core_san && "
            f"./build/test_mfilm_core_san"
        )
        run(["wsl", "-e", "bash", "-lc", cmd])
        return

    exe = BUILD / ("test_mfilm_core.exe" if os.name == "nt" else "test_mfilm_core")
    if shutil.which("gcc") or shutil.which("clang"):
        cc = shutil.which("gcc") or shutil.which("clang")
        print(f"=== Compiling & running C core test harness with {Path(cc).name} ===")
        run([cc, "-Wall", "-Wextra", "-Werror", "-std=c99", "-O2", "-Isrc", *C_SOURCES, "-lm", "-o", str(exe)])
    elif os.name == "nt" and VCVARS.is_file():
        print("=== Compiling & running C core test harness with MSVC (cl /W4 /WX) ===")
        srcs = " ".join(C_SOURCES)
        cmd = (
            f'call "{VCVARS}" >nul && '
            f'cl /nologo /W4 /WX /D_CRT_SECURE_NO_WARNINGS /O2 /Isrc '
            f'/Fe"{exe}" /Fo"{BUILD.as_posix()}/" {srcs}'
        )
        run(cmd, shell=True)
    else:
        raise SystemExit("No C compiler found (expected WSL gcc, native gcc/clang, or MSVC Build Tools).")

    run([str(exe)])


def cleanup():
    for d in (BUILD, OUT):
        if d.exists():
            shutil.rmtree(d, ignore_errors=True)


def main():
    ap = argparse.ArgumentParser(description="Compile and run mfilm-chdk PC tests.")
    ap.add_argument("--keep-artifacts", action="store_true", help="Keep build/ and tests/out/ after tests finish.")
    args = ap.parse_args()

    try:
        compile_and_run_c()
        print("=== Running Python PC integration tests (JPEG + Darkrooms ROLL_001.TXT + CHDK Lua check) ===")
        py = str(DARKROOMS_VENV_PY) if DARKROOMS_VENV_PY.is_file() else sys.executable
        run([py, "-m", "unittest", "discover", "-s", "tests", "-p", "test_pc_integration.py", "-v"])
    finally:
        if not args.keep_artifacts:
            cleanup()


if __name__ == "__main__":
    main()
