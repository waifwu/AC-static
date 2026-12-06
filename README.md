# MELTY BLOOD Act Cadenza: browser port

A port of MELTY BLOOD Act Cadenza (PC) to the browser by static recompilation: the game's exe is translated from x86 to C once, offline, and that C is compiled together with a small reimplementation of the Windows calls the game uses, for macOS and for WebAssembly.

This is its own project. It began on 2026-12-04 as a copy of the MELTY BLOOD ReACT port's code (that repository at commit `e62cf5f`, plus the uncommitted changes then in its working tree) and does not depend on it: nothing here reads from it, and nothing there is changed for this.

This repository holds the static recompiler, C runtime, reference tooling, and minimal bring-your-own-game `web/` frontend (no game files). The companion web deployment — with Settings, Controls, Guide, Music player, mobile touch controls, and 2-player QR phone controllers — lives at [waifwu/ActCadenza](https://github.com/waifwu/ActCadenza) and runs live at [cadenza.arcueid.date](https://cadenza.arcueid.date).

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
| `recompiler/tests/` | Instruction-level tests of the lifter against real x86 under Wine. `tests/audio/` asks Wine's DirectSound three questions the sound layer had to answer; `tests/input/` holds the key scripts of the input checks. |
| `recompiler/tools/` | Run and comparison scripts. `d3d_trace.py`, `frame_compare.py`, `refused_reach.py`, `sound_compare.py`, `sound_check.py`, `input_check.sh`, `movie_audio.py`, `web_check.sh`, `pictures_equal.py`, `files_equal.py`, `soak.sh`, `soak_gen.py`, `probe_keys.py` and `keys_moved.py` are this project's, and `webrun.mjs` (the browser test harness) is adapted to it; the rest is as copied from ReACT (see "Not adapted yet"). |
| `web/` | The browser side: the import page, the game page, the file-access library and their tests (see "The browser build" and `web/README.md`). |
| `port-work/` | The reference run of the real game under Wine: `run_reference.sh` (its header is the log of what works) and `tools/`, among them `mbacprobe`, which takes frame pictures of the real game, presses keys in it and records what it does with DirectSound. |
| `docs/from-react/` | ReACT's plan and progress notes, kept because code comments cite them, and some of its source files kept as models (`hle_fast.c`, `hle_ddraw.c`, its MP3 test and its sound check). `docs/from-react/web/` holds the parts of ReACT's site that are tied to that game: its settings and controls pages, their libraries and tests, its web notes. They describe ReACT. |

## Where it stands (2026-12-05)

- **Reference run:** `MBAC_DIR=MBACPC_EN port-work/run_reference.sh` runs the real game at 60 fps under the Game Porting Toolkit's Wine, silent and without the opening movie.
- **Lifter:** `make gen` lifts 2,312 functions covering 93.90 % of the code bytes. 9,988 instructions are refused and become traps that stop the run; `make refused` shows that none of them can be reached on the CPU the runtime reports (see "Refused instructions").
- **Lifter tests:** `make -C tests` passes (11,893 snippets). Its coverage check against the exe's instruction inventory is skipped: the test scripts still look for ReACT's `mbr.exe`.
- **Native build:** `make build` links `out/mbac_native`. Run headless, it goes through the start-up, the warning screen, the logo, the title and its menu, and the demonstration matches and ranking screen the game shows when left alone, and round again: 24,000 frames without a stop. Pictures come from the game's Direct3D 9 calls, drawn with OpenGL (see "Graphics"), and of the 321 frames of the real game compared, 311 are the same in every pixel, 7 differ by one colour level in a few pixels, and the other three are accounted for (see "Against the real game's pictures"). Of the 160 imports, 150 have an implementation and 10 do not; none of the 10 is reached.
- **Sound, keys, controllers and the opening movie work** (see "Sound, input and the opening movie"). With sound on, the 24,000 frames run without a stop. Everything the game does with DirectSound in a demonstration match and on the way from the title into an arcade match is the same as the real game's, call for call and byte for byte. Keys and virtual controllers steer the menus and a two-player match, and give the same frames as each other. The movie's sound and pictures are those ffmpeg decodes from the file. The whole of it together runs in real time with the window hidden. In unattended native runs no sound was sent to the Mac's speakers and no physical controller was attached.
- **The browser build runs and matches the native build** (see "The browser build"). `make wasm` compiles the same C with Emscripten; the import page stores the game's files in the browser and the game page runs it. In headless Chrome the same unattended runs give the same game data every frame, the same sound and the same pictures as the native build: the demonstration matches, a two-player match by keys and by controllers, the menus into an arcade match, the opening movie, and a first start with no settings files. The first two were also run in headless Firefox, with the same result. After the browser pacing fixes ("The frame hook" and "What was changed after the copy"), real-time Practice runs hold 60.0 frames a second with the main thread 91–92 % idle and no audio underruns.
- **Whole matches, every mode and every menu run** (see "Played through"). Scripted and headless: a two-player match to its end, the same match saved as a replay and played back, VS CPU, Tag Battle, Team Battle, 60,000 frames of Arcade through five opponents, a defeat and a Continue, Survival, Practice, Options, the pause menu, the F12 "Filter" mode and EXIT GAME. On top of that, 88 runs with keys pressed at random, 4.5 million frames in all (21 hours of play at 60 a second). Before this a match could not get past its first round: the game saves each round for a replay, and four file calls on that path had no implementation. Those, drawing into a texture (F12), a pause key the browser lets through, the Replay folder in the browser's storage and room for a four-character match were added. The scripted runs give the same data, sound, pictures and written files in the browser as natively. Against the real game: 1,250 frames of a two-player match with keys, and a practice match with F12, have the real game's sound calls throughout and its pictures (61 of 64 the same in every pixel, the other three different in at most 38 pixels), and on the step back on character select the real game replaces its five picture pointers as the port does (what that costs it in memory was not measured). Matches to their end, replays and the other modes have not been compared with it.

Prerequisites: Python 3 (`make venv`), `clang` + SDL2 (`sdl2-config`) for the native macOS build, Emscripten (`emcc`) for WebAssembly, and Node.js for `web/` and browser tests. Pass `GAME_DIR=/path/to/MBACPC_EN` if your game folder is not at `port-work/prefix/drive_c/Games/MBACPC_EN`.

```bash
cd recompiler
make venv          # once
make gen           # exe -> C in out/gen/
make build -j8     # -> out/mbac_native
make refused       # are the refused instructions dead code?
make -C tests      # lifter tests
make wasm -j8      # -> out/web/mbr-jspi.mjs and .wasm, the browser build (needs Emscripten)
```

Plain `make` is `gen`, `build` and then `run`, and `run` opens the game's window.

A headless run, given the reference install's game folder and Windows drive, that stops at frame 3000 and writes frames 600 and 2900 as PNG files:

```bash
MBR_HEADLESS=1 MBR_EPOCH=1165190400 MBR_GAME_DIR=../port-work/prefix/drive_c/Games/MBACPC_EN \
  MBR_DRIVE_C=../port-work/prefix/drive_c MBR_OVERLAY=out/run/overlay MBR_LOG=out/run/hle.log \
  MBR_OUT=out/run/frames MBR_DUMP_AT=600,2900 MBR_EXIT_AT=3000 out/mbac_native
```

`MBR_EPOCH` pins the date. The game seeds its random numbers from it, and with it two runs are the same frame for frame (checked over 9,000 frames by hashing the game's data each frame). Without `MBR_HEADLESS` a window opens, sound plays, the game is offered two controllers, and the run is paced in real time. That exact run has not been made since sound and input work. What has: the same run with the window hidden and the sound mixed but not sent to a device (`MBR_HEADLESS=1 MBR_PACE=1 MBR_SOUND=1 MBR_SOUND_OUT=0 MBR_PADS=2 MBR_MOVIE=play`), through the movie and the menus into a two-player match; and, before sound and input worked, a run in a window with `MBR_SOUND=0 MBR_PADS=0` (tried with `MBR_HOST_FULLSCREEN=0` as well, which keeps the window a window): 4,200 frames, through the opening movie to the title. `MBR_CANVAS_AT=frames` writes what the window is handed on those frames, at the window's own size (`canvas_NNNNNN.png` in the `MBR_OUT` folder): for the four game frames tried it is the back buffer with every pixel doubled, and for the two during the movie it is the movie's picture.

The port only reads the game folder. What the game writes goes to `recompiler/out/run/overlay/`: `app.cfg`, `cfg.cfg`, `_Ranking.dat`, and under `replay/` the rounds of the last match (`ReplayTmp/00.rpd`, ...) and saved replays (`Versus00/` with its `_Header.ini`). Folders the game makes, removes or renames are the overlay's too; the game folder's own are refused. The game folder's own copies kept their earlier modification times through all of these runs. A later run reads the overlay's copies, so a test that wants a known state deletes the overlay folder first.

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
5. DirectSound 8, and a DirectShow graph that is created and released again (the movie gets its own later).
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

The 10 imports without an implementation, none reached so far: `WinExec`, `GetLocaleInfoA`, `IsBadReadPtr`, `IsBadWritePtr`, `IsBadCodePtr`, `VirtualQuery`, `VirtualProtect`, `RaiseException`, `RtlUnwind`, `UnhandledExceptionFilter`. (`CreateDirectoryA`, `RemoveDirectoryA`, `MoveFileA` and `WritePrivateProfileStringA` were added later for replays; see "Played through".) The run log names unimplemented imports at its top.

Not verified:

- The game's threads seen so far are its loaders (0x41e740 and 0x41e510), which run and end, and the music stream's (0x421530), which waits for the sound layer's events and refills the stream. Its volume-fade thread (0x420710) has not been created in any run. Two threads wanting the same lock at once has still not been seen.
- Nothing here was compared with a call trace of the real game's start-up.
- Answers copied from ReACT and not looked at again for this exe (code page 1252, the `App Paths` registry key and others) may be wrong where this exe asks differently.
- The functions discovery added have no instruction-coverage check, like the rest.

## Graphics

The game's use of Direct3D 9 is small, and close to what ReACT's Direct3D 7 use was, so the device (`runtime/hle_d3d9_device.c`) is a thin layer over the OpenGL backend that came with the copy (`runtime/gfx_gl.c`, unchanged but for a texture handle onto a target's picture, which the F12 mode needs):

- one vertex format (0x2c4: screen position, two colours, two texture coordinates), which is the backend's own vertex;
- indexed triangle lists and line lists, passed by pointer (`DrawIndexedPrimitiveUP`);
- 32-bit textures filled through `LockRect`, uploaded when they changed. The pixels of every texture stay in the game's memory, as Direct3D's managed pool keeps them, and they are nearly all the memory the game uses: 115 to 152 MiB in a match of two characters, up to 288 MiB seen with four (see "Memory in a long session"). A run that needs more than there is stops by name;
- 16 render states, 7 texture stage states and 4 sampler states, whose numbers and values are the same in Direct3D 9 as in Direct3D 7. One value is new: the anisotropic filter (3), which the game sets for its F12 mode and which is drawn as the linear filter (with the one sample Direct3D takes by default the two should be the same, and the real game's F12 pictures under Wine are the port's: see "Against the real game");
- textures to draw into (`CreateTexture` with usage 1, `SetRenderTarget`), for the F12 mode below;
- a 640×480 back buffer, 32-bit in a window and 16-bit (R5G6B5, dithered) in the 16-bit full-screen mode.

Anything else stops the run by name: a method without an implementation, a state number never seen, a format or usage not handled, a draw with depth test or culling on. Nothing is answered with an error code, because the game's texture wrapper (0x40dd73) takes any failure except "out of memory" as "no texture" and draws on without it.

How it was checked:

- **Against a Wine trace of the real game** (`tools/d3d_trace.py`, with a run's `MBR_D3D_TRACE=file`). The trace is `port-work/logs/reference_20261127_145338.log`, 912 frames up to the title screen under Wine 11. The two runs are not in step frame for frame, so the tool compares what does not depend on timing: the 45 device calls before the first frame are the same in the same order; the 183 textures are created in the same order with the same sizes and formats; every distinct frame Wine drew (as a sequence of state changes and draws) is drawn by the port; and no state or draw call in the Wine trace is missing from the port's. Both runs also lock textures 4,378 times up to that point, and both free three of the 183 textures.
- **Against the real game's pictures**: the next section.
- **By eye**, on frame dumps of the warning screen, the logo, the title, three demonstration matches (one in the 16-bit full-screen mode) and the ranking screen. Line lists appear only in some matches (none with the date pinned as above; `MBR_EPOCH=1165190500` with `MBR_MOVIE=end` has 695 such draws from about frame 4,100 on): they are the sparks of a fire effect, up to 506 short untextured lines in one draw, added to the picture, and they look right in a dump, and the real game's frames with them are among those compared.

The Wine trace ends at the title screen, before any line list; what comes after it was compared by picture. The game draws some quads with no texture bound (one a frame at the title). The backend reads white for the missing texture, so they come out in the vertex colour. That is what Microsoft's documentation says for Direct3D 9, and the title's frames are the same as the real game's under Wine.

**The x87 precision.** `CreateDevice` without `D3DCREATE_FPU_PRESERVE` puts the calling thread's x87 into 24-bit precision, and the game does not ask for that flag: the probe reads the control word 0x007f on every frame of the real game. The port's `CreateDevice` does the same (0x027f to 0x007f), and from then on the lifted code rounds each result to a float. This is not a detail: before it was done, the same demonstration match showed damage figures off by one or two (1,091 where the real game has 1,093) and life bars a pixel off, in 83 of the 321 frames compared. `MBR_D3D_FPU_PRESERVE=1` leaves the x87 alone, to see what the precision changes: in another match the game's data differ from then on while the run's counts of calls and draws stay the same, so those counts say nothing about it.

Not implemented, and what reaches it:

- **Locking a texture that is drawn into**, and drawing with such a texture while it is the target: both stop by name, and the game does neither. Of the main loop's two paths that draw into a texture, the F12 one is implemented (below); the other needs a texture at 0x93320c, and no code was found that sets it.
- **`Reset`**, which the game calls when the device is lost, and the device's own `Release` at exit, which has not run.
- **The opening movie in Direct3D.** The game does not call `Present` while its movie plays (35 s: frames 900 to 3,000 of a headless run), so the movie is not this layer's business: the movie layer puts its own picture in the window (see "Sound, input and the opening movie").

**F12, the "Filter" mode** (0x441350). F12 makes two 640×480 textures to draw into (if either cannot be made the game frees both and carries on) and adds " Filter" to the title bar. From then on each frame is drawn into the first texture, and that texture is drawn onto the back buffer as one 640×480 quad with the smoothing filter, which softens the picture by half a pixel. F12 again frees the textures. In a practice match the mode changes about 209,000 of the 307,200 pixels, by 3.4 colour levels on average and 169 at most, and with it off again the pictures are those of a run that never pressed F12. Natively and in both browsers the 198 pictures of `tests/input/filter_f12.txt` are the same in every pixel. The real game's pictures in this mode (under Wine) are the port's in every pixel, 7 of 7 compared (see "Against the real game" in "Played through").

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

What this does not cover: the second demonstration match and the ranking screen; the 16-bit and full-screen modes; a played match beyond its first seconds (1,250 frames of a two-player match and a practice match were compared later: see "Against the real game" in "Played through"). The menus, character select and the start of an arcade match were compared later, with keys (see "Input"), and the movie with ffmpeg (see "The opening movie"). And the reference is the real game under Wine, whose Direct3D ends in OpenGL on the same graphics chip as the port's, so "the same pixels" says the two agree, not what a Windows machine's Direct3D would draw.

## Sound, input and the opening movie

### Sound

The game uses little of DirectSound 8, and `mbacprobe` recorded all of it on the real game: one device at the normal cooperative level; a primary buffer that it only asks to set and report a format; one buffer per sound effect and voice (16-bit mono at 44,100, 22,050 or 11,025 Hz), filled once with `Lock` and `Unlock` and played with `SetCurrentPosition(0)`, `SetVolume`, `SetPan(0)` and `Play`; and one looping stereo buffer for music (48,000 or 22,050 Hz), refilled by a thread that waits for three position notifications. The sound files are Ogg Vorbis, and the decoder is part of the exe, so it runs as lifted code.

`runtime/hle_dsound.c` is ReACT's layer with what this game needed added: `GetFormat`, `SetPan` (0 only: the game never passes anything else, and another value stops the run by name), and `PostThreadMessageA` in `hle_user32.c` for the music stream's shutdown. One thing had to change: a `Stop` now signals a buffer's stop notification only if the buffer was playing. The game stops its music buffer twice before it first plays it, and its refill thread ends on that notification, so the stream was never refilled after its first three seconds.

How it was checked:

- **Against the real game, call for call** (`tools/sound_compare.py`). With `MBACPROBE_SOUND=1` the probe answers the real game's `DirectSoundCreate8` with a recorder: it plays nothing, keeps what the game writes and logs every call. The port logs the same (`MBR_SOUND_LOG=1`). Over a demonstration match (9,000 frames of the real game) the two logs agree in all 364 buffers, all 371 writes by the checksum of their bytes (so the lifted Vorbis decoder and the stream's refills produce the real game's samples), 539 plays, 120 stops, 113 rewinds, 419 ends, 267 releases and 30 notifications, and the 1,490 timed events stay exactly 1,125 frames apart, which is how much longer the real game takes to load the match's voices. The pictures of that run are the same as the real game's too, 26 of 26 compared.
- **The mixer** (`tools/sound_check.py`). The game asks for an effect by setting a byte in a table during a frame; every such request for a loaded effect is played in the same frame, from the frame's first sample (554 requests in that match). The script then makes the whole output again from the log and the written bytes with its own copy of the arithmetic, and it is the port's capture sample for sample, for all five formats the runs used. That checks the mixer against its log. It does not check it against DirectSound.
- **DirectSound's own answers** (`tests/audio/check_dsound.sh`). A small program asks Wine 11's DirectSound, silently: at the normal cooperative level `SetFormat` on the primary buffer is refused and `GetFormat` reports 22,050 Hz stereo 8-bit, and a `Stop` signals the stop notification only when the buffer was playing. The port answers the same. The game ignores both format results.
- **Twice the same.** Two headless runs with the same date give the same sound log, the same capture and the same frames (7,880 frames, two builds).
- **In real time.** With the window hidden and the sound mixed but not played (the command under "Where it stands"), 5,860 frames: the music stream was refilled in time throughout (never less than 1.95 s of unplayed music left), effects started at most 5.7 ms into their frame, and the capture is again the re-made mix sample for sample.

```bash
cd port-work          # the real game with the recorder: its window is on screen for three minutes, silent
MBACPROBE_SOUND=1 MBACPROBE_EPOCH=1165190500 MBACPROBE_KEYS=903:0x31:6 MBACPROBE_EXIT_AT=9000 \
  MBACPROBE_DUMP_EVERY=300 tools/probe_run.sh runs/snd1 260
cd ../recompiler      # then a headless port run as under "Where it stands", with:
#   MBR_EPOCH=1165190500 MBR_MOVIE=end MBR_SOUND=1 MBR_SOUND_LOG=1 MBR_OUT=out/run/snd MBR_EXIT_AT=7880
#   MBR_SOUND_CAPTURE=out/run/snd/capture.wav MBR_SOUND_WRITES=out/run/snd/writes.raw
python3 tools/sound_compare.py ../port-work/runs/snd1 out/run/snd
.venv/bin/python tools/sound_check.py out/run/snd      # --paced for a run with MBR_PACE=1
tests/audio/check_dsound.sh
```

Not verified, in order of weight:

- **Native speaker output.** No native run has opened the Mac's sound device, so the SDL audio-output path (`MBR_SOUND_OUT`, on by default in a native window) is untested here. (The WebAssembly AudioWorklet path runs live on the companion site.)
- **Loudness.** The game plays up to eleven effects at once at full volume, and the port adds them and clips: in the demonstration match the sum peaks at 3.4 times full scale and 1.9 % of the output frames clip. What Windows' DirectSound does with such a sum (clip, or leave headroom) was not found out, so the port may be louder and more distorted in a busy fight than the game was.
- The recorder decides when a buffer ends and when a notification fires by the port's own rule, so those two agreeing shows the two games ask for the same things at the same pace, not that DirectSound's timing is matched. The oracle is Wine's DirectSound, not Windows'. The recorder itself accepts `SetFormat` and reports that format back, unlike DirectSound.
- A sound run that needs keys beyond the menus (a played match) has no real-game recording to compare with.

### Input

The keys are fixed in the exe: player 1 the arrow keys and N M , . J K, player 2 G T F H and Z X C V A S. N confirms in the menus. For controllers the game enumerates joysticks once at start-up, sets each axis's range by object id and reads `DIJOYSTATE2` every frame; a direction comes from the X and Y axes cut in thirds. The port offers two virtual joysticks (`MBR_PADS`) with X and Y axes and no hat, and the host maps a physical controller's d-pad and buttons onto them. What was missing was `IDirectInputDevice8A::EnumObjects` and setting a range by object id.

How it was checked:

- **Keys against the real game.** The same keys in both (the probe can press keys): from the title through the menu, character and colour select and the story text into an arcade match. The port's script is `tests/input/menu_arcade.txt` (`MBR_INPUT`); the real game got each key two frames later, which is how far behind the port it runs from frame 918 on (`MBACPROBE_KEYS=903:0x31:6,1302:0x31:6,1502:0x31:6,1702:0x31:6,1902:0xD0:6,2002:0x31:6,2202:0x31:6,2402:0x31:6`, with the recorder on, 3,300 frames). The DirectSound calls are the same throughout (`sound_compare.py` passes, the two sides one or two frames apart). Of 51 pictures compared, 40 are the same (5 of them within two colour levels) and 11 are not: three on character select, where only the small animated preview figure is at another step of its animation, and eight during the versus and loading screens, where the real game stalled for up to 0.4 s and the two sides were at different points of the sequence. Neither was traced further. From the start of the match on, every compared frame is the same again.
- **Controllers against keys** (`tools/input_check.sh`, three minutes, headless and silent). A two-player match (VERSUS, VS PLAYER; `tests/input/versus_keys.txt`) driven once by keys and once by two scripted controllers, the menus included, each player with all four directions, two diagonals and all six buttons: the same pictures (243 of 243, every fifth frame of the match) and the same sound log. A run with keys and two idle controllers attached is the same as well. Then the script is run 26 more times, each time without one of the match's inputs, and every one of them changes the pictures within five frames of where the input was, so none of the inputs compared is one that does nothing. Button `n` of a controller does what the `n`th of the six keys does.

Not verified: a physical controller (the host side, SDL's, came with the copy and was not run here); the real game with a joystick (the probe has none to offer); analogue sticks; the game's own button configuration screen, and `MBR_CONTROLS`, which stays off until two addresses of this exe are found (`GAME_PADCFG_MENU` and `GAME_PADCFG_MACROS` in `game.h`).

### The opening movie

`MBAC_OP.mpg` is MPEG-1 video (640×480, 30 pictures a second) with MPEG audio (44,100 Hz stereo), 35.0 s long. The game plays it through DirectShow (`RenderFile` and `Run`, then it waits for the end). `runtime/hle_dshow.c` answers that with a decoder of its own (pl_mpeg), shows the pictures in the window in place of the game's back buffer, and adds the sound to the mixer. `MBR_MOVIE=end` ends the movie the moment it starts, which is what an unattended run compared with the real game uses.

There is no reference run: neither Wine here plays the movie in the game. So it was compared with ffmpeg's decode of the same file:

- **Sound:** over the 35.00 s the capture differs from ffmpeg's samples by 3.9 rms (the signal's rms is 5,222; largest difference 43 of 32,767), two decoders rounding differently. It starts on the sample of the frame where the game calls `Run`.
- **Pictures:** at 5, 10, 20, 30 and 34 s the port shows the picture ffmpeg has at that time (mean difference at most 1.03 levels; the neighbouring pictures are further away). `MBR_MOVIE_DUMP=5,10,20,30,34` writes them.
- **In real time** (the hidden-window run above): 1,047 of the 1,050 pictures were shown, the largest delay of a picture 35 ms, the sound never ran out, and the game went on to the title at 35.01 s.

```bash
ffmpeg -i MBAC_OP.mpg -f s16le -ac 2 -ar 44100 out/run/mov/ffmpeg_audio.raw
# a headless port run with MBR_MOVIE=play MBR_MOVIE_DECODE=1 MBR_SOUND=1 MBR_SOUND_CAPTURE=out/run/mov/capture.wav MBR_EXIT_AT=3300
.venv/bin/python tools/movie_audio.py out/run/mov/capture.wav out/run/mov/ffmpeg_audio.raw
```

Not verified: what the real game shows around the movie (its first and last frames, a key pressed to skip it), and the movie in a visible window since phase 5.

## The browser build

`make wasm` compiles the lifted C and the runtime with Emscripten (7.0.1 here) into `recompiler/out/web/mbr-jspi.mjs` and `.wasm`; `make wasm WASM_MODE=asyncify` makes `mbr-asyncify`, for browsers without WebAssembly stack switching. Like the native build it is made from your own exe and is never committed. No runtime C file needed a change for it.

What differs from the native build is the host side only:

- **Files** come from the browser's private storage (OPFS). The import page (`web/index.html`) copies eleven files there and checks them: `mbacPC.exe` by size and hash (any other exe is useless), the eight archives and the movie by size, with a hash that only warns, and `comap.dat` by size alone, since it differs from install to install. They are stored whole, 1,227,808,722 bytes. The game's own `cfg.cfg`, `app.cfg` and `_Ranking.dat` are not imported: it writes them itself, into a separate area of the storage that survives from one start to the next.
- **Memory** is one fixed block of 608 MiB: the guest's address space up to 0x22000000, used as it is, and 64 MiB for the host. It was 480 MiB until a Tag Battle needed more (see "Memory in a long session").
- **Folders** the game makes, removes and renames (its replay folders) are kept in the same storage area as the files it writes. That area starts with an empty `Replay` folder, as the installed game has one and expects it.
- **Enter pauses.** The game opens its pause menu, and in Practice its practice menu, on F5 and on nothing else, and F5 reloads a browser page. The page hands the game F5 when Enter is pressed (the game does not read Enter itself). F11 and F12 stay the browser's, so the F12 mode cannot be reached from the page.
- **Pictures** go to a WebGL2 canvas, **sound** to an AudioWorklet, **keys** come from keyboard events and **controllers** from the Gamepad API.

```bash
cd recompiler
make wasm -j8
node tools/webrun.mjs import --headless    # the game files into the test browser's storage, once per browser
tools/web_check.sh                         # ten runs, native against browser (about eight minutes)
node ../web/tools/serve.mjs                # the site at http://localhost:8662/ : import page, then play.html
```

`tools/webrun.mjs` runs the game page in Chrome or Firefox with a profile of its own under `out/browser-profiles/`, hands it a run configuration, and collects what a native run writes to disk. It serves on port 8672. `--headless` keeps the browser off the screen, and without `--audible` the browser is muted.

### Against the native build

`tools/web_check.sh` makes the same unattended run in both builds, date pinned, sound mixed and captured but not played, and compares them, and the files the game wrote in each (settings, records, replays). The numbers below are headless Chrome 159 with the stack-switching build:

| Run | Frames | Game data, every frame | Sound log and captured sound | Pictures |
|---|---|---|---|---|
| `demo`: no input, the title and the demonstration matches | 8,000 | the same | the same (2,719 log lines, 23.5 MB) | 247 of 247 the same in every pixel |
| `keys`: `tests/input/versus_keys.txt`, a two-player match | 4,210 | the same | the same | 243 of 243 |
| `pads`: the same inputs on two scripted controllers | 4,210 | the same | the same | 243 of 243 |
| `menu`: `tests/input/menu_arcade.txt`, into an arcade match | 3,200 | the same | the same | 175 of 200; the other 25 differ by one colour level in at most 62 pixels |
| `movie`: the opening movie decoded and played | 3,300 | the same | the same, the movie's sound included | 207 of 207, and 5 of 5 movie pictures |
| `first`: no `cfg.cfg`, `app.cfg` or `_Ranking.dat` | 3,000 | the same | the same | 140 of 140 |
| `versus`: `tests/input/versus_full.txt`, a two-player match to its end | 9,000 | the same | the same (1,973 log lines) | 248 of 250; 2 differ by at most two levels in 5 pixels |
| `replay`: `tests/input/replay.txt`, that match saved and played back | 17,500 | the same | the same (3,703 log lines) | 245 of 252; 7 differ by at most two levels in 41 pixels |
| `filter`: `tests/input/filter_f12.txt`, the F12 mode on, off, on | 4,300 | the same | the same | 198 of 198 |
| `tag`: `tests/input/tag_battle.txt`, four characters | 9,000 | the same | the same | 230 of 246; 16 differ by at most two levels in 8 pixels |

The files written are the same in every run, byte for byte: the three settings files, and in `versus` the two rounds in `replay/ReplayTmp`, in `replay` the saved `replay/Versus00` with its two rounds and `_Header.ini`.

"Game data" is `frames.log`: hashes of the exe's data section in 256 KB pieces, taken every frame. The one-level differences in `menu` are blending done by two graphics back ends (OpenGL natively, WebGL on Metal in the browser); the game's data is the same in those frames.

Also run:

- **The Asyncify build** in Chrome: `demo` and `keys` on the earlier memory size, `versus`, `replay` and `tag` on this one. **Firefox 161** (headless, stack-switching build): `demo` earlier, and `keys`, `versus`, `replay`, `filter` and `tag` on this one. All pass. One Firefox left running by the harness after a run kept the next two from starting; they passed when run again.
- **The run that needs the most memory** (`tools/web_check.sh memory`, not in the default list: 93,500 frames of random keys, seed 81 of the soak, about twenty minutes): the same game data in all 93,500 frames, the same sound log (20,184 lines; the sound was not captured), 249 of 249 pictures and the same six files written. This is the run that fills the first large-block range and goes on into the second; in the browser 346 MiB of the guest space held something, up to address 0x1A6E0000.
- **Controllers through the Gamepad API.** The inputs of `pads` given as injected Gamepad API states (`webrun.mjs --pads`, two standard-layout pads) give the same data in all 4,210 frames, the same 243 pictures and the same sound log as the scripted controllers.
- **What the canvas shows.** The pictures above are the game's back buffer read back. The canvas itself, captured by the page at three frames and at five movie positions, is the same in every pixel, the right way up and opaque. With sharp scaling at twice the size it equals the back buffer enlarged two times; at the page's default size (692x519 in the test window) one picture was looked at and is right.
- **24,000 frames** unattended with sound, without a stop.
- **The site's own tests**: `node --test web/tests/node` (54 tests) and `node web/tests/run-browser.mjs chrome firefox` (23 tests of the import and the file access on real browser storage, with invented files) pass.

### The pages as a player gets them

Unattended runs skip what a player's page does, so `webrun.mjs --player` loads the page as it is for a player (real time, keyboard, default scaling, its own storage) and only adds an exit frame and the collection of results. Checked that way, headless and muted:

- **Nothing set at all.** One run was given only an exit frame: today's date, the opening movie played, the page's default size and scaling, sound path on. It ran its 3,400 frames at 59.1 a second, and the canvas showed the movie at frame 1500 and the title at frame 3350.
- **First start.** With nothing but the imported files, the game starts windowed in 32-bit colour and writes its three files. A second run finds them in the browser's storage.
- **Keys.** Real keyboard events (dispatched by the page at given frames) take the game from the title through the menus into an arcade match, as the script does in the unattended run. The opponent it met was another one; why was not traced.
- **Enter** opens the pause menu: in a practice match reached by real key events, Enter put up the PRACTICE MENU and the next arrow key moved its mark (two canvas captures).
- **Esc** ends the game: it calls `ExitProcess(1)`. The page then says the game has ended and how to start it again. That the real game does the same was not checked.
- **Registration.** See "Registration": the page asks for two letters when the check fails. With the right letters in the browser's storage the game starts; with none it stops at the check and the page puts up its form (the run reports the form as displayed). Typing into the form and saving was not exercised.
- **Real time.** Through the movie and the menus into a two-player match, 5,859 frames took 99.2 s (59.1 a second; frame intervals averaged 16.76 ms), with five frames longer than 40 ms (at frames 2999, 3832, 4656, 4990 and 5161; the longest 144 ms). The first is where the movie ends; what the others coincide with was not looked at. The sound path ran throughout: 33,200 blocks played with no underrun; 4,879 of 9.8 million samples were dropped by the worklet, which was not looked into. Headless Chrome has no display to keep step with, so these figures say that the build is fast enough, not how it looks on a screen.

Memory in the ten runs: of the 544 MiB guest space, at most 270 MiB held anything (`demo`; 268 MiB in `tag`, 200 MiB in a two-character match). Those runs stay inside the first large-block range; the one that goes beyond it is `memory`, above and in "Memory in a long session".

The first frame appears about one second after the page's script starts (Chrome, files already imported).

### Not adapted, not verified

- **No settings or controls page.** ReACT's were tied to its settings files and are in `docs/from-react/web/`. The page uses its defaults (picture fitted to the window with sharp scaling, sound on) and the game's own keys; the game's options are those on its own OPTIONS screen. The page's URL parameters still work (`web/play.js`).
- **Nobody has checked how it looks or sounds.** Every checked browser run was headless and muted, by choice; the one time it was opened in a visible pane to be played, nothing was written down. A visible window, sound from the speakers, a person's own key presses, a physical controller, full screen (`web/lib/fullscreen.js`, whose own test was not run here) and the import through the folder picker by hand are all untried.
- **Safari and phones** were not run, nor a screen with two device pixels per CSS pixel (the test browsers have one).
- **Hosting.** The site expects the build under `build/`, which `web/tools/serve.mjs` maps to `recompiler/out/web/`. Nothing is packaged for a static host, and nothing was deployed.
- **The frame wait in a visible window** (waiting for the display, as against a timer) has only run headless.

## Played through

Up to here the port had run what the game shows when left alone, the ways into a match and a few seconds of one. This part plays it: whole matches in every mode, every menu, and long runs with keys pressed at random. All of it ran natively and headless with the sound mixed but not played; four of the scripted runs then ran in the browser as well (the last four rows of the table in "Against the native build"). Two short matches and the step back on character select were then compared with the real game: see the end of this section.

### Scripted runs

| Run | What happens | Frames |
|---|---|---|
| `tests/input/versus_full.txt` | VS PLAYER: player 1 wins both rounds, the win pose, the results menu, back to character select | 9,000 |
| `tests/input/replay.txt` | the same match, "Save Replay" in the results menu, then REPLAY in the VERSUS menu and the saved match played to its end | 17,500 |
| `tests/input/tag_battle.txt` | TAG BATTLE: four characters on screen, to the end of the match and back | 9,000 |
| the same keys with one or four DOWN presses in the VERSUS menu | VS CPU and TEAM BATTLE: a match each, to the end and back | 14,000 each |
| `tests/input/menu_arcade.txt`, then player 1 attacking until the end | ARCADE: five opponents on five stages, a lost match, the Continue screen, and on | 60,000 |
| `tests/input/filter_f12.txt` | PRACTICE, with F12 on, off and on again | 4,300 |
| keys into SURVIVAL, PRACTICE with its F5 menu, OPTIONS and EXIT GAME | each opened and looked at in a frame dump; EXIT GAME ends with `ExitProcess(1)` | 3,000 to 4,300 each |

The pictures of each were looked at as contact sheets of frame dumps. The saved replay is listed with its date and plays back to the same end as the match it was saved from: PERFECT with 61 on the clock, 4 hits, 414 damage, WINNER PLAYER 1. Of the function keys, only F5 (the pause menu, in Practice the practice menu) and F12 do anything; F1 to F4 and F6 to F11 change no picture in a practice match.

A match's timing depends on the sound: the win pose waits for a voice to finish, so with `MBR_SOUND=0` everything after the first K.O. comes earlier. The scripts press keys at fixed frames and are for `MBR_SOUND=1`.

### Random keys

`tools/soak.sh FRAMES SEED...` makes one run per seed with both players' keys and F5 pressed at random (`tools/soak_gen.py`), a date of its own for each, starting in ARCADE, VERSUS, SURVIVAL, PRACTICE or OPTIONS by the seed. A run ends at its last frame or when the keys happen to choose EXIT GAME; anything else is a stop.

| Batch | Runs | Frames | Stops |
|---|---|---|---|
| 1 | 8 | 140,470 | one: `RemoveDirectoryA` had no implementation |
| 2, after that fix | 23 | 1,424,441 | one: `MoveFileA` had none |
| 3, after the fixes below except the memory | 32 | 1,823,564 | one: out of memory while a Tag Battle loaded |
| 4, on the present build | 16 | 865,828 | none |
| 5, the same build with F12 among the keys (`SOAK_OPTS=--f12`) | 9 | 270,657 | none |

Of the 79 runs of the first four batches, 22 reached their last frame (100,000 for most) and 51 ended early because the keys chose EXIT GAME, which the game answers with `ExitProcess(1)`. Three more runs of batch 2 report the same call but were cut from outside, when that batch was stopped by hand (a fourth left no report and is not counted); none ran into the 1,500 s limit a run was given. In dumps taken every 1,500 frames they show arcade and versus matches with many characters and stages, lost matches and the Continue countdown, story text, the pause menu and the command list, tag and team matches, and the menus in between.

Two runs with the same seed are the same: the seed that ran out of memory did so twice at the same frame with the same count of calls (1,411,833,499), and three more runs of it had the same game data in every one of the 90,000 frames compared.

### What it found

All of these are fixed, and the scripted runs above are the check for each.

- **A match could not get past its first round.** At the end of a round the game writes it to `.\replay\ReplayTmp\NN.rpd`, making the folder first; before the next match it empties and removes the folder; "Save Replay" renames it to `.\replay\Versus00` (through the C runtime's `rename`) and writes `_Header.ini` into it with `WritePrivateProfileStringA`. `CreateDirectoryA`, `RemoveDirectoryA`, `MoveFileA` and `WritePrivateProfileStringA` had no implementation (`runtime/hle_kernel32.c`, with the folder work in `runtime/hle_file_posix.c` and `hle_file_web.c`). The `.ini` writer puts sections and keys in the order they are first written, with CR LF line ends; the game reads the file back with its own parser. The file was not compared with one the real game writes.
- **File dates follow the pinned date.** The replay list shows a saved replay's date. With `MBR_EPOCH` set, every file date the game is told is that moment, so two runs show the same list.
- **The browser's storage had no `Replay` folder**, could not rename a folder, and gave files no dates (`web/lib/vfs.js`). A unit test for the rename then found that a folder made again under the old name, before the storage was written, kept the old folder's files in the storage: after a saved replay, the next match's `ReplayTmp` would have come back after a reload with rounds of the match before. Fixed: removals reach the storage first, then what is new.
- **No pause key in the browser** (see "The browser build": Enter).
- **F12 stopped the run** (see "Graphics").
- **A Tag Battle ran out of memory**: next.

### Memory in a long session

Texture pixels are nearly all of the memory the game asks for, and it asks at load: a match's textures are all made while it loads, none while it is played (the game then fills them again and again, several locks a frame). Measured with the count the run report now prints ("texture pixels in guest memory"):

- **Two characters.** One short match for each of the 23 characters of the select screen against the same opponent: 115 to 152 MiB while the match runs, 17 MiB more for a moment while it loads.
- **Four characters.** The soak run that stopped was loading another tag match with 279 MiB of texture pixels held and the 304 MiB range for large blocks full. The game's wrapper would have retried for a second and then drawn without the texture; the port stops by name instead, as it does for everything it cannot do right.
- **What a step back costs.** 55 of those 279 MiB were not in use. On character select the game loads five pictures for the handicap panel (`.\grp\c_sel\Handicap\...`, 5 MiB as textures) in a routine (0x4044a0) that is meant to run once: it returns at once if a sixth picture, `.\grp\c_sel\st_sel.bmp`, is already loaded. That picture never loads (its pointer at 0x4e7ed8 stays 0 in every run it was watched in: the soak seed for 14,500 frames, and the versus, Tag Battle and Arcade runs), so the routine loads the five again each time it is called. Leaving character select frees them (0x404550). But a step back inside it, such as M on the handicap panel (`tests/input/select_back.txt`), sets the screen up again (0x40a5d0) without leaving, and the five loaded before are then held for good. The lookup of the file is the game's own code reading its own archives, with no call to the system that the port could answer differently; so this is taken to be the game's own behaviour with these files, and the real game's pointers do go the same way (see "Against the real game" below).

What was done: a second range for large blocks, 128 MiB at 0x1A000000 to 0x22000000, used only when the first is full (`runtime/layout.h`). It lies above everything else, so no address of a run that fitted before has moved: a whole two-player match gives the same data hashes before and after. The browser's memory block grew from 480 to 608 MiB for it. The seed that stopped now runs its 100,000 frames, with at most 288 MiB of texture pixels held and 7 MiB of the new range used, and its first 93,500 frames, past the point where it stopped, are the same in the browser as natively.

What is not known: the most a match of the four largest characters needs. From the measurements above it should be about 320 MiB in large blocks, which fits the 432 MiB there are now, but no run chose those four. And the room is not endless: each step back on character select takes 5 MiB until the game is closed, so a long enough session of them ends with the stop by name. In a two-character session that is some fifty steps back; play without a step back was seen to lose nothing in three runs: a two-player match and the return to character select, a Tag Battle and its return, and the five matches of the Arcade run. Several versus matches in a row were not watched for it.

`MBR_TEX_LIVE=1` lists the textures alive at the end of a run with the frame they were made on, `MBR_TEX_STOP=N` stops when texture N is made, to see who makes it, and `MBR_STACK_DEEP=1` makes the stop report look further up the stack.

### Against the real game

Four runs of the real game under Wine were made on 2026-12-05 with the probe (`port-work/tools/mbacprobe`, which for this got a log of chosen addresses, `MBACPROBE_WATCH`; `tools/probe_keys.py` turns a port input script into the probe's key list). Each puts the game's window on the screen for about a minute and a half:

```bash
cd port-work
K() { python3 ../recompiler/tools/probe_keys.py ../recompiler/tests/input/$1; }
# the step back on character select, with the six picture pointers logged (watch.log)
MBACPROBE_SOUND=1 MBACPROBE_EPOCH=1165190500 MBACPROBE_EXIT_AT=3110 MBACPROBE_KEYS=$(K select_back.txt) \
  MBACPROBE_WATCH=4e7ed8,4e7edc,4e7ee0,4e7ee4,4e7ee8,4e7eec tools/probe_run.sh runs/p8_back 150
# a two-player match with keys, twice the same (runs/p8_repeat1 and runs/p8_repeat2)
MBACPROBE_SOUND=1 MBACPROBE_EPOCH=1165190500 MBACPROBE_EXIT_AT=4212 MBACPROBE_KEYS=$(K versus_keys.txt) \
  MBACPROBE_DUMP_AT=$(seq -s, 2600 50 4200) tools/probe_run.sh runs/p8_repeat1 170
# a practice match with F12 on, off and on again
MBACPROBE_SOUND=1 MBACPROBE_EPOCH=1165190500 MBACPROBE_EXIT_AT=4302 MBACPROBE_KEYS=$(K filter_f12.txt) \
  MBACPROBE_DUMP_AT=3400,3500,3590,3650,3700,3790,3850,3900,3990,4050,4100,4200,4290 tools/probe_run.sh runs/p8_filter 170
```

- **The step back is the game's own.** The real game's six pointers go the way the port's do, one frame later: 0x4e7ed8 (`st_sel.bmp`) stays 0 throughout; the five others are set at frame 1,733 (the port: 1,732), replaced by five new ones at 2,302 (2,301), which is the step back, with no frame at which they are 0 in between (the log takes them once a frame), and cleared at 2,732 (2,731) when character select is left. So the real game also loads the five pictures a second time over the ones it has. That it never frees the first five was not measured there (the probe does not count the game's memory); it follows from the same code having run. The run's three pictures are the port's: the two on character select are those of the port one frame earlier but for 6 and 24 pixels one colour level off, the third the same in every pixel. Its sound calls are the port's too (78 buffers, 86 writes, every play, stop, rewind and end), with one thing out of step: the music's fade-out on leaving character select. Both sides step the volume through the same values, the port one step a frame, the real game a little faster and five steps at once on the frame where it stalled for 0.1 s; it got through 388 steps by the end of the run and the port through the first 377 of them. So that fade goes by the clock in the real game. Not traced further; a headless port run's clock advances by exactly one frame a frame.
- **The real game does not repeat itself across a load.** The two identical runs agree up to the load before the match and not after it: the load ended at frame 2,906 in one and 2,917 in the other, 11 frames apart, so every key after it came 11 frames earlier in the second run's match. Of the 33 pictures taken in both, the 7 before the match are the same and the 26 in it are not. Keys given by frame number therefore cannot follow a port run past a load.
- **A port run can follow the real game, though.** `tools/sound_compare.py` on a real run and a port run of the same script prints how many frames apart the two are before and after the load (1 before; 16 after in the first run, 27 in the second: the load took the real game 15 and 26 frames longer than the headless port). `tools/keys_moved.py` then gives the port its keys after the load that many frames earlier, and the port plays the match that run of the real game played:

  | Real run | Port's keys after the load | Sound calls | Pictures in the match |
  |---|---|---|---|
  | `p8_repeat1` | 15 frames earlier | all the same | 25 of 26 the same in every pixel |
  | `p8_repeat2` | 26 frames earlier | all the same | 24 of 26 the same, 1 with two pixels off by one level |
  | `p8_filter` | 287 frames earlier | all the same | 12 of 12 the same |

  "All the same" is 193 buffers, every write by the checksum of its bytes (203; 202 in the practice match), and every play, stop, rewind, end, volume change, release and notification, with the timed ones a constant 16, 27 and 288 frames apart from the load to the end of the run. The match is 1,250 frames with 32 presses of both players' direction and attack keys, some held together. The one picture that is not the same, in both versus runs, is the frame where HEAT starts: 34 and 38 pixels of its burst of light differ, two of them by more than two colour levels, the largest by five.
- **The comparison notices one frame.** With the keys after the load 14 or 16 frames earlier instead of 15, 23 of the same 26 pictures differ from the first run's.
- **F12 looks the same.** Of the 12 pictures of the practice match (a thirteenth, frame 3,400, falls in the load and was left out), 7 were taken with the Filter mode on (after the F12 presses at real frames 3,602 and 4,002) and 5 with it off; all 12 are the port's in every pixel. A port run that never presses F12 gives the 5 and differs from each of the 7 in about 209,000 pixels, so the real game's mode was on and its smoothing is the port's, including the anisotropic filter the port treats as a linear one.
- **A screen the port let a key skip.** In the practice run the script presses N on the versus screen before the match. The headless port, with its load over at once, leaves the screen at that key; the real game did nothing with it (presumably it was still loading) and left the screen by itself at frame 3,090 (the port, given no key there, leaves at 3,089). For the comparison the port's script was therefore given without the three keys the real game got while loading (`--drop`).

To repeat the port's side (the same for the second run with 26 and offset -27, frames from 2,923, exit at 4,186):

```bash
cd recompiler
python3 tools/keys_moved.py tests/input/versus_keys.txt 3000 15 > out/vs_m15.txt
#   a headless port run with MBR_INPUT=out/vs_m15.txt MBR_SOUND=1 MBR_SOUND_OUT=0 MBR_SOUND_LOG=1 MBR_EPOCH=1165190500
#   MBR_MOVIE=end MBR_EXIT_AT=4197 MBR_DUMP_AT=$(seq -s, 2934 50 4184) MBR_OUT=out/run/vs1
.venv/bin/python tools/sound_compare.py ../port-work/runs/p8_repeat1 out/run/vs1
.venv/bin/python tools/frame_compare.py ../port-work/runs/p8_repeat1 out/run/vs1 --offset -16 --from 2950
python3 tools/keys_moved.py tests/input/filter_f12.txt 3500 287 --drop 2701 3499 > out/f12_m287.txt
#   the same run with MBR_INPUT=out/f12_m287.txt MBR_EXIT_AT=4015 MBR_OUT=out/run/f12 and the real run's picture frames less 288
.venv/bin/python tools/sound_compare.py ../port-work/runs/p8_filter out/run/f12
.venv/bin/python tools/frame_compare.py ../port-work/runs/p8_filter out/run/f12 --offset -288 --from 3500
```

The two versus picture comparisons end in `RESULT: DIFFERENCES` because of the one HEAT frame; what to look for is that the list stays that frame (3,600).

The 7 pictures before the match are the port's as well, at other frames: the six of the versus screen (the same in both real runs) are the port's of 14 frames later within one colour level in at most 68 pixels, and the last, at frame 2,900, is the port's frame 2,891 in every pixel. So on that screen the real game is ahead of the headless port and after the load behind it.

What was not traced: why the real game does nothing with the key on the versus screen; why the versus screen runs 14 frames ahead; and the small shifts between the counts: up to the load the sound calls and the character-select pictures are 1 frame apart and the menu pictures 2 (as in "Against the real game's pictures"), after it sound and pictures are both 16 apart.

What is still the port against itself: a match to its end with its win pose and results menu, the saved replay (its `_Header.ini` and round files) and its playback, Tag Battle, Team Battle, VS CPU, Arcade past the first seconds of its first match, Survival, the pause and practice menus, OPTIONS, and all the random-key runs. The way to compare them now exists (one run of the real game each, then the port's keys moved to follow it), with one condition: the real game must get through the script with its own load times, and the scripts were timed on the port. And the reference is the real game under Wine on this Mac, as in "Against the real game's pictures".

Also not run: a match in the 16-bit full-screen mode, changing settings on the OPTIONS screens (they were opened, not used), and a real person's keys and controller in any of this.

## The frame hook

The game's main loop (0x44cfc9 on) draws a frame, calls its frame limiter (0x44bc40) and then `Present`. The limiter measures the time since its last call, sleeps 1 ms, and spins on the clock until one frame time has passed. It also keeps the game's frame count, its "load" figure and the title-bar text.

The limiter is not replaced. The runtime uses two points of it (`runtime/hle_frame.c`):

- **Its entry** is where a frame is counted, logged, dumped and the input script run, with the finished frame in the back buffer and not yet shown.
- **Its `Sleep(1)`** is where the host waits for the frame: to the limiter's own deadline in a native real-time run, to a display refresh in the browser, by advancing the virtual clock in a headless one. The spin that follows then finds the time up.

In the browser the display's refresh is the only schedule, so after that wait the runtime ends the limiter's own: if its frame time is not yet up, its timer's mark (0x937e70 + 0x20) is moved back to one frame time ago and its next reading ends the spin. Nothing else reads the mark, and the limiter writes it anew a few instructions later. Left alone, the limiter ran a second schedule beside the display's, and a slightly slower one, because its spin ends on the first step of `performance.now()` past its mark. `MBR_LIMITER_SPIN=1` leaves the spin as it was and only counts, for comparing.

That wait is now all that sets the pace in the browser, as in the ReACT port, whose limiter is replaced outright. It takes a refresh that comes up to 1 ms before the 1/60 s mark, so a display a little faster than 60 Hz (up to about 63.8) runs the game at its own rate, where the limiter used to hold it to 60 by spinning and missing a refresh now and then. A slower display set the pace before as well. The runs below are headless at 60 Hz and show neither.

Checks:

- **The hook changes nothing the game computes.** `MBR_HOST_WAIT=0` leaves the wait to the game's own sleep and spin. With the movie ended at once (`MBR_MOVIE=end`), 5,000 frames give the same frame dumps either way, and the hashes of the game's data differ only in the three pieces that hold its timers. The movie was left out because the two ways part there: with the game's own wait the movie lasts 3,183 frames instead of 2,100. The cause is the headless clock, not the movie. The movie follows the sound clock, which is the virtual clock without the microsecond it creeps at every reading (`hle_sound_clock` and `hle_clock_frame` in `runtime/hle_thread.c`). With the host's wait a frame's time passes in one step and no creep is left over. With the game's own wait the limiter reads the clock until the frame's time is up, and that part of the time is creep: the sound clock advanced 11.0 ms a frame instead of 16.7. So in that one diagnostic setting all sound runs a third slow against the frames. How the 16.7 ms divide between the limiter's sleeps and its clock readings was not counted.
- **Real time.** Paced without a window and without sound, 1,200 frames ran at 59.7 per second, and the game's title bar read "60 fps". The wait first followed a schedule of its own, which left the limiter spinning for the difference every frame (about 38,000 clock reads a frame); aiming at the limiter's deadline brought that down to a few.
- **The browser's wait** (headless Chrome, sound not played). Over the 9,000-frame versus check at real speed the limiter found its time not yet up after 8,933 of 8,999 waits, by 9.95 ms on average, and polled the clock until it was: 541 million guest system calls in the run against 2.2 million with the mark moved. In a Practice match the page's main thread was idle 40% of the time before and 91% after. With `performance.now()` cut to 1 ms steps, as WebKit and Firefox give it, the old build ran at 59.0 frames a second with a missed refresh about once a second and a main thread that was never idle; the new one ran at 60.0 with the main thread 92% idle. Not run on a phone or in Safari.

Not checked: the case of the game's "Increase CPU priority level" option, where the limiter does not sleep and the host waits at its entry instead. The browser's variant of the wait and of showing the frame has run headless only (see "The browser build").

## Registration

The game builds a key for the machine from four things: the first letter of the user name, the first letter of the computer name, the CPU's family, model and stepping from CPUID, and a code for the Windows version. `comap.dat` in the game folder holds the same key, scrambled, between two fixed marker values. If they differ, the game starts `reg.exe`, checks again up to ten times, and then offers Retry or Cancel. The two CPUID uses in the game's own code (0x40bfc7 and 0x40c18e) are this check.

The port does not change the check and does not write `comap.dat`. With the reference install's own file, the game's check passes as lifted:

- The CPU and Windows version the runtime reports give the same key parts as the Wine the file was written under. That is a property of this install's file. A `comap.dat` written on another machine would differ in those parts and fail.
- The user and computer names come from `MBR_USER_NAME` and `MBR_COMPUTER_NAME` if set. Otherwise the user is the one user folder of the Windows drive given in `MBR_DRIVE_C` (the user the file was registered under), and the computer is this machine's host name.

On a mismatch the game calls `WinExec`, which has no implementation, so the run stops there by name.

In the browser there is no Windows drive and no host name to ask. The build reports the names given in `MBR_USER_NAME` and `MBR_COMPUTER_NAME` and otherwise `user` and `PC`. Only the first letter of each matters (checked natively: a run given just the two letters passes the check and computes the same data as one given the names). So:

- The game page (`web/play.html`) starts the game with the two letters kept in this browser's `localStorage`, if there are any. When the run stops at the check, it says so and asks for the first letter of the Windows user name and of the computer name the game was registered under, keeps them (`web/lib/registration.js`) and starts again. They are not put in the address and are sent nowhere. The page does not try letters by itself.
- The test harness (`tools/webrun.mjs`) works the names out as the native build does and hands them to the test browser in the run configuration, on this computer only. It does not print them or write them to its report.

What the page cannot supply is the other half of the key. A `comap.dat` registered on another computer was made for that computer's processor and Windows version, and fails whatever the letters are; the page says so after a second failure. See "Open questions".

## What was changed after the copy

- No ReACT address is left in live runtime code (there were 53 uses in 9 files; another 26 sit in six tool scripts, listed below as not adapted). The fast-path file's were removed with it, image bounds became `IMAGE_LO`/`IMAGE_HI`, and the rest are names in `runtime/game.h`. Those not found in this exe yet are 0 there, and each use tests for that and stays off. The two exes are laid out almost alike, so a leftover ReACT address would hit real but different code or data.
- No guest function is taken over by hand-written code. `RT_IS_OVERRIDE` gets the runtime called at the entry of three routines, and all three then run as lifted: the frame limiter (above), `ov_read` and the archive unpacker (`runtime/hle_fast.c`). ReACT's four fast paths are not here; the original is `docs/from-react/hle_fast.c`.
- `ov_read` (0x47b8f0) is watched because of the music stream's thread. It refills a third of its buffer, 2 s of music, in one turn without a system call, and a thread of raised priority was never cut: 14 to 30 ms in Chrome every 2 s, and the frame behind it came late, most times by a whole refresh. Between two calls of `ov_read` the thread now gives way when the frame is due and goes on in the next frames (`thr_raised_point` in `runtime/hle_thread.c`; real-time runs only). Over the versus check at real speed that left no frame over 25 ms inside the match, where there had been one every 120 frames. Stopped mid-match, the match's stream had been refilled 26 times with no stale block, 1.88 s ahead at the least (1.95 s in the Asyncify build). In a 30 s Practice match with the sound playing, both builds ran at 60.0 frames a second with no underrun; the JSPI run had one 100 ms gap, the Asyncify run none.
- The unpacker (0x431bf0) is only counted, with `MBR_UNPACK_STATS=1`. In the versus check it is given 16.6 MiB in 314 calls, and 3.1 MiB of that a second time, so remembering what it unpacked would save a fifth of its work. It and the routine that copies a picture into a texture (0x40e640, calling 0x40e1e0 for every pixel) make up about four fifths of three of that run's long frames at screen changes (903, 1732 and 8363: 60 to 90 ms natively, 90 to 160 ms in Chrome); neither has a hand-written twin. The long frame at the start of a battle (2556, about 150 ms in Chrome) is mostly the music stream's first fill, decoded on the main thread, and is as it was.
- `seeds.txt` was derived from this exe: six thread entries, the window procedure, three dialog procedures and the exception filter.
- The image range, exe name, guest folder, known hash, two ordinal names and four argument sizes are this exe's.
- `tests/harness/lifted_main.c` declared `rt_override` with the wrong return type and did not compile; fixed.

## Not adapted yet

- Environment variables and symbols still carry ReACT's `MBR_` prefix, and the browser build's files are still named `mbr-*`.
- `tests/run_tests.py` and `tests/lib/harness.py` look for `mbr.exe` for the coverage check, and `tools/inventory.py` labels ReACT's `_ftol` address.
- `recompiler/tools/` (`pad_check.sh`, `pad_script.py`, `pad_timeline.py`, `pad_training.py`, `compare_trace.py`, `frame_stats.py`, `inventory.py`, `pace_sim.mjs`, `sound_servo_sim.mjs`) and the Makefile's `title` and `compare` targets refer to ReACT's addresses, recordings or screenshots. None of them was run here.
- In `web/`: `lib/pfile.js` and `lib/ptrim.js` read ReACT's archive table and store archives without the parts that game cannot read. This game's archives have another header (ReACT's reader takes one for a table of 2.4 billion entries), so its manifest marks no file for either and stores everything whole. The code stays because the import and file-access code is built around it, and the site's tests exercise it with a two-folder set of invented files (`web/tests/fixtures/fixture-manifest.js`). The heap sizes in `runtime/layout.h` are ReACT's measurements plus the second large-block range this game needed ("Memory in a long session"), and the block-cache and read-ahead sizes in `web/play.js` are ReACT's.
- There is no settings page and no controls page (see "The browser build").

## Open questions

- **The loading screen in unattended runs.** A headless run never shows it (see "Against the real game's pictures"), so its picture is only checked by a real-time run. Whether the browser build should keep it up for a minimum time is not decided.
- **The real game's side of "Played through".** Compared so far: the step back, 1,250 frames of a two-player match (twice) and a practice match with F12. Not yet: a match to its end, the replay's files (`_Header.ini` and the rounds) and its playback, and the other modes. Each needs one run of the real game, which the port then follows with its keys moved (see "Against the real game"); whether the scripts, timed on the port, get the real game through its menus with its own load times is not known.
- **Memory over a long session.** The most a four-character match needs was estimated, not measured, and every step back on character select costs 5 MiB for good. The real game takes the same step (its memory was not measured). Whether the port should give that memory back (it could tell that the game has dropped the pointers) or leave the game as it is, is not decided.
- **Registration for other people.** The page asks for the two letters, which is enough for a `comap.dat` written under the same processor and Windows version as the runtime reports: this install's, made under Wine on this Mac. Anyone else's file fails on those two parts. What a public page should do about that is not decided; the port neither changes the check nor writes the file.
- **Dialog 106's hidden number.** The detail dialog's code sets and reads an integer in control 1057, which the dialog does not have, and stores it at 0x93764c. What it does is not traced.
- **Direct3D 9 use in a real match.** The reference trace ends at the title screen. Since then the menus, character select, the start of an arcade match and a short two-player match have run without reaching anything unimplemented, the first three also compared with the real game. Whole matches in every mode have since run on the port without reaching anything else unimplemented (see "Played through"); on the real game's side a two-player match's first 1,250 frames and a practice match with F12 were run and compared by picture, with no call trace.
- **How loud a busy fight should be.** See "Sound": the port clips where the sum of the effects goes over full scale, and what the real DirectSound did is not known.
- **The pace in real time.** In the browser build, ending the limiter spin after the display wait ("The frame hook") and slicing `ov_read` music refills ("What was changed after the copy") brought Practice runs to 60.0 fps with 91–92 % main-thread idle and eliminated the 2 s mid-match hitches; the remaining screen-change hitches (60–160 ms) were traced to the byte-pair unpacker, pixel-copy routine and initial music decode. Visible-window native macOS pacing has not been measured separately.
- **The two picture differences with keys** (the preview figure on character select, the versus and loading screens): see "Input".
