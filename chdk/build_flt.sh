#!/bin/bash
# Build the M-Film CHDK module (MFILM.FLT) against a CHDK 1.7.0 source tree.
#
#   CHDK_SRC=/path/to/chdk bash chdk/build_flt.sh [out_dir] [family...]
#
# A CHDK module only loads on the processor family it was built for (flt.h checks
# OPT_ARCHITECTURE), so one MFILM.FLT is built per family, with the flags CHDK's
# makefile_modules.inc + arm_rules.inc use for it:
#   d45  DIGIC 4 / 5: armv5te ARM code, 8-bit palette screen G12, S95, G15, S110, G1 X, SX50 HS
#   d6   DIGIC 6:     armv7-r Thumb-2 (Cortex-R4), RGBA      G7 X, G5 X, G16
#   d7   DIGIC 7:     armv7-a Thumb-2 (Cortex-A9), RGBA      G7 X Mark II
# Each goes to out_dir/<family>/MFILM.FLT. With no family named, all three are built.
#
# The CHDK tree is only read: its host tools (elf2flt, makeexport) are built into out_dir, never into
# the CHDK tree, and nothing from it is copied into this repository. A CHDK tree checked out with
# CRLF line ends works too (version.inc and the export list are read without the CR). Steps:
#   1. host tools: elf2flt (tools/elf2flt) and makeexport (tools/makeexport.c)
#   2. exportlist.inc from modules/module_exportlist.c: the symbols CHDK gives a module
#   3. per family: compile src/*.c and chdk/*.c with -DMF_TARGET_CHDK against CHDK
#      include/std; link like modules/Makefile (-nostdlib, relocatable); convert with elf2flt
#      (fails on any symbol CHDK does not export)
#   4. per family: symbol checks: every undefined symbol is exported by CHDK, no 64-bit libgcc
#      helper (the 32-bit division helpers armv5te needs are exported by CHDK), no soft-float
#      (incl. int -> float conversions), no libm, no VFP instruction (objdump)
set -euo pipefail

: "${CHDK_SRC:?set CHDK_SRC to a CHDK 1.7.0 source tree}"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$REPO/build/chdk}"
shift || true
FAMILIES="${*:-d45 d6 d7}"
CC=arm-none-eabi-gcc
mkdir -p "$OUT/tools"
OUT="$(cd "$OUT" && pwd)"          # absolute: later steps cd into $OUT/tools

# A CHDK tree checked out on Windows can have CRLF line ends: every value read from its text files
# drops the '\r' (else the version string breaks the makeexport build and symbol names never match)
CHDK_VER="$(sed -n 's/^BUILD_NUMBER := //p' "$CHDK_SRC/version.inc" | tr -d '\r')"
case "$CHDK_VER" in 1.7*) ;; *) echo "FAIL: $CHDK_SRC is not CHDK 1.7.x"; exit 1 ;; esac
echo "CHDK $CHDK_VER, $($CC --version | head -1)"

# The build id on the Home screen and in MFILM.LOG: git short hash, "-dirty" with uncommitted changes
# (MF_GIT_HASH set by the caller wins: a Windows git worktree is not readable by git in WSL)
if [ -n "${MF_GIT_HASH:-}" ]; then
    GIT_HASH="$MF_GIT_HASH"
else
    GIT_HASH="$(git -C "$REPO" rev-parse --short=7 HEAD 2>/dev/null || echo nogit)"
    if [ "$GIT_HASH" != nogit ] && [ -n "$(git -C "$REPO" status --porcelain --untracked-files=no 2>/dev/null)" ]; then
        GIT_HASH="$GIT_HASH-dirty"
    fi
fi
case "$GIT_HASH" in *[!0-9a-z-]*) echo "FAIL: odd git hash '$GIT_HASH'"; exit 1 ;; esac
echo "git $GIT_HASH"

# ---- 1. host tools (elfflt.c needs 32-bit pointer fields on a 64-bit host) ----
E="$CHDK_SRC/tools/elf2flt"
gcc -O2 -w -DUSE_INT32_FOR_PTRS -I"$E" -I"$CHDK_SRC/include" -I"$CHDK_SRC/modules" \
    "$E/myio.c" "$E/elf-arm.c" "$E/elfflt.c" "$E/main.c" -o "$OUT/tools/elf2flt"
gcc -O2 -w -DBUILD_NUMBER="\"$CHDK_VER\"" "$CHDK_SRC/tools/makeexport.c" -o "$OUT/tools/makeexport"

# ---- 2. export list ----
(cd "$OUT/tools" && ./makeexport module_exportlist.h exportlist.inc module_hashlist.c \
    "$CHDK_SRC/modules/module_exportlist.c" "$CHDK_SRC/modules/module_exportlist.inc" >/dev/null)
# exportlist.inc lines are "<hash> <symbol>"
tr -d '\r' < "$OUT/tools/exportlist.inc" | awk 'NF == 2 {print $2}' | sort -u > "$OUT/exported.txt"
[ -s "$OUT/exported.txt" ] || { echo "FAIL: empty export list"; exit 1; }
tr -d '\r' < "$E/stoplist.txt" > "$OUT/tools/stoplist.txt"

COMMON="-fno-tree-loop-distribute-patterns -fno-inline -Os -fno-strict-aliasing -fno-schedule-insns2
 -mlong-calls -DCHDK_MODULE_CODE -fno-reorder-functions -std=gnu11 -mfloat-abi=soft -mgeneral-regs-only
 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Werror=implicit-function-declaration
 -Wno-builtin-declaration-mismatch
 -nostdinc -I$CHDK_SRC/include -I$CHDK_SRC/include/std -I$CHDK_SRC/core -I$CHDK_SRC/modules -I$OUT/tools
 -I$REPO/src -DMF_TARGET_CHDK"
SRCS="src/mfilm_fmt.c src/mfilm_mem.c src/mfilm_roll.c src/mfilm_cr2.c src/mfilm_dev_s.c src/mfilm_menu.c chdk/mf_cam.c chdk/mfilm_mod.c"

for FAM in $FAMILIES; do
    case "$FAM" in
        # ARM (not Thumb-1) code on armv5te: Thumb-1 has no 32 x 32 -> 64 multiply (it would call
        # __aeabi_lmul) and its switch tables call __gnu_thumb1_case_*, none of which CHDK exports.
        # CHDK links ARM-mode objects into modules too (modules/nothumb.c is built with -marm);
        # calls between CHDK and the module interwork through BLX on armv5te.
        d45) ARCH="-marm -mtune=arm946e-s -march=armv5te -DOPT_ARCHITECTURE=GCC_EABI_THUMB -DCAM_DRAW_8BIT" ;;
        d6)  ARCH="-mthumb -march=armv7-r -DTHUMB_FW -DOPT_ARCHITECTURE=GCC_EABI_THUMB2 -DCAM_DRAW_RGBA" ;;
        # d7 also keeps roll logs out of A/DCIM (MF_ROLLS_IN_MFILM, see chdk/mf_cam.c)
        d7)  ARCH="-mthumb -march=armv7-a -DTHUMB_FW -DOPT_ARCHITECTURE=GCC_EABI_THUMB2A -DCAM_DRAW_RGBA -DMF_ROLLS_IN_MFILM" ;;
        *)   echo "FAIL: unknown family $FAM (d45, d6, d7)"; exit 1 ;;
    esac
    D="$OUT/$FAM"
    mkdir -p "$D/obj"
    echo "=== $FAM: $ARCH ==="

    # ---- 3. compile, link, elf2flt ----
    OBJS=""
    for s in $SRCS; do
        o="$D/obj/$(basename "${s%.c}").o"
        $CC $COMMON $ARCH "-DMF_BUILD_FAMILY=\"$FAM\"" "-DMF_GIT_HASH=\"$GIT_HASH\"" -c "$REPO/$s" -o "$o"
        OBJS="$OBJS $o"
    done
    $CC $COMMON $ARCH -o "$D/mfilm.elf" $OBJS -nostdlib -Wl,--allow-shlib-undefined \
        -Wl,-T,"$CHDK_SRC/tools/link-boot.ld" -Wl,-N,-Ttext,0x24 -r -Wl,-d
    (cd "$OUT/tools" && ./elf2flt "$D/mfilm.elf" "$D/MFILM.FLT" -iexportlist.inc \
        -!"$OUT/tools/stoplist.txt" > "$D/elf2flt.log") || { cat "$D/elf2flt.log"; echo "FAIL: elf2flt ($FAM)"; exit 1; }

    # ---- 4. symbol checks ----
    arm-none-eabi-nm -u "$D/mfilm.elf" | awk '{print $2}' | sort -u > "$D/undefined.txt"
    NOT_EXPORTED=$(comm -23 "$D/undefined.txt" "$OUT/exported.txt" || true)
    # CHDK exports the 32-bit division helpers (modules/module_exportlist.inc) but no 64-bit one
    HELPERS=$(grep -E '^__aeabi_(u?ldivmod|l)|^__(div|mod|udiv|umod)di3$' "$D/undefined.txt" || true)
    FLOATS=$(grep -E '^__aeabi_[fd]|^__aeabi_[iu]?[fd]2|^__aeabi_u?[il]2[fd]|^(pow|exp|exp2|log|log2|log10|sqrt|cos|sin|tan|floor|ceil|fabs|round|lround)f?$' "$D/undefined.txt" || true)
    echo "undefined symbols ($(wc -l < "$D/undefined.txt")): $(tr '\n' ' ' < "$D/undefined.txt")"
    [ -z "$NOT_EXPORTED" ] || { echo "FAIL: not exported by CHDK ($FAM): $NOT_EXPORTED"; exit 1; }
    [ -z "$HELPERS" ] || { echo "FAIL: 64-bit libgcc helpers ($FAM): $HELPERS"; exit 1; }
    [ -z "$FLOATS" ] || { echo "FAIL: float / libm ($FAM): $FLOATS"; exit 1; }
    # No VFP / NEON instruction anywhere in the module (mnemonics starting with "v": vldr, vmov, vcvt...)
    VFP=$(arm-none-eabi-objdump -d "$D/mfilm.elf" | awk -F'\t' 'NF >= 3 && $3 ~ /^v[a-z]/ {split($3, m, " "); print m[1]}' | sort -u | tr '\n' ' ')
    [ -z "$VFP" ] || { echo "FAIL: VFP instructions ($FAM): $VFP"; exit 1; }
    echo "OK ($FAM): every undefined symbol is in the CHDK export list; no 64-bit helper, no float, no libm, no VFP instruction"

    # ---- sizes ----
    arm-none-eabi-size "$D/mfilm.elf"
    python3 - "$D/MFILM.FLT" "$FAM" <<'PY'
import struct, sys
d = open(sys.argv[1], "rb").read()
magic, rev, entry, data_start, bss, reloc, imp, imp_size, info = struct.unpack_from("<4sIIIIIIII", d)
assert magic == b"CFLA" and rev == 10, (magic, rev)
print(f"{sys.argv[2]}/MFILM.FLT: file {len(d)} B | text {data_start - entry} B | rodata+data {reloc - data_start} B | "
      f"bss {bss} B | relocs {(imp - reloc) // 4} | imports {imp_size // 8} | "
      f"loaded in RAM {reloc + bss} B (header + text + data + bss, relocations dropped after load)")
PY
done
