/*
 * mbacprobe: reference probe for MELTY BLOOD Act Cadenza Ver.1.03A (the mbacPC.exe of the
 * mirror moon English v1.1 release). It is built as a stand-in dinput8.dll, put next to
 * mbacPC.exe for the length of one run and loaded by Wine with
 * WINEDLLOVERRIDES="dinput8=n,b" (run_reference.sh does both when MBAC_PROBE is set, and
 * takes the file away again). The approach is the ReACT port's mbprobe; this is a small
 * version of it, for frame pictures only.
 *
 * What it does (all in memory; nothing on disk is modified):
 *   - forwards DirectInput8Create to the system dinput8.dll;
 *   - redirects the 3 calls to the frame limiter 0x44bc40 (at 0x44ca1a, 0x44d0b8, 0x44d0cc)
 *     through a register-preserving stub, so it runs before the limiter with the finished
 *     frame in the back buffer and not yet shown: the point where the port hooks a frame
 *     (recompiler/runtime/hle_frame.c). A frame is counted only once the game has its
 *     Direct3D device, as the port counts;
 *   - logs each frame: number, elapsed ms, whether the game drew it (the call at 0x44d0b8)
 *     or only waited (0x44d0cc, 0x44ca1a), and the x87 control word;
 *   - writes the back buffer as a 24-bit BMP on chosen frames;
 *   - can end the process after a given frame;
 *   - can hold keys down on chosen frames, in the game's DirectInput keyboard, on top of the
 *     real keyboard (under this Wine the opening movie cannot play, and the game then waits
 *     in its movie state, drawing nothing, until a key is pressed);
 *   - can give the game a fixed date and time (see MBACPROBE_EPOCH);
 *   - can stand in for DirectSound and record what the game does with it (MBACPROBE_SOUND,
 *     mbacprobe_sound.c).
 *
 * Settings, from environment variables (Wine passes the Unix environment):
 *   MBACPROBE_OUT         output folder, a Windows path (default: .\probe_out)
 *   MBACPROBE_DUMP_AT     comma-separated frame numbers to dump
 *   MBACPROBE_DUMP_EVERY  dump every N frames (default 0 = off)
 *   MBACPROBE_DUMP_FROM, MBACPROBE_DUMP_TO   limit MBACPROBE_DUMP_EVERY to these frames
 *   MBACPROBE_EXIT_AT     quit after this frame (default 0 = never)
 *   MBACPROBE_KEYS        comma-separated FRAME:DIK[:FRAMES]: key DIK (a DirectInput scan code,
 *                         0x31 = N) is down from frame FRAME for FRAMES frames (default 6)
 *   MBACPROBE_SOUND       1: the sound recorder (sound.log in the output folder)
 *   MBACPROBE_WATCH       comma-separated addresses (hex) in the game's data: watch.log gets a
 *                         line "frame value value ..." (32-bit, hex) for frame 1 and for every
 *                         frame on which one of them has changed
 *   MBACPROBE_EPOCH       seconds since 1970 (UTC): GetSystemTimeAsFileTime and GetLocalTime,
 *                         as the game imports them, answer this moment plus 1/60 s for each
 *                         frame counted so far. That is the date a headless port run with the
 *                         same MBR_EPOCH sees (its clock advances by the frame, not by real
 *                         time). The game seeds its random numbers from the date (time() at
 *                         0x461660, 0x4616e0 and in WinMain), at start-up and again later, so
 *                         this gives both the same seeds as long as they are in step by frame.
 */
#define COBJMACROS
#include <windows.h>
#include <d3d9.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "mbacprobe.h"

#define ADDR_LIMITER     0x0044bc40u
#define ADDR_DEVICE_PTR  0x0068a298u   /* IDirect3DDevice9*, as the game's wrappers read it (0x40df40) */
#define SITE_DRAWN       0x0044d0b8u   /* the main loop's call after it rendered a frame */
static const uint32_t limiter_call_sites[3] = { 0x0044ca1au, SITE_DRAWN, 0x0044d0ccu };

char probe_out_dir[MAX_PATH] = ".\\probe_out";
#define out_dir probe_out_dir
static FILE *log_main, *log_frames;
static DWORD t0;
static unsigned cfg_exit_at, cfg_dump_every, cfg_dump_from, cfg_dump_to = 0xffffffffu;
static unsigned dump_at[256];
static int dump_at_n;
static uint64_t cfg_epoch;
static int have_epoch, cfg_sound;

#define logf_main probe_log
void probe_log(const char *fmt, ...)
{
    if (!log_main) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(log_main, "[%7lu ms] ", (unsigned long)(GetTickCount() - t0));
    vfprintf(log_main, fmt, ap);
    fputc('\n', log_main);
    fflush(log_main);
    va_end(ap);
}

/* ---- scripted keys ----
 * The game polls the DirectInput keyboard with GetDeviceState(256) (0x421ddc). The probe swaps
 * in a private copy of two vtables: IDirectInput8A::CreateDevice (slot 3), so that the
 * keyboard device it returns gets IDirectInputDevice8A::GetDeviceState (slot 9) replaced: the
 * real state with the scripted keys added. If the real call fails because the window is not
 * focused, the scripted keys are still delivered. */
unsigned probe_frame_no;
#define frame_no probe_frame_no
static struct { unsigned from, n; uint8_t dik; } keys[2048];
static int keys_n;
static void **di8_vtbl_copy, **kbd_vtbl_copy;
static void *orig_CreateDevice, *orig_GetDeviceState;
static const GUID guid_sys_keyboard = { 0x6f1d2b61, 0xd5a0, 0x11cf, { 0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
typedef HRESULT (WINAPI *PFN_GetDeviceState)(void *, DWORD, LPVOID);
typedef HRESULT (WINAPI *PFN_CreateDevice)(void *, REFGUID, void **, LPUNKNOWN);

static HRESULT WINAPI hook_GetDeviceState(void *dev, DWORD cb, LPVOID data)
{
    HRESULT hr = ((PFN_GetDeviceState)orig_GetDeviceState)(dev, cb, data);
    if (cb != 256 || !data || !keys_n) return hr;
    if (FAILED(hr)) { memset(data, 0, 256); hr = S_OK; }
    /* a poll belongs to the frame being made: the one after the last the limiter counted */
    for (int i = 0; i < keys_n; i++)
        if (frame_no + 1 >= keys[i].from && frame_no + 1 < keys[i].from + keys[i].n) ((uint8_t *)data)[keys[i].dik] |= 0x80;
    return hr;
}

static void **swap_vtable(void *obj, int slots, int slot, void *hook, void **orig)
{
    void **old = *(void ***)obj;
    void **copy = malloc(sizeof(void *) * slots);
    if (!copy) return NULL;
    memcpy(copy, old, sizeof(void *) * slots);
    *orig = old[slot];
    copy[slot] = hook;
    *(void ***)obj = copy;
    return copy;
}

static HRESULT WINAPI hook_CreateDevice(void *di, REFGUID guid, void **dev, LPUNKNOWN outer)
{
    HRESULT hr = ((PFN_CreateDevice)orig_CreateDevice)(di, guid, dev, outer);
    if (SUCCEEDED(hr) && dev && *dev && IsEqualGUID(guid, &guid_sys_keyboard)) {
        if (!kbd_vtbl_copy) kbd_vtbl_copy = swap_vtable(*dev, 32, 9, (void *)hook_GetDeviceState, &orig_GetDeviceState);
        else *(void ***)*dev = kbd_vtbl_copy;
        logf_main("keyboard device %p wrapped for scripted keys", *dev);
    }
    return hr;
}

/* ---- forwarding to the real dinput8 ---- */
typedef HRESULT (WINAPI *PFN_DI8Create)(HINSTANCE, DWORD, REFIID, LPVOID *, LPUNKNOWN);
static HMODULE real_dinput8;

HRESULT WINAPI DirectInput8Create(HINSTANCE inst, DWORD version, REFIID iid, LPVOID *out, LPUNKNOWN outer)
{
    if (!real_dinput8) {
        char path[MAX_PATH];
        UINT n = GetSystemDirectoryA(path, MAX_PATH);
        if (n == 0 || n > MAX_PATH - 16) return E_FAIL;
        strcat(path, "\\dinput8.dll");
        real_dinput8 = LoadLibraryA(path);
        logf_main("system dinput8: %s -> %p", path, (void *)real_dinput8);
        if (!real_dinput8) return E_FAIL;
    }
    PFN_DI8Create f = (PFN_DI8Create)(void *)GetProcAddress(real_dinput8, "DirectInput8Create");
    if (!f) return E_FAIL;
    HRESULT hr = f(inst, version, iid, out, outer);
    if (SUCCEEDED(hr) && out && *out && keys_n) {
        if (!di8_vtbl_copy) di8_vtbl_copy = swap_vtable(*out, 11, 3, (void *)hook_CreateDevice, &orig_CreateDevice);
        else *(void ***)*out = di8_vtbl_copy;
    }
    return hr;
}

/* ---- the back buffer as a BMP ---- */
static IDirect3DSurface9 *copy_surf;
static D3DSURFACE_DESC copy_desc;

static void dump_back_buffer(unsigned frame)
{
    IDirect3DDevice9 *dev = *(IDirect3DDevice9 **)ADDR_DEVICE_PTR;
    IDirect3DSurface9 *bb = NULL;
    D3DSURFACE_DESC d;
    D3DLOCKED_RECT lr;
    HRESULT hr;
    if (!dev) return;
    hr = IDirect3DDevice9_GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &bb);
    if (FAILED(hr) || !bb) { logf_main("frame %u: GetBackBuffer failed %08lx", frame, hr); return; }
    IDirect3DSurface9_GetDesc(bb, &d);
    if (copy_surf && (d.Width != copy_desc.Width || d.Height != copy_desc.Height || d.Format != copy_desc.Format)) {
        IDirect3DSurface9_Release(copy_surf);
        copy_surf = NULL;
    }
    if (!copy_surf) {
        hr = IDirect3DDevice9_CreateOffscreenPlainSurface(dev, d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &copy_surf, NULL);
        if (FAILED(hr)) { logf_main("frame %u: CreateOffscreenPlainSurface failed %08lx", frame, hr); goto out; }
        copy_desc = d;
        logf_main("back buffer %ux%u, format %u, multisample %u", d.Width, d.Height, (unsigned)d.Format, (unsigned)d.MultiSampleType);
    }
    hr = IDirect3DDevice9_GetRenderTargetData(dev, bb, copy_surf);
    if (FAILED(hr)) { logf_main("frame %u: GetRenderTargetData failed %08lx", frame, hr); goto out; }
    hr = IDirect3DSurface9_LockRect(copy_surf, &lr, NULL, D3DLOCK_READONLY);
    if (FAILED(hr)) { logf_main("frame %u: LockRect failed %08lx", frame, hr); goto out; }
    if (d.Format != D3DFMT_X8R8G8B8 && d.Format != D3DFMT_A8R8G8B8 && d.Format != D3DFMT_R5G6B5) {
        logf_main("frame %u: back buffer format %u is not written", frame, (unsigned)d.Format);
    } else {
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s\\frame_%06u.bmp", out_dir, frame);
        FILE *f = fopen(path, "wb");
        DWORD w = d.Width, h = d.Height, row = (w * 3 + 3) & ~3u, img = row * h;
        uint8_t *line = calloc(1, row);
        if (f && line) {
            BITMAPFILEHEADER fh = { 0x4d42, (DWORD)(sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + img), 0, 0,
                                    (DWORD)(sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)) };
            BITMAPINFOHEADER ih = { sizeof ih, (LONG)w, (LONG)h, 1, 24, BI_RGB, img, 2835, 2835, 0, 0 };
            fwrite(&fh, sizeof fh, 1, f);
            fwrite(&ih, sizeof ih, 1, f);
            for (LONG y = (LONG)h - 1; y >= 0; y--) {
                const uint8_t *src = (const uint8_t *)lr.pBits + y * lr.Pitch;
                for (DWORD x = 0; x < w; x++) {
                    if (d.Format == D3DFMT_R5G6B5) {
                        unsigned px = ((const uint16_t *)src)[x], r = px >> 11, g = (px >> 5) & 63, b = px & 31;
                        line[x * 3 + 0] = (uint8_t)((b * 255 + 15) / 31);
                        line[x * 3 + 1] = (uint8_t)((g * 255 + 31) / 63);
                        line[x * 3 + 2] = (uint8_t)((r * 255 + 15) / 31);
                    } else {
                        line[x * 3 + 0] = src[x * 4 + 0];
                        line[x * 3 + 1] = src[x * 4 + 1];
                        line[x * 3 + 2] = src[x * 4 + 2];
                    }
                }
                fwrite(line, 1, row, f);
            }
        } else {
            logf_main("frame %u: cannot write %s", frame, path);
        }
        free(line);
        if (f) fclose(f);
    }
    IDirect3DSurface9_UnlockRect(copy_surf);
out:
    IDirect3DSurface9_Release(bb);
}

/* ---- per-frame hook ---- */
static unsigned n_drawn;
static uint32_t watch_addr[16], watch_last[16];
static int watch_n;
static FILE *watch_f;

static void watch_frame(void)
{
    int changed = frame_no == 1;
    for (int i = 0; i < watch_n; i++) {
        uint32_t v = *(const uint32_t *)(uintptr_t)watch_addr[i];
        if (v != watch_last[i]) { watch_last[i] = v; changed = 1; }
    }
    if (!changed || !watch_f) return;
    fprintf(watch_f, "%u", frame_no);
    for (int i = 0; i < watch_n; i++) fprintf(watch_f, " %08x", (unsigned)watch_last[i]);
    fputc('\n', watch_f);
    fflush(watch_f);
}

void __cdecl pre_frame(uint32_t ret)
{
    if (!*(void **)ADDR_DEVICE_PTR) return;   /* the call from WinMain, before the device exists */
    int drawn = ret == SITE_DRAWN + 5;
    frame_no++;
    n_drawn += drawn;
    if (frame_no == 1) logf_main("first frame reached the limiter");
    if (cfg_sound) probe_sound_frame();
    if (watch_n) watch_frame();
    if (log_frames) {
        uint16_t cw;
        __asm__ volatile("fnstcw %0" : "=m"(cw));
        fprintf(log_frames, "%u %lu %d %04x\n", frame_no, (unsigned long)(GetTickCount() - t0), drawn, cw);
        if (frame_no % 60 == 0) fflush(log_frames);
    }
    int dump = cfg_dump_every > 0 && frame_no % cfg_dump_every == 0 && frame_no >= cfg_dump_from && frame_no <= cfg_dump_to;
    for (int i = 0; i < dump_at_n && !dump; i++) dump = dump_at[i] == frame_no;
    if (dump && drawn) dump_back_buffer(frame_no);
    if (cfg_exit_at && frame_no == cfg_exit_at) {
        logf_main("frame %u: MBACPROBE_EXIT_AT reached, exiting (%u frames drawn)", frame_no, n_drawn);
        if (log_frames) fflush(log_frames);
        if (cfg_sound) probe_sound_done();
        ExitProcess(0);
    }
}

/* The patched calls land here with the caller's return address on top of the stack. After
 * the probe's work it jumps to the limiter, which sees an unchanged call. */
uint32_t orig_limiter = ADDR_LIMITER;
__asm__(
    ".text\n"
    ".globl _limiter_stub\n"
    "_limiter_stub:\n"
    "  pushal\n"
    "  pushfl\n"
    "  pushl 36(%esp)\n"      /* 4 (flags) + 32 (pushal): the return address */
    "  call _pre_frame\n"
    "  addl $4, %esp\n"
    "  popfl\n"
    "  popal\n"
    "  jmp *_orig_limiter\n");
extern void limiter_stub(void);

static int patch_limiter_calls(void)
{
    for (int i = 0; i < 3; i++) {
        const uint8_t *site = (const uint8_t *)(uintptr_t)limiter_call_sites[i];
        if (site[0] != 0xe8 || (uint32_t)(limiter_call_sites[i] + 5 + *(const int32_t *)(site + 1)) != ADDR_LIMITER) {
            logf_main("%08x does not call the limiter: not the Ver.1.03A English exe, nothing hooked", limiter_call_sites[i]);
            return 0;
        }
    }
    for (int i = 0; i < 3; i++) {
        uint8_t *site = (uint8_t *)(uintptr_t)limiter_call_sites[i];
        DWORD old;
        VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old);
        *(int32_t *)(site + 1) = (int32_t)((uintptr_t)limiter_stub - (limiter_call_sites[i] + 5));
        VirtualProtect(site, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 5);
    }
    logf_main("limiter hook installed at 3 call sites");
    return 1;
}

/* ---- a fixed date (import table hooks) ---- */
static void epoch_filetime(FILETIME *ft)
{
    uint64_t t = (cfg_epoch + 11644473600ull) * 10000000ull + (uint64_t)frame_no * 10000000ull / 60u;
    ft->dwLowDateTime = (DWORD)t;
    ft->dwHighDateTime = (DWORD)(t >> 32);
}
static void WINAPI hook_GetSystemTimeAsFileTime(FILETIME *ft) { epoch_filetime(ft); }
static void WINAPI hook_GetLocalTime(SYSTEMTIME *st)
{
    FILETIME ft, lft;
    epoch_filetime(&ft);
    FileTimeToLocalFileTime(&ft, &lft);
    FileTimeToSystemTime(&lft, st);
}
static void WINAPI hook_GetSystemTime(SYSTEMTIME *st)
{
    FILETIME ft;
    epoch_filetime(&ft);
    FileTimeToSystemTime(&ft, st);
}

static int hook_iat(const char *dll, const char *func, void *hook)
{
    uint8_t *base = (uint8_t *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return 0;
    for (IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); imp->Name; imp++) {
        if (_stricmp((const char *)(base + imp->Name), dll) != 0 || !imp->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + imp->OriginalFirstThunk);
        IMAGE_THUNK_DATA *slots = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            if (names->u1.Ordinal & IMAGE_ORDINAL_FLAG) continue;
            IMAGE_IMPORT_BY_NAME *ibn = (IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData);
            if (strcmp((const char *)ibn->Name, func) != 0) continue;
            DWORD old;
            VirtualProtect(&slots->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            slots->u1.Function = (uintptr_t)hook;
            VirtualProtect(&slots->u1.Function, sizeof(void *), old, &old);
            return 1;
        }
    }
    return 0;
}

int probe_hook_iat_ordinal(const char *dll, unsigned ordinal, void *hook)
{
    uint8_t *base = (uint8_t *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return 0;
    for (IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir.VirtualAddress); imp->Name; imp++) {
        if (_stricmp((const char *)(base + imp->Name), dll) != 0 || !imp->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + imp->OriginalFirstThunk);
        IMAGE_THUNK_DATA *slots = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            if (!(names->u1.Ordinal & IMAGE_ORDINAL_FLAG) || (names->u1.Ordinal & 0xffff) != ordinal) continue;
            DWORD old;
            VirtualProtect(&slots->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            slots->u1.Function = (uintptr_t)hook;
            VirtualProtect(&slots->u1.Function, sizeof(void *), old, &old);
            return 1;
        }
    }
    return 0;
}

/* ---- settings ---- */
static unsigned env_u(const char *name, unsigned dflt)
{
    char buf[64];
    DWORD n = GetEnvironmentVariableA(name, buf, sizeof buf);
    return n > 0 && n < sizeof buf ? (unsigned)strtoul(buf, NULL, 10) : dflt;
}

static void load_settings(void)
{
    static char buf[32768];
    DWORD n = GetEnvironmentVariableA("MBACPROBE_OUT", out_dir, sizeof out_dir);
    if (n == 0 || n >= sizeof out_dir) strcpy(out_dir, ".\\probe_out");
    CreateDirectoryA(out_dir, NULL);
    cfg_exit_at = env_u("MBACPROBE_EXIT_AT", 0);
    cfg_sound = env_u("MBACPROBE_SOUND", 0) != 0;
    cfg_dump_every = env_u("MBACPROBE_DUMP_EVERY", 0);
    cfg_dump_from = env_u("MBACPROBE_DUMP_FROM", 0);
    cfg_dump_to = env_u("MBACPROBE_DUMP_TO", 0xffffffffu);
    n = GetEnvironmentVariableA("MBACPROBE_DUMP_AT", buf, sizeof buf);
    if (n > 0 && n < sizeof buf)
        for (char *t = strtok(buf, ","); t && dump_at_n < 256; t = strtok(NULL, ",")) dump_at[dump_at_n++] = (unsigned)strtoul(t, NULL, 10);
    n = GetEnvironmentVariableA("MBACPROBE_KEYS", buf, sizeof buf);
    if (n > 0 && n < sizeof buf)
        for (char *t = strtok(buf, ","); t && keys_n < 2048; t = strtok(NULL, ",")) {
            char *e;
            keys[keys_n].from = (unsigned)strtoul(t, &e, 10);
            if (*e != ':') continue;
            keys[keys_n].dik = (uint8_t)strtoul(e + 1, &e, 0);
            keys[keys_n].n = *e == ':' ? (unsigned)strtoul(e + 1, NULL, 10) : 6;
            keys_n++;
        }
    n = GetEnvironmentVariableA("MBACPROBE_WATCH", buf, sizeof buf);
    if (n > 0 && n < sizeof buf) {
        for (char *t = strtok(buf, ","); t && watch_n < 16; t = strtok(NULL, ",")) {
            uint32_t a = (uint32_t)strtoul(t, NULL, 16);
            if (a >= 0x00400000u && a + 4 <= 0x0094f000u) watch_addr[watch_n++] = a; /* inside the exe's image */
        }
        if (watch_n) {
            char path[MAX_PATH];
            snprintf(path, sizeof path, "%s\\watch.log", out_dir);
            watch_f = fopen(path, "w");
        }
    }
    n = GetEnvironmentVariableA("MBACPROBE_EPOCH", buf, sizeof buf);
    if (n > 0 && n < sizeof buf) { cfg_epoch = strtoull(buf, NULL, 10); have_epoch = cfg_epoch != 0; }
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)inst; (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        char path[MAX_PATH + 16];
        t0 = GetTickCount();
        load_settings();
        snprintf(path, sizeof path, "%s\\probe.log", out_dir);
        log_main = fopen(path, "w");
        snprintf(path, sizeof path, "%s\\frames.log", out_dir);
        log_frames = fopen(path, "w");
        if (log_frames) fprintf(log_frames, "# frame elapsed_ms drawn fpu_cw\n");
        logf_main("mbacprobe loaded: dump_every=%u (%u..%u) dump_at=%d frames exit_at=%u epoch=%llu keys=%d", cfg_dump_every, cfg_dump_from,
                  cfg_dump_to, dump_at_n, cfg_exit_at, (unsigned long long)cfg_epoch, keys_n);
        patch_limiter_calls();
        if (cfg_sound) probe_sound_init();
        if (have_epoch) {
            static const struct { const char *name; void *hook; } t[] = {
                { "GetSystemTimeAsFileTime", (void *)hook_GetSystemTimeAsFileTime },
                { "GetLocalTime", (void *)hook_GetLocalTime },
                { "GetSystemTime", (void *)hook_GetSystemTime },
            };
            for (int i = 0; i < 3; i++)
                logf_main("%s: %s", t[i].name, hook_iat("KERNEL32.dll", t[i].name, t[i].hook) ? "hooked" : "not imported");
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        logf_main("process detach after %u frames (%u drawn)", frame_no, n_drawn);
        if (cfg_sound) probe_sound_done();
        if (log_frames) fclose(log_frames);
        if (log_main) fclose(log_main);
    }
    return TRUE;
}
