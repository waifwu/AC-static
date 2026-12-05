/* What the probe's two source files share (mbacprobe.c, mbacprobe_sound.c). */
#pragma once
#include <stdint.h>

extern unsigned probe_frame_no;          /* the last frame the limiter counted */
extern char probe_out_dir[];             /* MBACPROBE_OUT */
void probe_log(const char *fmt, ...);    /* a line in probe.log */
int probe_hook_iat_ordinal(const char *dll, unsigned ordinal, void *hook);

void probe_sound_init(void);             /* MBACPROBE_SOUND=1 */
void probe_sound_frame(void);
void probe_sound_done(void);
