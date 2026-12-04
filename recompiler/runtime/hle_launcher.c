/* The Startup Menu (dialog 101) and its "Detailed configuration" (dialog 106), answered
 * without a user.
 *
 * The control numbers below were read from this exe's dialog templates in .rsrc:
 *   101  1 OK, 2 Cancel, 1001/1002 full screen / windowed, 1003/1004 16 / 32-bit colour,
 *        1017..1020 Controller 1..4, 1039 Detailed configuration, 1035 the information text
 *   106  1 OK, 2 Cancel, 1040/1041 16 / 32-bit colour, 1042 Default, 1053 "Increase CPU
 *        priority level", 1054 "Disable FPS counter in title bar", 1055 "Disable pre-loading
 *        of battle data", 1058 the frame rate as text ("60.00"; OK clamps it to 30..180)
 *        The procedure also sets and reads an integer in control 1057, which the template
 *        does not have; where that value goes (0x93764c) is not traced.
 * The dialog procedure's WM_INITDIALOG sets the radio buttons from the loaded app.cfg (or
 * the first-start defaults), and its OK reads them back (1001, 1003, 1004), so the stored
 * choices reach the game through its own code. This file only changes what a user would:
 *   - u_DialogBoxParamA's launcher_choice() runs first: a first start's default full screen
 *     becomes windowed, and MBR_FULLSCREEN / MBR_COLOR_DEPTH override;
 *   - MBR_LAUNCHER and MBR_LAUNCHER_DETAIL: comma-separated control numbers to click in
 *     dialog 101 and 106 (a number in MBR_LAUNCHER_DETAIL opens 106 through button 1039).
 *   - MBR_GAME_SPEED: typed into 106's frame-rate field 1058, as a user would. */
#include "hle.h"
#include "hle_launcher.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ID_FRAME_RATE 1058 /* dialog 106's edit field */

static float cfg_rate(void) { uint32_t u = rd32(GAME_CFG_RATE); float f; memcpy(&f, &u, 4); return f; }

/* Radio pairs (each an auto radio group of two) of dialogs 101 and 106. */
static const uint16_t radio_pairs[][2] = {
    { 1001, 1002 }, /* 101: full screen / windowed */
    { 1003, 1004 }, /* 101: 16 / 32-bit colour */
    { 1040, 1041 }, /* 106: 16 / 32-bit colour */
};

/* What a mouse click on the control does: a radio checks itself and clears its partner, a
 * check box toggles, anything else is a push button and sends WM_COMMAND. */
static void click(uint32_t id)
{
    for (size_t i = 0; i < sizeof radio_pairs / sizeof radio_pairs[0]; i++)
        for (int k = 0; k < 2; k++)
            if (radio_pairs[i][k] == id) {
                hle_dlg_set_checked(radio_pairs[i][k], 1);
                hle_dlg_set_checked(radio_pairs[i][!k], 0);
                return;
            }
    if (id >= 1053 && id <= 1055) {   /* 106's three check boxes */
        hle_dlg_set_checked(id, !hle_dlg_checked(id));
        return;
    }
    hle_dlg_command(id);
}

static void click_list(const char *var, const char *what)
{
    const char *v = getenv(var);
    if (!v || !*v) return;
    char buf[256];
    snprintf(buf, sizeof buf, "%s", v);
    for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
        uint32_t id = (uint32_t)strtoul(tok, NULL, 10);
        if (!id) continue;
        hle_log("  %s: click %u (%s)\n", what, id, var);
        click(id);
    }
}

static const char *env_set(const char *var) /* set and not empty */
{
    const char *v = getenv(var);
    return v && *v ? v : NULL;
}

static const char *game_speed(void) { return env_set("MBR_GAME_SPEED"); }

void hle_launcher_dialog(uint32_t tmpl)
{
    if (tmpl == 101) {
        hle_log("  launcher: as loaded: %s, %s\n", hle_dlg_checked(1001) ? "full screen" : hle_dlg_checked(1002) ? "windowed" : "no screen mode",
                hle_dlg_checked(1003) ? "16-bit colour" : hle_dlg_checked(1004) ? "32-bit colour" : "no colour depth");
        click_list("MBR_LAUNCHER", "launcher");
        if (game_speed() || env_set("MBR_LAUNCHER_DETAIL")) {
            hle_log("  launcher: opening Detailed configuration\n");
            click(1039); /* runs dialog 106 to its end; hle_launcher_dialog(106) below */
            hle_log("  launcher: frame rate as stored: %.2f\n", (double)cfg_rate());
        }
    } else if (tmpl == 106) {
        click_list("MBR_LAUNCHER_DETAIL", "detail");
        if (game_speed()) {
            hle_log("  detail: frame rate %s (MBR_GAME_SPEED)\n", game_speed());
            hle_dlg_set_text(ID_FRAME_RATE, game_speed());
        }
    }
}

/* Frames per second the game runs at: what the detail dialog stored, 60 before the config is
 * loaded. */
double hle_game_rate(void)
{
    float r = cfg_rate();
    return r >= 30.0f && r <= 180.0f ? (double)r : 60.0;
}
