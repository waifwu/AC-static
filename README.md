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
- **Lifter:** `make gen` lifts 2,193 functions covering 87.87 % of the code bytes. 9,987 instructions are refused and become traps that stop the run; `make refused` shows that none of them can be reached on the CPU the runtime reports (see "Refused instructions").
- **Lifter tests:** `make -C tests` passes (11,893 snippets). Its coverage check against the exe's instruction inventory is skipped: the test scripts still look for ReACT's `mbr.exe`.
- **Native build:** `make build` links `out/mbac_native`. Run headless, it makes 51 Windows calls and stops in the C runtime's start-up: `InitializeCriticalSection` (the first one called; its return address is 0x4958be) and `TlsAlloc` are not implemented, so the C runtime reports R6016 and exits. Of the 160 imports, 121 have an implementation and 39 do not.

```bash
cd recompiler
make venv          # once
make gen           # exe -> C in out/gen/
make build -j8     # -> out/mbac_native
make refused       # are the refused instructions dead code?
make -C tests      # lifter tests
```

The port is meant to only read the game folder, with whatever the game writes going to `recompiler/out/run/overlay/`. That is ReACT's file layer unchanged, but the run above ends before the game writes anything, so it is not yet shown here. The reference install's saves live in that folder: compare its listing before and after the first run that gets as far as a file write.

## Refused instructions

The lifter does not lift MMX, 3DNow, SSE or SSE2 code, and turns each such instruction into a trap that stops the run. This exe has 9,987 refused instructions in 145 functions. All but two are vector code (the two are `fnstenv` and `fldenv`), and all sit in two statically linked libraries that choose their code by asking about the CPU:

- **D3DX 9's maths** (0x461a78 to 0x473c5a, 9,605 instructions in 140 functions). Its dispatcher at 0x465e08 starts from a table of plain x87 routines and replaces entries with 3DNow, SSE2 or SSE versions only if `IsProcessorFeaturePresent(7)`, CPUID's SSE2 bit or `IsProcessorFeaturePresent(6)` says so. One more routine has an MMX version behind CPUID's MMX bit.
- **The Visual C++ runtime** (382 instructions in five functions; the exe's linker version is 7.10): SSE2 versions of its maths behind a flag set from CPUID's SSE2 bit, and the two x87 environment instructions on its Pentium FDIV-bug path.

The runtime reports a plain x87 CPU (`hle_cpuid` in `runtime/rt.c`, `IsProcessorFeaturePresent` in `runtime/hle_kernel32.c`), so all of it should be dead. Two things check that:

- **Statically, `make refused`** (`tools/refused_reach.py`). It builds a reference graph that errs on the side of too many edges, cuts it at the five places that hand out a routine's address after a CPU test, and requires every function with refused instructions to be unreachable or on its list of six flag-guarded ones (with the exact count and range of refused instructions recorded there). The 75,243 bytes of `.text` the lifter did not decode are taken as code that runs, except 5,044 that hold jump-table addresses. It passes, and fails when a gate is removed from its lists. It checks reachability, not the CPU tests themselves, which were read in the disassembly.
- **At run time, the run report.** Its "CPU-specific code" line prints what the two libraries concluded (`GAME_D3DX_CPU_MODE` and the three `GAME_CRT_` flags in `runtime/game.h`). The run still ends before either library has asked, so this has shown nothing yet; it is there for when the run gets further.

If the claim is ever wrong, the trap names the instruction.

Two gaps in what plain x87 code does reach were closed in the lifter, both with tests against real x86:

- **`fsincos`:** five routines in D3DX's default table use it.
- **Flags passed into a function.** The C runtime's 0x48abed begins `push edx; fstcw; je` on the zero flag its caller got from the call before (0x491398, which tests the argument for NaN or infinity). The lifter handed flags back from a callee but never into one, so that test always read "not NaN". Two routines of D3DX's plain x87 table call this (0x463a65 and 0x463fa7). Direct callers and jumps between functions now pass such flags; a call through a pointer still cannot, and the lifter warns about each function that would need it.

## The lifter's other warnings

`make gen` ends with 95 warnings. By kind, and what happens if the lifter's reading is wrong:

- **66 indirect jumps that are not table jumps** (61 `jmp [address]` in D3DX, 60 of them through its routine table; 4 `jmp eax`; 1 `jmp [eax+4]`). Each becomes a lookup of the target at run time. A target that is not a lifted function stops the run with its address.
- **27 jump tables whose length was found by scanning** rather than from a bound check (24 in two copy routines of the C runtime, one more in library code at 0x48ce77, 2 in the game). The lifted code reads the real table entry at run time and switches on the address. An address the scan missed falls through to the same lookup, so a short scan stops the run instead of jumping wrong.
- **2 functions with flags live at entry.** 0x48abed is the case above. 0x450045 is not a function: a dword inside a table of 16-bit values in `.data` (at 0x4b7c4c) happens to equal that address, and discovery takes every aligned dword in the data sections that points into `.text` for a code pointer. Nothing calls it, and the function it lies inside lifts those bytes itself.

Not covered by any of this: the code discovery never reached (53,088 bytes by the lifter's own count, 8.6 % of `.text`). If the game calls into it, the lookup stops the run with the target's address. And the instruction tests have no coverage check against this exe yet (see "Not adapted yet"), so an instruction form this exe uses and ReACT's did not is untested.

## What was changed after the copy

- No ReACT address is left in live runtime code (there were 53 uses in 9 files; another 26 sit in six tool scripts, listed below as not adapted). The fast-path file's were removed with it, image bounds became `IMAGE_LO`/`IMAGE_HI`, and the rest are names in `runtime/game.h`. Those not found in this exe yet are 0 there, and each use tests for that and stays off. The two exes are laid out almost alike, so a leftover ReACT address would hit real but different code or data.
- No guest function is taken over by hand-written code: `RT_IS_OVERRIDE` is off, so the game's own frame limiter runs as lifted. ReACT's four fast paths are a stub here; the original is `docs/from-react/hle_fast.c`.
- `seeds.txt` was derived from this exe: six thread entries, the window procedure, three dialog procedures and the exception filter.
- The image range, exe name, guest folder, known hash, two ordinal names and four argument sizes are this exe's.
- `tests/harness/lifted_main.c` declared `rt_override` with the wrong return type and did not compile; fixed.

## Not adapted yet

- `runtime/hle_ddraw.c` is ReACT's DirectDraw 7 layer. It still compiles, and this exe never calls it. The Direct3D 9 layer does not exist yet.
- Environment variables and symbols still carry ReACT's `MBR_` prefix.
- `runtime/hle_launcher.c` still holds ReACT's dialog and control numbers (dialog 106, controls 1039, 1053, 1057). Dialog 101 and its controls 1001 to 1004 and 1039 match this exe's Startup Menu; the rest are unverified.
- `tests/run_tests.py` and `tests/lib/harness.py` look for `mbr.exe` for the coverage check, and `tools/inventory.py` labels ReACT's `_ftol` address.
- The wasm targets have not been built here, so the browser-only code paths (one of them edited, in `hle_input.c`) have never been compiled in this project.
- `recompiler/tools/` (`web_check.sh`, `pad_check.sh`, `pad_training.py`, `compare_trace.py`, `sound_check.py`, `inventory.py`) and the Makefile's `title`, `compare` and `wasm` targets refer to ReACT's addresses, recordings or screenshots. None of them was run here.
- `web/` is ReACT's site as it was.

## Open questions

- **The frame hook.** In ReACT the runtime does its per-frame work (presenting, latching input, advancing sound, the frame log, stopping at a frame) inside the game's frame limiter, taken over by address. With no limiter located here, none of that runs. Finding this exe's limiter, or another place to hook a frame, comes before anything can be shown.
- **The game's own CPUID use.** It reads the CPU's family and model at 0x40bfc7 and something at 0x40c18e; what it does with them is not traced. It has no vector code of its own.
- **The registry.** D3DX looks for `DisablePSGP`, `DisableD3DXPSGP` and `DisableMMX` values through `RegOpenKeyA`, one of the calls not implemented yet. Not finding the key is the normal case. A call with no implementation returns 0, which for `RegOpenKeyA` means success: the implementation has to report the key as missing.
- **The Startup Menu's DxDiag query.** The dialog procedure asks DxDiag for nine strings and crashes if that fails (see `port-work/tools/dxdiag_standin/`). The runtime drives the game's own dialog procedure, so it has to answer those calls itself.
- **Registration.** The game checks `comap.dat` against the user and computer name; the patch's `reg.exe` writes that file without a disc. How the exe reads it is not traced, and how the port provides it is not decided.
- **Direct3D 9 use.** Known only up to the title screen (about 20 calls). A trace through a whole match is still to be taken.
