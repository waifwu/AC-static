/* Everything the runtime knows about one particular exe: MELTY BLOOD Act Cadenza Ver.1.03A,
 * the mbacPC.exe of the mirror moon English v1.1 release (876,544 bytes, SHA-256 7a0a30ee...).
 *
 * The runtime was copied from the MELTY BLOOD ReACT port, whose exe has a very similar layout:
 * a ReACT address used here lands on real but different code or data and corrupts silently.
 * So no address of the game is written anywhere else in runtime/: each one has a name below.
 *
 * A value of 0 means "not located in this exe yet". Every user of such a name tests it and
 * leaves the feature off; nothing reads, writes or takes over address 0.
 */
#pragma once

#define GAME_EXE_NAME   "mbacPC.exe"
#define GAME_GUEST_DIR  "C:\\Games\\MBACPC_EN"   /* where the reference install has it under Wine */

/* Section ranges, from the PE headers (image 0x400000 + 0x54f000, see IMAGE_HI in layout.h). */
#define GAME_TEXT_LO    0x00401000u   /* .text, 0x977aa bytes */
#define GAME_TEXT_HI    0x00499000u
#define GAME_DATA_LO    0x004b0000u   /* .data, 0x49b358 bytes (memory hashes cover it) */
#define GAME_DATA_HI    0x0094b358u

/* What the exe's two statically linked libraries concluded about the CPU. The lifter refuses
 * their MMX, 3DNow!, SSE and SSE2 code, and the runtime's CPU answers (hle_cpuid in rt.c,
 * IsProcessorFeaturePresent in hle_kernel32.c) are meant to keep all of it unselected: see the
 * README, "Refused instructions". The run report prints these so that a run shows it. */
#define GAME_D3DX_CPU_MODE    0x004b5388u   /* 0xffff not asked yet, 0 plain x87, 1 3DNow!, 2 SSE2, 3 SSE */
#define GAME_CRT_USE_SSE2     0x0094b210u   /* nonzero: the C runtime's maths take their SSE2 branch */
#define GAME_CRT_HAS_SSE2     0x0094b214u
#define GAME_CRT_FDIV_BUG     0x00945770u   /* 1: divisions take the Pentium FDIV workaround */

/* The frame limiter, where the runtime hooks a frame (hle_frame.c "The frame hook"). It is not
 * replaced: rt.h's RT_IS_OVERRIDE only gets the runtime called at its entry, and the lifted
 * routine then runs. The main loop calls it after rendering and before Present (0x44d0b8), or
 * alone on a frame it does not draw (0x44d0cc); WinMain calls it once before the device exists
 * (0x44ca1a). It sleeps 1 ms unless GAME_CFG_FLAGS bit 0, then spins on QueryPerformanceCounter
 * until the frame time (float seconds at 0x4b2c6c, 1 / GAME_CFG_RATE) has passed, unless the
 * byte GAME_LIMITER_NOWAIT is set, which it clears. */
#define GAME_FN_LIMITER         0x0044bc40u
#define GAME_LIMITER_SLEEP_RET  0x0044bcb6u   /* return address of the limiter's Sleep(1) */
#define GAME_LIMITER_NOWAIT     0x007b866cu   /* byte: this call does not wait */
#define GAME_LIMITER_TIMER      0x00937e70u   /* its timer object: +8 counter frequency, +0x20 the reading at
                                                 the end of the last wait (both 64-bit) */
#define GAME_FRAME_TIME         0x004b2c6cu   /* float: seconds per frame */

/* Two more routines at whose entry the runtime is called (hle_fast.c):
 *   ov_read of the game's libvorbisfile. It decodes one packet of music at most per call. The
 *   music streamer (thread 0x421530) refills a third of its 6 s buffer, 2 s of music, when the
 *   play cursor leaves it: 0x420760 has 0x44de60 call ov_read until that much is decoded, and
 *   only then locks the buffer, copies and unlocks. Between two calls is the one place where
 *   that thread can be made to give way (hle_thread.c, thr_raised_point); the routine itself
 *   always runs lifted.
 *   The archives' byte-pair unpacker, void (dst, entry, size): the entry's packed bytes start
 *   at entry + 0x48, its name at entry + 4. */
#define GAME_FN_OV_READ         0x0047b8f0u
#define GAME_FN_UNPACK          0x00431bf0u

/* Game variables the runtime reads or writes. */
#define GAME_REPLAY_MODE      0u   /* byte, logged per frame (ReACT: 0x78b605) */
#define GAME_SCENE            0u   /* byte, logged per frame (ReACT: 0x7cae0c) */
#define GAME_CFG_RATE         0x007b851cu   /* float, frames per second: "Detailed configuration" field
                                               1058 as its OK stores it (30 to 180, 60 by default);
                                               0x44c876 turns it into the limiter's frame time */
#define GAME_FRAMES_IN_SECOND  0x00933168u   /* dword: frames the limiter counted in the current second */
#define GAME_CFG_FLAGS        0x007b8524u   /* bit 0 check box 1053 (the limiter skips its Sleep),
                                               bit 1 check box 1054, bit 2 check box 1055 */
#define GAME_CFG_EVASION      0u   /* app.cfg "Problem evasion check" as loaded (ReACT: 0xa47170) */
#define GAME_PADCFG_SLOTS     0x00936850u   /* 10 bytes per player: the slot (joystick button) of each function,
                                               as 0x43d90b reads them for the keyboard's six buttons */
#define GAME_PADCFG_MENU      0u   /* 2 menu-button bytes per player (ReACT: 0x9e2ff8) */
#define GAME_PADCFG_MACROS    0u   /* 1 byte per player, low 3 bits (ReACT: 0xa46174) */
#define GAME_SOUND_REQ_TABLE  0x0093e5a8u   /* one request byte per effect id, 1,500 of them: 0x45c730 sets one
                                               during a frame's logic, 0x45c750 plays and clears them all
                                               right after the frame limiter returns (0x44d0e5) */
#define GAME_SOUND_OBJ_TABLE  0x0093ce20u   /* the effect's sound object, a pointer per id (0: not loaded). The
                                               object: +4 array of IDirectSoundBuffer8 pointers, +0xc their
                                               count (1 everywhere seen), +0x10 pan, +0x14 volume */
