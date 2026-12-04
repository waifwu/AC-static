#!/bin/bash
# Build mbacdiag.dll (the DxDiag stand-in) and dxtest.exe (its check), both 32-bit.
set -euo pipefail
cd "$(dirname "$0")"
CC=i686-w64-mingw32-gcc
"$CC" -O2 -Wall -shared -Wl,--enable-stdcall-fixup -o mbacdiag.dll mbacdiag.c mbacdiag.def -lole32 -loleaut32 -ladvapi32 -luser32 -luuid -static-libgcc
"$CC" -O2 -Wall -o dxtest.exe dxtest.c -lole32 -loleaut32 -luuid -static-libgcc
i686-w64-mingw32-objdump -p mbacdiag.dll | grep -A6 'Ordinal/Name Pointer' | grep -E 'Dll' || { echo "exports missing" >&2; exit 1; }
