#!/bin/bash
# One unattended run of the patched game for SECONDS: presses "windowed" + OK in the Startup
# Menu, notes the title bar every 5 s, takes CPU samples at the given times, stops.
# MBAC_WINE picks the Wine as in run_reference.sh (unset = Game Porting Toolkit, 11 = Wine 11).
#
#   tools/profile_run.sh OUTDIR SECONDS "t1 t2 ..."   (sample times in seconds after start)
#
# WINEDEBUG is passed through (default: err+all,+fps,warn+d3d_perf).
set -u
HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$1"; SECS="$2"; TIMES="${3:-}"
mkdir -p "$OUT"
WT="$HERE/tools/wtool/wt.sh"
export WINEDEBUG="${WINEDEBUG:-err+all,+fps,warn+d3d_perf}"
MBAC_DIR="${MBAC_DIR:-MBACPC_EN}" MBAC_TIMEOUT="$SECS" "$HERE/run_reference.sh" > "$OUT/logname.txt" 2>&1 &
runner=$!
start=$(date +%s)
el() { echo $(( $(date +%s) - start )); }
for i in $(seq 1 30); do
    dlg=$("$WT" list 2>/dev/null | iconv -f cp932 -t utf-8 | sed -n 's/^top \([0-9a-f]*\) .*Startup Menu.*/\1/p')
    [ -n "$dlg" ] && break
    sleep 1
done
if [ -n "${dlg:-}" ]; then
    "$WT" click "$dlg" 1002 > /dev/null; "$WT" click "$dlg" 1 > /dev/null
    echo "t=$(el): pressed OK in the start-up menu"
else
    echo "t=$(el): start-up menu not found"
fi
next=5
while kill -0 "$runner" 2>/dev/null && [ "$(el)" -lt "$SECS" ]; do
    t=$(el)
    if [ "$t" -ge "$next" ]; then
        echo "t=$t: $("$WT" list 2>/dev/null | iconv -f cp932 -t utf-8 | sed -n 's/^top .*class=MELTY.*title="\(.*\)"/\1/p')"
        next=$((next + 5))
    fi
    for s in $TIMES; do
        if [ "$t" -ge "$s" ] && [ ! -e "$OUT/sample_$s.txt" ]; then
            pid=$(pgrep -f 'mbacPC\.exe' | head -1)
            [ -n "$pid" ] && sample "$pid" 3 -mayDie -file "$OUT/sample_$s.txt" > /dev/null 2>&1
            echo "t=$(el): sampled pid $pid -> sample_$s.txt"
        fi
    done
    sleep 1
done
wait "$runner"
echo "ended after $(el) s"
