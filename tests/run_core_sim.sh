#!/usr/bin/env bash
# The G7 X Mark II core against a pretend camera (tests/core_sim.c), every run of it:
#   run_core_sim.sh OUT_DIR CORE_DIR [run ...]
# CORE_DIR is the folder chdk/build_core.sh built the core in. Three programs are made: as fast as they go, for a
# camera with little memory (its looks), and with the sanitizers. Then the runs, half as many again at a time as there
# are processors, for they wait for a camera most of the time. A run is NAME, or only those named are done. What each
# one says is in OUT_DIR/NAME/out.txt, its screens in OUT_DIR/NAME/shots.
set -euo pipefail
OUT="$1"
CORE="$2"
shift 2
HERE="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
export OUT CORE

# name, program, what its environment has more, mode
RUNS="\
san-main     san  SIM_HEAP=pc      main
san-dial     san  SIM_HEAP=pc      dial
san-touch    san  SIM_HEAP=pc      touch
san-touch2   san  SIM_HEAP=pc      touch2
san-classic  san  SIM_HEAP=pc      classic
san-lite     san  SIM_HEAP=pc      lite
san-lite2    san  SIM_HEAP=pc      lite2
san-looks    san  SIM_HEAP=pc      looks
san-gone     san  SIM_HEAP=pc      gone-touchable
san-size     san  SIM_HEAP=pc      size-lite
san-many     san  SIM_HEAP=pc      many
san-days     san  SIM_HEAP=pc      days
main         fast SIM_EXMEM=5120   main
dial         fast SIM_EXMEM=5120   dial
touch        fast SIM_EXMEM=5120   touch
touch2       fast SIM_EXMEM=5120   touch2
classic      fast SIM_EXMEM=5120   classic
lite         fast SIM_EXMEM=5120   lite
lite2        fast SIM_EXMEM=5120   lite2
looks        fast SIM_EXMEM=5120   looks
looks-low    low  SIM_EXMEM=5120   looks
looks-4mb    fast SIM_EXMEM=4096   looks
sharp        fast SIM_EXMEM=5120   sharp
sharp-4mb    fast SIM_EXMEM=4096   sharp
other        fast SIM_EXMEM=5120   other
gone-touch   fast SIM_EXMEM=5120   gone-touchable
gone-classic fast SIM_EXMEM=5120   gone-classic
gone-dial    fast SIM_EXMEM=5120   gone-dial
gone-lite    fast SIM_EXMEM=5120   gone-lite
size-touch   fast SIM_EXMEM=5120   size-touchable
size-classic fast SIM_EXMEM=5120   size-classic
size-dial    fast SIM_EXMEM=4096   size-dial
size-lite    fast SIM_EXMEM=5120   size-lite
many         fast SIM_EXMEM=5120   many
days         fast SIM_EXMEM=5120   days"

SIM_SAN= bash "$HERE/build_core_sim.sh" "$OUT/fast" "$CORE"
SIM_KIND=CAMERA_LOW_RAM SIM_SAN= bash "$HERE/build_core_sim.sh" "$OUT/low" "$CORE"
bash "$HERE/build_core_sim.sh" "$OUT/san" "$CORE"

one() {
    read -r name program more mode <<< "$1"
    d="$OUT/$name"
    rm -rf "$d"
    mkdir -p "$d/shots"
    cp -r "$CORE/card" "$d/card"
    go() { env "$more" "$OUT/$program/core_sim" "$d/card" "$d/shots" "$OUT/$program/a.CR2" "$OUT/$program/b.CR2" "$@"; }
    if [ "$mode" != main ]; then go "$mode"
    elif [ "$program" = san ]; then go
    else go && go again; fi > "$d/out.txt" 2>&1 && ok=0 || ok=$?         # again: the camera turned on once more
    if [ $ok = 0 ]; then echo "ok    $name"; else echo "FAIL  $name"; grep -v "^memory" "$d/out.txt" | head -40; fi
    return $ok
}
export -f one
[ $# = 0 ] || RUNS="$(for r in "$@"; do grep "^$r " <<< "$RUNS"; done)"
printf '%s\n' "$RUNS" | xargs -d '\n' -P $(($(nproc) * 3 / 2)) -I{} bash -c 'one "$1" || exit 1' _ {}
