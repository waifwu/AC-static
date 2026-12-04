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
| `recompiler/tools/` | Run and comparison scripts. `d3d_trace.py`, `frame_compare.py` and `refused_reach.py` are this project's; the rest is as copied from ReACT (see "Not adapted yet"). |
| `web/` | The browser pages and file import, as copied from ReACT and not adapted. |
| `port-work/` | The reference run of the real game under Wine: `run_reference.sh` (its header is the log of what works) and `tools/`, among them `mbacprobe`, which takes frame pictures of the real game. |
| `docs/from-react/` | ReACT's plan and progress notes, kept because code comments cite them, and two of its source files kept as models (`hle_fast.c`, `hle_ddraw.c`). They describe ReACT. |

## Where it stands (2026-12-04)

- **Reference run:** `MBAC_DIR=MBACPC_EN port-work/run_reference.sh` runs the real game at 60 fps under the Game Porting Toolkit's Wine, silent and without the opening movie.
- **Lifter:** `make gen` lifts 2,312 functions covering 93.90 % of the code bytes. 9,988 instructions are refused and become traps that stop the run; `make refused` shows that none of them can be reached on the CPU the runtime reports (see "Refused instructions").
- **Lifter tests:** `make -C tests` passes (11,893 snippets). Its coverage check against the exe's instruction inventory is skipped: the test scripts still look for ReACT's `mbr.exe`.
- **Native build:** `make build` links `out/mbac_native`. Run headless, it goes through the start-up, the warning screen, the logo, the title and its menu, and the demonstration matches and ranking screen the game shows when left alone, and round again: 24,000 frames without a stop. Pictures come from the game's Direct3D 9 calls, drawn with OpenGL (see "Graphics"), and of the 321 frames of the real game compared, 311 are the same in every pixel, 7 differ by one colour level in a few pixels, and the other three are accounted for (see "Against the real game's pictures"). In a window, without sound and controllers, it runs in real time and plays the opening movie. Sound and input are not done. Of the 160 imports, 145 have an implementation and 15 do not; none of the 15 is reached.

```bash
cd recompiler
make venv          # once
make gen           # exe -> C in out/gen/
make build -j8     # -> out/mbac_native
make refused       # are the refused instructions dead code?
make -C tests      # lifter tests
```

Plain `make` is `gen`, `build` and then `run`, and `run` opens the game's window.

A headless run, given the reference install's game folder and Windows drive, that stops at frame 3000 and writes frames 600 and 2900 as PNG files:

```bash
MBR_HEADLESS=1 MBR_EPOCH=1165190400 MBR_GAME_DIR=../port-work/prefix/drive_c/Games/MBACPC_EN \
  MBR_DRIVE_C=../port-work/prefix/drive_c MBR_OVERLAY=out/run/overlay MBR_LOG=out/run/hle.log \
  MBR_OUT=out/run/frames MBR_DUMP_AT=600,2900 MBR_EXIT_AT=3000 out/mbac_native
```

`MBR_EPOCH` pins the date. The game seeds its random numbers from it, and with it two runs are the same frame for frame (checked over 9,000 frames by hashing the game's data each frame). Without `MBR_HEADLESS` a window opens, sound is on, the game is offered controllers, and the run is paced in real time. Such a run stops before its first frame at a sound call, and without sound at a controller call (both under "Not adapted yet"). With `MBR_SOUND=0 MBR_PADS=0` it runs (tried with `MBR_HOST_FULLSCREEN=0` as well, which keeps the window a window): 4,200 frames, through the opening movie to the title. `MBR_CANVAS_AT=frames` writes what the window is handed on those frames, at the window's own size (`canvas_NNNNNN.png` in the `MBR_OUT` folder): for the four game frames tried it is the back buffer with every pixel doubled, and for the two during the movie it is the movie's picture.

The port only reads the game folder. What the game writes goes to `recompiler/out/run/overlay/`: so far `app.cfg`, `cfg.cfg` and `_Ranking.dat`. The game folder's own copies kept their earlier modification times through all of these runs. A later run reads the overlay's copies, so a test that wants a known state deletes the overlay folder first.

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
8. `IDirect3D9::CreateDevice`, and from there the main loop.

A run with the menu cancelled (`MBR_LAUNCHER=2`) leaves through the C runtime's exit routines to `ExitProcess` without a trap.

What the runtime gained for this:

- **A call with no implementation stops the run** with its name and return address. It used to return 0 and go on, which is success for some calls and failure for others. `MBR_UNIMPL_CONTINUE=1` brings the old behaviour back for exploring.
- **The C runtime's needs:** thread-local storage, critical sections that really lock (a second thread waits; leaving a lock one does not own stops the run), thread and process ids, `InterlockedExchange`, the system time.
- **DxDiag** (`runtime/hle_dxdiag.c`): the provider and container objects, answering the nine strings the Startup Menu asks for with fixed text. A name it was not written for stops the run.
- **`IDirect3D9`** (`runtime/hle_d3d9.c`): one adapter, four display modes (640×480 to 1280×960 at 60 Hz) in two formats, formats 21 to 26 as textures and render targets, and a capabilities block that is zero except for the device type and shader versions 0.0. The answers were chosen to be plausible. With them the game makes the same calls on this object, in the same order, as in a Wine trace of the real game (which lists 14 modes where this lists 4). The capabilities block is still not what the graphics layer really offers: nothing but the Startup Menu's text reads it.
- **The registry:** `RegOpenKeyA` reports the key as missing. D3DX has not asked yet.
- **The Startup Menu driver** (`runtime/hle_launcher.c`) knows this exe's controls. `MBR_LAUNCHER` and `MBR_LAUNCHER_DETAIL` click controls by number in dialogs 101 and 106, and `MBR_GAME_SPEED` types a frame rate into the detail dialog's field 1058. The game's own OK handler clamps it to 30 to 180 and stores it, which a run shows (10 becomes 30.00, 500 becomes 180.00, 59.94 stays). The limiter's frame time is worked out from it once, by 0x44c860; whether a rate typed in applies to the same run has not been seen, because the run stops first.

The 15 imports without an implementation, none reached so far: `CreateDirectoryA`, `RemoveDirectoryA`, `MoveFileA`, `WritePrivateProfileStringA`, `WinExec`, `PostThreadMessageA`, `GetLocaleInfoA`, `IsBadReadPtr`, `IsBadWritePtr`, `IsBadCodePtr`, `VirtualQuery`, `VirtualProtect`, `RaiseException`, `RtlUnwind`, `UnhandledExceptionFilter`. The run log names them at its top.

Not verified:

- The game creates one thread (its loader, 0x41e740), which runs and ends. Two threads wanting the same lock at once has still not been seen.
- Nothing here was compared with a call trace of the real game's start-up.
- Answers copied from ReACT and not looked at again for this exe (code page 1252, the `App Paths` registry key and others) may be wrong where this exe asks differently.
- The functions discovery added have no instruction-coverage check, like the rest.

## Graphics

The game's use of Direct3D 9 is small, and close to what ReACT's Direct3D 7 use was, so the device (`runtime/hle_d3d9_device.c`) is a thin layer over the OpenGL backend that came with the copy (`runtime/gfx_gl.c`, unchanged):

- one vertex format (0x2c4: screen position, two colours, two texture coordinates), which is the backend's own vertex;
- indexed triangle lists and line lists, passed by pointer (`DrawIndexedPrimitiveUP`);
- 32-bit textures filled through `LockRect`, uploaded when they changed. The pixels of every texture stay in the game's memory, as Direct3D's managed pool keeps them: the large-block area, which runs from 0x03000000 to 0x16000000 (304 MiB), had reached 0x11d00000 after 12,000 frames and 0x126d0000 after 24,000, with 117 blocks live at both points (1,476 textures created by then and 1,363 freed). So it does not grow without end left alone, but 57 MiB is all the room left, and what a played match or the other modes need is not known. A run that needs more stops by name in `CreateTexture`;
- 16 render states, 7 texture stage states and 4 sampler states, whose numbers and values are the same in Direct3D 9 as in Direct3D 7;
- a 640×480 back buffer, 32-bit in a window and 16-bit (R5G6B5, dithered) in the 16-bit full-screen mode.

Anything else stops the run by name: a method without an implementation, a state number never seen, a format or usage not handled, a draw with depth test or culling on. Nothing is answered with an error code, because the game's texture wrapper (0x40dd73) takes any failure except "out of memory" as "no texture" and draws on without it.

How it was checked:

- **Against a Wine trace of the real game** (`tools/d3d_trace.py`, with a run's `MBR_D3D_TRACE=file`). The trace is `port-work/logs/reference_20261127_145338.log`, 912 frames up to the title screen under Wine 11. The two runs are not in step frame for frame, so the tool compares what does not depend on timing: the 45 device calls before the first frame are the same in the same order; the 183 textures are created in the same order with the same sizes and formats; every distinct frame Wine drew (as a sequence of state changes and draws) is drawn by the port; and no state or draw call in the Wine trace is missing from the port's. Both runs also lock textures 4,378 times up to that point, and both free three of the 183 textures.
- **Against the real game's pictures**: the next section.
- **By eye**, on frame dumps of the warning screen, the logo, the title, three demonstration matches (one in the 16-bit full-screen mode) and the ranking screen. Line lists appear only in some matches (none with the date pinned as above; `MBR_EPOCH=1165190500` with `MBR_MOVIE=end` has 695 such draws from about frame 4,100 on): they are the sparks of a fire effect, up to 506 short untextured lines in one draw, added to the picture, and they look right in a dump, and the real game's frames with them are among those compared.

The Wine trace ends at the title screen, before any line list; what comes after it was compared by picture. The game draws some quads with no texture bound (one a frame at the title). The backend reads white for the missing texture, so they come out in the vertex colour. That is what Microsoft's documentation says for Direct3D 9, and the title's frames are the same as the real game's under Wine.

**The x87 precision.** `CreateDevice` without `D3DCREATE_FPU_PRESERVE` puts the calling thread's x87 into 24-bit precision, and the game does not ask for that flag: the probe reads the control word 0x007f on every frame of the real game. The port's `CreateDevice` does the same (0x027f to 0x007f), and from then on the lifted code rounds each result to a float. This is not a detail: before it was done, the same demonstration match showed damage figures off by one or two (1,091 where the real game has 1,093) and life bars a pixel off, in 83 of the 321 frames compared. `MBR_D3D_FPU_PRESERVE=1` leaves the x87 alone, to see what the precision changes: in another match the game's data differ from then on while the run's counts of calls and draws stay the same, so those counts say nothing about it.

Not implemented, and what reaches it:

- **Drawing into a texture** (`CreateTexture` with usage 1, `SetRenderTarget` to a texture). The main loop has two such paths. One starts when F12 is pressed (0x441367), for a full-screen effect that was not looked at further; pressing F12 stops the run by name. The other needs a texture at 0x93320c, and no code was found that sets it.
- **`Reset`**, which the game calls when the device is lost, and the device's own `Release` at exit, which has not run.
- **The opening movie's picture.** The movie's time passes (35 s: frames 900 to 3,000 of a headless run) and the game goes on. The game does not call `Present` meanwhile, and a headless run shows nothing for it. The movie code that came with the copy shows its own picture in a paced run: in a window it played for its 35 s (1,048 pictures), and two of them were looked at. It has been compared with nothing, since the Wine here cannot play it.

`Present` shows the back buffer without waiting for the display (`runtime/host_sdl.c` sets the swap interval to 0); the wait for a frame is the frame hook's.

## Against the real game's pictures

`port-work/tools/mbacprobe` is a small DLL that runs inside the real game under Wine (the ReACT port's probe, cut down). It hooks the three calls to the frame limiter, which is where the port hooks a frame, counts frames as the port does, and writes the back buffer of chosen frames as BMP files. It can also hold keys down on chosen frames and give the game a fixed date that advances by the frame, which is what a headless port run with `MBR_EPOCH` sees. `MBAC_PROBE=1 run_reference.sh` copies it beside the game as `dinput8.dll` for one run, takes it away afterwards and puts back the three files the game rewrites.

```bash
cd port-work
tools/mbacprobe/build.sh
MBACPROBE_EPOCH=1165190500 MBACPROBE_KEYS=903:0x31:6 MBACPROBE_EXIT_AT=6200 \
  MBACPROBE_DUMP_EVERY=1 MBACPROBE_DUMP_FROM=895 MBACPROBE_DUMP_TO=1010 \
  MBACPROBE_DUMP_AT=$(seq -s, 1025 25 6200) tools/probe_run.sh runs/ref2 200
cd ../recompiler      # then a headless port run as above, with:
#   MBR_EPOCH=1165190500 MBR_MOVIE=end MBR_OUT=out/run/cmp MBR_DUMP_EVERY=1 MBR_EXIT_AT=6200
.venv/bin/python tools/frame_compare.py ../port-work/runs/ref2 out/run/cmp --window 30
```

A probe run puts the game's window on screen for its length (two minutes for this one). The key is there because this Wine cannot play the opening movie: the game then stays in its movie state, drawing nothing, until a key is pressed. The probe presses N at frame 903, and the port's run ends its movie at once. The real game draws nothing on frames 901 to 903; the port leaves three frames undrawn too, and its frames 900 and 904 are the real game's.

What was compared: 321 frames of the real game, every frame from 895 to 1,010 and one in 25 from there to 6,200 (an earlier run gave one in 20 up to frame 900, all the same as the port's). They cover the end of the logo, the title, the loading screen, and a demonstration match with its line-drawn sparks; the earlier run covers the warning screen and the logo with their fades. Compared with the port's frames:

- **311 are the same in every pixel, and 7 more differ by one level** in at most 156 pixels (blending rounds differently in a few places).
- **The two runs are in step frame for frame up to frame 905.** From frame 906 the real game is one frame behind, and from 918 two. Why was not traced: the title's opening may advance by the clock and not by the frame, or leaving the movie by a key may differ from the port's ended movie. From the demonstration match on it is 14 behind, which is the loading screen below. `frame_compare.py` looks for the port's frame within a window and reports the offset.
- **With the same date, the same match is played**, blow for blow, for the 3,000 frames compared: the game's own arithmetic and random numbers come out the same in the lifted code, not only the drawing.
- **Three frames have no equal**, and none is a drawing fault. Frame 917 is a fade level between two of the port's frames (the untraced step above). Frame 3,150 is the real game's "Now Loading" screen. Frame 5,300 has one pixel off by three levels.
- **The loading screen.** The real game shows it for 15 frames before the match. A headless port run never shows it: the load is over within one frame, presumably because that run's clock stands still while the game loads (not traced). A port run in real time shows it for as long as its own load takes (6 frames here), and those six frames are the same as the real game's first six.

Because of those three frames the command above ends in `RESULT: DIFFERENCES`; what to look for is that the list stays these three.

What this does not cover: the second demonstration match and the ranking screen; everything that needs input (the menus, character select, a played match); the 16-bit and full-screen modes; the movie. And the reference is the real game under Wine, whose Direct3D ends in OpenGL on the same graphics chip as the port's, so "the same pixels" says the two agree, not what a Windows machine's Direct3D would draw.

## The frame hook

The game's main loop (0x44cfc9 on) draws a frame, calls its frame limiter (0x44bc40) and then `Present`. The limiter measures the time since its last call, sleeps 1 ms, and spins on the clock until one frame time has passed. It also keeps the game's frame count, its "load" figure and the title-bar text.

The limiter is not replaced. The runtime uses two points of it (`runtime/hle_frame.c`):

- **Its entry** is where a frame is counted, logged, dumped and the input script run, with the finished frame in the back buffer and not yet shown.
- **Its `Sleep(1)`** is where the host waits for the frame: to the limiter's own deadline in a real-time run, by advancing the virtual clock in a headless one. The spin that follows then finds the time up.

Checks:

- **The hook changes nothing the game computes.** `MBR_HOST_WAIT=0` leaves the wait to the game's own sleep and spin. With the movie ended at once (`MBR_MOVIE=end`), 5,000 frames give the same frame dumps either way, and the hashes of the game's data differ only in the three pieces that hold its timers. The movie was left out because the two ways part there: with it playing, the movie lasts a different number of frames (of 4,200 frames, 2,098 are presented with the host's wait and 1,015 without), and the dumps differ from then on. The cause was not traced; it belongs with the movie work.
- **Real time.** Paced without a window and without sound, 1,200 frames ran at 59.7 per second, and the game's title bar read "60 fps". The wait first followed a schedule of its own, which left the limiter spinning for the difference every frame (about 38,000 clock reads a frame); aiming at the limiter's deadline brought that down to a few.

Not checked: the browser's variant of the wait and of showing the frame, which has not been compiled here; and the case of the game's "Increase CPU priority level" option, where the limiter does not sleep and the host waits at its entry instead.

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

- Sound. In a run with sound on (any run with a window), the game stops at `IDirectSoundBuffer8::GetFormat`, which has no implementation. `MBR_SOUND=0` turns sound off.
- Input from the keyboard or a controller has not been tried. With a window the game is offered two controllers and stops at `IDirectInputDevice8A::EnumObjects`, which has no implementation; `MBR_PADS=0` offers none.
- Environment variables and symbols still carry ReACT's `MBR_` prefix.
- `runtime/hle_file_web.c`, the browser's file layer, and where the browser build gets a user and computer name.
- `tests/run_tests.py` and `tests/lib/harness.py` look for `mbr.exe` for the coverage check, and `tools/inventory.py` labels ReACT's `_ftol` address.
- The wasm targets have not been built here, so the browser-only code paths (one of them edited, in `hle_input.c`) have never been compiled in this project.
- `recompiler/tools/` (`web_check.sh`, `pad_check.sh`, `pad_training.py`, `compare_trace.py`, `sound_check.py`, `inventory.py`) and the Makefile's `title`, `compare` and `wasm` targets refer to ReACT's addresses, recordings or screenshots. None of them was run here.
- `web/` is ReACT's site as it was.

## Open questions

- **The loading screen in unattended runs.** A headless run never shows it (see "Against the real game's pictures"), so its picture is only checked by a real-time run. Whether the browser build should keep it up for a minimum time is not decided.
- **F12's effect.** What the game draws into a texture after F12 (see "Graphics"), and whether the port needs it.
- **Registration in the browser.** Which user and computer name the browser build reports, and what it does for someone whose `comap.dat` was written on another machine, are not decided.
- **Dialog 106's hidden number.** The detail dialog's code sets and reads an integer in control 1057, which the dialog does not have, and stores it at 0x93764c. What it does is not traced.
- **Direct3D 9 use in a real match.** The reference trace ends at the title screen and the picture comparison at the first demonstration match. The demonstration matches run here without reaching anything unimplemented, but a played match, the other modes and the options screens have not been run, on either side.
