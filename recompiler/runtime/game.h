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

/* Guest functions taken over by hand-written code (rt.h RT_IS_OVERRIDE, hle_frame.c, hle_fast.c).
 * None yet: with GAME_FN_LIMITER 0 the game's own frame limiter runs as lifted.
 * This exe's limiter is 0x44bc40 (seen running once, called from WinMain at 0x44ca1a; its other
 * two call sites, 0x44d0b8 and 0x44d0cc, were only read in the disassembly): Sleep(1) unless GAME_CFG_FLAGS bit 0, then it spins on
 * QueryPerformanceCounter until the frame time (float seconds at 0x4b2c6c, 1/60 by default) has
 * passed. It is not taken over yet: the name stays 0 until the frame hook is built on it. */
#define GAME_FN_LIMITER       0u   /* ReACT: 0x40f8a0 */

/* Game variables the runtime reads or writes. */
#define GAME_FRAME_COUNTER    0u   /* dword the limiter increments (ReACT: 0x644074). Not 0x933168:
                                      that one counts frames within the current second */
#define GAME_DDRAW_PTR        0u   /* ReACT's IDirectDraw7 pointer; this exe uses Direct3D 9 */
#define GAME_LAST_HRESULT     0u   /* ReACT: 0x647dd4 */
#define GAME_BACKBUFFER_SLOT  0u   /* ReACT's DirectDraw back-buffer slot, 0x64837c */
#define GAME_REPLAY_MODE      0u   /* byte, logged per frame (ReACT: 0x78b605) */
#define GAME_SCENE            0u   /* byte, logged per frame (ReACT: 0x7cae0c) */
#define GAME_CFG_RATE         0x007b851cu   /* float, frames per second: "Detailed configuration" field
                                               1058 as its OK stores it (30 to 180, 60 by default);
                                               0x44c876 turns it into the limiter's frame time */
#define GAME_CFG_FLAGS        0x007b8524u   /* bit 0 check box 1053 (the limiter skips its Sleep),
                                               bit 1 check box 1054, bit 2 check box 1055 */
#define GAME_CFG_EVASION      0u   /* app.cfg "Problem evasion check" as loaded (ReACT: 0xa47170) */
#define GAME_PADCFG_SLOTS     0u   /* 10 button bytes per player (ReACT: 0x9e2fd0) */
#define GAME_PADCFG_MENU      0u   /* 2 menu-button bytes per player (ReACT: 0x9e2ff8) */
#define GAME_PADCFG_MACROS    0u   /* 1 byte per player, low 3 bits (ReACT: 0xa46174) */
#define GAME_SOUND_REQ_TABLE  0u   /* one request byte per effect id (ReACT: 0xa4cd64) */
