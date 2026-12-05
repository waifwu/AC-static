#!/bin/bash
# Keys against controllers, in a two-player match (README, "Input").
#
#   tools/input_check.sh            (from recompiler/, after make build; about three minutes)
#
# All runs are headless on the virtual clock with the date pinned, silent, and exit at frame 4210.
# The script is tests/input/versus_keys.txt.
#   keys    the script as it is
#   idle    the same with two idle virtual controllers attached (MBR_PADS=2)
#   pads    the same inputs on two scripted controllers: a direction key becomes that
#           controller's d-pad, the nth button key becomes button n-1
#   one run per input of the match, with that input left out
# keys, idle and pads must give the same pictures (every fifth frame from 2990 to 4200) and the
# same sound log. Every run with an input left out must give different pictures, the first within
# 30 frames of where the input was: an input that does nothing would make "the same with a
# controller" say nothing about it.
set -u
cd "$(dirname "$0")/.."
GAME=${GAME_DIR:-../port-work/prefix/drive_c/Games/MBACPC_EN}
[ -f "$GAME/mbacPC.exe" ] || { echo "game folder not found: set GAME_DIR"; exit 2; }
O=out/input_check
rm -rf $O; mkdir -p $O
K=tests/input/versus_keys.txt
grep -v '^#' $K > $O/keys.txt
sed -E 's/press (RIGHT|LEFT|UP|DOWN) /press PAD1.\1 /; s/press N /press PAD1.B0 /; s/press M /press PAD1.B1 /
        s/press COMMA /press PAD1.B2 /; s/press PERIOD /press PAD1.B3 /; s/press J /press PAD1.B4 /; s/press K /press PAD1.B5 /
        s/press Z /press PAD2.B0 /; s/press X /press PAD2.B1 /; s/press C /press PAD2.B2 /; s/press V /press PAD2.B3 /
        s/press A /press PAD2.B4 /; s/press S /press PAD2.B5 /
        s/press G /press PAD2.DOWN /; s/press T /press PAD2.UP /; s/press F /press PAD2.LEFT /; s/press H /press PAD2.RIGHT /' $O/keys.txt > $O/pads.txt
DUMP=$(seq -s, 2990 5 4200 | sed 's/,$//')   # 243 frames: MBR_DUMP_AT holds 256
run() { # name script [VAR=value ...]
    local n=$1 s=$2; shift 2
    mkdir -p $O/$n
    env MBR_HEADLESS=1 MBR_EPOCH=1165190500 MBR_GAME_DIR="$GAME" MBR_DRIVE_C="${DRIVE_C:-$GAME/../..}" MBR_OVERLAY=$O/$n/overlay \
        MBR_LOG=/dev/null MBR_OUT=$O/$n MBR_MOVIE=end MBR_INPUT=$s MBR_DUMP_AT=$DUMP MBR_EXIT_AT=4210 "$@" out/mbac_native > $O/$n/stdout.txt 2>&1
    grep -q "MBR_EXIT_AT reached at frame 4210" $O/$n/stdout.txt || echo "run $n did not reach its end: $(head -1 $O/$n/stdout.txt)"
}
differ() { # a b -> "count first"
    local n=0 first=none b
    for p in $O/$1/frame_*.png; do
        b=$(basename $p)
        if ! cmp -s $p $O/$2/$b; then n=$((n + 1)); [ $first = none ] && first=$((10#${b//[!0-9]/})); fi
    done
    echo "$n $first"
}
bad=0
run keys $O/keys.txt MBR_SOUND=1 MBR_SOUND_LOG=1 &
run idle $O/keys.txt MBR_SOUND=1 MBR_SOUND_LOG=1 MBR_PADS=2 &
run pads $O/pads.txt MBR_SOUND=1 MBR_SOUND_LOG=1 &
run quiet $O/keys.txt &      # the baseline of the runs below: sound off, as they are
wait
total=$(ls $O/keys | grep -c frame_)
for v in idle pads; do
    set -- $(differ keys $v)
    cmp -s $O/keys/sound.log $O/$v/sound.log && snd="the same sound log" || { snd="ANOTHER sound log"; bad=1; }
    echo "$v against keys: $1 of $total pictures differ, $snd"
    [ $1 = 0 ] || bad=1
done
frames=$(awk '$1 >= 3000 { print $1 }' $O/keys.txt | sort -un)
i=0
for f in $frames; do
    grep -v "^$f " $O/keys.txt > $O/without_$f.txt
    run without_$f $O/without_$f.txt &
    i=$((i + 1)); [ $((i % 6)) = 0 ] && wait
done
wait
for f in $frames; do
    set -- $(differ quiet without_$f)
    what=$(grep "^$f " $O/keys.txt | awk '{ printf "%s ", $3 }')
    if [ $1 = 0 ] || [ $2 -gt $((f + 30)) ]; then verdict="NO EFFECT SHOWN"; bad=1; else verdict="acts"; fi
    echo "without frame $f ($what): $1 of $total pictures change, the first at $2: $verdict"
    rm -rf $O/without_$f
done
[ $bad = 0 ] && echo "RESULT: PASS" || { echo "RESULT: DIFFERENCES"; exit 1; }
