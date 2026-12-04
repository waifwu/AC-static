/* wtool: look at and poke the game's windows from inside the same Wine prefix.
 *
 * The Wine process has no macOS bundle id, and this host may not capture or script its
 * window from outside, so the reference run is inspected and driven from the Windows side.
 *
 *   wtool list                 top-level windows with their child controls
 *   wtool click HWND ID        press the button with control id ID in dialog HWND
 *   wtool check HWND ID 0|1    set a check box / radio button
 *   wtool key HWND VK [ms]     bring HWND to the front and press virtual key VK (hex) for ms
 *   wtool shot HWND FILE.bmp   copy the window's client area from the screen into a BMP
 *
 * Build: i686-w64-mingw32-gcc -O2 -Wall -o wtool.exe wtool.c -lgdi32 -static-libgcc
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

static BOOL CALLBACK child_cb(HWND h, LPARAM lp)
{
    char cls[64] = "", text[160] = "";
    RECT r;
    GetClassNameA(h, cls, sizeof cls);
    GetWindowTextA(h, text, sizeof text);
    GetWindowRect(h, &r);
    printf("    child %08lx id=%d class=%s style=%08lx %s rect=%ld,%ld-%ld,%ld text=\"%s\"\n",
           (unsigned long)(UINT_PTR)h, GetDlgCtrlID(h), cls, (unsigned long)GetWindowLongA(h, GWL_STYLE),
           IsWindowEnabled(h) ? "" : "(disabled)", r.left, r.top, r.right, r.bottom, text);
    return TRUE;
}

static BOOL CALLBACK top_cb(HWND h, LPARAM lp)
{
    char cls[64] = "", text[200] = "";
    RECT r;
    DWORD pid = 0;
    if (!IsWindowVisible(h)) return TRUE;
    GetClassNameA(h, cls, sizeof cls);
    GetWindowTextA(h, text, sizeof text);
    GetWindowRect(h, &r);
    GetWindowThreadProcessId(h, &pid);
    printf("top %08lx pid=%lu class=%s rect=%ld,%ld-%ld,%ld %s title=\"%s\"\n", (unsigned long)(UINT_PTR)h,
           (unsigned long)pid, cls, r.left, r.top, r.right, r.bottom, h == GetForegroundWindow() ? "[foreground]" : "", text);
    if (lp) EnumChildWindows(h, child_cb, 0);
    return TRUE;
}

static int shot(HWND h, const char *path)
{
    RECT rc;
    POINT o = { 0, 0 };
    GetClientRect(h, &rc);
    ClientToScreen(h, &o);
    int w = rc.right, ht = rc.bottom;
    if (w <= 0 || ht <= 0) { printf("empty client area\n"); return 1; }
    HDC scr = GetDC(NULL), mem = CreateCompatibleDC(scr);
    BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), w, -ht, 1, 32, BI_RGB } };
    void *bits = NULL;
    HBITMAP bmp = CreateDIBSection(scr, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(mem, bmp);
    BOOL ok = BitBlt(mem, 0, 0, w, ht, scr, o.x, o.y, SRCCOPY);
    GdiFlush();
    BITMAPFILEHEADER fh = { 0x4d42, sizeof fh + sizeof bi.bmiHeader + (DWORD)w * ht * 4, 0, 0, sizeof fh + sizeof bi.bmiHeader };
    FILE *f = fopen(path, "wb");
    if (!f) { printf("cannot write %s\n", path); return 1; }
    fwrite(&fh, sizeof fh, 1, f);
    fwrite(&bi.bmiHeader, sizeof bi.bmiHeader, 1, f);
    fwrite(bits, 4, (size_t)w * ht, f);
    fclose(f);
    unsigned long nz = 0;
    for (int i = 0; i < w * ht; i++) nz += (((DWORD *)bits)[i] & 0xffffff) != 0;
    printf("shot %dx%d at %ld,%ld BitBlt=%d non-black pixels=%lu -> %s\n", w, ht, o.x, o.y, ok, nz, path);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 2 && !strcmp(argv[1], "list")) { EnumWindows(top_cb, 1); return 0; }
    if (argc >= 4 && !strcmp(argv[1], "click")) {
        HWND d = (HWND)(UINT_PTR)strtoul(argv[2], NULL, 16), c = GetDlgItem(d, atoi(argv[3]));
        if (!c) { printf("no such control\n"); return 1; }
        PostMessageA(c, BM_CLICK, 0, 0);
        printf("clicked\n");
        return 0;
    }
    if (argc >= 5 && !strcmp(argv[1], "check")) {
        HWND d = (HWND)(UINT_PTR)strtoul(argv[2], NULL, 16);
        printf("check -> %d\n", CheckDlgButton(d, atoi(argv[3]), atoi(argv[4]) ? BST_CHECKED : BST_UNCHECKED));
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "key")) {
        HWND h = (HWND)(UINT_PTR)strtoul(argv[2], NULL, 16);
        WORD vk = (WORD)strtoul(argv[3], NULL, 16);
        DWORD ms = argc >= 5 ? (DWORD)atoi(argv[4]) : 80;
        SetForegroundWindow(h);
        Sleep(200);
        INPUT in = { INPUT_KEYBOARD };
        in.ki.wVk = vk;
        in.ki.wScan = (WORD)MapVirtualKeyA(vk, 0);
        SendInput(1, &in, sizeof in);
        Sleep(ms);
        in.ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(1, &in, sizeof in);
        printf("key %02x sent, foreground=%08lx\n", vk, (unsigned long)(UINT_PTR)GetForegroundWindow());
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "shot")) return shot((HWND)(UINT_PTR)strtoul(argv[2], NULL, 16), argv[3]);
    printf("usage: wtool list | click HWND ID | check HWND ID 0|1 | key HWND VK [ms] | shot HWND FILE.bmp\n");
    return 1;
}
