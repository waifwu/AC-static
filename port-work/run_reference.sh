#!/bin/bash
# Reference run of MELTY BLOOD Act Cadenza Ver.B (PC, 2007 disc) under Game Porting Toolkit Wine.
#
#   ./run_reference.sh                 # opens the game's window
#   MBAC_NOWINDOW=1 ./run_reference.sh # no display driver: nothing appears on screen, and the
#                                      # game gets only as far as it can without a window
#   MBAC_TIMEOUT=60 ./run_reference.sh # stop Wine after that many seconds (default: none)
#   MBAC_AUDIO=1 ./run_reference.sh    # leave the CoreAudio driver on (see below)
#   MBAC_WINE=11 ./run_reference.sh    # Wine 11.0 from wine11/ with its own prefix11/, audio on
#   MBAC_DIR=MBACPC_EN ./run_reference.sh # the copy with the mirror moon English v1.1 files
#                                      # (its mbacPC.exe, reg.exe and 06.p) put over it
#   MBAC_PROBE=1 ./run_reference.sh    # with tools/mbacprobe (frame pictures of the real game;
#                                      # settings MBACPROBE_*, see mbacprobe.c). Its dinput8.dll
#                                      # is copied next to the game for this run only, and the
#                                      # three files the game rewrites (app.cfg, cfg.cfg,
#                                      # _Ranking.dat) are put back afterwards. Output goes to
#                                      # MBAC_PROBE_OUT (default runs/probe_<time>).
#                                      # With MBACPROBE_SOUND=1 the probe also answers the
#                                      # game's DirectSoundCreate8 with a silent recorder
#                                      # (sound.log in the same folder; mbacprobe_sound.c),
#                                      # which is how the game gets as far as using sound
#                                      # under this Wine at all.
#
# State on 2026-11-27: the disc's mbacPC.exe starts, reads comap.dat, starts reg.exe and then
# only waits, re-reading comap.dat once a second. reg.exe looks for the disc in a CD drive with
# raw SCSI commands, which fail here (also with the disc image mounted as D:), so the game
# never reaches its title. Trace: logs/reference_20261127_141654.log (+relay, limited to the
# game's own calls at the time by HKCU\Software\Wine\Debug\RelayFromInclude, since removed).
#
# With the English v1.1 files (MBAC_DIR=MBACPC_EN; that exe is Ver.1.03A and uses Direct3D 9):
# its reg.exe writes comap.dat from the user and computer name without looking for a disc, and
# the game goes on to DirectInput, DirectSound, Direct3DCreate9 and its "Startup Menu" dialog.
# There it asks DxDiag for the DirectX and display details and crashes on a null pointer
# (0x41FFEA) because IDxDiagProvider::Initialize fails: with CoreAudio off, DirectShow's audio
# device enumeration fails inside it (seen with "dxdiag.exe /t" and +dxdiag,+devenum). With
# MBAC_AUDIO=1 Wine itself aborts at DirectSoundCreate8 (alloc_pages_vprot assert). So this
# Wine build, as it comes, cannot get the game past its start-up menu either way.
# Trace: logs/reference_20261127_142208.log.
#
# Since 2026-12-04 the prefix has a stand-in for the DxDiag provider (tools/dxdiag_standin:
# mbacdiag.dll in the game folder, and the 32-bit InprocServer32 value of
# CLSID_DxDiagProvider pointing at it; "install.sh undo" puts Wine's back). With it
#   MBAC_DIR=MBACPC_EN ./run_reference.sh
# gets through the Startup Menu and the game runs at 60 fps by its own title bar and by Wine's
# +fps count, logos and the state after them alike (tools/title_fps.sh, 75 s:
# logs/reference_20261204_112750.log). No sound (CoreAudio is off, DirectSound finds no
# device), and the opening movie does not play: DirectShow cannot build its MPEG graph here
# ("Failed to create filter for MPEG-I Stream Splitter") and the game goes on without it.
# This is the working way to run the patched game on this Mac.
#
# Since 2026-12-04 there is also the probe (MBAC_PROBE=1, tools/mbacprobe, tools/probe_run.sh):
# frame pictures of this run for comparison with the port's (the project README, "Against the
# real game's pictures"). Seen with it: the game sits in its opening-movie state, drawing
# nothing, from frame 901 until a key is pressed (MBACPROBE_KEYS=903:0x31:6 presses N), and the
# x87 control word is 0x007f from the first frame (Direct3D's 24-bit precision).
#
# With MBAC_WINE=11 (same patched copy, in prefix11/): sound and DxDiag work. Wine 11's 32-bit
# OpenGL path crashes on this Mac inside wow64cpu.dll during Direct3DCreate9 (its own 32-bit
# "dxdiag /t" crashes the same way; the 64-bit one does not), so prefix11 has
# HKCU\Software\Wine\Direct3D renderer=vulkan. With that the Startup Menu appears, and after
# "Use windowed mode" + OK (tools/wtool/wt.sh click HWND 1002, then click HWND 1) the game
# opens its 640x480 window, writes app.cfg and cfg.cfg, and runs with one core busy, but its
# title bar reports about 1 fps from the title screen on (the logo screens before it run at 60).
# Cause, from +vulkan,+timestamp and +d3d9 traces: once a frame has a dozen draws, one
# vkAllocateDescriptorSets call per frame takes 2.25 s inside MoltenVK (wined3d's Vulkan
# renderer; a single DrawIndexedPrimitiveUP waits for it). Not fixed by csmt=0, nor by
# MVK_CONFIG_USE_METAL_ARGUMENT_BUFFERS=0 (2 fps) or MVK_CONFIG_PREALLOCATE_DESCRIPTORS=0.
# MBAC_WINE=11 tools/title_fps.sh measures it; tools/profile_run.sh is the unattended run it
# uses (both, and tools/wtool/wt.sh, follow MBAC_WINE like this script).
# Both prefixes have HKCU\Software\Wine\WineDbg ShowCrashDialog=0 (no crash pop-up).
#
# The game was installed by copying the disc's MBACPC folder to prefix/drive_c/Games/MBACPC
# (the disc's setup.exe does that and adds an uninstall entry; the game reads no registry).
#
#   winecoreaudio.drv=d  GPTK 1.1's 32-bit-on-64-bit layer asserts when CoreAudio starts its
#                        thread (see the ReACT port-work/run_reference.sh), so audio is off.
#   LC_ALL=ja_JP.UTF-8   the game is the Japanese release: code page 932.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
if [ "${MBAC_WINE:-}" = 11 ]; then
    # WineHQ 11.0 stable (Gcenx build, the one the gcenx/wine Homebrew tap installs), unpacked
    # here so that /opt/homebrew/bin/wine64 stays the Game Porting Toolkit one ReACT uses.
    WINE="$HERE/wine11/Wine Stable.app/Contents/Resources/wine/bin/wine"
    PREFIX="$HERE/prefix11"
    MBAC_AUDIO=1
else
    WINE=/opt/homebrew/bin/wine64
    PREFIX="$HERE/prefix"
fi
GAME="$PREFIX/drive_c/Games/${MBAC_DIR:-MBACPC}"
[ -x "$WINE" ] || { echo "Wine not found at $WINE" >&2; exit 1; }
[ -d "$GAME" ] || { echo "game folder not found: $GAME" >&2; exit 1; }
mkdir -p "$HERE/logs"
cd "$GAME"
export WINEPREFIX="$PREFIX"
export LC_ALL=ja_JP.UTF-8
export WINEDLLOVERRIDES="mscoree,mshtml=${MBAC_NOWINDOW:+;winemac.drv=d}"
[ -n "${MBAC_AUDIO:-}" ] || WINEDLLOVERRIDES="winecoreaudio.drv=d;$WINEDLLOVERRIDES"
export WINEDEBUG="${WINEDEBUG:-err+all,-coreaudio}"
LOG="$HERE/logs/reference_$(date +%Y%m%d_%H%M%S).log"
echo "$LOG"
if [ -n "${MBAC_PROBE:-}" ]; then
    PROBE="$HERE/tools/mbacprobe/dinput8.dll"
    [ -f "$PROBE" ] || { echo "no $PROBE: run tools/mbacprobe/build.sh" >&2; exit 1; }
    [ ! -e "$GAME/dinput8.dll" ] || { echo "$GAME already has a dinput8.dll" >&2; exit 1; }
    POUT="${MBAC_PROBE_OUT:-$HERE/runs/probe_$(date +%Y%m%d_%H%M%S)}"
    mkdir -p "$POUT/game_files_before" "$POUT/game_files_after"
    for f in app.cfg cfg.cfg _Ranking.dat; do [ ! -e "$GAME/$f" ] || cp -p "$GAME/$f" "$POUT/game_files_before/"; done
    cp "$PROBE" "$GAME/dinput8.dll"
    probe_cleanup() {
        rm -f "$GAME/dinput8.dll"
        for f in app.cfg cfg.cfg _Ranking.dat; do
            [ ! -e "$GAME/$f" ] || cp -p "$GAME/$f" "$POUT/game_files_after/"
            if [ -e "$POUT/game_files_before/$f" ]; then cp -p "$POUT/game_files_before/$f" "$GAME/$f"; else rm -f "$GAME/$f"; fi
        done
    }
    trap probe_cleanup EXIT
    export MBACPROBE_OUT="Z:$(printf '%s' "$POUT" | tr / '\\')"
    WINEDLLOVERRIDES="dinput8=n,b;$WINEDLLOVERRIDES"
    echo "$POUT"
fi
# Started directly. A Wine virtual desktop ("explorer /desktop=NAME,640x480 mbacPC.exe") was
# tried on 2026-11-27 and never loaded the game with this Wine, so there is no such option.
"$WINE" "${MBAC_EXE:-mbacPC.exe}" > "$LOG" 2>&1 &
pid=$!
if [ -n "${MBAC_TIMEOUT:-}" ]; then
    ( sleep "$MBAC_TIMEOUT"; "$(dirname "$WINE")/wineserver" -k 2>/dev/null || true ) &
    killer=$!
fi
wait "$pid" || true
"$(dirname "$WINE")/wineserver" -w || true
[ -z "${killer:-}" ] || kill "$killer" 2>/dev/null || true
