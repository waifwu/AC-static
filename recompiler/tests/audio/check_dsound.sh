#!/bin/bash
# Asks a real DirectSound (Wine's, with the Mac's sound device) the questions the port's
# stand-in (runtime/hle_dsound.c) had to answer, and compares with the answers that stand-in
# was written to: tests/audio/dsound_oracle.expected.
#
#   tests/audio/check_dsound.sh          (from recompiler/)
#
# It does not run the port: the port's side of each answer is in dsb_SetFormat, dsb_GetFormat
# and dsb_Stop, and tools/sound_compare.py shows the game then makes the same calls on both.
# Plays nothing audible (one buffer of silence, 0.3 s). Needs i686-w64-mingw32-gcc and the
# Wine 11 build and prefix of port-work (run_reference.sh); set WINE and WINEPREFIX for others.
set -eu
cd "$(dirname "$0")/../.."
W=$(cd ../port-work && pwd)
WINE=${WINE:-$W/wine11/Wine Stable.app/Contents/Resources/wine/bin/wine}
export WINEPREFIX=${WINEPREFIX:-$W/prefix11}
[ -x "$WINE" ] || { echo "Wine not found: set WINE"; exit 2; }
mkdir -p out
i686-w64-mingw32-gcc -O2 -Wall -static-libgcc -o out/dsound_oracle.exe tests/audio/dsound_oracle.c -ldsound -ldxguid -lole32
cp out/dsound_oracle.exe "$WINEPREFIX/drive_c/dsound_oracle.exe"
trap 'rm -f "$WINEPREFIX/drive_c/dsound_oracle.exe"' EXIT
(cd "$WINEPREFIX/drive_c" && WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" perl -e 'alarm 60; exec @ARGV' "$WINE" 'C:\dsound_oracle.exe' 2>/dev/null) \
    | tr -d '\r' | grep -v '^\[mvk-\|^	' > out/dsound_oracle.txt || true
if diff -u tests/audio/dsound_oracle.expected out/dsound_oracle.txt; then
    echo "RESULT: PASS ($(wc -l < out/dsound_oracle.txt | tr -d ' ') answers the same as the stand-in was written to)"
else
    echo "RESULT: DIFFERENCES"; exit 1
fi
