#!/bin/bash
# Build the M-Film core: DISKBOOT.BIN for a card that starts M-Film by itself, and the card folder.
#
#   CHDK_SRC=/path/to/chdk MFILM_EOS=/path/to/mfilm-canon-film-simulation bash chdk/build_core.sh [out_dir]
#
# The core is CHDK 1.7.0 with everything but M-Film taken out, and the film OS of M-Film for Canon's EOS
# cameras on top of it (chdk/core/README.md). It is built for the PowerShot G7 X Mark II with firmware
# 1.01a or 1.01b (CHDK's g7x2 / 101a port) only.
#
# Both source trees are only read. Steps:
#   1. copy CHDK to out_dir/chdk and the film OS to out_dir/filmos, at the revisions below, and apply
#      chdk/core/chdk.patch and chdk/core/filmos.patch
#   2. build CHDK's boot code, stubs and wrappers with chdk/core/*.c and the film OS (makefile_sub.inc)
#   3. check: no unresolved symbol, no soft-float, libm or 64-bit helper in this repository's code
#   4. out_dir/card: DISKBOOT.BIN (encoded as the camera's boot ROM wants it), MFILM/DATA (fonts, films,
#      canisters, labels, languages, made here from the film OS's sources), licences, INSTALL-MFILM.txt
#   5. with MF_CARD_DIR (an unpacked release zip of M-Film for the EOS M, which has the film tables in
#      ML/DARKROOM and the sample photographs in ML/SAMPLES): those too, and
#      out_dir/MFilm-G7X2-<version>-Full-<git hash>.zip to unpack onto a card
#
# Needs arm-none-eabi-gcc 9 to 11 with newlib, host gcc, make, patch, git and Python 3.
set -euo pipefail

: "${CHDK_SRC:?set CHDK_SRC to a CHDK 1.7.0 source tree}"
: "${MFILM_EOS:?set MFILM_EOS to a clone of github.com/HNGSeries/mfilm-canon-film-simulation}"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$REPO/build/core}"
CHDK_REV=3d8aa1082ed57a04efa556103e49da751ba1e44c      # github.com/eoschdk/trunk the patch was made on
FOS_REV=47b0a57e6b25d59237a09361ee162aab05e5334d       # M-Film for Canon 0.3.0, the film OS the other patch was made on
CAM=g7x2
FW=101a

CHDK_VER="$(sed -n 's/^BUILD_NUMBER := //p' "$CHDK_SRC/version.inc" | tr -d '\r')"
case "$CHDK_VER" in 1.7*) ;; *) echo "FAIL: $CHDK_SRC is not CHDK 1.7.x"; exit 1 ;; esac
GCC_VER="$(arm-none-eabi-gcc -dumpversion)"
case "${GCC_VER%%.*}" in 9|10|11) ;; *) echo "FAIL: arm-none-eabi-gcc $GCC_VER (CHDK wants 9 to 11)"; exit 1 ;; esac

# The build id on the Home screen and in MFILM.LOG, as in build_flt.sh
if [ -n "${MF_GIT_HASH:-}" ]; then
    GIT_HASH="$MF_GIT_HASH"
else
    GIT_HASH="$(git -C "$REPO" rev-parse --short=7 HEAD 2>/dev/null || echo nogit)"
    if [ "$GIT_HASH" != nogit ] && [ -n "$(git -C "$REPO" status --porcelain --untracked-files=no 2>/dev/null)" ]; then
        GIT_HASH="$GIT_HASH-dirty"
    fi
fi
case "$GIT_HASH" in *[!0-9a-z-]*) echo "FAIL: odd git hash '$GIT_HASH'"; exit 1 ;; esac
echo "CHDK $CHDK_VER, arm-none-eabi-gcc $GCC_VER, git $GIT_HASH, $CAM $FW"

# ---- 1. a patched copy of CHDK ----
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
T="$OUT/chdk"
E="$OUT/filmos"
rm -rf "$T" "$E" "$OUT/card"
mkdir -p "$T" "$E" "$OUT/card/MFILM/DATA"
if git -C "$CHDK_SRC" cat-file -e "$CHDK_REV^{commit}" 2>/dev/null; then
    git -C "$CHDK_SRC" -c core.autocrlf=false archive "$CHDK_REV" | tar -x -C "$T"
else
    echo "NOTE: $CHDK_SRC does not hold CHDK revision ${CHDK_REV:0:7}; using its files as they are"
    (cd "$CHDK_SRC" && tar -c --exclude=.git --exclude=.svn .) | tar -x -C "$T"
fi
patch -d "$T" -p1 --no-backup-if-mismatch < "$REPO/chdk/core/chdk.patch"
git -C "$MFILM_EOS" cat-file -e "$FOS_REV^{commit}" 2>/dev/null ||
    { echo "FAIL: $MFILM_EOS does not hold revision ${FOS_REV:0:7} (git fetch --unshallow?)"; exit 1; }
git -C "$MFILM_EOS" -c core.autocrlf=false archive "$FOS_REV" ml-dev/filmos ml-dev/films | tar -x -C "$E"
patch -d "$E/ml-dev" -p1 --no-backup-if-mismatch < "$REPO/chdk/core/filmos.patch"
FOS="$E/ml-dev/filmos"

# ---- 2. build (CHDK's makefiles are not safe with make -j) ----
mkdir -p "$T/bin"
echo "BUILD_SVNREV := 0" > "$T/revision.inc"
ARGS=(PLATFORM=$CAM PLATFORMSUB=$FW OPT_GEN_SIGS= OPT_GEN_STUBS= OPT_CAPSTONE_TOOLS= OPT_PTP= OPT_CURVES= OPT_DEBUGGING=
      "MFILM_REPO=$REPO" "MFILM_FOS=$FOS" "MF_DEFS=-DMF_GIT_HASH=\\\"$GIT_HASH\\\"")
echo "building (log: $OUT/build.log)"
: > "$OUT/build.log"
mk() { make -C "$T/$1" "${ARGS[@]}" "${@:2}" >> "$OUT/build.log" 2>&1 || { tail -30 "$OUT/build.log"; echo "FAIL: $1"; exit 1; }; }
mk tools dancingbits
mk lib/armutil
mk platform/$CAM
mk platform/$CAM/sub/$FW
mk loader/$CAM
if grep -E '/(chdk/core|src)/mf[^/]*:[0-9:]* warning|/filmos/fos_[^/]*:[0-9:]* warning' "$OUT/build.log"; then echo "FAIL: warnings in M-Film code"; exit 1; fi

# ---- 3. checks ----
SUB="$T/platform/$CAM/sub/$FW"
ELF="$SUB/main.elf"
[ ! -s "$ELF.syms" ] || { cat "$ELF.syms"; echo "FAIL: unresolved symbols"; exit 1; }
# The film OS does use float, as on the EOS cameras; CHDK's code uses what it always used
BAD=$(arm-none-eabi-nm -u "$SUB"/*.mf.o | awk '$1 == "U" {print $2}' | sort -u |
      grep -E '^__aeabi_[fd]|^__aeabi_[iu]?[fd]2|^__aeabi_u?[il]2[fd]|^__aeabi_(u?ldivmod|l)|^(pow|exp|log|sqrt|cos|sin|tan|floor|ceil|fabs|round)f?$' || true)
[ -z "$BAD" ] || { echo "FAIL: float, libm or 64-bit helpers: $BAD"; exit 1; }
arm-none-eabi-size "$ELF"

# ---- 4. the card ----
VER="$(sed -n 's/^NEED_ENCODED_DISKBOOT=//p' "$T/platform/$CAM/makefile.inc" | tr -d '\r')"
"$T/tools/dancingbits" "$T/loader/$CAM/main.bin" "$OUT/card/DISKBOOT.BIN" "$VER"
[ -s "$OUT/card/DISKBOOT.BIN" ] || { echo "FAIL: DISKBOOT.BIN was not made"; exit 1; }
# the film OS's data, as M-Film for Canon's own build makes it (build_fork.sh there)
PY="${PYTHON:-python3}"
D="$OUT/card/MFILM/DATA"
gcc -O2 -I"$FOS" -o "$E/fontblob" "$FOS/tools/fontblob.c"
"$E/fontblob" "$D/FOSFONT.BIN"
"$PY" "$FOS/tools/genfilms.py" "$D/FOSFILMS.BIN"
cp "$FOS/cans/FOSCANS.BIN" "$REPO/chdk/core/covers/FOSCOVER.BIN" "$D/"
mkdir -p "$D/LANG"
cp "$FOS"/lang/pack/*.BIN "$D/LANG/"
LIC="$OUT/card/MFILM/LICENSES"
mkdir -p "$LIC"
cp "$REPO/LICENSE" "$LIC/LICENSE.txt"
cp "$REPO/licenses/CORE-NOTICE.txt" "$LIC/"
MF_VER="$(sed -n 's/^#define MF_VERSION_NUM *"\([^"]*\)".*/\1/p' "$REPO/src/mfilm_config.h" | tr -d '\r')"
tr -d '\r' < "$REPO/scripts/release/INSTALL-G7X2.txt" |
    sed -e "s/@VERSION@/$MF_VER/g" -e "s/@GIT@/$GIT_HASH/g" -e 's/$/\r/' > "$OUT/card/INSTALL-MFILM.txt"

# ---- 5. film tables, samples and zip ----
if [ -n "${MF_CARD_DIR:-}" ]; then
    mkdir -p "$OUT/card/MFILM/DARKROOM" "$OUT/card/MFILM/SAMPLES"
    cp "$MF_CARD_DIR"/ML/DARKROOM/LOOK*.LUT "$OUT/card/MFILM/DARKROOM/"
    cp "$MF_CARD_DIR"/ML/data/FOSQR.BIN "$D/"
    cp "$MF_CARD_DIR"/ML/SAMPLES/F*.BMP "$OUT/card/MFILM/SAMPLES/"
    cp "$MF_CARD_DIR"/{THIRD_PARTY,SPEKTRAFILM_LICENSE,SPEKTRAFILM_CHANGELOG}.txt "$LIC/"
    ZIP="$OUT/MFilm-G7X2-$MF_VER-Full-$GIT_HASH.zip"
    rm -f "$ZIP"
    (cd "$OUT/card" && "$PY" -c 'import shutil, sys; shutil.make_archive(sys.argv[1], "zip", ".")' "${ZIP%.zip}")
    echo "zip: $ZIP"
fi
(cd "$OUT/card" && find . -type f | sort | xargs ls -l | awk '{print $5, $9}')
echo "OK: $OUT/card"
