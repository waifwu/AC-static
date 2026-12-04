#!/bin/bash
# One unattended run of the patched game with the probe (tools/mbacprobe): presses "windowed"
# + OK in the Startup Menu and waits for the game to end. The game's window is on screen for
# the length of the run.
#
#   MBACPROBE_EXIT_AT=1300 MBACPROBE_DUMP_AT=300,600 tools/probe_run.sh OUTDIR [SECONDS]
#
# SECONDS (default 120) is the longest the run may take; Wine is stopped then. The probe's
# pictures and logs are in OUTDIR.
set -u
HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$1"; SECS="${2:-120}"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
WT="$HERE/tools/wtool/wt.sh"
MBAC_PROBE=1 MBAC_PROBE_OUT="$OUT" MBAC_DIR="${MBAC_DIR:-MBACPC_EN}" MBAC_TIMEOUT="$SECS" "$HERE/run_reference.sh" > "$OUT/logname.txt" 2>&1 &
runner=$!
start=$(date +%s)
el() { echo $(( $(date +%s) - start )); }
dlg=
for i in $(seq 1 30); do
    dlg=$("$WT" list 2>/dev/null | iconv -f cp932 -t utf-8 | sed -n 's/^top \([0-9a-f]*\) .*Startup Menu.*/\1/p')
    [ -n "$dlg" ] && break
    kill -0 "$runner" 2>/dev/null || break
    sleep 1
done
if [ -n "$dlg" ]; then
    "$WT" click "$dlg" 1002 > /dev/null; "$WT" click "$dlg" 1 > /dev/null
    echo "t=$(el): pressed OK in the start-up menu"
else
    echo "t=$(el): start-up menu not found"
fi
wait "$runner"
echo "ended after $(el) s"
