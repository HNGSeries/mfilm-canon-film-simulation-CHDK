#!/bin/bash
# Build tests/core_sim.c: the M-Film core and the film OS compiled for this PC against CHDK's headers.
#
#   bash tests/build_core_sim.sh OUT_DIR CORE_DIR
#
# CORE_DIR is the folder chdk/build_core.sh built the core in: it leaves CHDK and the film OS there, both
# with this repository's patches. -> OUT_DIR/core_sim, and OUT_DIR/a.CR2, b.CR2: made-up pictures, laid
# out as this camera writes them. SIM_SAN= (empty) builds without the sanitizers, for the speed.
set -euo pipefail
CORE="$(cd "$2" && pwd)"
CHDK_SRC="$CORE/chdk"
FOS_SRC="$CORE/filmos/ml-dev/filmos"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$1"
rm -rf "$OUT/o" "$OUT/core_sim"
mkdir -p "$OUT/o"
TIMES="-DIDLE_CLOSE_MS=6000"
SAN="-g ${SIM_SAN--O1 -fsanitize=address,undefined -fno-sanitize=alignment}"
[ -n "${SIM_SAN-x}" ] || SAN="-g -O2"
FOS="-std=gnu11 -DFOS_POWERSHOT -DFOS_LOWMEM -DFOS_TEXT_TRACE -I$FOS_SRC -I$REPO/chdk/core"
CFLAGS="-nostdinc -std=gnu11 -fno-builtin $SAN $TIMES -Wall -Wextra -Werror -Wno-unused-parameter -Wno-sign-compare -Wno-builtin-declaration-mismatch
 -Wno-pointer-to-int-cast -isystem $CHDK_SRC/include -isystem $CHDK_SRC/include/std -isystem $CHDK_SRC/core -isystem $CHDK_SRC/platform/g7x2
 -I$REPO/chdk/core/inc -I$REPO/src -I$REPO/chdk/core $FOS -DMF_TARGET_CHDK -DMF_ROLLS_IN_MFILM -DCAM_DRAW_RGBA -DTHUMB_FW -DLOW_LEVEL
 -DUNCACHED=sim_uncached -DMF_GIT_HASH=\"${MF_GIT_HASH:-sim}\"
 -DPLATFORM=\"g7x2\" -DPLATFORMSUB=\"101a\" -DPLATFORMID=12988 -DCAM_DRYOS_REL=58 -DBUILD_NUMBER=\"sim\" -DBUILD_SVNREV=\"0\""
[ -z "${SIM_KIND:-}" ] || CFLAGS="$CFLAGS -DMF_CAMERA_KIND=$SIM_KIND"     # CAMERA_LOW_RAM: the looks of such a camera
TOUCH="-include $REPO/tests/core_sim_touch.h"           # Canon's touch driver, for mf_touch.c
OBJS=""
cc1() { gcc "${@:3}" -c "$1" -o "$OUT/o/$2.o" & OBJS="$OBJS $OUT/o/$2.o"; }
for s in chdk/core/mf_core chdk/core/mf_port chdk/core/mf_screen chdk/core/mf_rolls chdk/core/mf_touch src/mfilm_fmt src/mfilm_roll; do
    cc1 "$REPO/$s.c" "$(basename "$s")" $CFLAGS $TOUCH
done
cc1 "$REPO/tests/core_sim_ck.c" sim_ck $CFLAGS
cc1 "$CHDK_SRC/core/suba.c" suba $CFLAGS -w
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
gcc -O2 -w -o "$OUT/mkcr2" "$FOS_SRC/sim/tools/mkcr2.c" -lm
[ -s "$OUT/a.CR2" ] || "$OUT/mkcr2" "$OUT/a.CR2" --g7x2 --wb 2.0,1.6 --lens 8.8,1.8 --portrait --scene street
[ -s "$OUT/b.CR2" ] || "$OUT/mkcr2" "$OUT/b.CR2" --g7x2 --wb 2.0,1.6 --lens 11.3,4 --scene street
