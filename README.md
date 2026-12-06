# MELTY BLOOD Act Cadenza — Static Recompiler

Static x86-to-C recompiler, Win32/DirectX 9 HLE runtime, Wine reference probe, and bring-your-own-files browser frontend for **MELTY BLOOD Act Cadenza** (PC). The game executable is lifted offline to C once and compiled either natively (macOS / SDL2 / OpenGL) or to WebAssembly (JSPI + Asyncify / WebGL2 / AudioWorklet).

No game files, generated C, or build outputs are committed (`.gitignore` is an allowlist).

The companion web deployment — with Settings, Controls, Guide, Music player, mobile touch controls, and 2-player QR phone controllers — lives at [waifwu/ActCadenza](https://github.com/waifwu/ActCadenza) and runs live at [cadenza.arcueid.date](https://cadenza.arcueid.date).

## Target

- **Executable:** `mbacPC.exe` (Ver.1.03A) from the mirror moon English v1.1 release — 876,544 bytes, SHA-256 `7a0a30ee9a3a7c9f0b26809e274d256a3a5ba91683930ad3ba2077f1da1f70f7`. Uses Direct3D 9, DirectSound 8, and DirectInput 8.
- **Unsupported:** The Japanese disc `mbacPC.exe` (Ver.B, DirectDraw 7), which requires physical-disc registration.
- **Browser import files:** 11 files from one game folder (`mbacPC.exe`, `00.p`–`06.p`, `10.p`, `MBAC_OP.mpg`, `comap.dat`), stored whole in OPFS (~1.23 GB).

## Repository layout

| Path | Description |
|---|---|
| `recompiler/mbrecomp/` | Python x86→C lifter (`seeds.txt` beside it lists indirect entry points for `mbacPC.exe`). |
| `recompiler/runtime/` | C runtime: memory layout, x87, Win32/Direct3D 9/DirectSound 8/DirectInput 8/DirectShow HLE, OpenGL/WebGL2 renderer. |
| `recompiler/runtime/game.h` | All `mbacPC.exe`-specific addresses, tables, and symbols (unlocated entries are `0` and disabled). |
| `recompiler/tests/` | Differential instruction tests against Wine x86 (`tests/README.md`), DirectSound probes (`tests/audio/`), and input scripts (`tests/input/`). |
| `recompiler/tools/` | Verification scripts (`refused_reach.py`, `d3d_trace.py`, `frame_compare.py`, `sound_compare.py`, `sound_check.py`, `input_check.sh`, `movie_audio.py`, `web_check.sh`, `soak.sh`, `webrun.mjs`). |
| [`web/`](web/README.md) | Minimal BYO-files browser frontend: OPFS importer (`index.html`), game runner (`play.html`), VFS (`lib/vfs.js`), registration prompt (`lib/registration.js`), and tests. |
| `port-work/` | Wine reference runner (`run_reference.sh`), DxDiag stand-in, and `tools/mbacprobe/` (`dinput8.dll` frame/input/sound/memory probe). |
| `docs/from-react/` | Archived ReACT design notes and source models kept for code-comment references. |

## Prerequisites

- **Lifter:** Python 3.11+ (`make venv` installs `iced-x86`).
- **Native macOS build:** Xcode CLI tools (`clang`) and SDL2 (`brew install sdl2` / `sdl2-config`).
- **WebAssembly build:** Emscripten (`emcc`).
- **Web frontend & tests:** Node.js 20+.

## Quick start

Pass `GAME_DIR=/path/to/MBACPC_EN` if your game folder is not at `port-work/prefix/drive_c/Games/MBACPC_EN`.

```bash
cd recompiler
make venv            # once
make gen             # mbacPC.exe -> out/gen/*.c (2,312 functions, 93.90% of .text)
make refused         # verify refused SIMD instructions are statically unreachable
make build -j8       # -> out/mbac_native
make -C tests        # lifter instruction tests
make wasm-all -j8    # -> out/web/mbr-{jspi,asyncify}.{mjs,wasm}

# Run natively (opens a window, real-time, sound and 2 virtual pads on)
make run

# Serve the browser frontend at http://localhost:8662/ (maps /build/ -> recompiler/out/web/)
node ../web/tools/serve.mjs
```

Deterministic headless native run (dumps frames 600 and 2900 as PNGs):

```bash
MBR_HEADLESS=1 MBR_EPOCH=1165190400 \
  MBR_GAME_DIR=../port-work/prefix/drive_c/Games/MBACPC_EN \
  MBR_DRIVE_C=../port-work/prefix/drive_c \
  MBR_OVERLAY=out/run/overlay MBR_LOG=out/run/hle.log \
  MBR_OUT=out/run/frames MBR_DUMP_AT=600,2900 MBR_EXIT_AT=3000 \
  out/mbac_native
```

The game folder is read-only; all game writes (`app.cfg`, `cfg.cfg`, `_Ranking.dat`, `replay/`) go to `MBR_OVERLAY` natively or OPFS `mbac/user/` in the browser.

## Architecture & key details

- **Refused SIMD instructions & traps:** The lifter does not translate MMX/3DNow/SSE/SSE2 (9,988 refused instructions in D3DX 9 math and MSVC 7.10 CRT) and emits traps for them. All sit behind CPUID / `IsProcessorFeaturePresent` checks; the runtime reports a plain x87 CPU, and `make refused` (`tools/refused_reach.py`) verifies they are unreachable. Unimplemented imports (10 of 160) and unhandled D3D/COM paths stop the run by name (`MBR_UNIMPL_CONTINUE=1` overrides). The lifter supports `fsincos` and entry-live flags (`0x48abed`).
- **Graphics (`hle_d3d9.c`, `hle_d3d9_device.c`, `gfx_gl.c`):** Thin Direct3D 9 translation onto the OpenGL / WebGL2 backend (pre-transformed vertex format `0x2c4`, indexed triangle and line lists, 32-bit managed textures, render-to-texture for F12 Filter mode, 32-bit windowed / 16-bit dithered fullscreen back buffer).
  - **24-bit x87 precision:** `CreateDevice` switches the x87 control word from `0x027f` to `0x007f` (matching Direct3D 9 without `D3DCREATE_FPU_PRESERVE`). This is required for damage/life-bar accuracy; `MBR_D3D_FPU_PRESERVE=1` disables it.
- **Memory layout (`runtime/layout.h`):** Fixed 608 MiB WebAssembly linear memory: 544 MiB guest space (`0x00000000`–`0x22000000`, including a second 128 MiB large-block range at `0x1A000000`–`0x22000000` for 4-character Tag Battles) plus 64 MiB host. Managed texture pixels live in guest memory (115–152 MiB for 2 characters, up to ~288 MiB seen in Tag Battle). Note: stepping back inside character select leaks ~5 MiB of handicap textures in the original game (`0x4044a0` / `0x4e7ed8`), which behaves identically here.
- **Frame hook & browser pacing (`hle_frame.c`, `hle_thread.c`, `hle_fast.c`):** No guest routine is replaced by hand-written C. `RT_IS_OVERRIDE` hooks three entries and lets lifted code execute:
  - Frame limiter (`0x44bc40`): entry counts frames/runs scripts/dumps; `Sleep(1)` performs the host wait. In WebAssembly, moving the limiter's timer mark (`0x937e70 + 0x20`) past one frame period after display refresh prevents busy-spinning (`MBR_LIMITER_SPIN=1` keeps the original spin; `MBR_HOST_WAIT=0` disables the host wait).
  - `ov_read` (`0x47b8f0`): slices the music stream thread's 2 s Ogg Vorbis refills across frames (`thr_raised_point`) to prevent periodic browser hitches.
  - Archive unpacker (`0x431bf0`): instrumented for stats (`MBR_UNPACK_STATS=1`).
- **Sound, input & opening movie:**
  - **DirectSound 8 (`hle_dsound.c`):** 44.1 kHz stereo integer mixer + AudioWorklet in browser. Ogg Vorbis decoding runs as lifted code inside `mbacPC.exe`. `Stop` signals a buffer's stop notification only if the buffer was playing (matching DirectSound; required so the music refill thread does not exit prematurely).
  - **Input (`hle_input.c`, `host_pad.c`):** Fixed keys — P1 arrows + `N M , . J K`, P2 `G T F H` + `Z X C V A S` (`N` confirms); in the browser, `Enter` sends `F5` (pause/practice menu) and `Esc` exits the game. Two virtual DirectInput 8 joysticks (`MBR_PADS`) map SDL2 / Gamepad API controllers.
  - **Opening movie (`hle_dshow.c`, `movie_plmpeg.c`):** `MBAC_OP.mpg` (MPEG-1, 640×480, 35 s) decoded via DirectShow HLE + vendored `pl_mpeg`; use `MBR_MOVIE=end` to skip immediately in unattended runs.
- **Registration check (`comap.dat`, `web/lib/registration.js`):** Lifted unmodified. The game derives a machine key from the first letters of the Windows user name and computer name, CPUID family/model/stepping, and Windows version, and compares it against `comap.dat` (calling unimplemented `WinExec` on mismatch). Natively, set `MBR_USER_NAME` / `MBR_COMPUTER_NAME` (otherwise inferred from `MBR_DRIVE_C` + hostname). In the browser, `play.html` prompts for the two letters on failure and stores them in `localStorage`.

## Verification

```bash
# Native vs browser parity (10 scripted runs: demo, keys, pads, menu, movie, first-start, versus, replay, F12 filter, tag)
cd recompiler
node tools/webrun.mjs import --headless   # once per browser profile
tools/web_check.sh                        # add `memory` for the long 93.5k-frame soak check

# Input parity (keyboard vs virtual controllers) & random-key soak tests
tools/input_check.sh
tools/soak.sh 50000 1 2 3

# Web frontend unit & real-OPFS browser tests
node --test ../web/tests/node
node ../web/tests/run-browser.mjs chrome firefox

# Reference comparison against the real game under Wine
cd ../port-work
tools/mbacprobe/build.sh
MBAC_DIR=MBACPC_EN MBAC_PROBE=1 ./run_reference.sh
```

Debug helpers: `MBR_D3D_TRACE=file`, `MBR_SOUND_LOG=1`, `MBR_SOUND_CAPTURE=file.wav`, `MBR_TEX_LIVE=1`, `MBR_TEX_STOP=N`, `MBR_STACK_DEEP=1`, `MBR_CANVAS_AT=frames`.

## Known gaps / areas to build on

- **Naming:** Environment variables (`MBR_*`) and wasm build outputs (`mbr-*`) still use ReACT's prefixes.
- **Unadapted scripts:** `recompiler/tools/` scripts `pad_*`, `compare_trace.py`, `frame_stats.py`, `inventory.py`, `pace_sim.mjs`, `sound_servo_sim.mjs`, the Makefile `title`/`compare` targets, and the lifter test coverage check still reference ReACT's `mbr.exe`.
- **Frontend UI:** This repo omits settings and controls pages (archived ReACT versions live in `docs/from-react/web/`); `play.js` URL params and in-game `OPTIONS` work, and [waifwu/ActCadenza](https://github.com/waifwu/ActCadenza) provides the full web UI.
- **Cross-machine `comap.dat`:** Supplying the two registration letters only passes when `comap.dat` matches the runtime's reported CPUID and Windows version; a file registered on another PC still fails.
- **Audio headroom:** Busy fights sum multiple full-volume voices and clip; Windows DirectSound's exact mixing headroom has not been measured.
- **Archive trimming:** `web/lib/pfile.js` and `web/lib/ptrim.js` are kept for tests only; Act Cadenza's `.p` headers differ from ReACT's, so archives are stored untrimmed.
