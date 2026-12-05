#!/bin/bash
# Random-key runs of the native build: does anything stop the game? (README, "Played through")
#
#   tools/soak.sh FRAMES SEED...      (from recompiler/, after make build)
#
# One headless run per seed, four at a time (SOAK_PAR), sound mixed but not played. Each gets
# an input script from tools/soak_gen.py (both players' keys and F5, pressed at random from frame
# 1300 on; the seed also picks the title-menu entry it starts with) and a date of its own, so the
# runs meet different opponents and stages. A run ends at FRAMES, or earlier when the keys choose
# EXIT GAME, which the game answers with ExitProcess(1). Anything else is a stop to look at:
# the line names it, and out/soak/SEED/stdout.txt has the report. SOAK_OPTS="--f12" adds F12.
set -u
cd "$(dirname "$0")/.."
GAME=${GAME_DIR:-../port-work/prefix/drive_c/Games/MBACPC_EN}
[ -f "$GAME/mbacPC.exe" ] || { echo "game folder not found: set GAME_DIR"; exit 2; }
[ $# -ge 2 ] || { echo "usage: tools/soak.sh FRAMES SEED..."; exit 2; }
N=$1; shift
OPTS=(); [ -z "${SOAK_OPTS:-}" ] || read -r -a OPTS <<< "$SOAK_OPTS"
one() {
    local s=$1 d=out/soak/$1
    rm -rf $d; mkdir -p $d
    python3 tools/soak_gen.py $s $N $d/input.txt ${OPTS[@]+"${OPTS[@]}"} > /dev/null
    env MBR_HEADLESS=1 MBR_GAME_DIR="$GAME" MBR_DRIVE_C="${DRIVE_C:-$GAME/../..}" MBR_OVERLAY=$d/overlay MBR_LOG=/dev/null MBR_OUT=$d \
        MBR_EPOCH=$((1165190500 + s * 7919)) MBR_MOVIE=end MBR_SOUND=1 MBR_SOUND_OUT=0 MBR_FRAMES_LOG=0 MBR_DUMP_EVERY=${SOAK_DUMP_EVERY:-1500} \
        MBR_INPUT=$d/input.txt MBR_EXIT_AT=$N out/mbac_native > $d/stdout.txt 2>&1
    local why; why=$(grep -a -m1 '^stop:' $d/stdout.txt | cut -c1-160)
    case "$why" in
        *"MBR_EXIT_AT reached"*|*"ExitProcess(1)"*) echo "seed $s: $(grep -a -o 'frames: [0-9]*' $d/stdout.txt | head -1), ${why#stop: }";;
        *) echo "seed $s: STOPPED: ${why:-no report}"; return 1;;
    esac
}
bad=0; n=0; pids=()
for s in "$@"; do
    one $s & pids+=($!); n=$((n + 1))
    if [ $n -ge ${SOAK_PAR:-4} ]; then for p in "${pids[@]}"; do wait $p || bad=1; done; pids=(); n=0; fi
done
for p in ${pids[@]+"${pids[@]}"}; do wait $p || bad=1; done
[ $bad = 0 ] && echo "RESULT: no stops" || { echo "RESULT: STOPS"; exit 1; }
