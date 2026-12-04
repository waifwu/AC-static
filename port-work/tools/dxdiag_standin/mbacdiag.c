/* mbacdiag: a stand-in for the DxDiag provider (dxdiagn.dll), for the Game Porting Toolkit prefix.
 *
 * The patched mbacPC.exe (Ver.1.03A) fills the text box of its Startup Menu from DxDiag and
 * dereferences a null pointer when any step of that fails. In the Game Porting Toolkit Wine the
 * real provider's Initialize fails, because sound has to be off there and its DirectShow part
 * cannot list audio devices. This DLL answers the game's queries and nothing else:
 *
 *   CoCreateInstance(CLSID_DxDiagProvider) -> Initialize -> GetRootContainer
 *   root: GetChildContainer("DxDiag_SystemInfo"), GetChildContainer("DxDiag_DisplayDevices")
 *   display devices: EnumChildContainerNames(0) -> GetChildContainer(that name)
 *   GetProp(name) for the nine strings in the tables below, each expected as VT_BSTR
 *
 * The game only shows the strings (it appends them to one 2000-byte text buffer), so they are
 * kept short and plain ASCII. Every object is static: AddRef and Release do nothing.
 *
 * Build:   tools/dxdiag_standin/build.sh
 * Install: tools/dxdiag_standin/install.sh (copies it to the game folder and points the 32-bit
 *          registration of CLSID_DxDiagProvider at it; "install.sh undo" puts Wine's back)
 */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <ole2.h>
#include <dxdiag.h>
#include <stdio.h>
#include <wchar.h>

enum { C_ROOT, C_SYSTEM, C_DISPLAYS, C_DISPLAY0, C_COUNT };

typedef struct {
    IDxDiagContainer iface;
    int kind;
} Container;

static const IDxDiagContainerVtbl container_vtbl;
static Container containers[C_COUNT] = {
    { { (IDxDiagContainerVtbl *)&container_vtbl }, C_ROOT },
    { { (IDxDiagContainerVtbl *)&container_vtbl }, C_SYSTEM },
    { { (IDxDiagContainerVtbl *)&container_vtbl }, C_DISPLAYS },
    { { (IDxDiagContainerVtbl *)&container_vtbl }, C_DISPLAY0 },
};

static const WCHAR *const child_names[C_COUNT][3] = {
    [C_ROOT]     = { L"DxDiag_SystemInfo", L"DxDiag_DisplayDevices", NULL },
    [C_DISPLAYS] = { L"0", NULL },
};
static const int child_kinds[C_COUNT][2] = {
    [C_ROOT]     = { C_SYSTEM, C_DISPLAYS },
    [C_DISPLAYS] = { C_DISPLAY0 },
};
static const WCHAR *const prop_names[C_COUNT][6] = {
    [C_SYSTEM]   = { L"szOSExLongEnglish", L"szDirectXVersionLongEnglish", L"szPhysicalMemoryEnglish",
                     L"szProcessorEnglish", NULL },
    [C_DISPLAY0] = { L"szDescription", L"szDisplayMemoryEnglish", L"szDisplayModeEnglish",
                     L"szDriverVersion", L"szDriverName", NULL },
};

static int count(const WCHAR *const *names)
{
    int n = 0;
    while (names[n]) n++;
    return n;
}

static void reg_string(const WCHAR *key, const WCHAR *value, WCHAR *out, DWORD chars)
{
    DWORD bytes = (chars - 1) * sizeof(WCHAR);
    out[0] = 0;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, value, RRF_RT_REG_SZ, NULL, out, &bytes) != ERROR_SUCCESS)
        lstrcpyW(out, L"unknown");
    out[chars - 1] = 0;
}

static void prop_value(int kind, int index, WCHAR *out, DWORD chars)
{
    lstrcpyW(out, L"unknown");
    if (kind == C_SYSTEM) {
        if (index == 0) {
            WCHAR name[96];
            OSVERSIONINFOW v = { sizeof v };
            reg_string(L"Software\\Microsoft\\Windows NT\\CurrentVersion", L"ProductName", name, 96);
            GetVersionExW(&v);
            swprintf(out, chars, L"%ls (%lu.%lu, Build %lu)", name, v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
        } else if (index == 1) {
            /* What Wine's own provider reports. */
            lstrcpyW(out, L"DirectX 9.0c (4.09.0000.0904)");
        } else if (index == 2) {
            MEMORYSTATUSEX m = { sizeof m };
            if (GlobalMemoryStatusEx(&m))
                swprintf(out, chars, L"%luMB RAM", (unsigned long)(m.ullTotalPhys >> 20));
        } else if (index == 3) {
            reg_string(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString", out, 96);
        }
    } else if (kind == C_DISPLAY0) {
        if (index == 0) {
            DISPLAY_DEVICEW d = { sizeof d };
            if (EnumDisplayDevicesW(NULL, 0, &d, 0)) {
                d.DeviceString[95] = 0;
                lstrcpyW(out, d.DeviceString);
            }
        } else if (index == 2) {
            DEVMODEW m = { .dmSize = sizeof m };
            if (EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &m))
                swprintf(out, chars, L"%lu x %lu (%lu bit) (%luHz)", m.dmPelsWidth, m.dmPelsHeight,
                         m.dmBitsPerPel, m.dmDisplayFrequency);
        } else if (index == 4) {
            lstrcpyW(out, L"mbacdiag stand-in");
        }
        /* Display memory (1) and driver version (3) are not looked up: "unknown". */
    }
    out[chars - 1] = 0;
}

static HRESULT WINAPI container_QueryInterface(IDxDiagContainer *iface, REFIID riid, void **out)
{
    if (!out) return E_INVALIDARG;
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IDxDiagContainer)) {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI container_AddRef(IDxDiagContainer *iface) { return 1; }
static ULONG WINAPI container_Release(IDxDiagContainer *iface) { return 1; }

static HRESULT enum_name(const WCHAR *const *names, DWORD index, WCHAR *out, DWORD chars)
{
    if (!out || !chars) return E_INVALIDARG;
    if (index >= (DWORD)count(names)) return E_INVALIDARG;
    lstrcpynW(out, names[index], chars);
    return (DWORD)lstrlenW(names[index]) < chars ? S_OK : DXDIAG_E_INSUFFICIENT_BUFFER;
}

static HRESULT WINAPI container_GetNumberOfChildContainers(IDxDiagContainer *iface, DWORD *n)
{
    if (!n) return E_INVALIDARG;
    *n = count(child_names[((Container *)iface)->kind]);
    return S_OK;
}

static HRESULT WINAPI container_EnumChildContainerNames(IDxDiagContainer *iface, DWORD index, LPWSTR out, DWORD chars)
{
    return enum_name(child_names[((Container *)iface)->kind], index, out, chars);
}

static HRESULT WINAPI container_GetChildContainer(IDxDiagContainer *iface, LPCWSTR name, IDxDiagContainer **out)
{
    int kind = ((Container *)iface)->kind;
    if (!name || !out) return E_INVALIDARG;
    *out = NULL;
    for (int i = 0; child_names[kind][i]; i++)
        if (!lstrcmpW(name, child_names[kind][i])) {
            *out = &containers[child_kinds[kind][i]].iface;
            return S_OK;
        }
    return E_INVALIDARG;
}

static HRESULT WINAPI container_GetNumberOfProps(IDxDiagContainer *iface, DWORD *n)
{
    if (!n) return E_INVALIDARG;
    *n = count(prop_names[((Container *)iface)->kind]);
    return S_OK;
}

static HRESULT WINAPI container_EnumPropNames(IDxDiagContainer *iface, DWORD index, LPWSTR out, DWORD chars)
{
    return enum_name(prop_names[((Container *)iface)->kind], index, out, chars);
}

static HRESULT WINAPI container_GetProp(IDxDiagContainer *iface, LPCWSTR name, VARIANT *out)
{
    int kind = ((Container *)iface)->kind;
    if (!name || !out) return E_INVALIDARG;
    for (int i = 0; prop_names[kind][i]; i++)
        if (!lstrcmpW(name, prop_names[kind][i])) {
            WCHAR text[160];
            prop_value(kind, i, text, 160);
            V_VT(out) = VT_BSTR;
            V_BSTR(out) = SysAllocString(text);
            return V_BSTR(out) ? S_OK : E_OUTOFMEMORY;
        }
    return E_INVALIDARG;
}

static const IDxDiagContainerVtbl container_vtbl = {
    container_QueryInterface, container_AddRef, container_Release,
    container_GetNumberOfChildContainers, container_EnumChildContainerNames, container_GetChildContainer,
    container_GetNumberOfProps, container_EnumPropNames, container_GetProp,
};

static HRESULT WINAPI provider_QueryInterface(IDxDiagProvider *iface, REFIID riid, void **out)
{
    if (!out) return E_INVALIDARG;
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IDxDiagProvider)) {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI provider_AddRef(IDxDiagProvider *iface) { return 1; }
static ULONG WINAPI provider_Release(IDxDiagProvider *iface) { return 1; }

static HRESULT WINAPI provider_Initialize(IDxDiagProvider *iface, DXDIAG_INIT_PARAMS *params)
{
    if (!params || params->dwSize != sizeof *params) return E_INVALIDARG;
    return S_OK;
}

static HRESULT WINAPI provider_GetRootContainer(IDxDiagProvider *iface, IDxDiagContainer **out)
{
    if (!out) return E_INVALIDARG;
    *out = &containers[C_ROOT].iface;
    return S_OK;
}

static const IDxDiagProviderVtbl provider_vtbl = {
    provider_QueryInterface, provider_AddRef, provider_Release, provider_Initialize, provider_GetRootContainer,
};
static IDxDiagProvider provider = { (IDxDiagProviderVtbl *)&provider_vtbl };

static HRESULT WINAPI factory_QueryInterface(IClassFactory *iface, REFIID riid, void **out)
{
    if (!out) return E_INVALIDARG;
    if (IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IClassFactory)) {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI factory_AddRef(IClassFactory *iface) { return 1; }
static ULONG WINAPI factory_Release(IClassFactory *iface) { return 1; }

static HRESULT WINAPI factory_CreateInstance(IClassFactory *iface, IUnknown *outer, REFIID riid, void **out)
{
    if (outer) return CLASS_E_NOAGGREGATION;
    return provider_QueryInterface(&provider, riid, out);
}

static HRESULT WINAPI factory_LockServer(IClassFactory *iface, BOOL lock) { return S_OK; }

static const IClassFactoryVtbl factory_vtbl = {
    factory_QueryInterface, factory_AddRef, factory_Release, factory_CreateInstance, factory_LockServer,
};
static IClassFactory factory = { (IClassFactoryVtbl *)&factory_vtbl };

HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void **out)
{
    if (!IsEqualGUID(clsid, &CLSID_DxDiagProvider)) {
        if (out) *out = NULL;
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    return factory_QueryInterface(&factory, riid, out);
}

/* Static objects that never count references: never say the DLL may go. */
HRESULT WINAPI DllCanUnloadNow(void) { return S_FALSE; }
