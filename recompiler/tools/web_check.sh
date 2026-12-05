#!/bin/bash
# The browser build against the native build: the same runs in both, compared (README, "The browser build").
#
#   tools/web_check.sh [--browser chrome|firefox] [--mode jspi|asyncify] [RUN ...]
#       (from recompiler/, after make build, make wasm and tools/webrun.mjs import; about eight minutes)
#
# Runs (default: all): demo  no input, title to the demonstration match, 8,000 frames
#                      keys  tests/input/versus_keys.txt, a two-player match
#                      pads  the same inputs on two scripted controllers
#                      menu  tests/input/menu_arcade.txt, into an arcade match
#                      movie the opening movie decoded and played
#                      first a first start: no cfg.cfg, app.cfg or _Ranking.dat
#                      versus tests/input/versus_full.txt, a two-player match to its end and back
#                             to character select
#                      replay tests/input/replay.txt, that match saved as a replay and played back
#                      filter tests/input/filter_f12.txt, the F12 "Filter" mode on, off and on
#                      tag    tests/input/tag_battle.txt, a Tag Battle: four characters, the most
#                             memory a match holds
# Not in the default list:  memory  93,500 frames of random keys (tools/soak_gen.py, seed 81), the
#                             run that fills the first large-block range and goes on into the
#                             second (README, "Memory in a long session"); sound logged, not
#                             captured; ten to twenty minutes
# Every run is unattended on the virtual clock with the date pinned and the sound mixed, logged
# and captured but not played; the browser is headless. For each run, both sides must give
#   - the same frames.log but for the elapsed column: hashes of the game's data, every frame
#   - the same sound.log and the same captured sound, byte for byte
#   - the same pictures, to within 2 levels (the two builds blend on different graphics back ends)
#   - the same files written, byte for byte (settings, records, replays)
# Native output goes to out/web_check/n_RUN, the browser's to out/webrun/wc_RUN.
set -u
cd "$(dirname "$0")/.."
GAME=${GAME_DIR:-../port-work/prefix/drive_c/Games/MBACPC_EN}
[ -f "$GAME/mbacPC.exe" ] || { echo "game folder not found: set GAME_DIR"; exit 2; }
PY=${PYTHON:-.venv/bin/python}
BROWSER=chrome; MODE=()
while [ $# -gt 0 ]; do
    case "$1" in
        --browser) BROWSER=$2; shift 2;;
        --mode) MODE=(--mode "$2"); shift 2;;
        *) break;;
    esac
done
[ $# -gt 0 ] || set -- demo keys pads menu movie first versus replay filter tag
O=out/web_check
mkdir -p $O
grep -v '^#' tests/input/versus_keys.txt > $O/keys.txt
sed -E 's/press (RIGHT|LEFT|UP|DOWN) /press PAD1.\1 /; s/press N /press PAD1.B0 /; s/press M /press PAD1.B1 /
        s/press COMMA /press PAD1.B2 /; s/press PERIOD /press PAD1.B3 /; s/press J /press PAD1.B4 /; s/press K /press PAD1.B5 /
        s/press Z /press PAD2.B0 /; s/press X /press PAD2.B1 /; s/press C /press PAD2.B2 /; s/press V /press PAD2.B3 /
        s/press A /press PAD2.B4 /; s/press S /press PAD2.B5 /
        s/press G /press PAD2.DOWN /; s/press T /press PAD2.UP /; s/press F /press PAD2.LEFT /; s/press H /press PAD2.RIGHT /' $O/keys.txt > $O/pads.txt
every() { seq -s, $1 $2 $3 | sed 's/,$//'; }   # at most 256 frames: MBR_DUMP_AT holds no more
bad=0
pair() { # name exit_frame input|- game_folder|- [VAR=value ...]
    local n=$1 x=$2 in=$3 folder=$4; shift 4
    local a=$O/n_$n b=out/webrun/wc_$n nat=() web=() kv
    for kv in MBR_EPOCH=1165190500 MBR_HASH=1 MBR_SOUND=1 MBR_SOUND_LOG=1 MBR_EXIT_AT=$x "$@"; do nat+=("$kv"); web+=(--env "$kv"); done
    [ "$in" = - ] || { nat+=("MBR_INPUT=$in"); web+=(--input "$in"); }
    [ "$folder" = - ] || { nat+=("MBR_GAME_DIR=$folder"); web+=(--no-seed); }
    rm -rf $a; mkdir -p $a
    env MBR_HEADLESS=1 MBR_GAME_DIR="$GAME" MBR_DRIVE_C="${DRIVE_C:-$GAME/../..}" MBR_OVERLAY=$a/overlay MBR_LOG=/dev/null MBR_OUT=$a \
        MBR_SOUND_CAPTURE=$a/capture.wav "${nat[@]}" out/mbac_native > $a/stdout.txt 2>&1 &
    node tools/webrun.mjs run --browser $BROWSER --headless ${MODE[@]+"${MODE[@]}"} --name wc_$n --timeout ${WEB_TIMEOUT:-600} --env MBR_SOUND_CAPTURE=/out/capture.wav "${web[@]}" > $O/w_$n.txt 2>&1
    wait
    local ok=1 v
    grep -q "MBR_EXIT_AT reached at frame $x" $a/stdout.txt || { echo "$n: the native run did not reach frame $x: $(head -1 $a/stdout.txt)"; ok=0; }
    grep -q "MBR_EXIT_AT reached at frame $x" $O/w_$n.txt || { echo "$n: the browser run did not reach frame $x: $(grep -E '^(stop|failed|no report)' $O/w_$n.txt | head -1)"; ok=0; }
    if [ $ok = 1 ]; then
        v=$($PY tools/frames_equal.py $a/frames.log $b/frames/frames.log 2>&1) || ok=0
        echo "$n: data: $(echo "$v" | head -2 | tr "\n" " ")"
        cmp -s $a/sound.log $b/frames/sound.log && v="the same sound log ($(wc -l < $a/sound.log | tr -d ' ') lines)" || { v="ANOTHER sound log"; ok=0; }
        if [ ! -e $a/capture.wav ] && [ ! -e $b/capture.wav ]; then v="$v, sound not captured in this run"
        else cmp -s $a/capture.wav $b/capture.wav && v="$v, the same captured sound ($(wc -c < $a/capture.wav | tr -d ' ') bytes)" || { v="$v, ANOTHER captured sound"; ok=0; }; fi
        echo "$n: sound: $v"
        v=$($PY tools/pictures_equal.py $a $b/frames) || ok=0
        echo "$n: pictures: $v"
        if ls $a/movie_*.png > /dev/null 2>&1; then
            v=$($PY tools/pictures_equal.py $a $b/frames --prefix movie_) || ok=0
            echo "$n: movie pictures: $v"
        fi
        v=$($PY tools/files_equal.py $a/overlay $b/user 2>&1) || ok=0
        echo "$n: files written: $v"
        echo "$n: browser: $(grep -E '^  memory' $O/w_$n.txt | sed 's/^  //')"
    fi
    [ $ok = 1 ] && echo "$n: PASS" || { echo "$n: DIFFERENCES"; bad=1; }
}
for r in "$@"; do
    case $r in
        demo)  pair demo 8000 - - MBR_MOVIE=end MBR_DUMP_AT=$(every 100 32 8000);;
        keys)  pair keys 4210 $O/keys.txt - MBR_MOVIE=end MBR_DUMP_AT=$(every 2990 5 4200);;
        pads)  pair pads 4210 $O/pads.txt - MBR_MOVIE=end MBR_DUMP_AT=$(every 2990 5 4200);;
        menu)  pair menu 3200 tests/input/menu_arcade.txt - MBR_MOVIE=end MBR_DUMP_AT=$(every 1200 10 3190);;
        movie) pair movie 3300 - - MBR_MOVIE=play MBR_MOVIE_DECODE=1 MBR_MOVIE_DUMP=1,5,10,20,30 MBR_DUMP_AT=$(every 200 15 3290);;
        first) # the game folder without its settings and records, as a first start in a browser has it
            F=$O/first_game; rm -rf $F; mkdir -p $F
            for f in "$GAME"/*; do case "$(basename "$f")" in cfg.cfg|app.cfg|_Ranking.dat) ;; *) ln -s "$(cd "$(dirname "$f")" && pwd)/$(basename "$f")" $F/;; esac; done
            pair first 3000 - $F MBR_MOVIE=end MBR_DUMP_AT=$(every 200 20 2990);;
        versus) pair versus 9000 tests/input/versus_full.txt - MBR_MOVIE=end MBR_DUMP_AT=$(every 3000 24 8990);;
        replay) pair replay 17500 tests/input/replay.txt - MBR_MOVIE=end MBR_DUMP_AT=$(every 8700 35 17490);;
        filter) pair filter 4300 tests/input/filter_f12.txt - MBR_MOVIE=end MBR_DUMP_AT=$(every 3500 4 4290);;
        tag)    pair tag 9000 tests/input/tag_battle.txt - MBR_MOVIE=end MBR_DUMP_AT=$(every 3600 22 8990);;
        memory) python3 tools/soak_gen.py 81 100000 $O/soak81.txt > /dev/null
                WEB_TIMEOUT=3000 pair memory 93500 $O/soak81.txt - MBR_EPOCH=$((1165190500 + 81 * 7919)) MBR_MOVIE=end MBR_SOUND_CAPTURE= MBR_DUMP_AT=$(every 92000 6 93490);;
        *) echo "unknown run $r"; bad=1;;
    esac
done
[ $bad = 0 ] && echo "RESULT: PASS" || { echo "RESULT: DIFFERENCES"; exit 1; }
