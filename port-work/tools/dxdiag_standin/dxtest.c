/* dxtest: ask DxDiag the same questions, in the same order, as the Startup Menu of the patched
 * mbacPC.exe (its code at 0x420040 and 0x41ffb0), and print each step's result. Exit code 0 only
 * if every step the game cannot survive without succeeded.
 *
 * Build: tools/dxdiag_standin/build.sh        Run: tools/dxdiag_standin/install.sh test
 */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <ole2.h>
#include <dxdiag.h>
#include <stdio.h>

static int get(IDxDiagContainer *c, const WCHAR *name)
{
    VARIANT v;
    char text[256] = "";
    VariantInit(&v);
    HRESULT hr = IDxDiagContainer_GetProp(c, name, &v);
    if (hr >= 0 && V_VT(&v) == VT_BSTR) WideCharToMultiByte(CP_ACP, 0, V_BSTR(&v), -1, text, sizeof text, NULL, NULL);
    printf("  %-28ls hr=%08lx vt=%d \"%s\"\n", name, (unsigned long)hr, hr >= 0 ? V_VT(&v) : -1, text);
    if (hr >= 0) VariantClear(&v);
    return hr >= 0;
}

int main(void)
{
    IDxDiagProvider *prov = NULL;
    IDxDiagContainer *root = NULL, *sys = NULL, *disp = NULL, *dev = NULL;
    DXDIAG_INIT_PARAMS p = { sizeof p, DXDIAG_DX9_SDK_VERSION, FALSE, NULL };
    WCHAR name[256] = L"";
    HRESULT hr;

#define STEP(what, call) hr = (call); printf("%-46s hr=%08lx\n", what, (unsigned long)hr); if (hr < 0) return 1
    STEP("CoInitialize", CoInitialize(NULL));
    STEP("CoCreateInstance(CLSID_DxDiagProvider)", CoCreateInstance(&CLSID_DxDiagProvider, NULL, CLSCTX_INPROC_SERVER, &IID_IDxDiagProvider, (void **)&prov));
    STEP("Initialize", IDxDiagProvider_Initialize(prov, &p));
    STEP("GetRootContainer", IDxDiagProvider_GetRootContainer(prov, &root));
    STEP("GetChildContainer(DxDiag_SystemInfo)", IDxDiagContainer_GetChildContainer(root, L"DxDiag_SystemInfo", &sys));
    STEP("GetChildContainer(DxDiag_DisplayDevices)", IDxDiagContainer_GetChildContainer(root, L"DxDiag_DisplayDevices", &disp));
    STEP("EnumChildContainerNames(0)", IDxDiagContainer_EnumChildContainerNames(disp, 0, name, 256));
    printf("  first display device: \"%ls\"\n", name);
    STEP("GetChildContainer(that name)", IDxDiagContainer_GetChildContainer(disp, name, &dev));

    int ok = 0;
    ok += get(sys, L"szDirectXVersionLongEnglish");
    ok += get(sys, L"szOSExLongEnglish");
    ok += get(sys, L"szProcessorEnglish");
    ok += get(sys, L"szPhysicalMemoryEnglish");
    ok += get(dev, L"szDescription");
    ok += get(dev, L"szDisplayMemoryEnglish");
    ok += get(dev, L"szDriverName");
    ok += get(dev, L"szDriverVersion");
    ok += get(dev, L"szDisplayModeEnglish");
    printf("%d of 9 strings answered\n", ok);

    /* The game's clean-up (0x41ff20): release all five, then CoUninitialize. */
    IDxDiagContainer_Release(dev);
    IDxDiagContainer_Release(disp);
    IDxDiagContainer_Release(sys);
    IDxDiagContainer_Release(root);
    IDxDiagProvider_Release(prov);
    CoUninitialize();
    printf("released\n");
    return 0;
}
