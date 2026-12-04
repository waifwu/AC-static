#!/bin/bash
# Run wtool inside the prefix the game is running in: tools/wtool/wt.sh list | click ... | key ...
# Follows MBAC_WINE like run_reference.sh: unset = Game Porting Toolkit (prefix/), 11 = Wine 11
# (prefix11/). wtool.exe is copied to that prefix's C:\ when it is missing or older.
HERE="$(cd "$(dirname "$0")/../.." && pwd)"
if [ "${MBAC_WINE:-}" = 11 ]; then
    WINE="$HERE/wine11/Wine Stable.app/Contents/Resources/wine/bin/wine"
    export WINEPREFIX="$HERE/prefix11" WINEDLLOVERRIDES="mscoree,mshtml="
else
    WINE=/opt/homebrew/bin/wine64
    export WINEPREFIX="$HERE/prefix" WINEDLLOVERRIDES="winecoreaudio.drv=d;mscoree,mshtml="
fi
export WINEDEBUG=-all LC_ALL=ja_JP.UTF-8
[ "$WINEPREFIX/drive_c/wtool.exe" -nt "$HERE/tools/wtool/wtool.exe" ] || cp "$HERE/tools/wtool/wtool.exe" "$WINEPREFIX/drive_c/wtool.exe"
cd "$WINEPREFIX/drive_c" && exec "$WINE" 'C:\wtool.exe' "$@"
