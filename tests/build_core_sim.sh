#!/bin/bash
# Build tests/core_sim.c: the M-Film core compiled for this PC against CHDK's headers.
#
#   CHDK_SRC=/path/to/chdk bash tests/build_core_sim.sh OUT_DIR      -> OUT_DIR/core_sim
set -euo pipefail
: "${CHDK_SRC:?set CHDK_SRC to a CHDK 1.7.0 source tree}"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$1"
mkdir -p "$OUT"
IDLE=-DIDLE_CLOSE_MS=4000
SAN="-g -O1 -fsanitize=address,undefined -fno-sanitize=alignment -fno-builtin"
CORE="-nostdinc -std=gnu11 $SAN $IDLE -Wall -Wextra -Werror -Wno-unused-parameter -Wno-builtin-declaration-mismatch -Wno-pointer-to-int-cast
 -isystem $CHDK_SRC/include -isystem $CHDK_SRC/include/std -isystem $CHDK_SRC/core -isystem $CHDK_SRC/platform/g7x2
 -I$REPO/src -I$REPO/chdk -DMF_TARGET_CHDK -DMF_ROLLS_IN_MFILM -DCAM_DRAW_RGBA -DTHUMB_FW -DLOW_LEVEL
 -DMF_BUILD_FAMILY=\"core\" -DMF_GIT_HASH=\"${MF_GIT_HASH:-sim}\"
 -DPLATFORM=\"g7x2\" -DPLATFORMSUB=\"101a\" -DPLATFORMID=12988 -DCAM_DRYOS_REL=58 -DBUILD_NUMBER=\"sim\" -DBUILD_SVNREV=\"0\""
SRCS="chdk/core/mf_core.c chdk/mf_cam.c src/mfilm_ui.c src/mfilm_art.c src/mfilm_jpgdec.c src/mfilm_menu.c src/mfilm_fmt.c
 src/mfilm_roll.c src/mfilm_mem.c src/mfilm_cr2.c src/mfilm_dev_s.c"
OBJS=""
for s in $SRCS; do
    o="$OUT/$(basename "$s" .c).o"
    gcc $CORE -c "$REPO/$s" -o "$o" &
    OBJS="$OBJS $o"
done
for j in $(jobs -p); do wait "$j"; done
# Every function and variable the core takes from CHDK becomes ck_<name>, defined in core_sim.c
nm $OBJS | awk 'NF == 3 {print $3}' | sort -u > "$OUT/defined"
nm $OBJS | awk '$1 == "U" {print $2}' | grep -v '^__\|^_GLOBAL' | sort -u | comm -23 - "$OUT/defined" |
    awk '{print $1, "ck_" $1}' > "$OUT/renames"
for o in $OBJS; do objcopy --redefine-syms="$OUT/renames" "$o"; done
gcc -std=gnu11 $SAN $IDLE -Wall -Wextra -Werror -I"$REPO/src" "$REPO/tests/core_sim.c" $OBJS -lpthread -o "$OUT/core_sim"
