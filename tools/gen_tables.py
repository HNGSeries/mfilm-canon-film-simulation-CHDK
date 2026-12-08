"""Generate src/mfilm_tables.h: every constant table the integer S pipeline needs.

    python tools/gen_tables.py            # rewrite src/mfilm_tables.h
    python tools/gen_tables.py --check    # exit 1 if src/mfilm_tables.h is out of date

The camera has no FPU worth using and no libm in a CHDK module, so everything that needs
log10 / pow / exp is worked out here once, on a PC, with Python's standard library only:

  MF_CIN_PLACE   linear light (4096 = 1.0, up to 16.0) -> place on the film table's axis,
                 in 1/256 of a grid step. The same formula as Darkrooms' _table_place() and
                 M-Film's fos_dev.c cin[] table: Cineon code (685 + 300 log10(x)) / 1023.
  MF_LOG2_Q16    log2(1 + i/256) in Q16, i = 0..256 (scanner exposure: mean log luminance)
  MF_EXP2_Q16    2^(i/256) in Q16, i = 0..256 (exposure gain from stops)
  MF_PLAIN_PRINT a neutral print over Cineon code, for when no LOOKnn.LUT is given
  MF_CAMERAS     per PowerShot model: camera RGB -> linear sRGB (Q12) and daylight balance (Q12),
                 from the Adobe XYZ -> camera matrices LibRaw carries (colordata.cpp), turned into
                 rgb_cam exactly as LibRaw's cam_xyz_coeff() does.
"""

import argparse
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "src" / "mfilm_tables.h"

GRID = 33
CIN_BLACK = 0.0108          # 10^((95 - 685) * 0.002 / 0.6), as Darkrooms and fos_dev.c

# LibRaw's xyz_rgb (sRGB D65 primaries)
XYZ_RGB = [
    [0.412453, 0.357580, 0.180423],
    [0.212671, 0.715160, 0.072169],
    [0.019334, 0.119193, 0.950227],
]

# Adobe XYZ -> camera matrices (x 10000) as in LibRaw colordata.cpp; CFA at raw (0, 0).
# CFA codes: 0 RGGB, 1 GBRG, 2 GRBG, 3 BGGR (mf_cfa_t).
# Nominal black and the precision it is given at: the masked-column measure has to land near it.
# Matrix, CFA and black checked against LibRaw 0.22.2 (rawpy 0.28) on one CC0 sample per camera
# from raw.pixls.us; LibRaw's measured blacks were 511 / 2048 / 126 / 2048 / 127 / 127 / 513 /
# 128 / 128 / 128 in the order below.
CAMERAS = [
    # model, XYZ -> camera x 10000, CFA at (0, 0), black, black bits
    ("Canon PowerShot G7 X", (9602, -3823, -937, -2984, 11495, 1675, -407, 1415, 5049), 0, 512, 12),
    ("Canon PowerShot G5 X", (9602, -3823, -937, -2984, 11495, 1675, -407, 1415, 5049), 0, 2048, 14),
    ("Canon PowerShot G16", (8020, -2687, -682, -3704, 11879, 2052, -965, 1921, 5556), 0, 128, 12),
    ("Canon PowerShot G7 X Mark II", (9602, -3823, -937, -2984, 11495, 1675, -407, 1415, 5049), 0, 2048, 14),
    ("Canon PowerShot G15", (7474, -2301, -567, -4056, 11456, 2975, -222, 716, 4181), 1, 128, 12),
    ("Canon PowerShot S110", (8039, -2643, -654, -3783, 11230, 2930, -206, 690, 4194), 1, 128, 12),
    ("Canon PowerShot G1 X", (7378, -1255, -1043, -4088, 12251, 2048, -876, 1946, 5805), 0, 512, 14),
    ("Canon PowerShot SX50 HS", (12432, -4753, -1247, -2110, 10691, 1629, -412, 1623, 4926), 0, 128, 12),
    ("Canon PowerShot G12", (13244, -5501, -1248, -1508, 9858, 1935, -270, 1083, 4366), 0, 128, 12),
    ("Canon PowerShot S95", (13440, -5896, -1279, -1236, 9598, 1931, -180, 1001, 4651), 0, 128, 12),
]


def inv3(m):
    a, b, c = m[0]
    d, e, f = m[1]
    g, h, i = m[2]
    det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
    return [
        [(e * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e) / det],
        [(f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det],
        [(d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det],
    ]


def camera_entry(xyz10000):
    cam_xyz = [[xyz10000[3 * r + k] / 10000.0 for k in range(3)] for r in range(3)]
    cam_rgb = [[sum(cam_xyz[i][k] * XYZ_RGB[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
    pre_mul = []
    for i in range(3):
        num = sum(cam_rgb[i])
        cam_rgb[i] = [v / num for v in cam_rgb[i]]
        pre_mul.append(1.0 / num)
    rgb_cam = inv3(cam_rgb)
    mat = [[int(round(v * 4096)) for v in row] for row in rgb_cam]
    day = [pre_mul[0] / pre_mul[1], 1.0, pre_mul[2] / pre_mul[1]]
    return mat, [int(round(v * 4096)) for v in day], day


def cin_place(lin):
    x = max(lin, 0.0) * (1 - CIN_BLACK) + CIN_BLACK
    v = (685 + 300 * math.log10(x)) / 1023
    v = min(max(v, 0.0), 1.0)
    code = int(math.floor(v * 65535 + 0.5))
    return (code * ((GRID - 1) * 256)) >> 16


def plain_print(i):
    v = i / (GRID - 1)
    lin = (10 ** ((v * 1023 - 685) / 300) - CIN_BLACK) / (1 - CIN_BLACK)
    lin = min(max(lin, 0.0), 1.0)
    s = 12.92 * lin if lin <= 0.0031308 else 1.055 * lin ** (1 / 2.4) - 0.055
    return int(math.floor(s * 255 + 0.5))


def c_array(name, ctype, values, per_line=16):
    lines = [f"static const {ctype} {name}[{len(values)}] = {{"]
    for i in range(0, len(values), per_line):
        lines.append("    " + ", ".join(str(v) for v in values[i:i + per_line]) + ",")
    lines.append("};")
    return "\n".join(lines)


def render():
    cin = [cin_place(i / 4096.0) for i in range(4096)]
    cin += [cin_place((4096 + k * 16) / 4096.0) for k in range(3841)]
    log2 = [int(math.floor(math.log2(1 + i / 256.0) * 65536 + 0.5)) for i in range(257)]
    exp2 = [int(math.floor(2 ** (i / 256.0) * 65536 + 0.5)) for i in range(257)]
    plain = [plain_print(i) for i in range(GRID)]

    cams = []
    for model, xyz, cfa, black, black_bits in CAMERAS:
        mat, day, _ = camera_entry(xyz)
        cams.append(
            "    { \"%s\", %d, %d, %d,\n      { { %d, %d, %d }, { %d, %d, %d }, { %d, %d, %d } },\n      { %d, %d, %d } },"
            % (model, cfa, black, black_bits, *mat[0], *mat[1], *mat[2], *day)
        )

    return "\n".join([
        "/* Generated by tools/gen_tables.py -- do not edit by hand. */",
        "#ifndef MFILM_TABLES_H",
        "#define MFILM_TABLES_H",
        "",
        "#include \"mfilm_config.h\"",
        "",
        "/* Linear light -> film table place (1/256 grid step). Index: lin < 4096 ? lin : 4096 + ((lin - 4096) >> 4),",
        " * lin in 1/4096 (4096 = 1.0) up to 65535 (16.0). */",
        "#define MF_CIN_PLACE_N %d" % len(cin),
        c_array("MF_CIN_PLACE", "uint16_t", cin),
        "",
        "/* log2(1 + i/256) and 2^(i/256), Q16 */",
        c_array("MF_LOG2_Q16", "uint32_t", log2, 12),
        "",
        c_array("MF_EXP2_Q16", "uint32_t", exp2, 12),
        "",
        "/* Neutral print (sRGB 8-bit) for each of the 33 Cineon grid codes: the fallback table */",
        c_array("MF_PLAIN_PRINT", "uint8_t", plain),
        "",
        "/* Camera RGB -> linear sRGB (Q12) and daylight balance R, G, B (Q12, G = 4096);",
        " * nominal black level at black_bits precision. */",
        "typedef struct {",
        "    const char *model;",
        "    int cfa_at_origin;",
        "    int black;",
        "    int black_bits;",
        "    int16_t rgb_cam_q12[3][3];",
        "    int16_t daylight_q12[3];",
        "} mf_camera_color_t;",
        "",
        "#define MF_CAMERA_COUNT %d" % len(cams),
        "static const mf_camera_color_t MF_CAMERAS[MF_CAMERA_COUNT] = {",
        *cams,
        "};",
        "",
        "#endif /* MFILM_TABLES_H */",
        "",
    ])


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--show", action="store_true", help="print the camera matrices and daylight balance")
    a = ap.parse_args()
    text = render()
    if a.show:
        for model, xyz, *_ in CAMERAS:
            mat, day_q, day = camera_entry(xyz)
            print(model, "rgb_cam_q12", mat, "daylight", [round(v, 4) for v in day])
    if a.check:
        cur = OUT.read_text(encoding="ascii") if OUT.is_file() else ""
        if cur.replace("\r\n", "\n") != text:
            print("src/mfilm_tables.h is out of date: run python tools/gen_tables.py", file=sys.stderr)
            return 1
        print("src/mfilm_tables.h is up to date")
        return 0
    OUT.write_text(text, encoding="ascii", newline="\n")
    print(f"wrote {OUT.relative_to(ROOT)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
