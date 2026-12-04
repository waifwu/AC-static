/* The launcher ("Startup Menu", dialog 101, and its "Detailed configuration", dialog 106):
 * what the HLE answers in place of a user, and the game speed it sets.
 * Inventory and file formats: PROGRESS-settings.md. */
#pragma once
#include <stdint.h>

/* hle_user32.c: the controls of the dialog being run (BM_CLICK-free: state only) */
uint32_t hle_dlg_checked(uint32_t id);
void hle_dlg_set_checked(uint32_t id, uint32_t v);
void hle_dlg_set_text(uint32_t id, const char *s);
uint32_t hle_dlg_command(uint32_t id); /* WM_COMMAND (BN_CLICKED) to the dialog procedure */

/* hle_launcher.c: called by DialogBoxParamA after WM_INITDIALOG, before the HLE confirms
 * the dialog with IDOK. tmpl is the dialog resource ID. */
void hle_launcher_dialog(uint32_t tmpl);

/* The game's frame rate: what "Detailed configuration" stored (GAME_CFG_RATE in game.h, 30 to
 * 180), 60 before the config is loaded. Nothing paces to it until the limiter is taken over. */
double hle_game_rate(void);
