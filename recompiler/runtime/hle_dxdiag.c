/* DxDiag, as far as the game's Startup Menu asks (its dialog procedure, around 0x420040).
 *
 * The menu shows a "system information" text. To build it the game creates a DxDiagProvider,
 * walks to DxDiag_SystemInfo and to the first child of DxDiag_DisplayDevices, and reads nine
 * string properties, appending each to a 2000-byte buffer at 0x7eedb8. It checks none of the
 * results: a failure anywhere ends in a null dereference at 0x41ffea, which is what happens
 * under a Wine whose dxdiagn.dll is missing (port-work/tools/dxdiag_standin/ is the stand-in
 * for that case, and the model for this file).
 *
 * The answers are fixed and describe the machine the runtime presents, not the host: the
 * Windows version of GetVersionExA, the memory of GlobalMemoryStatus, the CPU of hle_cpuid
 * and the display adapter of hle_d3d9.c. A name the game does not ask for stops the run. */
#include "hle.h"

#include <stdio.h>
#include <string.h>

enum { C_ROOT, C_SYSTEM, C_DISPLAYS, C_DISPLAY0, C_KINDS };
static const char *const child_names[C_KINDS][3] = {
    [C_ROOT] = { "DxDiag_SystemInfo", "DxDiag_DisplayDevices", NULL },
    [C_DISPLAYS] = { "0", NULL },
};
static const int child_kind[C_KINDS][2] = { [C_ROOT] = { C_SYSTEM, C_DISPLAYS }, [C_DISPLAYS] = { C_DISPLAY0 } };
static const struct { int kind; const char *name, *value; } props[] = {
    { C_SYSTEM, "szOSExLongEnglish", "Windows 8 (6.2, Build 9200)" },
    { C_SYSTEM, "szDirectXVersionLongEnglish", "DirectX 9.0c (4.09.0000.0904)" },
    { C_SYSTEM, "szPhysicalMemoryEnglish", "2048MB RAM" },
    { C_SYSTEM, "szProcessorEnglish", "GenuineIntel x86 Family 6 Model 12 Stepping 0" },
    { C_DISPLAY0, "szDescription", HLE_ADAPTER_DESCRIPTION },
    { C_DISPLAY0, "szDisplayMemoryEnglish", "256.0 MB" },
    { C_DISPLAY0, "szDisplayModeEnglish", "1470 x 956 (32 bit) (60Hz)" },   /* GetSystemMetrics' screen */
    { C_DISPLAY0, "szDriverVersion", HLE_ADAPTER_DRIVER_VERSION },
    { C_DISPLAY0, "szDriverName", HLE_ADAPTER_DRIVER },
};

static void wide_to_ascii(uint32_t w, char *out, size_t n)
{
    size_t i = 0;
    for (; w && i < n - 1; i++) {
        uint16_t ch = rd16(w + 2 * (uint32_t)i);
        if (!ch) break;
        out[i] = ch < 0x80 ? (char)ch : '?';
    }
    out[i] = 0;
}

static uint32_t put_wide(uint32_t dst, uint32_t chars, const char *s)
{
    size_t n = strlen(s);
    if (n + 1 > chars) return 0x800700EAu; /* HRESULT of ERROR_MORE_DATA, as DxDiag returns */
    for (size_t i = 0; i <= n; i++) wr16(dst + 2 * (uint32_t)i, (uint8_t)s[i]);
    return 0;
}

static ComClass cls_container;
static uint32_t new_container(int kind)
{
    uint32_t o = com_new(&cls_container, 4);
    wr32(com_extra(o), (uint32_t)kind);
    return o;
}
static int kind_of(uint32_t self) { return (int)rd32(com_extra(self)); }
static int n_children(int kind) { int n = 0; while (n < 2 && child_names[kind][n]) n++; return n; }
static int n_props(int kind) { int n = 0; for (size_t i = 0; i < sizeof props / sizeof props[0]; i++) n += props[i].kind == kind; return n; }

static uint32_t dc_GetNumberOfChildContainers(HleCtx *c) { wr32(ARG(1), (uint32_t)n_children(kind_of(ARG(0)))); return 0; }
static uint32_t dc_EnumChildContainerNames(HleCtx *c)
{
    int kind = kind_of(ARG(0));
    if ((int)ARG(1) >= n_children(kind)) return 0x80070057u; /* E_INVALIDARG */
    return put_wide(ARG(2), ARG(3), child_names[kind][ARG(1)]);
}
static uint32_t dc_GetChildContainer(HleCtx *c)
{
    int kind = kind_of(ARG(0));
    char name[80];
    wide_to_ascii(ARG(1), name, sizeof name);
    for (int i = 0; i < n_children(kind); i++)
        if (strcmp(name, child_names[kind][i]) == 0) {
            wr32(ARG(2), new_container(child_kind[kind][i]));
            hle_log("  DxDiag container \"%s\"\n", name);
            return 0;
        }
    char why[160];
    snprintf(why, sizeof why, "DxDiag: the game asked for a container this runtime does not have: \"%s\"", name);
    hle_stop(why);
}
static uint32_t dc_GetNumberOfProps(HleCtx *c) { wr32(ARG(1), (uint32_t)n_props(kind_of(ARG(0)))); return 0; }
static uint32_t dc_EnumPropNames(HleCtx *c)
{
    int kind = kind_of(ARG(0)), k = 0;
    for (size_t i = 0; i < sizeof props / sizeof props[0]; i++)
        if (props[i].kind == kind && k++ == (int)ARG(1)) return put_wide(ARG(2), ARG(3), props[i].name);
    return 0x80070057u;
}
static uint32_t dc_GetProp(HleCtx *c)
{
    int kind = kind_of(ARG(0));
    char name[80];
    wide_to_ascii(ARG(1), name, sizeof name);
    for (size_t i = 0; i < sizeof props / sizeof props[0]; i++)
        if (props[i].kind == kind && strcmp(name, props[i].name) == 0) {
            memset(G2H(ARG(2)), 0, 16);
            wr16(ARG(2), 8);                         /* VT_BSTR; the game calls VariantClear on it */
            wr32(ARG(2) + 8, hle_bstr(props[i].value));
            hle_log("  DxDiag %s = \"%s\"\n", name, props[i].value);
            return 0;
        }
    char why[160];
    snprintf(why, sizeof why, "DxDiag: the game asked for a property this runtime does not have: \"%s\"", name);
    hle_stop(why);
}

#define DC "IDxDiagContainer"
static const HleDef container_methods[] = {
    { "COM", DC "::QueryInterface", 12, "xgx", com_QueryInterface }, { "COM", DC "::AddRef", 4, "", com_AddRef },
    { "COM", DC "::Release", 4, "", com_Release },
    { "COM", DC "::GetNumberOfChildContainers", 8, "", dc_GetNumberOfChildContainers },
    { "COM", DC "::EnumChildContainerNames", 16, "", dc_EnumChildContainerNames },
    { "COM", DC "::GetChildContainer", 12, "xw", dc_GetChildContainer },
    { "COM", DC "::GetNumberOfProps", 8, "", dc_GetNumberOfProps },
    { "COM", DC "::EnumPropNames", 16, "", dc_EnumPropNames },
    { "COM", DC "::GetProp", 12, "xw", dc_GetProp },
};
static ComClass cls_container = { DC, container_methods, sizeof container_methods / sizeof container_methods[0], NULL, 0 };

static uint32_t dp_Initialize(HleCtx *c)
{
    /* DXDIAG_INIT_PARAMS: size, version (0x6f = DXDIAG_DX9_SDK_VERSION), allow WHQL, reserved */
    if (rd32(ARG(1)) != 16 || rd32(ARG(1) + 4) != 0x6f) return 0x80070057u;
    return 0;
}
static uint32_t dp_GetRootContainer(HleCtx *c) { wr32(ARG(1), new_container(C_ROOT)); return 0; }

#define DP "IDxDiagProvider"
static const HleDef provider_methods[] = {
    { "COM", DP "::QueryInterface", 12, "xgx", com_QueryInterface }, { "COM", DP "::AddRef", 4, "", com_AddRef },
    { "COM", DP "::Release", 4, "", com_Release },
    { "COM", DP "::Initialize", 8, "", dp_Initialize },
    { "COM", DP "::GetRootContainer", 8, "", dp_GetRootContainer },
};
static ComClass cls_provider = { DP, provider_methods, sizeof provider_methods / sizeof provider_methods[0], NULL, 0 };

/* CoCreateInstance(CLSID_DxDiagProvider, ..., IID_IDxDiagProvider, out) */
uint32_t hle_dxdiag_create(uint32_t riid, uint32_t out)
{
    if (!guid_eq(riid, "{9c6b4cb0-23f8-49cc-a3ed-45a55000a6d2}")) { wr32(out, 0); return 0x80004002u; } /* E_NOINTERFACE */
    wr32(out, com_new(&cls_provider, 0));
    return 0;
}
