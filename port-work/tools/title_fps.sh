#!/bin/bash
# Measure the frame rate of the patched game's title state (MBAC_WINE picks the Wine, as in
# run_reference.sh): start it, press OK in
# the Startup Menu, press N about 40 s in (leaves the opening-movie state), then print the
# title bar and the number of frames Wine presented, for about 30 s more.
#
#   tools/title_fps.sh OUTDIR [SECONDS=75]
set -u
HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$1"; SECS="${2:-75}"
WT="$HERE/tools/wtool/wt.sh"
rm -rf "$OUT"
WINEDEBUG="${WINEDEBUG:-err+all,+fps}" "$HERE/tools/profile_run.sh" "$OUT" "$SECS" "" > "$OUT.out" 2>&1 &
start=$(date +%s)
el() { echo $(( $(date +%s) - start )); }
while [ "$(el)" -lt 40 ]; do sleep 1; done
h=$("$WT" list 2>/dev/null | iconv -f cp932 -t utf-8 | sed -n 's/^top \([0-9a-f]*\) .*class=MELTY.*/\1/p')
[ -n "$h" ] && "$WT" key "$h" 4e 150 > /dev/null
wait
L=$(head -1 "$OUT/logname.txt")
grep -E '^t=(2[5-9]|[3-9][0-9]):|ended|not found' "$OUT.out" | cut -c1-90
echo "frames presented per second, in order: $(grep -a 'fps:.*approx' "$L" | sed -E 's/.*approx ([0-9.]+) ?fps.*/\1/' | awk '{printf "%d ", $1 + 0.5}')"
echo "log: $L"
