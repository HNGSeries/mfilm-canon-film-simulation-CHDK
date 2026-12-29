#!/bin/bash
# Build tests/core_sim.c: the M-Film core and the film OS compiled for this PC against CHDK's headers.
#
#   bash tests/build_core_sim.sh OUT_DIR CORE_DIR
#
# CORE_DIR is the folder chdk/build_core.sh built the core in: it leaves CHDK and the film OS there, both
# with this repository's patches. SIM_CAM is the camera (g7x2 without it), as in chdk/core/cameras.py.
# -> OUT_DIR/core_sim, and OUT_DIR/a.CR2, b.CR2: made-up pictures, laid out as this camera writes them (a.JPG, b.JPG
# for a camera that keeps no RAW: the IXUS 185).
# SIM_SAN= (empty) builds without the sanitizers, for the speed.
set -euo pipefail
CORE="$(cd "$2" && pwd)"
CHDK_SRC="$CORE/chdk"
FOS_SRC="$CORE/filmos/ml-dev/filmos"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$1"
rm -rf "$OUT/o" "$OUT/core_sim"
mkdir -p "$OUT/o"
TIMES="-DIDLE_CLOSE_MS=6000"
CAM="${SIM_CAM:-g7x2}"
# its name in a RAW file, and its lens at the wide end and further in
case $CAM in
    g7x2) RAW="G7 X Mark II" LENS="8.8,1.8 11.3,4" ;;
    g7x) RAW="G7 X" LENS="8.8,1.8 11.3,4" ;;
    g5x) RAW="G5 X" LENS="8.8,1.8 11.3,4" ;;
    g16) RAW=G16 LENS="6.1,1.8 12,4" ;;
    g15) RAW=G15 LENS="6.1,1.8 12,4" ;;
    s110) RAW=S110 LENS="5.2,2 10,4" ;;
    g1x) RAW="G1 X" LENS="15.1,2.8 25,4" ;;
    sx50hs) RAW="SX50 HS" LENS="4.3,3.4 200,6.5" ;;
    g12) RAW=G12 LENS="6.1,2.8 12,4" ;;
    s95) RAW=S95 LENS="6,2 12,4" ;;
    ixus185_elph185) RAW= LENS= ;;
    *) echo "FAIL: no camera $CAM"; exit 1 ;;
esac
CAMERA="-DCAMERA_$CAM -DPLATFORM=\"$CAM\" -isystem $CHDK_SRC/platform/$CAM"
FREE="$(sed -n 's/^ *#define *CHDK_COLOR_BASE *\(0x[0-9A-F]*\).*/\1/p' "$CHDK_SRC/platform/$CAM"/*.h)"
# the processors of these do not read a word from an odd address, and do not say so
case $CAM in g15|s110|g1x|sx50hs|g12|s95|ixus185_elph185) ALIGN= ;; *) ALIGN=-fno-sanitize=alignment; CAMERA="$CAMERA -DCAM_DRAW_RGBA -DTHUMB_FW" ;; esac
SAN="-g ${SIM_SAN--O1 -fsanitize=address,undefined $ALIGN}"
[ -n "${SIM_SAN-x}" ] || SAN="-g -O2"
FOS="-std=gnu11 -DMF_STAGE=\"$(python3 "$REPO/chdk/core/cameras.py" "$CAM" stage)\" -DFOS_POWERSHOT -DFOS_LOWMEM -DFOS_TEXT_TRACE -I$FOS_SRC -I$REPO/chdk/core"
CFLAGS="-nostdinc -std=gnu11 -fno-builtin $SAN $TIMES -Wall -Wextra -Werror -Wno-unused-parameter -Wno-sign-compare -Wno-builtin-declaration-mismatch
 -Wno-pointer-to-int-cast -isystem $CHDK_SRC/include -isystem $CHDK_SRC/include/std -isystem $CHDK_SRC/core $CAMERA
 -I$REPO/chdk/core/inc -I$REPO/src -I$REPO/chdk/core $FOS -DMF_TARGET_CHDK -DMF_ROLLS_IN_MFILM -DLOW_LEVEL
 -DUNCACHED=sim_uncached -DMF_GIT_HASH=\"${MF_GIT_HASH:-sim}\"
 -DPLATFORMSUB=\"101a\" -DPLATFORMID=12988 -DCAM_DRYOS_REL=58 -DBUILD_NUMBER=\"sim\" -DBUILD_SVNREV=\"0\""
[ $CAM = g7x2 ] || FOS="$FOS -DCAMERA_$CAM"
TOUCH="-include $REPO/tests/core_sim_touch.h"           # Canon's touch driver, for mf_touch.c
[ $CAM = g7x2 ] || TOUCH="$TOUCH -DTP_NONE"
[ -z "$FREE" ] || TOUCH="$TOUCH -DSIM_FREE=$FREE"
OBJS=""
cc1() { gcc "${@:3}" -c "$1" -o "$OUT/o/$2.o" & OBJS="$OBJS $OUT/o/$2.o"; }
for s in chdk/core/mf_core chdk/core/mf_port chdk/core/mf_screen chdk/core/mf_rolls chdk/core/mf_touch src/mfilm_fmt src/mfilm_roll; do
    cc1 "$REPO/$s.c" "$(basename "$s")" $CFLAGS $TOUCH
done
cc1 "$REPO/tests/core_sim_ck.c" sim_ck $CFLAGS
cc1 "$CHDK_SRC/core/suba.c" suba $CFLAGS -w $([ -z "${SIM_SAN-x}" ] || echo -fno-sanitize=all -Dsuba_init=real_suba_init -Dsuba_alloc=real_suba_alloc -Dsuba_free=real_suba_free)
cc1 "$REPO/chdk/core/mf_libc.c" mf_libc $CFLAGS
CK="$OBJS"
for s in gfx film ui shelf spr pages hud print dark dev lab looks jpeg lang; do
    cc1 "$FOS_SRC/fos_$s.c" "fos_$s" $FOS $SAN -Dsnprintf=mf_snprintf -w
done
for s in eos_pages eos_dark; do
    cc1 "$REPO/chdk/core/fos_$s.c" "fos_$s" $FOS $SAN -Dsnprintf=mf_snprintf -w
done
for s in touch tfont dial lite lens; do
    cc1 "$REPO/chdk/core/fos_$s.c" "fos_$s" $FOS $SAN -Dsnprintf=mf_snprintf -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare
done
for j in $(jobs -p); do wait "$j"; done
objcopy --redefine-sym memmove=t_memmove --redefine-sym atoi=t_atoi --redefine-sym __errno=t_errno "$OUT/o/mf_libc.o"
# Every function and variable the core takes from CHDK becomes ck_<name>, defined in core_sim.c
nm -g $OBJS | awk 'NF == 3 {print $3}' | sort -u | grep -v '^camera_info$\|^mode_get$\|^canon_menu_active$' > "$OUT/defined"
nm $CK | awk '$1 == "U" {print $2}' | grep -v '^__\|^_GLOBAL' | sort -u | comm -23 - "$OUT/defined" |
    awk '{print $1, "ck_" $1}' > "$OUT/renames"
for o in $CK; do objcopy --redefine-syms="$OUT/renames" "$o"; done
gcc -std=gnu11 $SAN $TIMES $TOUCH -Wall -Wextra -Werror $FOS "$REPO/tests/core_sim.c" $OBJS -lpthread -lm -o "$OUT/core_sim"
if [ -z "$RAW" ]; then                                  # Canon's JPEGs, one standing with restart markers
    [ -s "$OUT/a.JPG" ] || python3 "$REPO/tests/mkjpeg.py" "$OUT/a.JPG" --portrait --restart
    [ -s "$OUT/b.JPG" ] || python3 "$REPO/tests/mkjpeg.py" "$OUT/b.JPG"
    exit 0
fi
gcc -O2 -w -o "$OUT/mkcr2" "$FOS_SRC/sim/tools/mkcr2.c" -lm
[ -s "$OUT/a.CR2" ] || "$OUT/mkcr2" "$OUT/a.CR2" --powershot "$RAW" --wb 2.0,1.6 --lens "${LENS% *}" --portrait --scene street
[ -s "$OUT/b.CR2" ] || "$OUT/mkcr2" "$OUT/b.CR2" --powershot "$RAW" --wb 2.0,1.6 --lens "${LENS#* }" --scene street
