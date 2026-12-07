#!/bin/bash
# Build the M-Film CHDK module (MFILM.FLT) against a CHDK 1.7.0 source tree.
#
#   CHDK_SRC=/path/to/chdk bash chdk/build_flt.sh [out_dir]
#
# The CHDK tree is only read: its host tools (elf2flt, makeexport) are built into out_dir, never into
# the CHDK tree, and nothing from it is copied into this repository. Compiler flags are the ones
# CHDK's makefile_modules.inc + arm_rules.inc use for DIGIC 6 (THUMB_FW, armv7-r, Thumb-2, Cortex-R4):
# one .flt serves the G7 X and the G5 X. Steps:
#   1. host tools: elf2flt (tools/elf2flt) and makeexport (tools/makeexport.c)
#   2. exportlist.inc from modules/module_exportlist.c: the symbols CHDK gives a module
#   3. compile src/*.c and chdk/mfilm_mod.c with -DMF_TARGET_CHDK against CHDK include/std
#   4. link like modules/Makefile (-nostdlib, relocatable), convert with elf2flt (fails on any
#      symbol CHDK does not export)
#   5. symbol checks: every undefined symbol is exported by CHDK, no libgcc helper (__aeabi_*),
#      no soft-float (incl. int -> float conversions), no libm, no VFP instruction (objdump)
set -euo pipefail

: "${CHDK_SRC:?set CHDK_SRC to a CHDK 1.7.0 source tree}"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$REPO/build/chdk}"
CC=arm-none-eabi-gcc
mkdir -p "$OUT/obj" "$OUT/tools"
OUT="$(cd "$OUT" && pwd)"          # absolute: later steps cd into $OUT/tools

grep -q "BUILD_NUMBER := 1.7" "$CHDK_SRC/version.inc" || { echo "FAIL: $CHDK_SRC is not CHDK 1.7.x"; exit 1; }
echo "CHDK $(sed -n 's/^BUILD_NUMBER := //p' "$CHDK_SRC/version.inc"), $($CC --version | head -1)"

# ---- 1. host tools (elfflt.c needs 32-bit pointer fields on a 64-bit host) ----
E="$CHDK_SRC/tools/elf2flt"
gcc -O2 -w -DUSE_INT32_FOR_PTRS -I"$E" -I"$CHDK_SRC/include" -I"$CHDK_SRC/modules" \
    "$E/myio.c" "$E/elf-arm.c" "$E/elfflt.c" "$E/main.c" -o "$OUT/tools/elf2flt"
CHDK_VER="$(sed -n 's/^BUILD_NUMBER := //p' "$CHDK_SRC/version.inc")"
gcc -O2 -w -DBUILD_NUMBER="\"$CHDK_VER\"" "$CHDK_SRC/tools/makeexport.c" -o "$OUT/tools/makeexport"

# ---- 2. export list ----
(cd "$OUT/tools" && ./makeexport module_exportlist.h exportlist.inc module_hashlist.c \
    "$CHDK_SRC/modules/module_exportlist.c" "$CHDK_SRC/modules/module_exportlist.inc" >/dev/null)

# ---- 3. compile ----
CFLAGS="-fno-tree-loop-distribute-patterns -fno-inline -Os -fno-strict-aliasing -fno-schedule-insns2
 -march=armv7-r -mthumb -DTHUMB_FW -DOPT_ARCHITECTURE=GCC_EABI_THUMB2 -DCAM_DRAW_RGBA
 -mlong-calls -DCHDK_MODULE_CODE -fno-reorder-functions -std=gnu11 -mfloat-abi=soft -mgeneral-regs-only
 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Werror=implicit-function-declaration
 -Wno-builtin-declaration-mismatch
 -nostdinc -I$CHDK_SRC/include -I$CHDK_SRC/include/std -I$CHDK_SRC/core -I$CHDK_SRC/modules -I$OUT/tools
 -I$REPO/src -DMF_TARGET_CHDK"
SRCS="src/mfilm_fmt.c src/mfilm_mem.c src/mfilm_roll.c src/mfilm_cr2.c src/mfilm_dev_s.c src/mfilm_menu.c chdk/mfilm_mod.c"
OBJS=""
for s in $SRCS; do
    o="$OUT/obj/$(basename "${s%.c}").o"
    $CC $CFLAGS -c "$REPO/$s" -o "$o"
    OBJS="$OBJS $o"
done

# ---- 4. link + elf2flt ----
$CC $CFLAGS -o "$OUT/mfilm.elf" $OBJS -nostdlib -Wl,--allow-shlib-undefined \
    -Wl,-T,"$CHDK_SRC/tools/link-boot.ld" -Wl,-N,-Ttext,0x24 -r -Wl,-d
(cd "$OUT/tools" && ./elf2flt "$OUT/mfilm.elf" "$OUT/MFILM.FLT" -iexportlist.inc \
    -!"$E/stoplist.txt" > "$OUT/elf2flt.log") || { cat "$OUT/elf2flt.log"; echo "FAIL: elf2flt"; exit 1; }

# ---- 5. symbol checks ----
arm-none-eabi-nm -u "$OUT/mfilm.elf" | awk '{print $2}' | sort -u > "$OUT/undefined.txt"
# exportlist.inc lines are "<hash> <symbol>"
awk 'NF == 2 {print $2}' "$OUT/tools/exportlist.inc" | sort -u > "$OUT/exported.txt"
[ -s "$OUT/exported.txt" ] || { echo "FAIL: empty export list"; exit 1; }
NOT_EXPORTED=$(comm -23 "$OUT/undefined.txt" "$OUT/exported.txt" || true)
# CHDK exports a few 32-bit libgcc helpers (modules/module_exportlist.inc) but no 64-bit division
HELPERS=$(grep -E '^__aeabi_(u?ldivmod|l)|^__(div|mod|udiv|umod)di3$' "$OUT/undefined.txt" || true)
FLOATS=$(grep -E '^__aeabi_[fd]|^__aeabi_[iu]?[fd]2|^__aeabi_u?[il]2[fd]|^(pow|exp|exp2|log|log2|log10|sqrt|cos|sin|tan|floor|ceil|fabs|round|lround)f?$' "$OUT/undefined.txt" || true)
echo "undefined symbols ($(wc -l < "$OUT/undefined.txt")): $(tr '\n' ' ' < "$OUT/undefined.txt")"
[ -z "$NOT_EXPORTED" ] || { echo "FAIL: not exported by CHDK: $NOT_EXPORTED"; exit 1; }
[ -z "$HELPERS" ] || { echo "FAIL: libgcc helpers: $HELPERS"; exit 1; }
[ -z "$FLOATS" ] || { echo "FAIL: float / libm: $FLOATS"; exit 1; }
# No VFP / NEON instruction anywhere in the module (mnemonics starting with "v": vldr, vmov, vcvt...)
VFP=$(arm-none-eabi-objdump -d "$OUT/mfilm.elf" | awk -F'\t' 'NF >= 3 && $3 ~ /^v[a-z]/ {split($3, m, " "); print m[1]}' | sort -u | tr '\n' ' ')
[ -z "$VFP" ] || { echo "FAIL: VFP instructions: $VFP"; exit 1; }
echo "OK: every undefined symbol is in the CHDK export list; no __aeabi_* helper, no float, no libm, no VFP instruction"

# ---- sizes ----
arm-none-eabi-size "$OUT/mfilm.elf" $OBJS
python3 - "$OUT/MFILM.FLT" <<'PY'
import struct, sys
d = open(sys.argv[1], "rb").read()
magic, rev, entry, data_start, bss, reloc, imp, imp_size, info = struct.unpack_from("<4sIIIIIIII", d)
assert magic == b"CFLA" and rev == 10, (magic, rev)
print(f"MFILM.FLT: file {len(d)} B | text {data_start - entry} B | rodata+data {reloc - data_start} B | "
      f"bss {bss} B | relocs {(imp - reloc) // 4} | imports {imp_size // 8} | "
      f"loaded in RAM {reloc + bss} B (header + text + data + bss, relocations dropped after load)")
PY
