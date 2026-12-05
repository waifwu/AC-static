/* ADVAPI32, OLE32, WINMM, DSOUND and DINPUT8/DINPUT HLE (Direct3D 9: hle_d3d9.c, hle_d3d9_device.c).
 * COM interfaces are listed slot by slot; a slot without an implementation is a
 * logged stub that returns 0 and is reported at the end of the run. */
#include "hle.h"
#include "layout.h"
#include "hle_gfx.h"
#include "hle_thread.h"
#include "hle_input.h"

#include "hle_dshow.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <ctype.h>
#include <unistd.h>

static uint32_t ok0(HleCtx *c) { (void)c; return 0; }

/* ------------------------------------------------------------------ ADVAPI32 */
#define HKEY_APP_PATHS 0x00000100u
static uint32_t a_RegOpenKeyExA(HleCtx *c)
{
    const char *sub = gstr(ARG(1));
    if (strcasestr(sub, "App Paths\\MeltyBlood")) { wr32(ARG(4), HKEY_APP_PATHS); return 0; }
    return 2; /* ERROR_FILE_NOT_FOUND */
}

static uint32_t a_RegQueryValueExA(HleCtx *c)
{
    if (ARG(0) != HKEY_APP_PATHS) return 2;
    const char *name = gstr(ARG(1));
    const char *base = getenv("MBR_BASE_GAME_GUEST_DIR");
    const char *v = strcasecmp(name, "Path") == 0 ? (base ? base : "C:\\Games\\MeltyBlood") : NULL;
    if (!v) return 2;
    uint32_t need = (uint32_t)strlen(v) + 1;
    if (ARG(3)) wr32(ARG(3), 1); /* REG_SZ */
    if (ARG(5)) {
        uint32_t have = rd32(ARG(5));
        wr32(ARG(5), need);
        if (ARG(4) && have < need) return 234; /* ERROR_MORE_DATA */
    }
    if (ARG(4)) gput_str(ARG(4), v, need);
    return 0;
}

static uint32_t a_RegCloseKey(HleCtx *c) { (void)c; return 0; }

/* RegOpenKeyA: only the exe's D3DX calls it (0x465c47, 0x465cc8), looking for values that
 * switch its CPU-specific maths off. No such key: the normal case on any machine. */
static uint32_t a_RegOpenKeyA(HleCtx *c) { (void)c; return 2; /* ERROR_FILE_NOT_FOUND */ }

/* The user and computer name. The game's registration check reads the first byte of each
 * (0x40bf40, see the README). MBR_USER_NAME / MBR_COMPUTER_NAME set them. Otherwise the
 * native build answers as the Windows installation it was given would: the user is the one
 * profile folder of MBR_DRIVE_C (users\<name>, which is who the game ran as under Wine),
 * the computer is the host's name as Wine reports it. No name is written into the source. */
#if !defined(__EMSCRIPTEN__)
#include <dirent.h>
static int drive_user(char *out, size_t n)
{
    char dir[1100];
    snprintf(dir, sizeof dir, "%s/users", hle_config()->drive_c);
    DIR *d = opendir(dir);
    if (!d) return 0;
    int found = 0;
    for (struct dirent *e; (e = readdir(d));) {
        if (e->d_name[0] == '.' || strcasecmp(e->d_name, "Public") == 0 || e->d_type != DT_DIR) continue;
        if (found++ == 0) snprintf(out, n, "%s", e->d_name);
    }
    closedir(d);
    return found == 1;   /* several profiles: no way to tell which, fall back */
}
#endif
static const char *host_name(int computer)
{
    static char user[64], comp[16];
    char *out = computer ? comp : user;
    size_t cap = computer ? sizeof comp : sizeof user;
    if (out[0]) return out;
    const char *e = getenv(computer ? "MBR_COMPUTER_NAME" : "MBR_USER_NAME");
#if !defined(__EMSCRIPTEN__)
    char buf[256] = "";
    if (!e || !*e) {
        if (computer) { if (gethostname(buf, sizeof buf - 1) == 0) e = buf; }
        else e = drive_user(buf, sizeof buf) ? buf : getenv("USER");
    }
#endif
    if (!e || !*e) e = computer ? "PC" : "user";
    size_t n = 0;
    for (; e[n] && n < cap - 1 && !(computer && e[n] == '.'); n++)
        out[n] = computer ? (char)toupper((unsigned char)e[n]) : e[n];   /* a NetBIOS name: upper case, no domain */
    out[n] = 0;
    return out;
}
static uint32_t name_out(HleCtx *c, const char *v, int count_nul)
{
    uint32_t need = (uint32_t)strlen(v) + 1, have = rd32(ARG(1));
    if (have < need) { wr32(ARG(1), need); g_last_error = count_nul ? 122 : 111; return 0; } /* INSUFFICIENT_BUFFER / BUFFER_OVERFLOW */
    gput_str(ARG(0), v, need);
    wr32(ARG(1), count_nul ? need : need - 1);   /* GetUserName counts the NUL, GetComputerName does not */
    return 1;
}
static uint32_t a_GetUserNameA(HleCtx *c) { return name_out(c, host_name(0), 1); }
uint32_t hle_GetComputerNameA(HleCtx *c) { return name_out(c, host_name(1), 0); }

/* ------------------------------------------------------------------ OLEAUT32 */
/* VARIANT: +0 vt (16 bits), +8 value. A BSTR points at its characters; its byte length is the
 * dword in front, which is where the block from hle_bstr starts. */
uint32_t hle_bstr(const char *s)
{
    uint32_t n = (uint32_t)strlen(s), p = hle_heap_alloc(4 + 2 * n + 2, 1);
    wr32(p, 2 * n);
    for (uint32_t i = 0; i < n; i++) wr16(p + 4 + 2 * i, (uint8_t)s[i]);
    return p + 4;
}
static uint32_t v_VariantInit(HleCtx *c) { wr16(ARG(0), 0); return 0; }
static uint32_t v_VariantClear(HleCtx *c)
{
    uint32_t v = ARG(0), vt = rd16(v);
    if (vt == 8 && rd32(v + 8)) hle_heap_free(rd32(v + 8) - 4);   /* VT_BSTR */
    else if (vt > 23 || vt == 9 || vt == 13) hle_stop("VariantClear of a type that needs more than a free");
    wr16(v, 0);
    return 0;
}

/* ------------------------------------------------------------------ WINMM */
static uint32_t w_timeGetTime(HleCtx *c)
{
    (void)c;
    return 5000000u + (uint32_t)(hle_clock() * 1000.0); /* guest clock (hle_thread.c) */
}

/* ------------------------------------------------------------------ generic COM object */
#define QI_ADDREF_RELEASE(I) { "COM", I "::QueryInterface", 12, "xgx", com_QueryInterface }, \
    { "COM", I "::AddRef", 4, "", com_AddRef }, { "COM", I "::Release", 4, "", com_Release }
#define M(I, name, bytes) { "COM", I "::" name, bytes, "", NULL }
#define MI(I, name, bytes, fn) { "COM", I "::" name, bytes, "", fn }

/* ------------------------------------------------------------------ OLE32 */
static uint32_t o_CoCreateInstance(HleCtx *c)
{
    char g1[40], g2[40];
    guid_str(ARG(0), g1);
    guid_str(ARG(3), g2);
    if (guid_eq(ARG(0), "{e436ebb3-524f-11ce-9f53-0020af0ba770}")) return hle_dshow_create(ARG(3), ARG(4)); /* hle_dshow.c */
    if (guid_eq(ARG(0), "{a65b8071-3bfe-4213-9a5b-491da4461ca7}")) return hle_dxdiag_create(ARG(3), ARG(4)); /* hle_dxdiag.c */
    /* An object whose every method returns 0 without filling anything in would send the game
     * on with garbage, so an unknown class fails like an unregistered one. */
    hle_log("  CoCreateInstance %s %s: no such class here\n", g1, g2);
    if (ARG(4)) wr32(ARG(4), 0);
    return 0x80040154u; /* REGDB_E_CLASSNOTREG */
}

/* ------------------------------------------------------------------ DINPUT8 */
static uint32_t di_CreateDevice(HleCtx *c);
/* extra bytes of a device object: +0 kind (1 keyboard, 2 mouse, 3 joystick (hle_input.c), 0 other), +4 joystick */
static uint32_t did_GetDeviceState(HleCtx *c)
{
    uint32_t n = ARG(1), out = ARG(2);
    if (rd32(com_extra(ARG(0))) == 3) { hle_input_joy_state((int)rd32(com_extra(ARG(0)) + 4), out, n); return 0; }
    memset(G2H(out), 0, n);
    if (rd32(com_extra(ARG(0))) == 1 && n == 256) {
        const uint8_t *k = hle_input_keys();
        for (int i = 0; i < 256; i++)
            if (k[i]) wr8(out + (uint32_t)i, 0x80);
    }
    return 0;
}
static uint32_t did_SetProperty(HleCtx *c)
{
    if (rd32(com_extra(ARG(0))) == 3) hle_input_joy_property((int)rd32(com_extra(ARG(0)) + 4), ARG(1), ARG(2));
    return 0;
}
static uint32_t did_EnumObjects(HleCtx *c)
{
    if (rd32(com_extra(ARG(0))) != 3) hle_stop("IDirectInputDevice8A::EnumObjects on a device that is not a joystick is not implemented");
    return hle_input_joy_objects((int)rd32(com_extra(ARG(0)) + 4), ARG(1), ARG(2), ARG(3));
}
static uint32_t did_GetDeviceData(HleCtx *c) { if (ARG(3)) wr32(ARG(3), 0); return 0; }

#define DI8 "IDirectInput8A"
static const HleDef di8_methods[] = {
    QI_ADDREF_RELEASE(DI8),
    MI(DI8, "CreateDevice", 16, di_CreateDevice), MI(DI8, "EnumDevices", 20, hle_input_EnumDevices), M(DI8, "GetDeviceStatus", 8),
    M(DI8, "RunControlPanel", 12), M(DI8, "Initialize", 12), M(DI8, "FindDevice", 16),
    M(DI8, "EnumDevicesBySemantics", 24), M(DI8, "ConfigureDevices", 20),
};
static ComClass cls_di8 = { DI8, di8_methods, sizeof di8_methods / sizeof di8_methods[0], NULL, 0 };

#define DID "IDirectInputDevice8A"
static const HleDef did8_methods[] = {
    QI_ADDREF_RELEASE(DID),
    M(DID, "GetCapabilities", 8), MI(DID, "EnumObjects", 16, did_EnumObjects), M(DID, "GetProperty", 12), MI(DID, "SetProperty", 12, did_SetProperty),
    MI(DID, "Acquire", 4, ok0), MI(DID, "Unacquire", 4, ok0), MI(DID, "GetDeviceState", 12, did_GetDeviceState),
    MI(DID, "GetDeviceData", 20, did_GetDeviceData), MI(DID, "SetDataFormat", 8, ok0),
    M(DID, "SetEventNotification", 8), MI(DID, "SetCooperativeLevel", 12, ok0), M(DID, "GetObjectInfo", 16),
    M(DID, "GetDeviceInfo", 8), M(DID, "RunControlPanel", 12), M(DID, "Initialize", 16), M(DID, "CreateEffect", 20),
    M(DID, "EnumEffects", 16), M(DID, "GetEffectInfo", 12), M(DID, "GetForceFeedbackState", 8),
    M(DID, "SendForceFeedbackCommand", 8), M(DID, "EnumCreatedEffectObjects", 16), M(DID, "Escape", 8),
    MI(DID, "Poll", 4, ok0), M(DID, "SendDeviceData", 20), M(DID, "EnumEffectsInFile", 20),
    M(DID, "WriteEffectToFile", 20), M(DID, "BuildActionMap", 16), M(DID, "SetActionMap", 16), M(DID, "GetImageInfo", 8),
};
static ComClass cls_did8 = { DID, did8_methods, sizeof did8_methods / sizeof did8_methods[0], NULL, 0 };

static uint32_t di_CreateDevice(HleCtx *c)
{
    char g[40];
    guid_str(ARG(1), g);
    uint32_t dev = com_new(&cls_did8, 16);
    uint32_t kind = strcasecmp(g, "{6f1d2b61-d5a0-11cf-bfc7-444553540000}") == 0 ? 1
                  : strcasecmp(g, "{6f1d2b60-d5a0-11cf-bfc7-444553540000}") == 0 ? 2 : 0;
    int joy = hle_input_joy_of_guid(ARG(1));
    if (joy >= 0) { kind = 3; wr32(com_extra(dev) + 4, (uint32_t)joy); }
    wr32(com_extra(dev), kind);
    hle_log("  device %s -> %08x%s\n", g, dev, kind == 1 ? " (keyboard)" : kind == 2 ? " (mouse)" : kind == 3 ? " (joystick)" : "");
    wr32(ARG(2), dev);
    return 0;
}

static uint32_t i_DirectInput8Create(HleCtx *c)
{
    wr32(ARG(3), com_new(&cls_di8, 0));
    return 0;
}

/* ------------------------------------------------------------------ DSOUND: hle_dsound.c */
uint32_t snd_DirectSoundCreate8(HleCtx *c);

/* ------------------------------------------------------------------ table */
const HleDef hle_misc[] = {
    { "ADVAPI32.DLL", "RegOpenKeyExA", -1, "xsxxx", a_RegOpenKeyExA },
    { "ADVAPI32.DLL", "RegQueryValueExA", -1, "xsxxxx", a_RegQueryValueExA },
    { "ADVAPI32.DLL", "RegCloseKey", -1, "", a_RegCloseKey },
    { "ADVAPI32.DLL", "RegOpenKeyA", -1, "xsx", a_RegOpenKeyA },
    { "ADVAPI32.DLL", "GetUserNameA", -1, "", a_GetUserNameA },
    { "KERNEL32.DLL", "GetComputerNameA", -1, "", hle_GetComputerNameA },
    { "OLEAUT32.DLL", "VariantInit", -1, "", v_VariantInit },
    { "OLEAUT32.DLL", "VariantClear", -1, "", v_VariantClear },
    { "WINMM.DLL", "timeGetTime", -1, "", w_timeGetTime },
    { "OLE32.DLL", "CoInitialize", -1, "", ok0 },
    { "OLE32.DLL", "CoUninitialize", -1, "", ok0 },
    { "OLE32.DLL", "CoCreateInstance", -1, "gxxgx", o_CoCreateInstance },
    { "DINPUT8.DLL", "DirectInput8Create", -1, "xxgxx", i_DirectInput8Create },
    { "DSOUND.DLL", "DirectSoundCreate8", -1, "gxx", snd_DirectSoundCreate8 },
    { "D3D9.DLL", "Direct3DCreate9", -1, "", hle_Direct3DCreate9 },
    { "DINPUT.DLL", "DirectInputCreateA", 16, "xxxx", NULL },
};
const size_t hle_misc_count = sizeof hle_misc / sizeof hle_misc[0];
