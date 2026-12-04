# MELTY BLOOD Act Cadenza: browser port

A port of MELTY BLOOD Act Cadenza (PC) to the browser by static recompilation: the game's exe is translated from x86 to C once, offline, and that C is compiled together with a small reimplementation of the Windows calls the game uses, first for macOS and later for WebAssembly.

This is its own project. It began on 2026-12-04 as a copy of the MELTY BLOOD ReACT port's code (that repository at commit `e62cf5f`, plus the uncommitted changes then in its working tree) and does not depend on it: nothing here reads from it, and nothing there is changed for this.

## The target

`mbacPC.exe` as installed by the mirror moon English v1.1 release: its title bar says Ver.1.03A, 876,544 bytes, SHA-256 `7a0a30ee9a3a7c9f0b26809e274d256a3a5ba91683930ad3ba2077f1da1f70f7`. It uses Direct3D 9, DirectSound 8 and DirectInput 8.

The Japanese disc's own `mbacPC.exe` (Ver.B, DirectDraw 7) is not the target: it waits for a registration step that needs the physical disc.

No game file, generated code, screenshot or sound is ever committed (`.gitignore` is an allowlist).

## Layout

| Folder | What it is |
|---|---|
| `recompiler/mbrecomp/` | The lifter: x86 to C. `seeds.txt` beside it lists this exe's known entry points. |
| `recompiler/runtime/` | The C runtime the lifted code runs on: memory, x87, the Windows calls, graphics, sound, input. |
| `recompiler/runtime/game.h` | Every address and name that belongs to this particular exe. |
| `recompiler/tests/` | Instruction-level tests of the lifter against real x86 under Wine. |
| `recompiler/tools/` | Run and comparison scripts, as copied from ReACT (see "Not adapted yet"). |
| `web/` | The browser pages and file import, as copied from ReACT and not adapted. |
| `port-work/` | The reference run of the real game under Wine: `run_reference.sh` (its header is the log of what works) and `tools/`. |
| `docs/from-react/` | ReACT's plan and progress notes, kept because code comments cite them. They describe ReACT. |

## Where it stands (2026-12-04)

- **Reference run:** `MBAC_DIR=MBACPC_EN port-work/run_reference.sh` runs the real game at 60 fps under the Game Porting Toolkit's Wine, silent and without the opening movie.
- **Lifter:** `make gen` lifts 2,312 functions covering 93.90 % of the code bytes. 9,988 instructions are refused and become traps that stop the run; `make refused` shows that none of them can be reached on the CPU the runtime reports (see "Refused instructions").
- **Lifter tests:** `make -C tests` passes (11,893 snippets). Its coverage check against the exe's instruction inventory is skipped: the test scripts still look for ReACT's `mbr.exe`.
- **Native build:** `make build` links `out/mbac_native`. Run headless, it goes through the game's whole start-up (about 32,500 Windows calls) and stops at `IDirect3D9::CreateDevice`, called from 0x41184d: the Direct3D 9 layer behind that call is the next piece of work. See "The start-up, as it runs". Of the 160 imports, 145 have an implementation and 15 do not; none of the 15 is reached.

```bash
cd recompiler
make venv          # once
make gen           # exe -> C in out/gen/
make build -j8     # -> out/mbac_native
make refused       # are the refused instructions dead code?
make -C tests      # lifter tests
```

A headless run, given the reference install's game folder and Windows drive:

```bash
MBR_HEADLESS=1 MBR_GAME_DIR=../port-work/prefix/drive_c/Games/MBACPC_EN MBR_DRIVE_C=../port-work/prefix/drive_c \
  MBR_OVERLAY=out/run/overlay MBR_LOG=out/run/hle.log out/mbac_native
```

The port is meant to only read the game folder, with whatever the game writes going to `recompiler/out/run/overlay/`. That is ReACT's file layer unchanged. The run above opens 13 files, all for reading, and leaves the overlay folder empty, so a write has still not been seen here. The reference install's saves live in the game folder: compare its listing before and after the first run that gets as far as a file write.

## Refused instructions

The lifter does not lift MMX, 3DNow, SSE or SSE2 code, and turns each such instruction into a trap that stops the run. This exe has 9,988 refused instructions in 146 functions. All but two are vector code (the two are `fnstenv` and `fldenv`), and all sit in two statically linked libraries that choose their code by asking about the CPU:

- **D3DX 9's maths** (0x461a78 to 0x473c5a, 9,605 instructions in 140 functions). Its dispatcher at 0x465e08 starts from a table of plain x87 routines and replaces entries with 3DNow, SSE2 or SSE versions only if `IsProcessorFeaturePresent(7)`, CPUID's SSE2 bit or `IsProcessorFeaturePresent(6)` says so. One more routine has an MMX version behind CPUID's MMX bit.
- **The Visual C++ runtime** (383 instructions in six functions; the exe's linker version is 7.10): SSE2 versions of its maths behind a flag set from CPUID's SSE2 bit, one `movapd` that probes whether Windows keeps SSE2 state (called only after the same CPUID bit), and the two x87 environment instructions on its Pentium FDIV-bug path.

The runtime reports a plain x87 CPU (`hle_cpuid` in `runtime/rt.c`, `IsProcessorFeaturePresent` in `runtime/hle_kernel32.c`), so all of it should be dead. Two things check that:

- **Statically, `make refused`** (`tools/refused_reach.py`). It builds a reference graph that errs on the side of too many edges, cuts it at the six places that hand out or call a routine after a CPU test, and requires every function with refused instructions to be unreachable or on its list of six flag-guarded ones (with the exact count and range of refused instructions recorded there). The 37,872 bytes of `.text` the lifter did not decode are taken as code that runs, except 5,048 that hold jump-table addresses. It passes, and fails when a gate is removed from its lists. It checks reachability, not the CPU tests themselves, which were read in the disassembly.
- **At run time, the run report.** Its "CPU-specific code" line prints what the two libraries concluded (`GAME_D3DX_CPU_MODE` and the three `GAME_CRT_` flags in `runtime/game.h`). The C runtime has now asked: its initialiser 0x4902a3 ran, and the call log shows its `IsProcessorFeaturePresent(0)`. Its SSE2 flags stayed 0 and its FDIV workaround off, so it runs plain x87. D3DX has not asked yet (its mode still holds the "not asked" value); by the disassembly it asks at its first maths call.

If the claim is ever wrong, the trap names the instruction.

Two gaps in what plain x87 code does reach were closed in the lifter, both with tests against real x86:

- **`fsincos`:** five routines in D3DX's default table use it.
- **Flags passed into a function.** The C runtime's 0x48abed begins `push edx; fstcw; je` on the zero flag its caller got from the call before (0x491398, which tests the argument for NaN or infinity). The lifter handed flags back from a callee but never into one, so that test always read "not NaN". Two routines of D3DX's plain x87 table call this (0x463a65 and 0x463fa7). Direct callers and jumps between functions now pass such flags; a call through a pointer still cannot, and the lifter warns about each function that would need it.

## The lifter's other warnings

`make gen` ends with 101 warnings. By kind, and what happens if the lifter's reading is wrong:

- **73 indirect jumps that are not table jumps** (68 `jmp [address]`, all in D3DX, each through one of its stored routine pointers; 4 `jmp eax`; 1 `jmp [eax+4]`). Each becomes a lookup of the target at run time. A target that is not a lifted function stops the run with its address.
- **27 jump tables whose length was found by scanning** rather than from a bound check (24 in two copy routines of the C runtime, one more in library code at 0x48ce77, 2 in the game). The lifted code reads the real table entry at run time and switches on the address. An address the scan missed falls through to the same lookup, so a short scan stops the run instead of jumping wrong.
- **1 function with flags live at entry:** 0x48abed, the case above.

Not covered by any of this: the code discovery never reached (15,779 bytes by the lifter's own count, 2.5 % of `.text`). If the game calls into it, the lookup stops the run with the target's address. And the instruction tests have no coverage check against this exe yet (see "Not adapted yet"), so an instruction form this exe uses and ReACT's did not is untested.

## Code reached only through data

Some routines are never called by address in code: their address sits in a table in the data sections. Discovery takes aligned dwords there that point into `.text` as candidates, and its filter was throwing real ones away. A run stopped on one: 0x4902a3, an initialiser the C runtime calls through a table during its start-up. Two rules were wrong:

- A candidate had to reach a `ret` or `jmp` within 64 instructions. Long routines failed that. The limit is now 4,096.
- A pointer standing alone (not in a run of pointers) had to be 16-aligned. Routines that start right after another routine's `ret`, `jmp` or padding are now accepted too. These are mostly unwind entries of `try`/`finally` blocks, and one routine the C runtime runs at every exit (0x495cdf).

One new rule rejects more: a value whose low 16 bits are below 0x100 reads as two 16-bit characters, and is taken only if it follows a routine boundary. That removed two false functions that were really text (0x450045 and 0x470000).

Together these took the lifter from 2,193 functions to 2,312, among them 28 routines of D3DX's plain x87 table and the Ogg Vorbis decoder's function tables, and cut the undiscovered bytes from 53,088 to 15,779.

Of 458 candidates, 356 are accepted and 12 more were function entries already. Each of the 90 rejected ones is listed with its reason in `out/gen/report.txt` ("rejected data pointer"): 52 read as 16-bit characters, 19 point inside an instruction already lifted, 16 stand alone without following a boundary, 2 reach no `ret` or `jmp`, 1 stands alone inside a lifted function. A wrongly rejected routine stops the run with its address when it is called. A wrongly accepted one is lifted and never called.

## The start-up, as it runs

In order, with the game's own code doing each step:

1. The C runtime's start-up, then the window class and window.
2. The registration check (see "Registration").
3. One wait in the frame limiter, 0x44bc40.
4. DirectInput 8, then the archives (`10.p`, `00.p` to `06.p`).
5. DirectSound 8 and a DirectShow graph. These are ReACT's sound layer; nothing is played yet.
6. `Direct3DCreate9`, then the adapter's identifier, display modes, formats and capabilities.
7. The Startup Menu, dialog 101. The game fills its information box from DxDiag and Direct3D, and the runtime confirms it with OK.
8. `IDirect3D9::CreateDevice`, where the run stops.

A run with the menu cancelled (`MBR_LAUNCHER=2`) leaves through the C runtime's exit routines to `ExitProcess` without a trap.

What the runtime gained for this:

- **A call with no implementation stops the run** with its name and return address. It used to return 0 and go on, which is success for some calls and failure for others. `MBR_UNIMPL_CONTINUE=1` brings the old behaviour back for exploring.
- **The C runtime's needs:** thread-local storage, critical sections that really lock (a second thread waits; leaving a lock one does not own stops the run), thread and process ids, `InterlockedExchange`, the system time.
- **DxDiag** (`runtime/hle_dxdiag.c`): the provider and container objects, answering the nine strings the Startup Menu asks for with fixed text. A name it was not written for stops the run.
- **`IDirect3D9`** (`runtime/hle_d3d9.c`): the enumeration methods only. One adapter, four display modes (640×480 to 1280×960 at 60 Hz) in two formats, formats 21 to 26 as textures and render targets, and a capabilities block that is zero except for the device type and shader versions 0.0. These answers are provisional: they were chosen to be plausible, not taken from a trace of the real game, and the capabilities must be filled in from what the Direct3D layer really offers. The other methods stop the run.
- **The registry:** `RegOpenKeyA` reports the key as missing. D3DX has not asked yet.
- **The Startup Menu driver** (`runtime/hle_launcher.c`) knows this exe's controls. `MBR_LAUNCHER` and `MBR_LAUNCHER_DETAIL` click controls by number in dialogs 101 and 106, and `MBR_GAME_SPEED` types a frame rate into the detail dialog's field 1058. The game's own OK handler clamps it to 30 to 180 and stores it, which a run shows (10 becomes 30.00, 500 becomes 180.00, 59.94 stays). The limiter's frame time is worked out from it once, by 0x44c860; whether a rate typed in applies to the same run has not been seen, because the run stops first.

The 15 imports without an implementation, none reached so far: `CreateDirectoryA`, `RemoveDirectoryA`, `MoveFileA`, `WritePrivateProfileStringA`, `WinExec`, `PostThreadMessageA`, `GetLocaleInfoA`, `IsBadReadPtr`, `IsBadWritePtr`, `IsBadCodePtr`, `VirtualQuery`, `VirtualProtect`, `RaiseException`, `RtlUnwind`, `UnhandledExceptionFilter`. The run log names them at its top.

Not verified:

- The game has not created a thread yet, so a lock two threads want and thread-local storage on a second thread have never run.
- Nothing here was compared with a call trace of the real game's start-up.
- Answers copied from ReACT and not looked at again for this exe (code page 1252, the `App Paths` registry key and others) may be wrong where this exe asks differently.
- The functions discovery added have no instruction-coverage check, like the rest.

## Registration

The game builds a key for the machine from four things: the first letter of the user name, the first letter of the computer name, the CPU's family, model and stepping from CPUID, and a code for the Windows version. `comap.dat` in the game folder holds the same key, scrambled, between two fixed marker values. If they differ, the game starts `reg.exe`, checks again up to ten times, and then offers Retry or Cancel. The two CPUID uses in the game's own code (0x40bfc7 and 0x40c18e) are this check.

The port does not change the check and does not write `comap.dat`. With the reference install's own file, the game's check passes as lifted:

- The CPU and Windows version the runtime reports give the same key parts as the Wine the file was written under. That is a property of this install's file. A `comap.dat` written on another machine would differ in those parts and fail.
- The user and computer names come from `MBR_USER_NAME` and `MBR_COMPUTER_NAME` if set. Otherwise the user is the one user folder of the Windows drive given in `MBR_DRIVE_C` (the user the file was registered under), and the computer is this machine's host name.

On a mismatch the game calls `WinExec`, which has no implementation, so the run stops there by name.

## What was changed after the copy

- No ReACT address is left in live runtime code (there were 53 uses in 9 files; another 26 sit in six tool scripts, listed below as not adapted). The fast-path file's were removed with it, image bounds became `IMAGE_LO`/`IMAGE_HI`, and the rest are names in `runtime/game.h`. Those not found in this exe yet are 0 there, and each use tests for that and stays off. The two exes are laid out almost alike, so a leftover ReACT address would hit real but different code or data.
- No guest function is taken over by hand-written code: `RT_IS_OVERRIDE` is off, so the game's own frame limiter runs as lifted. ReACT's four fast paths are a stub here; the original is `docs/from-react/hle_fast.c`.
- `seeds.txt` was derived from this exe: six thread entries, the window procedure, three dialog procedures and the exception filter.
- The image range, exe name, guest folder, known hash, two ordinal names and four argument sizes are this exe's.
- `tests/harness/lifted_main.c` declared `rt_override` with the wrong return type and did not compile; fixed.

## Not adapted yet

- `runtime/hle_ddraw.c` is ReACT's DirectDraw 7 layer. It still compiles, and this exe never calls it. The Direct3D 9 layer does not exist yet.
- Environment variables and symbols still carry ReACT's `MBR_` prefix.
- `runtime/hle_file_web.c`, the browser's file layer, and where the browser build gets a user and computer name.
- `tests/run_tests.py` and `tests/lib/harness.py` look for `mbr.exe` for the coverage check, and `tools/inventory.py` labels ReACT's `_ftol` address.
- The wasm targets have not been built here, so the browser-only code paths (one of them edited, in `hle_input.c`) have never been compiled in this project.
- `recompiler/tools/` (`web_check.sh`, `pad_check.sh`, `pad_training.py`, `compare_trace.py`, `sound_check.py`, `inventory.py`) and the Makefile's `title`, `compare` and `wasm` targets refer to ReACT's addresses, recordings or screenshots. None of them was run here.
- `web/` is ReACT's site as it was.

## Open questions

- **The frame hook.** In ReACT the runtime does its per-frame work (presenting, latching input, advancing sound, the frame log, stopping at a frame) inside the game's frame limiter, taken over by address. This exe's limiter is found: 0x44bc40. It ran once, from WinMain at 0x44ca1a; its two other call sites (0x44d0b8 and 0x44d0cc) look like the main loop in the disassembly and have not run yet. It sleeps 1 ms, then spins on `QueryPerformanceCounter` until one frame time has passed (1 over the configured frame rate, so 1/60 s by default). It is not taken over yet, so none of the per-frame work runs. As lifted, each wait costs about 15,700 timer calls on the headless run's virtual clock.
- **Registration in the browser.** Which user and computer name the browser build reports, and what it does for someone whose `comap.dat` was written on another machine, are not decided.
- **Dialog 106's hidden number.** The detail dialog's code sets and reads an integer in control 1057, which the dialog does not have, and stores it at 0x93764c. What it does is not traced.
- **Direct3D 9 use.** Known only up to the title screen (about 20 calls). A trace through a whole match is still to be taken.
