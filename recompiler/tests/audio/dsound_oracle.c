/* What DirectSound itself does in the three places where the port's stand-in (runtime/hle_dsound.c)
 * had to decide, asked of a real implementation: Wine's dsound.dll with a sound device.
 *
 *   i686-w64-mingw32-gcc -O2 -Wall -o out/dsound_oracle.exe tests/audio/dsound_oracle.c -ldsound -ldxguid -lole32
 *   (tests/audio/check_dsound.sh builds it, runs it and compares with dsound_oracle.expected)
 *
 * It plays nothing audible: its one buffer holds silence.
 *
 *   1. The primary buffer at the normal cooperative level: SetFormat's result, and what GetFormat
 *      reports afterwards (the game does both at 0x4203bc and 0x4203cd).
 *   2. Stop on a buffer that is not playing: is the DSBPN_OFFSETSTOP event signalled? The game
 *      stops a music buffer twice before its first Play, and the stream's thread ends on that event.
 *   3. Stop on a playing buffer: the event is signalled (the way that thread is meant to end).
 */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <dsound.h>
#include <stdio.h>

static int signalled(HANDLE e) { return WaitForSingleObject(e, 200) == WAIT_OBJECT_0; }

int main(void)
{
    IDirectSound8 *ds = NULL;
    HRESULT hr = DirectSoundCreate8(NULL, &ds, NULL);
    printf("DirectSoundCreate8 %08lx\n", (unsigned long)hr);
    if (FAILED(hr)) return 2;
    hr = IDirectSound8_SetCooperativeLevel(ds, GetDesktopWindow(), DSSCL_NORMAL);
    printf("SetCooperativeLevel(DSSCL_NORMAL) %08lx\n", (unsigned long)hr);

    DSBUFFERDESC pd = { sizeof pd, DSBCAPS_PRIMARYBUFFER, 0, 0, NULL, { 0 } };
    IDirectSoundBuffer *prim = NULL;
    hr = IDirectSound8_CreateSoundBuffer(ds, &pd, &prim, NULL);
    printf("primary CreateSoundBuffer %08lx\n", (unsigned long)hr);
    if (SUCCEEDED(hr)) {
        WAVEFORMATEX set = { WAVE_FORMAT_PCM, 2, 44100, 44100 * 4, 4, 16, 0 }, got;
        DWORD n = 0;
        memset(&got, 0, sizeof got);
        hr = IDirectSoundBuffer_SetFormat(prim, &set);
        printf("primary SetFormat(44100 Hz, 2 ch, 16 bit) %08lx\n", (unsigned long)hr);
        hr = IDirectSoundBuffer_GetFormat(prim, &got, 0x12, &n);
        printf("primary GetFormat %08lx: %lu bytes, tag %u, %u ch, %lu Hz, %u bit\n", (unsigned long)hr, (unsigned long)n,
               got.wFormatTag, got.nChannels, (unsigned long)got.nSamplesPerSec, got.wBitsPerSample);
    }

    WAVEFORMATEX w = { WAVE_FORMAT_PCM, 2, 48000, 48000 * 4, 4, 16, 0 };
    DSBUFFERDESC d = { sizeof d, 0x181e8 /* the game's flags for a music stream */, 48000 * 4, 0, &w, { 0 } };
    IDirectSoundBuffer *b = NULL;
    hr = IDirectSound8_CreateSoundBuffer(ds, &d, &b, NULL);
    printf("stream CreateSoundBuffer(flags 181e8) %08lx\n", (unsigned long)hr);
    if (FAILED(hr)) return 3;
    void *p1; DWORD n1;
    if (SUCCEEDED(IDirectSoundBuffer_Lock(b, 0, 0, &p1, &n1, NULL, NULL, DSBLOCK_ENTIREBUFFER))) {
        memset(p1, 0, n1); /* silence */
        IDirectSoundBuffer_Unlock(b, p1, n1, NULL, 0);
    }
    IDirectSoundNotify *nt = NULL;
    hr = IDirectSoundBuffer_QueryInterface(b, &IID_IDirectSoundNotify, (void **)&nt);
    HANDLE stop = CreateEventA(NULL, FALSE, FALSE, NULL), half = CreateEventA(NULL, FALSE, FALSE, NULL);
    DSBPOSITIONNOTIFY pn[2] = { { 48000 * 2, half }, { DSBPN_OFFSETSTOP, stop } };
    hr = IDirectSoundNotify_SetNotificationPositions(nt, 2, pn);
    printf("SetNotificationPositions %08lx\n", (unsigned long)hr);

    hr = IDirectSoundBuffer_Stop(b);
    printf("Stop of a buffer that never played %08lx: stop event %s\n", (unsigned long)hr, signalled(stop) ? "signalled" : "not signalled");
    hr = IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    Sleep(300);
    printf("Play(looping) %08lx: stop event %s\n", (unsigned long)hr, signalled(stop) ? "signalled" : "not signalled");
    hr = IDirectSoundBuffer_Stop(b);
    printf("Stop of the playing buffer %08lx: stop event %s\n", (unsigned long)hr, signalled(stop) ? "signalled" : "not signalled");
    hr = IDirectSoundBuffer_Stop(b);
    printf("Stop again %08lx: stop event %s\n", (unsigned long)hr, signalled(stop) ? "signalled" : "not signalled");
    IDirectSoundNotify_Release(nt);
    IDirectSoundBuffer_Release(b);
    if (prim) IDirectSoundBuffer_Release(prim);
    IDirectSound8_Release(ds);
    return 0;
}
