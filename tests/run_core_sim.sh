#!/usr/bin/env bash
# The M-Film core against a pretend camera (tests/core_sim.c), every run of it:
#   run_core_sim.sh OUT_DIR CORE_DIR [camera or run ...]
# CORE_DIR is the folder chdk/build_core.sh built the core in, for all ten cameras (one firmware of each will do). A
# program is made for each camera, as fast as it goes, and for three of them one with the sanitizers: with a malloc
# of the PC's (san-...), and with CHDK's allocator in the camera's memory, watched as closely (heap-...). Then the
# runs, half as many again at a time as there are processors, for they wait for a camera most of the time. The G7 X
# Mark II has them all; each of the others has a first day (plain) with a roll shot, developed and looked at, and
# for each kind of them (the screen, the memory, the look it starts with) one has the rest. A run is CAMERA/NAME: only
# those named are done, or those of the cameras named. What each one says is in OUT_DIR/CAMERA/NAME/out.txt, its
# screens in OUT_DIR/CAMERA/NAME/shots.
set -euo pipefail
OUT="$1"
CORE="$2"
shift 2
HERE="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
CORE="$(cd "$CORE" && pwd)"
export OUT CORE

# run, program, what its environment has more (two of it with a comma between), mode
RUNS="\
g7x2/san-main     san  SIM_HEAP=pc      main
g7x2/san-dial     san  SIM_HEAP=pc      dial
g7x2/san-touch    san  SIM_HEAP=pc      touch
g7x2/san-touch2   san  SIM_HEAP=pc      touch2
g7x2/san-classic  san  SIM_HEAP=pc      classic
g7x2/san-lite     san  SIM_HEAP=pc      lite
g7x2/san-lite2    san  SIM_HEAP=pc      lite2
g7x2/san-looks    san  SIM_HEAP=pc      looks
g7x2/san-gone     san  SIM_HEAP=pc      gone-touchable
g7x2/san-size     san  SIM_HEAP=pc      size-lite
g7x2/san-many     san  SIM_HEAP=pc      many
g7x2/san-days     san  SIM_HEAP=pc      days
g7x2/heap-looks   san  SIM_EXMEM=5120   looks
g7x2/heap-size    san  SIM_EXMEM=5120   size-touchable
g7x2/main         fast SIM_EXMEM=5120   main
g7x2/dial         fast SIM_EXMEM=5120   dial
g7x2/touch        fast SIM_EXMEM=5120   touch
g7x2/touch2       fast SIM_EXMEM=5120   touch2
g7x2/classic      fast SIM_EXMEM=5120   classic
g7x2/lite         fast SIM_EXMEM=5120   lite
g7x2/lite2        fast SIM_EXMEM=5120   lite2
g7x2/looks        fast SIM_EXMEM=5120   looks
g7x2/looks-4mb    fast SIM_EXMEM=4096   looks
g7x2/sharp        fast SIM_EXMEM=5120   sharp
g7x2/sharp-4mb    fast SIM_EXMEM=4096   sharp
g7x2/other        fast SIM_EXMEM=5120   other
g7x2/gone-touch   fast SIM_EXMEM=5120   gone-touchable
g7x2/gone-classic fast SIM_EXMEM=5120   gone-classic
g7x2/gone-dial    fast SIM_EXMEM=5120   gone-dial
g7x2/gone-lite    fast SIM_EXMEM=5120   gone-lite
g7x2/size-touch   fast SIM_EXMEM=5120   size-touchable
g7x2/size-classic fast SIM_EXMEM=5120   size-classic
g7x2/size-dial    fast SIM_EXMEM=4096   size-dial
g7x2/size-lite    fast SIM_EXMEM=5120   size-lite
g7x2/many         fast SIM_EXMEM=5120   many
g7x2/days         fast SIM_EXMEM=5120   days
g7x2/quick        fast SIM_EXMEM=5120   quick
g7x2/quick-4mb    fast SIM_EXMEM=4096   quick
g7x2/heap-quick   san  SIM_EXMEM=5120   quick
g7x/plain         fast SIM=             plain
g7x/plain-4mb     fast SIM_EXMEM=4096   plain
g7x/classic-626   fast SIM_CANON=626,SIM_EAT=22  size-classic
g7x/classic-592   fast SIM_CANON=592,SIM_EAT=22  size-classic
g7x/classic-cjk   fast SIM_CANON=633,SIM_EAT=224 size-classic
g5x/plain         fast SIM=             plain
g5x/size-classic  fast SIM_EXMEM=4096   size-classic
g16/san-plain     san  SIM_HEAP=pc      plain
g16/heap-size     san  SIM_EXMEM=4096   size-lite
g16/plain         fast SIM=             plain
g16/classic       fast SIM=             classic
g16/lite          fast SIM=             lite
g16/looks         fast SIM=             looks
g16/gone-lite     fast SIM=             gone-lite
g16/size-lite     fast SIM_EXMEM=4096   size-lite
g16/days          fast SIM=             days
g15/san-plain     san  SIM_HEAP=pc      plain
g15/san-classic   san  SIM_HEAP=pc      classic
g15/san-size      san  SIM_HEAP=pc      size-classic
g15/heap-size     san  SIM=             size-classic
g15/heap-size2    san  SIM=             size-lite
g15/heap-many     san  SIM=             many
g15/plain         fast SIM=             plain
g15/classic       fast SIM=             classic
g15/lite          fast SIM=             lite
g15/looks         fast SIM=             looks
g15/gone-classic  fast SIM=             gone-classic
g15/gone-lite     fast SIM=             gone-lite
g15/size-classic  fast SIM=             size-classic
g15/size-lite     fast SIM=             size-lite
g15/many          fast SIM=             many
g15/days          fast SIM=             days
g15/quick         fast SIM=             quick
s110/plain        fast SIM=             plain
s110/classic      fast SIM=             classic
s110/size-lite    fast SIM=             size-lite
s110/canon-600    fast SIM_CANON=600    plain
s110/san-canon    san  SIM_CANON=560    plain
s110/short        fast SIM_EXMEM=2048   short
s110/oom          fast SIM_CANON=590    oom
g1x/plain         fast SIM=             plain
g1x/size-classic  fast SIM=             size-classic
sx50hs/plain      fast SIM=             plain
sx50hs/size-lite  fast SIM=             size-lite
g12/plain         fast SIM=             plain
g12/lite          fast SIM=             lite
g12/size-classic  fast SIM=             size-classic
s95/plain         fast SIM=             plain
s95/classic       fast SIM=             classic
s95/size-lite     fast SIM=             size-lite
ixus185_elph185/san-plain  san  SIM_HEAP=pc  plain
ixus185_elph185/heap-lite  san  SIM=         lite
ixus185_elph185/plain      fast SIM=         plain
ixus185_elph185/classic    fast SIM=         classic
ixus185_elph185/looks      fast SIM=         looks
ixus185_elph185/many       fast SIM=         many
ixus185_elph185/days       fast SIM=         days
ixus185_elph185/solid      fast SIM_SOLID=3 plain
ixus185_elph185/san-looks  san  SIM=         looks
ixus185_elph185/famode     fast SIM_NOFIRMUP=1 plain
ixus185_elph185/little     fast SIM_CANON=900 plain"

[ $# = 0 ] || RUNS="$(for r in "$@"; do grep -E "^$r[ /]" <<< "$RUNS"; done)"
for p in $(awk '{split($1, a, "/"); print a[1] "/" $2}' <<< "$RUNS" | sort -u); do
    export SIM_CAM="${p%/*}"
    if [ "${p#*/}" = fast ]; then SIM_SAN= bash "$HERE/build_core_sim.sh" "$OUT/$p" "$CORE"
    else bash "$HERE/build_core_sim.sh" "$OUT/$p" "$CORE"; fi 2>&1 | grep -v "\.CR2: " || true
    [ -x "$OUT/$p/core_sim" ] || { echo "FAIL: $p was not built"; exit 1; }
done

one() {
    read -r name program more mode <<< "$1"
    d="$OUT/$name" p="$OUT/${name%/*}/$program"
    rm -rf "$d"
    mkdir -p "$d/shots"
    cp -r "$CORE/cards/${name%/*}" "$d/card"
    x=CR2; [ ! -s "$p/a.JPG" ] || x=JPG                             # the IXUS 185 keeps JPEGs only
    go() { env ${more//,/ } "$p/core_sim" "$d/card" "$d/shots" "$p/a.$x" "$p/b.$x" "$@"; }
    if [ "$mode" != main ]; then go "$mode"
    elif [ "$program" = san ]; then go
    else go && go again; fi > "$d/out.txt" 2>&1 && ok=0 || ok=$?         # again: the camera turned on once more
    if [ $ok = 0 ]; then echo "ok    $name"; else echo "FAIL  $name"; grep -v "^memory" "$d/out.txt" | head -40; fi
    return $ok
}
export -f one
printf '%s\n' "$RUNS" | xargs -d '\n' -P $(($(nproc) * 3 / 2)) -I{} bash -c 'one "$1" || exit 1' _ {}
