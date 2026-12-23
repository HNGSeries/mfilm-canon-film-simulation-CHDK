"""Make src/mfilm_font.h: the anti-aliased fonts of the M-Film core screen (chdk/core).

    python tools/gen_font.py --jetbrains DIR --symbols SymbolsNerdFont-Regular.ttf

Text is JetBrains Mono (SIL OFL 1.1); the icons are from Symbols Nerd Font (Material Design Icons,
Apache 2.0). Sizes are for the 720 x 480 canvas of src/mfilm_ui.c. Glyphs are 4 bits per pixel,
two pixels a byte (left pixel in the high nibble), each row starting on a new byte. Needs Pillow.
"""

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
ASCII = "".join(chr(c) for c in range(32, 127)) + "\u00b7"
DIGITS = "0123456789/%"
# name, codepoint in Symbols Nerd Font
ICONS = [
    ("CAMERA", 0xF0100), ("FILM", 0xF022F), ("FLASK", 0xF0093), ("CHECK", 0xF012C),
    ("LEFT", 0xF0141), ("RIGHT", 0xF0142), ("ALERT", 0xF0026), ("WIFI", 0xF05A9),
    ("LOCK", 0xF033E), ("IMAGE", 0xF02E9), ("SAVE", 0xF0193), ("CIRCLE", 0xF012F),
]


def glyph(font, ch):
    x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")
    w, h = x1 - x0, y1 - y0
    adv = round(font.getlength(ch))
    if w <= 0 or h <= 0:
        return 0, 0, 0, 0, adv, b""
    im = Image.new("L", (w, h), 0)
    ImageDraw.Draw(im).text((-x0, -y0), ch, font=font, fill=255, anchor="ls")
    px = im.load()
    out = bytearray()
    for y in range(h):
        for x in range(0, w, 2):
            a = (px[x, y] + 8) // 17
            b = (px[x + 1, y] + 8) // 17 if x + 1 < w else 0
            out.append(a << 4 | b)
    return w, h, x0, -y0, adv, bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--jetbrains", required=True)
    ap.add_argument("--symbols", required=True)
    ap.add_argument("--out", default=str(ROOT / "src" / "mfilm_font.h"))
    a = ap.parse_args()
    jb = Path(a.jetbrains)
    fonts = [
        ("S", jb / "JetBrainsMono-SemiBold.ttf", 22, ASCII),
        ("M", jb / "JetBrainsMono-SemiBold.ttf", 28, ASCII),
        ("L", jb / "JetBrainsMono-ExtraBold.ttf", 42, ASCII),
        ("XL", jb / "JetBrainsMono-ExtraBold.ttf", 104, DIGITS),
        ("ICON", Path(a.symbols), 34, "".join(chr(c) for _, c in ICONS)),
        ("ICONL", Path(a.symbols), 72, "".join(chr(c) for _, c in ICONS)),
    ]
    out = [
        "/* Made by tools/gen_font.py. Do not edit.",
        " * JetBrains Mono (c) The JetBrains Mono Project Authors, SIL Open Font License 1.1;",
        " * icons: Material Design Icons (Apache 2.0) from Symbols Nerd Font. See licenses/FONTS.txt. */",
        "#ifndef MFILM_FONT_H", "#define MFILM_FONT_H", "", "#include \"mfilm_config.h\"", "",
        "/* bitmap offset; size; x of the left edge and height of the top edge from the pen on the baseline */",
        "typedef struct { uint32_t off; uint8_t w, h; int8_t x, top; uint8_t adv; } mf_glyph_t;",
        "typedef struct { const uint8_t *bits; const mf_glyph_t *glyphs; int count, cap; } mf_font_t;", "",
        "enum {",
    ]
    for i, (n, _) in enumerate(ICONS):
        out.append(f"    MF_ICON_{n} = {i},")
    out += ["    MF_ICON_COUNT", "};", "", f"#define MF_FONT_DIGITS \"{DIGITS}\"", ""]
    total = 0
    decl = []
    for name, path, size, chars in fonts:
        f = ImageFont.truetype(str(path), size)
        bits = bytearray()
        rows = []
        for ch in chars:
            w, h, x, top, adv, data = glyph(f, ch)
            assert max(w, h, adv) < 256 and -128 <= x < 128 and -128 <= top < 128, (name, ch, w, h, x, top)
            rows.append(f"    {{ {len(bits)}, {w}, {h}, {x}, {top}, {adv} }},")
            bits += data
        cap = -f.getbbox("H" if name != "ICON" and name != "ICONL" else chars[0], anchor="ls")[1]
        total += len(bits) + 12 * len(rows)
        out.append(f"static const uint8_t FONT_{name}_BITS[{len(bits)}] = {{")
        for i in range(0, len(bits), 24):
            out.append("    " + ",".join(str(b) for b in bits[i:i + 24]) + ",")
        out += ["};", f"static const mf_glyph_t FONT_{name}_GLYPHS[{len(rows)}] = {{", *rows, "};", ""]
        decl.append(f"static const mf_font_t MF_FONT_{name} = {{ FONT_{name}_BITS, FONT_{name}_GLYPHS, {len(rows)}, {cap} }};")
    out += decl + ["", "#endif /* MFILM_FONT_H */", ""]
    Path(a.out).write_text("\n".join(out), encoding="utf-8", newline="\n")
    print(f"{a.out}: {total} bytes of font data")


if __name__ == "__main__":
    main()
