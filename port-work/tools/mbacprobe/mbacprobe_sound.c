/*
 * mbacprobe, the sound recorder (MBACPROBE_SOUND=1): a stand-in DirectSound for the real game.
 *
 * Under the Game Porting Toolkit Wine the game has no sound: CoreAudio is off there and
 * DirectSoundCreate8 fails. With this on, the game's import of DSOUND ordinal 11 answers with
 * the objects below instead. They play nothing. They keep each buffer's bytes, move a play
 * cursor by the frame, and write everything the game does with them to sound.log, so that the
 * game's own x86 code (its Ogg Vorbis decoder, its effect requests, its music stream) can be
 * compared with the port's (recompiler/tools/sound_compare.py):
 *
 *   FRAME create I flags F bytes N rate R ch C bits B     a buffer, numbered as the port numbers them
 *   FRAME unlock I OFFSET LENGTH CRC32                    what the game wrote, one line per part
 *   FRAME play I pos P loop L vol V
 *   FRAME stop I pos P                                    only a Stop of a playing buffer
 *   FRAME volume I V                                      only a change
 *   FRAME setpos I P
 *   FRAME notifyset I N OFFSET...
 *   FRAME notify I OFFSET                                 the cursor passed a notification offset
 *   FRAME end I                                           a buffer that does not loop reached its end
 *   FRAME release I
 *   FRAME other NAME ...                                  any other call; `unimplemented` ones return E_NOTIMPL
 *
 * FRAME is the last frame the limiter counted (0 before the first), as in the port's log.
 *
 * What this is and is not. The bytes and the calls are the real game's. The DirectSound
 * behind them is not: this file decides when a buffer has played to its end and when a
 * notification fires, by the same rule as the port (the cursor advances by 1/60 s of the
 * buffer's rate per counted frame; a Stop signals the stop event only if the buffer was
 * playing). So it is no reference for DirectSound's own behaviour, and none for the mix.
 * One answer is known to differ from DirectSound's: the primary buffer's SetFormat succeeds here
 * and GetFormat reports that format back, where DirectSound at the normal cooperative level
 * refuses the one and reports 22,050 Hz stereo 8-bit to the other (Wine's does:
 * recompiler/tests/audio/dsound_oracle.c). The game looks at neither result.
 */
#define COBJMACROS
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "mbacprobe.h"

#define MAX_BUF 2048
#define MAX_NOTIFY 16

typedef struct SBuf {
    void **vtbl;                /* IDirectSoundBuffer8 */
    void **nvtbl;               /* IDirectSoundNotify, the same object */
    LONG ref, nref;
    int index, used, primary;
    DWORD flags, size, rate;
    WORD ch, bits, align;
    uint8_t *mem;
    int playing, looping;
    LONG vol, pan;
    double pos;                 /* bytes */
    int nnotify;
    DWORD noff[MAX_NOTIFY];
    HANDLE nev[MAX_NOTIFY];
} SBuf;

static SBuf bufs[MAX_BUF];
static CRITICAL_SECTION cs;
static FILE *slog;
static struct { void **vtbl; LONG ref; } ds;
static WAVEFORMATEX primary_fmt = { 1, 2, 44100, 176400, 4, 16, 0 };

static void sl(const char *fmt, ...)
{
    if (!slog) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(slog, "%u ", probe_frame_no);
    vfprintf(slog, fmt, ap);
    fputc('\n', slog);
    va_end(ap);
}

static uint32_t crc32_of(const uint8_t *p, size_t n)
{
    static uint32_t t[256];
    if (!t[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
    uint32_t c = 0xffffffffu;
    for (size_t i = 0; i < n; i++) c = t[(c ^ p[i]) & 0xff] ^ (c >> 8);
    return c ^ 0xffffffffu;
}

static void maybe_free(SBuf *b)
{
    if (b->ref > 0 || b->nref > 0) return;
    sl("release %d", b->index);
    free(b->mem);
    int i = b->index;
    memset(b, 0, sizeof *b);
    b->index = i;
}

/* ---- IDirectSoundNotify ---- */
#define NB(p) ((SBuf *)((char *)(p) - offsetof(SBuf, nvtbl)))
static HRESULT WINAPI n_QueryInterface(void *self, REFIID iid, void **out) { (void)self; (void)iid; *out = NULL; return E_NOINTERFACE; }
static ULONG WINAPI n_AddRef(void *self) { return (ULONG)InterlockedIncrement(&NB(self)->nref); }
static ULONG WINAPI n_Release(void *self)
{
    SBuf *b = NB(self);
    EnterCriticalSection(&cs);
    LONG n = --b->nref;
    maybe_free(b);
    LeaveCriticalSection(&cs);
    return (ULONG)n;
}
static HRESULT WINAPI n_SetNotificationPositions(void *self, DWORD n, const DWORD *p)
{
    SBuf *b = NB(self);
    EnterCriticalSection(&cs);
    if (n > MAX_NOTIFY) n = MAX_NOTIFY;
    b->nnotify = (int)n;
    if (slog) fprintf(slog, "%u notifyset %d %lu", probe_frame_no, b->index, (unsigned long)n);
    for (DWORD k = 0; k < n; k++) {
        b->noff[k] = p[2 * k];
        b->nev[k] = (HANDLE)(uintptr_t)p[2 * k + 1];
        if (slog) fprintf(slog, " %lu", (unsigned long)b->noff[k]);
    }
    if (slog) fputc('\n', slog);
    LeaveCriticalSection(&cs);
    return S_OK;
}
static void *n_vtbl[4] = { n_QueryInterface, n_AddRef, n_Release, n_SetNotificationPositions };

/* ---- IDirectSoundBuffer8 ---- */
static const GUID iid_notify = { 0xb0210783, 0x89cd, 0x11d0, { 0xaf, 0x08, 0x00, 0xa0, 0xc9, 0x25, 0xcd, 0x16 } };

/* the cursor as a byte offset of a whole sample frame, as DirectSound reports one */
static unsigned long cursor(const SBuf *b) { return b->align ? (unsigned long)((DWORD)b->pos / b->align * b->align) : 0; }

static void fire_stop(SBuf *b)
{
    for (int k = 0; k < b->nnotify; k++)
        if (b->noff[k] == 0xffffffffu) SetEvent(b->nev[k]);
}

static HRESULT WINAPI b_QueryInterface(SBuf *b, REFIID iid, void **out)
{
    if (IsEqualGUID(iid, &iid_notify)) {
        InterlockedIncrement(&b->nref);
        *out = &b->nvtbl;
        return S_OK;
    }
    sl("other QueryInterface %d {%08lx-...}", b->index, (unsigned long)iid->Data1);
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI b_AddRef(SBuf *b) { return (ULONG)InterlockedIncrement(&b->ref); }
static ULONG WINAPI b_Release(SBuf *b)
{
    EnterCriticalSection(&cs);
    LONG n = --b->ref;
    if (n == 0) b->playing = 0;
    maybe_free(b);
    LeaveCriticalSection(&cs);
    return (ULONG)n;
}
static HRESULT WINAPI b_unimpl2(SBuf *b, void *a) { (void)a; sl("other unimplemented(2) %d", b->index); return E_NOTIMPL; }
static HRESULT WINAPI b_GetCaps(SBuf *b, void *a) { (void)a; sl("other unimplemented GetCaps %d", b->index); return E_NOTIMPL; }
static HRESULT WINAPI b_GetCurrentPosition(SBuf *b, DWORD *play, DWORD *write)
{
    sl("other GetCurrentPosition %d", b->index);
    if (play) *play = (DWORD)cursor(b);
    if (write) *write = (DWORD)cursor(b);
    return S_OK;
}
static HRESULT WINAPI b_GetFormat(SBuf *b, WAVEFORMATEX *w, DWORD n, DWORD *written)
{
    WAVEFORMATEX f = primary_fmt;
    if (!b->primary) {
        f.nChannels = b->ch; f.nSamplesPerSec = b->rate; f.wBitsPerSample = b->bits; f.nBlockAlign = b->align;
        f.nAvgBytesPerSec = b->rate * b->align;
    }
    sl("other GetFormat %d size %lu", b->index, (unsigned long)n);
    if (n > sizeof f) n = sizeof f;
    if (w) memcpy(w, &f, n);
    if (written) *written = n;
    return S_OK;
}
static HRESULT WINAPI b_GetVolume(SBuf *b, LONG *v) { sl("other GetVolume %d", b->index); *v = b->vol; return S_OK; }
static HRESULT WINAPI b_GetPan(SBuf *b, LONG *v) { sl("other GetPan %d", b->index); *v = b->pan; return S_OK; }
static HRESULT WINAPI b_GetStatus(SBuf *b, DWORD *st)
{
    EnterCriticalSection(&cs);
    *st = b->playing ? (1u | (b->looping ? 4u : 0u)) : 0u;
    LeaveCriticalSection(&cs);
    return S_OK;
}
static HRESULT WINAPI b_Initialize(SBuf *b, void *d, void *e) { (void)d; (void)e; sl("other unimplemented Initialize %d", b->index); return E_NOTIMPL; }
static HRESULT WINAPI b_Lock(SBuf *b, DWORD off, DWORD bytes, void **p1, DWORD *n1, void **p2, DWORD *n2, DWORD flags)
{
    if (b->primary || (flags & 1)) { sl("other unimplemented Lock %d flags %lu", b->index, (unsigned long)flags); return E_NOTIMPL; }
    if (flags & 2) bytes = b->size;
    if (off >= b->size || bytes > b->size || bytes == 0) return E_INVALIDARG;
    DWORD a = bytes < b->size - off ? bytes : b->size - off;
    *p1 = b->mem + off;
    *n1 = a;
    if (p2) *p2 = bytes > a ? b->mem : NULL;
    if (n2) *n2 = bytes > a ? bytes - a : 0;
    return S_OK;
}
static HRESULT WINAPI b_Play(SBuf *b, DWORD r1, DWORD prio, DWORD flags)
{
    (void)r1; (void)prio;
    EnterCriticalSection(&cs);
    if (!b->playing) sl("play %d pos %lu loop %d vol %ld", b->index, cursor(b), (int)(flags & 1), (long)b->vol);
    b->playing = 1;
    b->looping = (int)(flags & 1);
    LeaveCriticalSection(&cs);
    return S_OK;
}
static HRESULT WINAPI b_SetCurrentPosition(SBuf *b, DWORD p)
{
    if (b->primary || p >= b->size) return E_INVALIDARG;
    EnterCriticalSection(&cs);
    p -= p % b->align;
    if (cursor(b) != p) sl("setpos %d %lu", b->index, (unsigned long)p);
    b->pos = p;
    LeaveCriticalSection(&cs);
    return S_OK;
}
static HRESULT WINAPI b_SetFormat(SBuf *b, const WAVEFORMATEX *w)
{
    sl("other SetFormat %d tag %u ch %u rate %lu bits %u", b->index, w->wFormatTag, w->nChannels, (unsigned long)w->nSamplesPerSec, w->wBitsPerSample);
    if (b->primary) memcpy(&primary_fmt, w, 16);
    return S_OK;
}
static HRESULT WINAPI b_SetVolume(SBuf *b, LONG v)
{
    EnterCriticalSection(&cs);
    if (b->vol != v) sl("volume %d %ld", b->index, (long)v);
    b->vol = v;
    LeaveCriticalSection(&cs);
    return S_OK;
}
static HRESULT WINAPI b_SetPan(SBuf *b, LONG v)
{
    if (v) sl("other SetPan %d %ld", b->index, (long)v); /* the port has no pan: any value but 0 matters */
    b->pan = v;
    return S_OK;
}
static HRESULT WINAPI b_SetFrequency(SBuf *b, DWORD f) { sl("other unimplemented SetFrequency %d %lu", b->index, (unsigned long)f); return E_NOTIMPL; }
static HRESULT WINAPI b_Stop(SBuf *b)
{
    EnterCriticalSection(&cs);
    if (b->playing) {
        sl("stop %d pos %lu", b->index, cursor(b));
        b->playing = 0;
        fire_stop(b);
    }
    LeaveCriticalSection(&cs);
    return S_OK;
}
static HRESULT WINAPI b_Unlock(SBuf *b, void *p1, DWORD n1, void *p2, DWORD n2)
{
    EnterCriticalSection(&cs);
    if (p1 && n1) sl("unlock %d %lu %lu %08lx", b->index, (unsigned long)((uint8_t *)p1 - b->mem), (unsigned long)n1, (unsigned long)crc32_of(p1, n1));
    if (p2 && n2) sl("unlock %d %lu %lu %08lx", b->index, (unsigned long)((uint8_t *)p2 - b->mem), (unsigned long)n2, (unsigned long)crc32_of(p2, n2));
    LeaveCriticalSection(&cs);
    return S_OK;
}
static HRESULT WINAPI b_Restore(SBuf *b) { sl("other Restore %d", b->index); return S_OK; }
static HRESULT WINAPI b_unimpl4(SBuf *b, void *x, void *y, void *z) { (void)x; (void)y; (void)z; sl("other unimplemented(4) %d", b->index); return E_NOTIMPL; }
static HRESULT WINAPI b_unimpl5(SBuf *b, void *x, void *y, void *z, void *w) { (void)x; (void)y; (void)z; (void)w; sl("other unimplemented(5) %d", b->index); return E_NOTIMPL; }
static void *b_vtbl[24] = {
    b_QueryInterface, b_AddRef, b_Release, b_GetCaps, b_GetCurrentPosition, b_GetFormat, b_GetVolume, b_GetPan,
    b_unimpl2 /* GetFrequency */, b_GetStatus, b_Initialize, b_Lock, b_Play, b_SetCurrentPosition, b_SetFormat, b_SetVolume,
    b_SetPan, b_SetFrequency, b_Stop, b_Unlock, b_Restore, b_unimpl4 /* SetFX */, b_unimpl4 /* AcquireResources */,
    b_unimpl5 /* GetObjectInFX */,
};

/* ---- IDirectSound8 ---- */
static HRESULT WINAPI d_QueryInterface(void *self, REFIID iid, void **out) { (void)self; (void)iid; sl("other IDirectSound8::QueryInterface"); *out = NULL; return E_NOINTERFACE; }
static ULONG WINAPI d_AddRef(void *self) { (void)self; return (ULONG)InterlockedIncrement(&ds.ref); }
static ULONG WINAPI d_Release(void *self)
{
    (void)self;
    LONG n = InterlockedDecrement(&ds.ref);
    if (n == 0) { sl("other IDirectSound8 released"); if (slog) fflush(slog); }
    return (ULONG)n;
}
typedef struct { DWORD size, flags, bytes, reserved; WAVEFORMATEX *fmt; } Desc;
static HRESULT WINAPI d_CreateSoundBuffer(void *self, const Desc *d, void **out, void *outer)
{
    (void)self; (void)outer;
    EnterCriticalSection(&cs);
    int i;
    for (i = 0; i < MAX_BUF; i++)
        if (!bufs[i].used) break;
    if (i == MAX_BUF) { LeaveCriticalSection(&cs); return E_OUTOFMEMORY; }
    SBuf *b = &bufs[i];
    memset(b, 0, sizeof *b);
    b->index = i;
    b->used = 1;
    b->vtbl = b_vtbl;
    b->nvtbl = n_vtbl;
    b->ref = 1;
    b->flags = d->flags;
    if (d->flags & 1) {
        b->primary = 1;
    } else {
        const WAVEFORMATEX *w = d->fmt;
        b->ch = w->nChannels; b->bits = w->wBitsPerSample; b->align = w->nBlockAlign; b->rate = w->nSamplesPerSec;
        b->size = d->bytes - d->bytes % b->align;
        b->mem = malloc(b->size);
        memset(b->mem, b->bits == 8 ? 0x80 : 0, b->size);
    }
    sl("create %d flags %08lx bytes %lu rate %lu ch %u bits %u", i, (unsigned long)d->flags, (unsigned long)b->size, (unsigned long)b->rate, b->ch, b->bits);
    *out = b;
    LeaveCriticalSection(&cs);
    return S_OK;
}
static HRESULT WINAPI d_unimpl2(void *self, void *a) { (void)self; (void)a; sl("other unimplemented IDirectSound8(2)"); return E_NOTIMPL; }
static HRESULT WINAPI d_DuplicateSoundBuffer(void *self, void *a, void **out) { (void)self; (void)a; sl("other unimplemented DuplicateSoundBuffer"); *out = NULL; return E_NOTIMPL; }
static HRESULT WINAPI d_SetCooperativeLevel(void *self, HWND w, DWORD level) { (void)self; (void)w; sl("other SetCooperativeLevel %lu", (unsigned long)level); return S_OK; }
static HRESULT WINAPI d_Compact(void *self) { (void)self; sl("other Compact"); return S_OK; }
static void *d_vtbl[12] = {
    d_QueryInterface, d_AddRef, d_Release, d_CreateSoundBuffer, d_unimpl2 /* GetCaps */, d_DuplicateSoundBuffer,
    d_SetCooperativeLevel, d_Compact, d_unimpl2 /* GetSpeakerConfig */, d_unimpl2 /* SetSpeakerConfig */,
    d_unimpl2 /* Initialize */, d_unimpl2 /* VerifyCertification */,
};

static HRESULT WINAPI hook_DirectSoundCreate8(const GUID *dev, void **out, void *outer)
{
    (void)dev; (void)outer;
    ds.vtbl = d_vtbl;
    ds.ref = 1;
    *out = &ds;
    sl("other DirectSoundCreate8");
    probe_log("DirectSoundCreate8 answered by the sound recorder");
    return S_OK;
}

/* ---- once per counted frame: the play cursors ---- */
void probe_sound_frame(void)
{
    if (!slog) return;
    EnterCriticalSection(&cs);
    for (int i = 0; i < MAX_BUF; i++) {
        SBuf *b = &bufs[i];
        if (!b->used || !b->playing || b->primary || !b->size) continue;
        const double step = (double)b->rate * b->align / 60.0;
        double from = b->pos, to = from + step;
        for (int pass = 0; pass < 2; pass++) { /* the stretch up to the end, then the one after the wrap */
            const double hi = to < b->size ? to : (double)b->size;
            for (int k = 0; k < b->nnotify; k++)
                if (b->noff[k] != 0xffffffffu && b->noff[k] >= from && b->noff[k] < hi) {
                    sl("notify %d %lu", i, (unsigned long)b->noff[k]);
                    SetEvent(b->nev[k]);
                }
            if (to < b->size) break;
            if (!b->looping) {
                b->playing = 0;
                to = 0;
                sl("end %d", i);
                fire_stop(b);
                break;
            }
            from = 0;
            to -= b->size;
        }
        b->pos = to;
    }
    if (probe_frame_no % 60 == 0) fflush(slog);
    LeaveCriticalSection(&cs);
}

void probe_sound_init(void)
{
    char path[MAX_PATH + 16];
    InitializeCriticalSection(&cs);
    snprintf(path, sizeof path, "%s\\sound.log", probe_out_dir);
    slog = fopen(path, "w");
    if (slog) fprintf(slog, "# frame event buffer details (the sound recorder: mbacprobe_sound.c)\n");
    probe_log("DSOUND ordinal 11: %s", probe_hook_iat_ordinal("DSOUND.dll", 11, (void *)hook_DirectSoundCreate8) ? "hooked" : "not imported");
}

void probe_sound_done(void)
{
    if (slog) fclose(slog);
    slog = NULL;
}
