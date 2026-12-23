#!/bin/bash
# Build tests/core_sim.c: the M-Film core and the film OS compiled for this PC against CHDK's headers.
#
#   CHDK_SRC=/path/to/chdk FOS_SRC=/path/to/patched/ml-dev/filmos bash tests/build_core_sim.sh OUT_DIR
#
# -> OUT_DIR/core_sim, and OUT_DIR/a.CR2, b.CR2 (pictures as this camera writes them, made up).
# chdk/build_core.sh leaves a patched film OS in <out_dir>/filmos/ml-dev/filmos. SIM_SAN= (empty) builds
# without the sanitizers, for the speed.
set -euo pipefail
: "${CHDK_SRC:?set CHDK_SRC to a CHDK 1.7.0 source tree}"
: "${FOS_SRC:?set FOS_SRC to the film OS with chdk/core/filmos.patch applied}"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$1"
mkdir -p "$OUT/o"
TIMES="-DIDLE_CLOSE_MS=6000 -DSHARP_TRIAL_MS=4000"
SAN="-g ${SIM_SAN--O1 -fsanitize=address,undefined -fno-sanitize=alignment}"
[ -n "${SIM_SAN-x}" ] || SAN="-g -O2"
FOS="-std=gnu11 -DFOS_POWERSHOT -DFOS_LOWMEM -DFOS_TEXT_TRACE -DMFILM_VERSION=\"0.3.0\" -I$FOS_SRC"
CORE="-nostdinc -std=gnu11 -fno-builtin $SAN $TIMES -Wall -Wextra -Werror -Wno-unused-parameter -Wno-sign-compare -Wno-builtin-declaration-mismatch
 -Wno-pointer-to-int-cast -isystem $CHDK_SRC/include -isystem $CHDK_SRC/include/std -isystem $CHDK_SRC/core -isystem $CHDK_SRC/platform/g7x2
 -I$REPO/chdk/core/inc -I$REPO/src -I$REPO/chdk/core $FOS -DMF_TARGET_CHDK -DMF_ROLLS_IN_MFILM -DCAM_DRAW_RGBA -DTHUMB_FW -DLOW_LEVEL
 -DMF_GIT_HASH=\"${MF_GIT_HASH:-sim}\"
 -DPLATFORM=\"g7x2\" -DPLATFORMSUB=\"101a\" -DPLATFORMID=12988 -DCAM_DRYOS_REL=58 -DBUILD_NUMBER=\"sim\" -DBUILD_SVNREV=\"0\""
OBJS=""
cc1() { gcc "${@:3}" -c "$1" -o "$OUT/o/$2.o" & OBJS="$OBJS $OUT/o/$2.o"; }
for s in chdk/core/mf_core chdk/core/mf_port chdk/core/mf_screen chdk/core/mf_rolls src/mfilm_fmt src/mfilm_roll; do
    cc1 "$REPO/$s.c" "$(basename "$s")" $CORE
done
cc1 "$REPO/tests/core_sim_ck.c" sim_ck $CORE
cc1 "$CHDK_SRC/core/suba.c" suba $CORE -w
CK="$OBJS"
for s in gfx film ui shelf spr pages hud print dark dev lab looks jpeg lang; do
    cc1 "$FOS_SRC/fos_$s.c" "fos_$s" $FOS $SAN -Dsnprintf=mf_snprintf -w
done
for j in $(jobs -p); do wait "$j"; done
# Every function and variable the core takes from CHDK becomes ck_<name>, defined in core_sim.c
nm -g $OBJS | awk 'NF == 3 {print $3}' | sort -u | grep -v '^camera_info$\|^mode_get$\|^canon_menu_active$' > "$OUT/defined"
nm $CK | awk '$1 == "U" {print $2}' | grep -v '^__\|^_GLOBAL' | sort -u | comm -23 - "$OUT/defined" |
    awk '{print $1, "ck_" $1}' > "$OUT/renames"
for o in $CK; do objcopy --redefine-syms="$OUT/renames" "$o"; done
gcc -std=gnu11 $SAN $TIMES -Wall -Wextra -Werror $FOS "$REPO/tests/core_sim.c" $OBJS -lpthread -lm -o "$OUT/core_sim"
gcc -O2 -w -o "$OUT/mkcr2" "$FOS_SRC/sim/tools/mkcr2.c" -lm
[ -s "$OUT/a.CR2" ] || "$OUT/mkcr2" "$OUT/a.CR2" --g7x2 --wb 2.0,1.6 --portrait --scene street
[ -s "$OUT/b.CR2" ] || "$OUT/mkcr2" "$OUT/b.CR2" --g7x2 --wb 2.0,1.6 --scene street
