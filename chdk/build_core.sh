#!/bin/bash
# Build the M-Film core: DISKBOOT.BIN for a card that starts M-Film by itself, and the card folder.
#
#   CHDK_SRC=/path/to/chdk MFILM_EOS=/path/to/mfilm-canon-film-simulation bash chdk/build_core.sh [out_dir [camera ...]]
#
# The cameras are CHDK's names for them, as in chdk/core/cameras.py: g7x2 (the PowerShot G7 X Mark II, which
# is what is built without one), g7x, g5x, g16, g15, s110, g1x, sx50hs, g12, s95; or "all". g15:100b is only
# that firmware.
#
# The core is CHDK 1.7.0 with everything but M-Film taken out, and the film OS of M-Film for Canon's EOS
# cameras on top of it (chdk/core/README.md). Each camera has a DISKBOOT.BIN for every firmware CHDK knows.
#
# Both source trees are only read. Steps:
#   1. copy CHDK to out_dir/chdk and the film OS to out_dir/filmos, at the revisions below, and apply
#      chdk/core/chdk.patch and chdk/core/filmos.patch; chdk/core/port.py changes the camera's own files
#   2. build CHDK's boot code, stubs and wrappers with chdk/core/*.c and the film OS (makefile_sub.inc)
#   3. check: no unresolved symbol, no soft-float, libm or 64-bit helper in this repository's code
#   4. out_dir/cards/<camera>: DISKBOOT.BIN (encoded as the camera's boot ROM wants it; one in a folder for
#      each firmware, if there are several), MFILM/DATA (fonts, films, canisters, labels, languages, made
#      here from the film OS's sources), licences, INSTALL-MFILM.txt
#   5. with MF_CARD_DIR (an unpacked release zip of M-Film for the EOS M, which has the film tables in
#      ML/DARKROOM and the sample photographs in ML/SAMPLES): those too, and
#      out_dir/MFilm-<camera>-<version>-<Full or Beta>-<git hash>.zip to unpack onto a card
#
# Needs arm-none-eabi-gcc 9 to 11 with newlib, host gcc, make, patch, git and Python 3.
set -euo pipefail

: "${CHDK_SRC:?set CHDK_SRC to a CHDK 1.7.0 source tree}"
: "${MFILM_EOS:?set MFILM_EOS to a clone of github.com/HNGSeries/mfilm-canon-film-simulation}"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${1:-$REPO/build/core}"
CHDK_REV=3d8aa1082ed57a04efa556103e49da751ba1e44c      # github.com/eoschdk/trunk the patch was made on
FOS_REV=47b0a57e6b25d59237a09361ee162aab05e5334d       # M-Film for Canon 0.3.0, the film OS the other patch was made on
PY="${PYTHON:-python3}"
ALL="$("$PY" "$REPO/chdk/core/cameras.py")"
CAMS="${*:2}"
[ -n "$CAMS" ] || CAMS=g7x2
[ "$CAMS" != all ] || CAMS="$ALL"
for CAM in $CAMS; do case " $ALL " in *" ${CAM%%:*} "*) ;; *) echo "FAIL: no camera $CAM; there are: $ALL"; exit 1 ;; esac; done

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
echo "CHDK $CHDK_VER, arm-none-eabi-gcc $GCC_VER, git $GIT_HASH, for: $CAMS"

# ---- 1. a patched copy of CHDK ----
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
T="$OUT/chdk"
E="$OUT/filmos"
rm -rf "$T" "$E" "$OUT/cards" "$OUT/common"
mkdir -p "$T" "$E" "$OUT/cards" "$OUT/common/DATA"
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

# ---- 2. what is on the card of every camera ----
# the film OS's data, as M-Film for Canon's own build makes it (build_fork.sh there)
D="$OUT/common/DATA"
gcc -O2 -I"$FOS" -o "$E/fontblob" "$FOS/tools/fontblob.c"
"$E/fontblob" "$D/FOSFONT.BIN"
"$PY" "$FOS/tools/genfilms.py" "$D/FOSFILMS.BIN"
cp "$FOS/cans/FOSCANS.BIN" "$REPO/chdk/core/covers/FOSCOVER.BIN" "$D/"
mkdir -p "$D/LANG"
cp "$FOS"/lang/pack/*.BIN "$D/LANG/"
LIC="$OUT/common/LICENSES"
mkdir -p "$LIC"
cp "$REPO/LICENSE" "$LIC/LICENSE.txt"
cp "$REPO/licenses/CORE-NOTICE.txt" "$LIC/"
if [ -n "${MF_CARD_DIR:-}" ]; then      # film tables and samples
    mkdir -p "$OUT/common/DARKROOM" "$OUT/common/SAMPLES"
    cp "$MF_CARD_DIR"/ML/DARKROOM/LOOK*.LUT "$OUT/common/DARKROOM/"
    cp "$MF_CARD_DIR"/ML/data/FOSQR.BIN "$D/"
    cp "$MF_CARD_DIR"/ML/SAMPLES/F*.BMP "$OUT/common/SAMPLES/"
    cp "$MF_CARD_DIR"/{THIRD_PARTY,SPEKTRAFILM_LICENSE,SPEKTRAFILM_CHANGELOG}.txt "$LIC/"
fi

# ---- 3. build (CHDK's makefiles are not safe with make -j) ----
mkdir -p "$T/bin"
echo "BUILD_SVNREV := 0" > "$T/revision.inc"
echo "building (log: $OUT/build.log)"
: > "$OUT/build.log"
mk() {
    make -C "$T/$1" PLATFORM=$CAM PLATFORMSUB=$FW OPT_GEN_SIGS= OPT_GEN_STUBS= OPT_CAPSTONE_TOOLS= OPT_PTP= OPT_CURVES= OPT_DEBUGGING= \
        "MFILM_REPO=$REPO" "MFILM_FOS=$FOS" "MF_DEFS=-DMF_GIT_HASH=\\\"$GIT_HASH\\\" -DMF_STAGE=\\\"$STAGE\\\"" "${@:2}" >> "$OUT/build.log" 2>&1 ||
        { tail -30 "$OUT/build.log"; echo "FAIL: $CAM $FW: $1"; exit 1; }
}

# one camera and firmware -> its DISKBOOT.BIN in the folder $1
build() {
    "$PY" "$REPO/chdk/core/port.py" "$T" $CAM $FW
    [ -x "$T/tools/dancingbits" ] || mk tools dancingbits
    mk platform/$CAM
    mk platform/$CAM/sub/$FW
    mk loader/$CAM

    # The film OS does use float, as on the EOS cameras; CHDK's code uses what it always used
    local sub="$T/platform/$CAM/sub/$FW" bad ver
    if grep -E '/(chdk/core|src)/mf[^/]*:[0-9:]* warning|/filmos/fos_[^/]*:[0-9:]* warning' "$OUT/build.log"; then echo "FAIL: warnings in M-Film code"; exit 1; fi
    [ ! -s "$sub/main.elf.syms" ] || { cat "$sub/main.elf.syms"; echo "FAIL: $CAM $FW: unresolved symbols"; exit 1; }
    bad=$(arm-none-eabi-nm -u "$sub"/*.mf.o | awk '$1 == "U" {print $2}' | sort -u |
          grep -E '^__aeabi_[fd]|^__aeabi_[iu]?[fd]2|^__aeabi_u?[il]2[fd]|^__aeabi_(u?ldivmod|l)|^(pow|exp|log|sqrt|cos|sin|tan|floor|ceil|fabs|round)f?$' || true)
    [ -z "$bad" ] || { echo "FAIL: $CAM $FW: float, libm or 64-bit helpers: $bad"; exit 1; }

    ver="$(cat "$T/platform/$CAM/makefile.inc" "$T/platform/$CAM/sub/$FW/makefile.inc" | tr -d ' \r' | sed -n 's/^NEED_ENCODED_DISKBOOT=//p')"
    mkdir -p "$1"
    "$T/tools/dancingbits" "$T/loader/$CAM/main.bin" "$1/DISKBOOT.BIN" "$ver"
    [ -s "$1/DISKBOOT.BIN" ] || { echo "FAIL: $CAM $FW: DISKBOOT.BIN was not made"; exit 1; }
    echo "$CAM $FW: $(arm-none-eabi-size "$sub/main.elf" | awk 'NR == 2 {print $4}') bytes of memory, DISKBOOT.BIN $(wc -c < "$1/DISKBOOT.BIN")"
}

MF_VER="$(sed -n 's/^#define MF_VERSION_NUM *"\([^"]*\)".*/\1/p' "$REPO/src/mfilm_config.h" | tr -d '\r')"
for CAM in $CAMS; do
    FWS=
    case $CAM in *:*) FWS="${CAM#*:}"; CAM="${CAM%%:*}" ;; esac
    CARD="$OUT/cards/$CAM"
    STAGE="$("$PY" "$REPO/chdk/core/cameras.py" $CAM stage)"
    [ -n "$FWS" ] || FWS="$("$PY" "$REPO/chdk/core/cameras.py" $CAM fw)"
    LAST=
    for FW in $FWS; do
        if [ -z "$LAST" ]; then         # what the camera before has left there is for another processor
            mk lib/armutil clean
            mk lib/armutil
        else                            # only CHDK's part is another one for each firmware
            mk loader/$CAM clean
            cp -p "$T/platform/$CAM/sub/$LAST"/*.{mf,fos}.o "$T/platform/$CAM/sub/$FW/"
        fi
        if [ "$FWS" = "$FW" ]; then build "$CARD"; else build "$CARD/$("$PY" "$REPO/chdk/core/cameras.py" $CAM folder $FW)"; fi
        LAST=$FW
    done

    # ---- 4. the card ----
    mkdir -p "$CARD/MFILM"
    cp -r "$OUT/common"/* "$CARD/MFILM/"
    "$PY" "$REPO/scripts/release/install_text.py" $CAM "$MF_VER" "$GIT_HASH" "$CARD/INSTALL-MFILM.txt"
    if [ -n "${MF_CARD_DIR:-}" ]; then
        ZIP="$OUT/MFilm-$("$PY" "$REPO/chdk/core/cameras.py" $CAM zip)-$MF_VER-$STAGE-$GIT_HASH.zip"
        rm -f "$ZIP"
        (cd "$CARD" && "$PY" -c 'import shutil, sys; shutil.make_archive(sys.argv[1], "zip", ".")' "${ZIP%.zip}")
        echo "zip: $ZIP"
    fi
done
(cd "$OUT/cards" && find . -type f -not -path '*/MFILM/*' | sort | xargs -d '\n' ls -l | awk '{print $5, $9, $10}')
echo "OK: $OUT/cards"
