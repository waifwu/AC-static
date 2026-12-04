#!/bin/bash
# Put the DxDiag stand-in to work in the Game Porting Toolkit prefix (../../prefix), or take it out.
#
#   install.sh        copy mbacdiag.dll into the patched game's folder and make the 32-bit
#                     registration of CLSID_DxDiagProvider load it
#   install.sh undo   point that registration back at Wine's own C:\windows\system32\dxdiagn.dll
#   install.sh show   print the registration as it is
#   install.sh test   run dxtest.exe (the game's query sequence) with nothing on screen
#
# Only this one registry value changes:
#   HKLM\Software\Classes\Wow6432Node\CLSID\{A65B8071-3BFE-4213-9A5B-491DA4461CA7}\InprocServer32
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
WINE=/opt/homebrew/bin/wine64
export WINEPREFIX="$ROOT/prefix" WINEDEBUG="${WINEDEBUG:--all}" LC_ALL=ja_JP.UTF-8
export WINEDLLOVERRIDES="winecoreaudio.drv=d;mscoree,mshtml=;winemac.drv=d"
KEY='HKLM\Software\Classes\Wow6432Node\CLSID\{A65B8071-3BFE-4213-9A5B-491DA4461CA7}\InprocServer32'
GAME="$WINEPREFIX/drive_c/Games/MBACPC_EN"
case "${1:-install}" in
install)
    [ -f "$HERE/mbacdiag.dll" ] || "$HERE/build.sh"
    cp "$HERE/mbacdiag.dll" "$GAME/mbacdiag.dll"
    "$WINE" reg add "$KEY" /ve /d 'C:\Games\MBACPC_EN\mbacdiag.dll' /f > /dev/null
    ;;
undo)
    "$WINE" reg add "$KEY" /ve /d 'C:\windows\system32\dxdiagn.dll' /f > /dev/null
    rm -f "$GAME/mbacdiag.dll"
    ;;
show) ;;
test)
    cp "$HERE/dxtest.exe" "$WINEPREFIX/drive_c/dxtest.exe"
    cd "$WINEPREFIX/drive_c"
    "$WINE" 'C:\dxtest.exe'
    exit $?
    ;;
*)  echo "usage: install.sh [install|undo|show|test]" >&2; exit 2 ;;
esac
"$WINE" reg query "$KEY" /ve | iconv -f cp932 -t utf-8 | grep -v '^[[:space:]]*$'
/opt/homebrew/bin/wineserver -w 2>/dev/null || true
