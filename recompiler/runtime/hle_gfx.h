/* Glue between the Direct3D 9 HLE (hle_d3d9_device.c), the frame loop (hle_frame.c: the hook
 * at the game's frame limiter, pacing, dumps, scripted input) and USER32. */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* hle_frame.c */
int hle_gfx_init(void);              /* host window + GL, once; 0 on success */
void hle_gfx_swap(void);
const uint8_t *hle_input_keys(void); /* DIK-indexed keyboard: host keys OR scripted keys (1 = down) */
unsigned hle_frame_number(void);

/* hle_d3d9_device.c */
int hle_gfx_have_device(void);                         /* IDirect3D9::CreateDevice has run */
int hle_gfx_present_backbuffer(void);                  /* show the back buffer now; the game's next Present then shows nothing. 0 if no device */
int hle_gfx_read_target(uint8_t **rgba, int *w, int *h); /* the back buffer, RGBA top-down */
void hle_gfx_stats(char *out, size_t n);

/* hle_user32.c */
int hle_user32_pump(void);           /* dispatch queued messages to the window procedure; 0 after WM_QUIT */
void hle_user32_post_close(void);    /* the host window was closed: WM_CLOSE to the game's window */
