/* Direct3D 9: so far only the IDirect3D9 object, which describes adapters and display modes
 * and draws nothing. The game's Startup Menu fills its lists from it. IDirect3D9::CreateDevice
 * is where the graphics layer starts, and it does not exist yet: a method without an
 * implementation stops the run with its name.
 *
 * Slot order and argument sizes are those of d3d9.h (mingw-w64). */
#include "hle.h"

#include <stdio.h>
#include <string.h>

#define D3D "IDirect3D9"
#define M(name, bytes) { "COM", D3D "::" name, bytes, "", NULL }
#define MI(name, bytes, fn) { "COM", D3D "::" name, bytes, "", fn }

/* One adapter. Its answers are fixed, so that a run does not depend on the host's display:
 * the desktop is the screen GetSystemMetrics reports, and full-screen modes exist in the two
 * display formats the Startup Menu offers (16 and 32-bit colour). PROVISIONAL: which formats
 * and sizes the graphics layer really supports is decided when it is written. */
enum { FMT_A8R8G8B8 = 21, FMT_X8R8G8B8 = 22, FMT_R5G6B5 = 23, FMT_X1R5G5B5 = 24, FMT_A1R5G5B5 = 25, FMT_A4R4G4B4 = 26 };
#define D3DERR_INVALIDCALL 0x8876086Cu
#define D3DERR_NOTAVAILABLE 0x8876086Au
static const uint16_t modes[][2] = { { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1280, 960 } };
#define N_MODES (sizeof modes / sizeof modes[0])
static int display_format(uint32_t f) { return f == FMT_X8R8G8B8 || f == FMT_R5G6B5; }

static uint32_t d3d_GetAdapterCount(HleCtx *c) { (void)c; return 1; }
static uint32_t d3d_GetAdapterDisplayMode(HleCtx *c)
{
    if (ARG(1) != 0) return D3DERR_INVALIDCALL;
    wr32(ARG(2), 1470); wr32(ARG(2) + 4, 956); wr32(ARG(2) + 8, 60); wr32(ARG(2) + 12, FMT_X8R8G8B8);
    return 0;
}
static uint32_t d3d_GetAdapterModeCount(HleCtx *c)
{
    hle_log("  mode count for format %u\n", ARG(2));
    return ARG(1) == 0 && display_format(ARG(2)) ? (uint32_t)N_MODES : 0;
}
static uint32_t d3d_EnumAdapterModes(HleCtx *c)
{
    if (ARG(1) != 0 || ARG(3) >= N_MODES) return D3DERR_INVALIDCALL;
    if (!display_format(ARG(2))) return D3DERR_NOTAVAILABLE;
    wr32(ARG(4), modes[ARG(3)][0]); wr32(ARG(4) + 4, modes[ARG(3)][1]); wr32(ARG(4) + 8, 60); wr32(ARG(4) + 12, ARG(2));
    return 0;
}
static uint32_t d3d_CheckDeviceType(HleCtx *c)
{
    uint32_t type = ARG(2), display = ARG(3), back = ARG(4), windowed = ARG(5);
    int ok = ARG(1) == 0 && type == 1 /* HAL */ && display_format(display)
             && (back == display || (display == FMT_X8R8G8B8 && back == FMT_A8R8G8B8) || (windowed && back == 0));
    hle_log("  device type %u, display format %u, back buffer %u, %s: %s\n", type, display, back,
            windowed ? "windowed" : "full screen", ok ? "available" : "not available");
    return ok ? 0 : D3DERR_NOTAVAILABLE;
}
static uint32_t d3d_CheckDeviceFormat(HleCtx *c)
{
    uint32_t type = ARG(2), adapter_fmt = ARG(3), usage = ARG(4), rtype = ARG(5), fmt = ARG(6);
    int ok = ARG(1) == 0 && type == 1 && display_format(adapter_fmt)
             && (usage & ~1u) == 0   /* plain use or render target; no depth, dynamic or mipmap-generation asks yet */
             && (rtype == 1 || rtype == 3) /* surface, texture */
             && fmt >= FMT_A8R8G8B8 && fmt <= FMT_A4R4G4B4;
    hle_log("  format %u as resource type %u, usage %#x, on display format %u: %s\n", fmt, rtype, usage, adapter_fmt,
            ok ? "available" : "not available");
    return ok ? 0 : D3DERR_NOTAVAILABLE;
}
static uint32_t d3d_GetAdapterIdentifier(HleCtx *c)
{
    if (ARG(1) != 0) return D3DERR_INVALIDCALL;
    uint32_t p = ARG(3);   /* D3DADAPTER_IDENTIFIER9, 1100 bytes */
    memset(G2H(p), 0, 1100);
    gput_str(p, HLE_ADAPTER_DRIVER, 512);
    gput_str(p + 512, HLE_ADAPTER_DESCRIPTION, 512);
    gput_str(p + 1024, "\\\\.\\DISPLAY1", 32);
    wr32(p + 1056, 0); wr32(p + 1060, 0x00010000u);   /* DriverVersion 1.0.0.0 */
    return 0;                                          /* vendor, device, GUID, WHQL level: 0 */
}

/* D3DCAPS9 (304 bytes). The game keeps the block in its adapter record (0x68a0e0, +8), and the
 * only reader of that record's capabilities is the Startup Menu's information text (0x4451aa),
 * which prints the vertex and pixel shader versions (+0xc4, +0xcc). Nothing else is filled in:
 * every other field is 0 until the graphics layer exists and can answer for itself.
 * PROVISIONAL: shader version 0.0, since no shader support is planned (the game uses none). */
static uint32_t d3d_GetDeviceCaps(HleCtx *c)
{
    if (ARG(1) != 0 || ARG(2) != 1) return D3DERR_INVALIDCALL;
    uint32_t p = ARG(3);
    memset(G2H(p), 0, 304);
    wr32(p, 1);                      /* DeviceType: HAL */
    wr32(p + 0xc4, 0xFFFE0000u);     /* VertexShaderVersion 0.0 */
    wr32(p + 0xcc, 0xFFFF0000u);     /* PixelShaderVersion 0.0 */
    return 0;
}

static const HleDef d3d_methods[] = {
    { "COM", D3D "::QueryInterface", 12, "xgx", com_QueryInterface }, { "COM", D3D "::AddRef", 4, "", com_AddRef },
    { "COM", D3D "::Release", 4, "", com_Release },
    M("RegisterSoftwareDevice", 8), MI("GetAdapterCount", 4, d3d_GetAdapterCount),
    MI("GetAdapterIdentifier", 16, d3d_GetAdapterIdentifier), MI("GetAdapterModeCount", 12, d3d_GetAdapterModeCount),
    MI("EnumAdapterModes", 20, d3d_EnumAdapterModes), MI("GetAdapterDisplayMode", 12, d3d_GetAdapterDisplayMode),
    MI("CheckDeviceType", 24, d3d_CheckDeviceType), MI("CheckDeviceFormat", 28, d3d_CheckDeviceFormat),
    M("CheckDeviceMultiSampleType", 28),
    M("CheckDepthStencilMatch", 24), M("CheckDeviceFormatConversion", 20), MI("GetDeviceCaps", 16, d3d_GetDeviceCaps),
    M("GetAdapterMonitor", 8), M("CreateDevice", 28),
};
static ComClass cls_d3d = { D3D, d3d_methods, sizeof d3d_methods / sizeof d3d_methods[0], NULL, 0 };

uint32_t hle_Direct3DCreate9(HleCtx *c)
{
    if (ARG(0) != 31 && ARG(0) != 32) hle_log("  Direct3DCreate9: SDK version %u (the 9.0 SDKs pass 31 or 32)\n", ARG(0));
    return com_new(&cls_d3d, 0);
}
