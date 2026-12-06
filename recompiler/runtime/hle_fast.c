/* The runtime's part in two hot guest routines (game.h; rt.h's RT_IS_OVERRIDE gets hle_fast()
 * called at their entry, with the guest stack as the caller left it).
 *
 *   ov_read (GAME_FN_OV_READ)   stays lifted. Its entry is where the music streamer, which
 *                               decodes 2 s of music in one turn without a system call, can be
 *                               made to give way to the main thread (hle_thread.c,
 *                               thr_raised_point).
 *   the unpacker (GAME_FN_UNPACK) stays lifted as well. MBR_UNPACK_STATS=1 counts what it is
 *                               given, and how much of that it was given before, for the run
 *                               report: 16.6 MiB in 314 calls over the versus check, 3.1 MiB
 *                               of it a second time, so remembering results (ReACT's "unpack
 *                               cache") would save a fifth here and was not built.
 *
 * In the ReACT port this file replaced four routines of that exe by address (its _ftol, the
 * MP3 synthesis window, the byte-pair unpacker and the music stream's refill); that code is
 * kept as a model in docs/from-react/hle_fast.c. hle_fast_abandon and hle_fast_buffer_stopped
 * belonged to its music refill and do nothing here.
 */
#include "hle.h"
#include "hle_sound.h"
#include "hle_thread.h"
#include "game.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ the unpacker, counted
 * void unpack(uint8_t *dst, const Entry *src, int size): Philip Gage's byte-pair expansion,
 * block by block, of the size - 0x48 bytes at src + 0x48. */
#define SEEN_MAX 8192
static int stats_on = -1;
static unsigned long un_calls, un_again;
static uint64_t un_bytes, un_again_bytes, un_most;
static struct { uint64_t h; uint32_t n; } seen[SEEN_MAX];
static int n_seen;

static void unpack_count(void)
{
    const uint32_t esp = cpu.r[R_ESP];
    const uint32_t src = rd32(esp + 8), size = rd32(esp + 12);
    if (size <= 0x48u || size >= 0x40000000u) return;
    const uint8_t *p = (const uint8_t *)GPTR(src);
    uint64_t h = 1469598103934665603ull;
    for (uint32_t i = 0; i < size; i++) h = (h ^ p[i]) * 1099511628211ull;
    un_calls++;
    un_bytes += size;
    if (size > un_most) un_most = size;
    for (int i = 0; i < n_seen; i++)
        if (seen[i].h == h && seen[i].n == size) { un_again++; un_again_bytes += size; return; }
    if (n_seen < SEEN_MAX) { seen[n_seen].h = h; seen[n_seen].n = size; n_seen++; }
}

int hle_fast(uint32_t addr)
{
    if (addr == GAME_FN_OV_READ) {
        thr_raised_point();
        return 0; /* the lifted ov_read runs */
    }
    if (addr == GAME_FN_UNPACK) {
        if (stats_on < 0) { const char *e = getenv("MBR_UNPACK_STATS"); stats_on = e && atoi(e); }
        if (stats_on) unpack_count();
        return 0; /* the lifted unpacker runs */
    }
    return 0;
}

void hle_fast_report(FILE *f)
{
    if (stats_on > 0 && un_calls)
        fprintf(f, "  unpacker: %lu calls, %.1f MiB packed (largest entry %.1f KiB); %lu calls (%.1f MiB) with bytes it was given before\n",
                un_calls, (double)un_bytes / 1048576.0, (double)un_most / 1024.0, un_again, (double)un_again_bytes / 1048576.0);
}

int hle_fast_abandon(uint32_t entry, uint32_t param) { (void)entry; (void)param; return 0; }
void hle_fast_buffer_stopped(uint32_t obj) { (void)obj; }
