#!/bin/bash
# Build the probe as dinput8.dll (32-bit). run_reference.sh copies it next to the game for a
# run with MBAC_PROBE=1 and removes it afterwards; it never stays in the game folder.
set -euo pipefail
cd "$(dirname "$0")"
i686-w64-mingw32-gcc -O2 -Wall -Wno-format-truncation -shared -o dinput8.dll mbacprobe.c mbacprobe_sound.c -Wl,--kill-at -static-libgcc
i686-w64-mingw32-objdump -p dinput8.dll | grep DirectInput8Create > /dev/null || { echo "export missing" >&2; exit 1; }
