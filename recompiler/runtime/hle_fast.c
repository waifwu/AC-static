/* Hand-written twins of hot guest routines: none for this exe yet.
 *
 * In the ReACT port this file replaced four routines of that exe by address (its _ftol, the
 * MP3 synthesis window, the byte-pair unpacker and the music stream's refill) and called their
 * lifted originals by name. None of those addresses means the same here, so that code is kept
 * only as a model in docs/from-react/hle_fast.c, and these are the entry points the rest of
 * the runtime calls, doing nothing. A twin added here needs its address in game.h and in
 * rt.h's RT_IS_OVERRIDE.
 */
#include "hle.h"
#include "hle_sound.h"

int hle_fast(uint32_t addr) { (void)addr; return 0; }
void hle_fast_report(FILE *f) { (void)f; }
int hle_fast_abandon(uint32_t entry, uint32_t param) { (void)entry; (void)param; return 0; }
void hle_fast_buffer_stopped(uint32_t obj) { (void)obj; }
