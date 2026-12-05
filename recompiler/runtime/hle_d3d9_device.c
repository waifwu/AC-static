/* Direct3D 9: the device, its textures and their surfaces, drawn through gfx.h.
 *
 * What the game uses is small and fixed (read from its code and from a Wine trace of a run to
 * the title, port-work/logs/reference_20261127_145338.log): one vertex format, 0x2c4
 * (pre-transformed position, diffuse, specular, two texture coordinates: gfx.h's GfxVertex
 * as it stands), indexed triangle lists passed by pointer, 32-bit textures filled through
 * LockRect, and a handful of render, stage and sampler states. The numbers of those states and
 * of their values are the same in Direct3D 9 as in the Direct3D 7 the backend was written for.
 *
 * Everything else stops the run by name: a method without an implementation, a state number
 * that was never seen, a format or usage that is not handled. Nothing is answered with an
 * error code, because the game's texture wrapper (0x40dd73) takes any failure but
 * E_OUTOFMEMORY as "no texture" and goes on drawing without it.
 *
 * Slot order and argument sizes are those of d3d9.h (mingw-w64). */
#include "hle.h"
#include "hle_gfx.h"
#include "hle_dshow.h"
#include "gfx.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FMT_A8R8G8B8 = 21, FMT_X8R8G8B8 = 22, FMT_R5G6B5 = 23 };
enum { D3DFMT_INDEX16 = 101, D3DRTYPE_SURFACE = 1, D3DRTYPE_TEXTURE = 3, D3DPT_LINELIST = 2, D3DPT_TRIANGLELIST = 4 };
#define FVF_GAME 0x2c4u
#define D3D_OK 0u

static void stopf(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
static void stopf(const char *fmt, ...)
{
    char why[240];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(why, sizeof why, fmt, ap);
    va_end(ap);
    hle_stop(why);
}

/* ------------------------------------------------------------------ call trace (MBR_D3D_TRACE)
 * One line per device, texture and surface call, with objects named by the order they were
 * created in (t1, t2, ...), so that tools/d3d_trace.py can compare a run with a Wine +d3d9
 * log. */
static FILE *trace_f;
static void trace_open(void)
{
    static int tried;
    if (tried++) return;
    const char *p = getenv("MBR_D3D_TRACE");
    if (p && *p && !(trace_f = fopen(p, "w"))) stopf("MBR_D3D_TRACE: cannot write %s", p);
}
static void tr(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void tr(const char *fmt, ...)
{
    if (!trace_f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(trace_f, fmt, ap);
    va_end(ap);
    fputc('\n', trace_f);
}

/* ------------------------------------------------------------------ textures */
typedef struct Tex {
    int live, w, h;
    uint32_t fmt;
    uint32_t mem;        /* guest memory LockRect hands out: w * h * 4 bytes, top row first */
    uint32_t obj, surf;  /* the IDirect3DTexture9 object, and its level 0 surface once asked for */
    int gtex, dirty;     /* gfx texture, and whether mem changed since the last upload */
    int rt;              /* a texture to draw into (usage 1): its gfx target; it has no mem and takes no locks */
    int locks;           /* LockRect calls not yet unlocked */
    int filled;          /* UnlockRect calls so far: after the first, a lock is a lock again */
    unsigned ordinal;    /* 1 for the first texture created, 2 for the next... */
    unsigned born;       /* the present count when it was created */
} Tex;
#define MAX_TEX 4096
static Tex texs[MAX_TEX];
static unsigned n_tex_created, n_tex_freed, n_locks, n_presents, n_draws;
static unsigned n_relocks, n_relocked;       /* locks of a texture filled before, and how many textures saw one */
static uint64_t tex_bytes, tex_bytes_peak;  /* guest memory held as texture pixels */

static struct {
    uint32_t obj;            /* IDirect3DDevice9, 0 before CreateDevice */
    int w, h, bb;            /* back buffer size and its gfx target */
    int cur, cur_w, cur_h;   /* the target draws go to: the back buffer, or a texture's (SetRenderTarget) */
    uint32_t bb_fmt, bb_surf;
    uint32_t rs[256];        /* render states */
    uint32_t tss[2][33];     /* texture stage states, two stages */
    uint32_t samp[2][14];    /* sampler states */
    int tex[2];              /* bound textures (index into texs), 0 = none */
    uint32_t fvf;
    int in_scene;
} dev;

static uint8_t *scratch(size_t n)
{
    static uint8_t *buf;
    static size_t cap;
    if (n > cap) {
        cap = n + (n >> 2);
        buf = realloc(buf, cap);
        if (!buf) hle_stop("out of host memory (Direct3D scratch buffer)");
    }
    return buf;
}

static void tex_upload(Tex *t)
{
    size_t n = (size_t)t->w * (size_t)t->h;
    uint8_t *px = scratch(n * 4);
    const uint8_t *s = G2H(t->mem);
    const int opaque = t->fmt == FMT_X8R8G8B8;
    for (size_t i = 0; i < n; i++, s += 4) { /* B G R A in memory -> R G B A */
        px[4 * i] = s[2];
        px[4 * i + 1] = s[1];
        px[4 * i + 2] = s[0];
        px[4 * i + 3] = opaque ? 255 : s[3];
    }
    if (!t->gtex) t->gtex = gfx_texture_new();
    gfx_texture_upload(t->gtex, t->w, t->h, px);
    t->dirty = 0;
}

/* ---- IDirect3DSurface9: level 0 of a texture, or the back buffer ----
 * extra: +0 texture index (0 = the back buffer). A texture's surface has no life of its own:
 * AddRef and Release go to the texture, as in Direct3D. */
#define SURF "IDirect3DSurface9"
static int surf_tex(uint32_t obj) { return (int)rd32(com_extra(obj)); }

static uint32_t tex_release(Tex *t);

static uint32_t surf_AddRef(HleCtx *c)
{
    int ti = surf_tex(ARG(0));
    uint32_t o = ti ? texs[ti].obj : ARG(0);
    wr32(o + 4, rd32(o + 4) + 1);
    return rd32(o + 4);
}
static uint32_t surf_Release(HleCtx *c)
{
    int ti = surf_tex(ARG(0));
    if (ti) return tex_release(&texs[ti]);
    uint32_t n = rd32(ARG(0) + 4);
    if (n) wr32(ARG(0) + 4, --n);
    return n;
}

static void put_desc(uint32_t p, uint32_t fmt, uint32_t type, uint32_t usage, uint32_t pool, int w, int h)
{
    wr32(p, fmt); wr32(p + 4, type); wr32(p + 8, usage); wr32(p + 12, pool);
    wr32(p + 16, 0); wr32(p + 20, 0); /* no multisampling */
    wr32(p + 24, (uint32_t)w); wr32(p + 28, (uint32_t)h);
}
static uint32_t surf_GetDesc(HleCtx *c)
{
    int ti = surf_tex(ARG(0));
    if (ti) put_desc(ARG(1), texs[ti].fmt, D3DRTYPE_SURFACE, texs[ti].rt ? 1 : 0, texs[ti].rt ? 0 : 1, texs[ti].w, texs[ti].h);
    else put_desc(ARG(1), dev.bb_fmt, D3DRTYPE_SURFACE, 1 /* render target */, 0, dev.w, dev.h);
    return D3D_OK;
}

static uint32_t lock_tex(Tex *t, uint32_t out, uint32_t rect, uint32_t flags, const char *who)
{
    uint32_t x = 0, y = 0;
    if (t->rt) stopf("%s::LockRect on a texture created to be drawn into (t%u) is not implemented", who, t->ordinal);
    if (rect) {
        x = rd32(rect); y = rd32(rect + 4);
        if (x >= (uint32_t)t->w || y >= (uint32_t)t->h || rd32(rect + 8) > (uint32_t)t->w || rd32(rect + 12) > (uint32_t)t->h)
            stopf("%s::LockRect: rectangle (%u,%u)-(%u,%u) outside a %dx%d texture", who, x, y, rd32(rect + 8),
                  rd32(rect + 12), t->w, t->h);
    }
    wr32(out, (uint32_t)t->w * 4);                           /* Pitch */
    wr32(out + 4, t->mem + (y * (uint32_t)t->w + x) * 4);    /* pBits */
    t->locks++;
    n_locks++;
    if (t->filled) { n_relocks++; if (t->filled == 1) n_relocked++; }
    tr("LockRect t%u %s flags %x", t->ordinal, rect ? "rect" : "whole", flags);
    return D3D_OK;
}
static uint32_t unlock_tex(Tex *t, const char *who)
{
    if (!t->locks) stopf("%s::UnlockRect on a texture that is not locked", who);
    t->locks--;
    t->dirty = 1;
    if (t->filled < 2) t->filled++;
    tr("UnlockRect t%u", t->ordinal);
    return D3D_OK;
}
static uint32_t surf_LockRect(HleCtx *c)
{
    int ti = surf_tex(ARG(0));
    if (!ti) hle_stop(SURF "::LockRect on the back buffer is not implemented");
    return lock_tex(&texs[ti], ARG(1), ARG(2), ARG(3), SURF);
}
static uint32_t surf_UnlockRect(HleCtx *c)
{
    int ti = surf_tex(ARG(0));
    if (!ti) hle_stop(SURF "::UnlockRect on the back buffer is not implemented");
    return unlock_tex(&texs[ti], SURF);
}

#define SM(name, bytes) { "COM", SURF "::" name, bytes, "", NULL }
#define SMI(name, bytes, fn) { "COM", SURF "::" name, bytes, "", fn }
static const HleDef surf_methods[] = {
    SM("QueryInterface", 12), SMI("AddRef", 4, surf_AddRef), SMI("Release", 4, surf_Release),
    SM("GetDevice", 8), SM("SetPrivateData", 20), SM("GetPrivateData", 16), SM("FreePrivateData", 8),
    SM("SetPriority", 8), SM("GetPriority", 4), SM("PreLoad", 4), SM("GetType", 4), SM("GetContainer", 12),
    SMI("GetDesc", 8, surf_GetDesc), SMI("LockRect", 16, surf_LockRect), SMI("UnlockRect", 4, surf_UnlockRect),
    SM("GetDC", 8), SM("ReleaseDC", 8),
};
static ComClass cls_surf = { SURF, surf_methods, sizeof surf_methods / sizeof surf_methods[0], NULL, 0 };

/* ---- IDirect3DTexture9 ---- extra: +0 index into texs */
#define TEX "IDirect3DTexture9"
static Tex *tex_of(uint32_t obj)
{
    uint32_t i = rd32(com_extra(obj));
    if (!i || i >= MAX_TEX || !texs[i].live || texs[i].obj != obj) stopf(TEX ": %08x is not a live texture", obj);
    return &texs[i];
}

static uint32_t tex_release(Tex *t)
{
    uint32_t n = rd32(t->obj + 4);
    if (n) wr32(t->obj + 4, --n);
    if (n) return n;
    tr("Release t%u", t->ordinal);
    int ti = (int)(t - texs);
    for (int s = 0; s < 2; s++)
        if (dev.tex[s] == ti) dev.tex[s] = 0; /* Direct3D holds a reference for a bound texture; the game unbinds first */
    if (t->rt) {
        if (dev.cur == t->rt) { dev.cur = dev.bb; dev.cur_w = dev.w; dev.cur_h = dev.h; }
        gfx_target_free(t->rt); /* and with it t->gtex, the handle that samples it */
    } else {
        if (t->gtex) gfx_texture_free(t->gtex);
        hle_heap_free(t->mem);
        tex_bytes -= (uint64_t)t->w * t->h * 4;
    }
    if (t->surf) com_free(t->surf);
    com_free(t->obj);
    memset(t, 0, sizeof *t);
    n_tex_freed++;
    return 0;
}

static const ComClass *tex_query(const uint8_t iid[16]);
static uint32_t tex_Release(HleCtx *c) { return tex_release(tex_of(ARG(0))); }
static uint32_t tex_GetType(HleCtx *c) { (void)c; return D3DRTYPE_TEXTURE; }
static uint32_t tex_GetLevelCount(HleCtx *c) { (void)c; return 1; }
static void need_level0(uint32_t level, const char *m)
{
    if (level) stopf(TEX "::%s: level %u of a texture that has one level", m, level);
}
static uint32_t tex_GetLevelDesc(HleCtx *c)
{
    Tex *t = tex_of(ARG(0));
    need_level0(ARG(1), "GetLevelDesc");
    put_desc(ARG(2), t->fmt, D3DRTYPE_SURFACE, t->rt ? 1 : 0, t->rt ? 0 : 1, t->w, t->h);
    return D3D_OK;
}
static uint32_t tex_GetSurfaceLevel(HleCtx *c)
{
    Tex *t = tex_of(ARG(0));
    need_level0(ARG(1), "GetSurfaceLevel");
    if (!t->surf) {
        t->surf = com_new(&cls_surf, 4);
        wr32(t->surf + 4, 0); /* its count is the texture's */
        wr32(com_extra(t->surf), (uint32_t)(t - texs));
    }
    wr32(t->obj + 4, rd32(t->obj + 4) + 1);
    wr32(ARG(2), t->surf);
    return D3D_OK;
}
static uint32_t tex_LockRect(HleCtx *c)
{
    need_level0(ARG(1), "LockRect");
    return lock_tex(tex_of(ARG(0)), ARG(2), ARG(3), ARG(4), TEX);
}
static uint32_t tex_UnlockRect(HleCtx *c)
{
    need_level0(ARG(1), "UnlockRect");
    return unlock_tex(tex_of(ARG(0)), TEX);
}

#define TM(name, bytes) { "COM", TEX "::" name, bytes, "", NULL }
#define TMI(name, bytes, fn) { "COM", TEX "::" name, bytes, "", fn }
static const HleDef tex_methods[] = {
    { "COM", TEX "::QueryInterface", 12, "xgx", com_QueryInterface }, { "COM", TEX "::AddRef", 4, "", com_AddRef },
    TMI("Release", 4, tex_Release),
    TM("GetDevice", 8), TM("SetPrivateData", 20), TM("GetPrivateData", 16), TM("FreePrivateData", 8),
    TM("SetPriority", 8), TM("GetPriority", 4), TM("PreLoad", 4), TMI("GetType", 4, tex_GetType), TM("SetLOD", 8),
    TM("GetLOD", 4), TMI("GetLevelCount", 4, tex_GetLevelCount), TM("SetAutoGenFilterType", 8),
    TM("GetAutoGenFilterType", 4), TM("GenerateMipSubLevels", 4), TMI("GetLevelDesc", 12, tex_GetLevelDesc),
    TMI("GetSurfaceLevel", 12, tex_GetSurfaceLevel), TMI("LockRect", 20, tex_LockRect),
    TMI("UnlockRect", 8, tex_UnlockRect), TM("AddDirtyRect", 8),
};
static ComClass cls_tex = { TEX, tex_methods, sizeof tex_methods / sizeof tex_methods[0], tex_query, 0 };

/* IDirect3DTexture9 and the two interfaces it derives from are the same object. */
static const ComClass *tex_query(const uint8_t iid[16])
{
    static const uint8_t ids[3][16] = {
        { 0x27, 0x12, 0xc3, 0x85, 0xe5, 0x3d, 0x00, 0x4f, 0x9b, 0x3a, 0xf1, 0x1a, 0xc3, 0x8c, 0x18, 0xb5 }, /* IDirect3DTexture9 */
        { 0x7e, 0xa8, 0x0c, 0x58, 0x3c, 0x1d, 0x54, 0x4d, 0x99, 0x1d, 0xb7, 0xd3, 0xe3, 0xc2, 0x98, 0xce }, /* IDirect3DBaseTexture9 */
        { 0x5d, 0xc0, 0xee, 0x05, 0x7d, 0x8f, 0x62, 0x43, 0xb9, 0x99, 0xd1, 0xba, 0xf3, 0x57, 0xc7, 0x04 }, /* IDirect3DResource9 */
    };
    for (int i = 0; i < 3; i++)
        if (!memcmp(iid, ids[i], 16)) return &cls_tex;
    return NULL;
}

/* ------------------------------------------------------------------ the device */
#define DEV "IDirect3DDevice9"

/* Direct3D 9's defaults for the states the layer keeps. */
static void state_defaults(void)
{
    memset(dev.rs, 0, sizeof dev.rs);
    memset(dev.tss, 0, sizeof dev.tss);
    memset(dev.samp, 0, sizeof dev.samp);
    dev.rs[7] = 0;            /* ZENABLE: no depth buffer was asked for (checked in CreateDevice) */
    dev.rs[8] = 3;            /* FILLMODE solid */
    dev.rs[9] = 2;            /* SHADEMODE gouraud */
    dev.rs[14] = 1;           /* ZWRITEENABLE */
    dev.rs[19] = 2;           /* SRCBLEND one */
    dev.rs[20] = 1;           /* DESTBLEND zero */
    dev.rs[22] = 3;           /* CULLMODE counter-clockwise */
    dev.rs[25] = 8;           /* ALPHAFUNC always */
    dev.rs[60] = 0xFFFFFFFFu; /* TEXTUREFACTOR */
    for (int s = 0; s < 2; s++) {
        dev.tss[s][1] = s ? 1 : 4; /* COLOROP: modulate in stage 0, disabled after */
        dev.tss[s][2] = 2;         /* COLORARG1 texture */
        dev.tss[s][3] = 1;         /* COLORARG2 current */
        dev.tss[s][4] = s ? 1 : 2; /* ALPHAOP: select arg 1 in stage 0, disabled after */
        dev.tss[s][5] = 2;         /* ALPHAARG1 texture */
        dev.tss[s][6] = 1;         /* ALPHAARG2 current */
        dev.tss[s][11] = (uint32_t)s; /* TEXCOORDINDEX */
        dev.samp[s][1] = dev.samp[s][2] = 1; /* ADDRESSU, ADDRESSV wrap */
        dev.samp[s][5] = dev.samp[s][6] = 1; /* MAGFILTER, MINFILTER point */
    }
    dev.tex[0] = dev.tex[1] = 0;
    dev.fvf = 0;
}

static uint32_t dev_TestCooperativeLevel(HleCtx *c) { (void)c; return D3D_OK; }
static uint32_t dev_SetDialogBoxMode(HleCtx *c) { tr("SetDialogBoxMode %u", ARG(1)); return D3D_OK; }

static uint32_t dev_GetBackBuffer(HleCtx *c)
{
    if (ARG(1) != 0 || ARG(2) != 0 || ARG(3) != 0)
        stopf(DEV "::GetBackBuffer(swap chain %u, buffer %u, type %u): only the one back buffer exists", ARG(1), ARG(2), ARG(3));
    if (!dev.bb_surf) {
        dev.bb_surf = com_new(&cls_surf, 4);
        wr32(dev.bb_surf + 4, 0);
        wr32(com_extra(dev.bb_surf), 0);
    }
    wr32(dev.bb_surf + 4, rd32(dev.bb_surf + 4) + 1);
    wr32(ARG(4), dev.bb_surf);
    tr("GetBackBuffer");
    return D3D_OK;
}

static uint32_t dev_CreateTexture(HleCtx *c)
{
    uint32_t w = ARG(1), h = ARG(2), levels = ARG(3), usage = ARG(4), fmt = ARG(5), pool = ARG(6), out = ARG(7);
    tr("CreateTexture %u %u levels %u usage %x format %u pool %u", w, h, levels, usage, fmt, pool);
    if (fmt != FMT_A8R8G8B8 && fmt != FMT_X8R8G8B8) stopf(DEV "::CreateTexture: format %u is not implemented (%ux%u)", fmt, w, h);
    if (usage & ~1u) stopf(DEV "::CreateTexture: usage 0x%x is not implemented (only 1, a texture to draw into)", usage);
    if (levels != 1) stopf(DEV "::CreateTexture: %u levels asked for, one is implemented", levels);
    if (!w || !h || w > 4096 || h > 4096) stopf(DEV "::CreateTexture: size %ux%u", w, h);
    if (ARG(8)) hle_stop(DEV "::CreateTexture with a shared handle");
    int ti = 0;
    for (int i = 1; i < MAX_TEX && !ti; i++)
        if (!texs[i].live) ti = i;
    if (!ti) hle_stop(DEV "::CreateTexture: more live textures than the table holds (MAX_TEX)");
    Tex *t = &texs[ti];
    memset(t, 0, sizeof *t);
    t->live = 1; t->w = (int)w; t->h = (int)h; t->fmt = fmt;
    if (usage) {
        /* A texture to draw into: the game's two 640x480 ones for its F12 "Filter" mode (0x441350),
         * where each frame is drawn into one and that one then drawn onto the back buffer. Its
         * pixels live in the renderer only. */
        if (fmt != FMT_X8R8G8B8) stopf(DEV "::CreateTexture: a texture to draw into of format %u is not implemented", fmt);
        t->rt = gfx_target_new((int)w, (int)h);
        t->gtex = gfx_target_texture(t->rt);
    } else {
        t->mem = hle_heap_alloc(w * h * 4, 1);
        if (!t->mem) hle_stop(DEV "::CreateTexture: the guest heap is full");
        t->dirty = 1;
        tex_bytes += (uint64_t)w * h * 4;
        if (tex_bytes > tex_bytes_peak) tex_bytes_peak = tex_bytes;
    }
    t->ordinal = ++n_tex_created;
    { /* MBR_TEX_STOP=N: stop when texture N is created, to see who creates it (the stop report has the stack) */
        static long stop_at = -1;
        if (stop_at < 0) { const char *p = getenv("MBR_TEX_STOP"); stop_at = p && *p ? atol(p) : 0; }
        if (stop_at && (long)n_tex_created == stop_at) stopf("MBR_TEX_STOP: texture t%u (%ux%u) created", n_tex_created, w, h);
    }
    t->born = n_presents;
    t->obj = com_new(&cls_tex, 4);
    wr32(com_extra(t->obj), (uint32_t)ti);
    wr32(out, t->obj);
    (void)pool; /* managed or not, the pixels live in t->mem and are uploaded when they changed */
    return D3D_OK;
}

static uint32_t dev_SetRenderTarget(HleCtx *c)
{
    uint32_t surf = ARG(2);
    if (ARG(1) != 0) stopf(DEV "::SetRenderTarget: target index %u", ARG(1));
    if (!surf) hle_stop(DEV "::SetRenderTarget(0, NULL)");
    if (surf == dev.bb_surf) {
        dev.cur = dev.bb; dev.cur_w = dev.w; dev.cur_h = dev.h;
        tr("SetRenderTarget backbuffer");
        return D3D_OK;
    }
    int ti = surf_tex(surf);
    if (ti <= 0 || ti >= MAX_TEX || !texs[ti].live || texs[ti].surf != surf) stopf(DEV "::SetRenderTarget: %08x is not a surface of a live texture", surf);
    if (!texs[ti].rt) stopf(DEV "::SetRenderTarget to texture t%u, which was not created to be drawn into", texs[ti].ordinal);
    dev.cur = texs[ti].rt; dev.cur_w = texs[ti].w; dev.cur_h = texs[ti].h;
    tr("SetRenderTarget t%u", texs[ti].ordinal);
    return D3D_OK;
}

static uint32_t dev_BeginScene(HleCtx *c) { (void)c; dev.in_scene = 1; tr("BeginScene"); return D3D_OK; }
static uint32_t dev_EndScene(HleCtx *c) { (void)c; dev.in_scene = 0; tr("EndScene"); return D3D_OK; }

static uint32_t dev_Clear(HleCtx *c)
{
    uint32_t count = ARG(1), rects = ARG(2), flags = ARG(3), color = ARG(4);
    tr("Clear rects %u flags %x color %08x", count, flags, color);
    if (flags & ~1u) stopf(DEV "::Clear: flags 0x%x (only the colour target exists, flag 1)", flags);
    if (!(flags & 1)) return D3D_OK;
    if (!count) {
        gfx_target_clear(dev.cur, 0, 0, dev.cur_w, dev.cur_h, color);
        return D3D_OK;
    }
    for (uint32_t i = 0; i < count; i++) { /* D3DRECT: x1 y1 x2 y2 */
        int x0 = (int)rd32(rects + 16 * i), y0 = (int)rd32(rects + 16 * i + 4);
        int x1 = (int)rd32(rects + 16 * i + 8), y1 = (int)rd32(rects + 16 * i + 12);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > dev.cur_w) x1 = dev.cur_w;
        if (y1 > dev.cur_h) y1 = dev.cur_h;
        if (x0 < x1 && y0 < y1) gfx_target_clear(dev.cur, x0, y0, x1, y1, color);
    }
    return D3D_OK;
}

/* Render states. Kept and used: 15 ALPHATESTENABLE, 19 SRCBLEND, 20 DESTBLEND, 24 ALPHAREF,
 * 25 ALPHAFUNC, 26 DITHERENABLE, 27 ALPHABLENDENABLE, 29 SPECULARENABLE, 60 TEXTUREFACTOR.
 * Kept and checked at each draw, since the backend has no depth buffer, culling or wireframe:
 * 7 ZENABLE, 8 FILLMODE, 22 CULLMODE. Without effect on pre-transformed vertices or on a
 * target that is not multisampled: 9 SHADEMODE (gouraud only), 14 ZWRITEENABLE,
 * 143 NORMALIZENORMALS, 161 MULTISAMPLEANTIALIAS. Any other number stops the run. */
static uint32_t dev_SetRenderState(HleCtx *c)
{
    uint32_t s = ARG(1), v = ARG(2);
    tr("SetRenderState %u %x", s, v);
    switch (s) {
    case 7: case 8: case 14: case 15: case 19: case 20: case 22: case 24: case 25: case 26: case 27: case 29: case 60:
    case 143: case 161:
        break;
    case 9:
        if (v != 2) stopf(DEV "::SetRenderState: shade mode %u (gouraud, 2, is what the backend does)", v);
        break;
    default:
        stopf(DEV "::SetRenderState: state %u (value 0x%x) is not implemented", s, v);
    }
    if ((s == 19 || s == 20) && (v < 1 || v > 13)) stopf(DEV "::SetRenderState: blend factor %u for state %u", v, s);
    dev.rs[s] = v;
    return D3D_OK;
}

static uint32_t dev_SetTexture(HleCtx *c)
{
    uint32_t stage = ARG(1), obj = ARG(2);
    if (stage > 1) stopf(DEV "::SetTexture: stage %u (two stages are implemented)", stage);
    Tex *t = obj ? tex_of(obj) : NULL;
    dev.tex[stage] = t ? (int)(t - texs) : 0;
    if (t) tr("SetTexture %u t%u", stage, t->ordinal);
    else tr("SetTexture %u none", stage);
    return D3D_OK;
}

/* Stage states kept: 1 COLOROP, 2 COLORARG1, 3 COLORARG2, 4 ALPHAOP, 5 ALPHAARG1, 6 ALPHAARG2,
 * 11 TEXCOORDINDEX. */
static uint32_t dev_SetTextureStageState(HleCtx *c)
{
    uint32_t stage = ARG(1), s = ARG(2), v = ARG(3);
    tr("SetTextureStageState %u %u %x", stage, s, v);
    if (stage > 1) stopf(DEV "::SetTextureStageState: stage %u (two stages are implemented)", stage);
    if (!((s >= 1 && s <= 6) || s == 11)) stopf(DEV "::SetTextureStageState: state %u (value 0x%x) is not implemented", s, v);
    if (s == 11 && v > 1) stopf(DEV "::SetTextureStageState: texture coordinate index 0x%x", v);
    dev.tss[stage][s] = v;
    return D3D_OK;
}

/* Sampler states kept: 1 ADDRESSU, 2 ADDRESSV, 5 MAGFILTER, 6 MINFILTER (point or linear). */
static uint32_t dev_SetSamplerState(HleCtx *c)
{
    uint32_t smp = ARG(1), s = ARG(2), v = ARG(3);
    tr("SetSamplerState %u %u %x", smp, s, v);
    if (smp > 1) stopf(DEV "::SetSamplerState: sampler %u (two are implemented)", smp);
    if (s == 1 || s == 2) {
        if (v < 1 || v > 3) stopf(DEV "::SetSamplerState: address mode %u", v);
    } else if (s == 5 || s == 6) {
        /* 3, anisotropic: the game's F12 "Filter" mode draws its copy of the frame with it. The
         * game never sets a maximum anisotropy, and at the default of 1 it is the linear filter. */
        if (v == 3) v = 2;
        if (v != 1 && v != 2) stopf(DEV "::SetSamplerState: filter %u (point, linear and anisotropic are implemented)", v);
    } else {
        stopf(DEV "::SetSamplerState: state %u (value 0x%x) is not implemented", s, v);
    }
    dev.samp[smp][s] = v;
    return D3D_OK;
}

static uint32_t dev_SetFVF(HleCtx *c)
{
    if (ARG(1) != FVF_GAME) stopf(DEV "::SetFVF(0x%x): only 0x2c4 is implemented", ARG(1));
    dev.fvf = ARG(1);
    tr("SetFVF %x", ARG(1));
    return D3D_OK;
}

static void build_state(GfxState *g)
{
    memset(g, 0, sizeof *g);
    for (int s = 0; s < 2; s++) {
        GfxStage *st = &g->st[s];
        const uint32_t *t = dev.tss[s], *m = dev.samp[s];
        st->colorop = (int)t[1]; st->carg1 = (int)t[2]; st->carg2 = (int)t[3];
        st->alphaop = (int)t[4]; st->aarg1 = (int)t[5]; st->aarg2 = (int)t[6];
        st->texcoord = (int)t[11];
        st->addressu = (int)m[1]; st->addressv = (int)m[2];
        st->magfilter = (int)m[5]; st->minfilter = (int)m[6];
        if (dev.tex[s]) {
            Tex *x = &texs[dev.tex[s]];
            if (x->locks) stopf(DEV ": a draw uses texture t%u while it is locked", x->ordinal);
            if (x->rt && x->rt == dev.cur) stopf(DEV ": a draw into texture t%u samples the same texture", x->ordinal);
            if (x->dirty) tex_upload(x);
            st->tex = x->gtex;
        }
    }
    g->blend_enable = dev.rs[27] != 0;
    g->srcblend = (int)dev.rs[19];
    g->destblend = (int)dev.rs[20];
    g->alphatest_enable = dev.rs[15] != 0;
    g->alphafunc = (int)dev.rs[25];
    g->alpharef = (int)(dev.rs[24] & 0xFF);
    g->specular_enable = dev.rs[29] != 0;
    g->dither_enable = dev.rs[26] != 0; /* the backend dithers 16-bit targets only */
    g->tfactor = dev.rs[60];
    g->vp_x = 0; g->vp_y = 0; g->vp_w = dev.cur_w; g->vp_h = dev.cur_h; /* the game never sets a viewport: the whole target */
}

static uint32_t dev_DrawIndexedPrimitiveUP(HleCtx *c)
{
    uint32_t type = ARG(1), min_idx = ARG(2), nv = ARG(3), prims = ARG(4), idx = ARG(5), ifmt = ARG(6), verts = ARG(7),
             stride = ARG(8);
    tr("DrawIndexedPrimitiveUP type %u verts %u prims %u", type, nv, prims);
    if (type != D3DPT_TRIANGLELIST && type != D3DPT_LINELIST)
        stopf(DEV "::DrawIndexedPrimitiveUP: primitive type %u (triangle and line lists are implemented)", type);
    if (ifmt != D3DFMT_INDEX16) stopf(DEV "::DrawIndexedPrimitiveUP: index format %u (16-bit is implemented)", ifmt);
    if (dev.fvf != FVF_GAME || stride != sizeof(GfxVertex))
        stopf(DEV "::DrawIndexedPrimitiveUP: vertex format 0x%x, %u bytes each (0x2c4 and 40 are implemented)", dev.fvf, stride);
    if (min_idx) stopf(DEV "::DrawIndexedPrimitiveUP: lowest index %u", min_idx);
    if (dev.rs[7] || dev.rs[8] != 3 || dev.rs[22] != 1)
        stopf(DEV ": a draw with depth test %u, fill mode %u, cull mode %u (the backend has no depth buffer, "
              "fills, and does not cull: 0, 3, 1)", dev.rs[7], dev.rs[8], dev.rs[22]);
    if (!nv || !prims) return D3D_OK;
    static GfxVertex *vbuf;
    static uint16_t *ibuf;
    static uint32_t vcap, icap;
    uint32_t ni = prims * (type == D3DPT_LINELIST ? 2 : 3);
    if (nv > vcap) { vcap = nv + 1024; vbuf = realloc(vbuf, vcap * sizeof *vbuf); }
    if (ni > icap) { icap = ni + 4096; ibuf = realloc(ibuf, icap * sizeof *ibuf); }
    if (!vbuf || !ibuf) hle_stop("out of host memory (Direct3D vertices)");
    memcpy(vbuf, G2H(verts), nv * sizeof *vbuf); /* the same layout: little-endian floats and colours */
    for (uint32_t i = 0; i < ni; i++) {
        ibuf[i] = rd16(idx + 2 * i);
        if (ibuf[i] >= nv) stopf(DEV "::DrawIndexedPrimitiveUP: index %u of %u vertices", ibuf[i], nv);
    }
    GfxState g;
    build_state(&g);
    if (hle_log_verbose()) {
        const GfxVertex *v = &vbuf[0];
        hle_log("  draw %u %s | tex t%u,t%u | s0 %d(%x,%x)/%d(%x,%x) s1 %d/%d | blend %d %d/%d atest %d %d/%d spec %d"
                " | v0 %.1f,%.1f z%.3f w%.3f d%08x s%08x uv %.3f,%.3f\n",
                prims, type == D3DPT_LINELIST ? "lines" : "triangles", dev.tex[0] ? texs[dev.tex[0]].ordinal : 0, dev.tex[1] ? texs[dev.tex[1]].ordinal : 0, g.st[0].colorop,
                g.st[0].carg1, g.st[0].carg2, g.st[0].alphaop, g.st[0].aarg1, g.st[0].aarg2, g.st[1].colorop, g.st[1].alphaop,
                g.blend_enable, g.srcblend, g.destblend, g.alphatest_enable, g.alphafunc, g.alpharef, g.specular_enable,
                v->x, v->y, v->z, v->rhw, v->diffuse, v->specular, v->u0, v->v0);
        if (type == D3DPT_LINELIST) /* a line is short enough to log whole */
            for (uint32_t i = 0; i + 1 < ni && i < 8; i += 2)
                hle_log("    line %.1f,%.1f d%08x to %.1f,%.1f d%08x\n", vbuf[ibuf[i]].x, vbuf[ibuf[i]].y, vbuf[ibuf[i]].diffuse,
                        vbuf[ibuf[i + 1]].x, vbuf[ibuf[i + 1]].y, vbuf[ibuf[i + 1]].diffuse);
    }
    gfx_draw(dev.cur, &g, type == D3DPT_LINELIST ? GFX_LINES : GFX_TRIANGLES, vbuf, (int)nv, ibuf, (int)ni);
    n_draws++;
    return D3D_OK;
}

/* Present. The browser build shows a paced frame from the frame hook, before its wait
 * (hle_frame.c); the game's own Present, which follows the wait, then has nothing left to do. */
static int shown_early;
static void show_backbuffer(void)
{
    if (!hle_dshow_present()) gfx_present(dev.bb); /* the movie's video window covers the game's */
    hle_gfx_swap();
}
static uint32_t dev_Present(HleCtx *c)
{
    if (ARG(1) || ARG(2) || ARG(3) || ARG(4))
        stopf(DEV "::Present with a source %08x, destination %08x, window %08x or dirty region %08x", ARG(1), ARG(2), ARG(3), ARG(4));
    tr("Present");
    n_presents++;
    if (shown_early) shown_early = 0;
    else show_backbuffer();
    return D3D_OK;
}

#define DM(name, bytes) { "COM", DEV "::" name, bytes, "", NULL }
#define DMI(name, bytes, fn) { "COM", DEV "::" name, bytes, "", fn }
static const HleDef dev_methods[] = {
    { "COM", DEV "::QueryInterface", 12, "xgx", com_QueryInterface }, { "COM", DEV "::AddRef", 4, "", com_AddRef },
    { "COM", DEV "::Release", 4, "", com_Release },
    DMI("TestCooperativeLevel", 4, dev_TestCooperativeLevel), DM("GetAvailableTextureMem", 4), DM("EvictManagedResources", 4),
    DM("GetDirect3D", 8), DM("GetDeviceCaps", 8), DM("GetDisplayMode", 12), DM("GetCreationParameters", 8),
    DM("SetCursorProperties", 16), DM("SetCursorPosition", 16), DM("ShowCursor", 8), DM("CreateAdditionalSwapChain", 12),
    DM("GetSwapChain", 12), DM("GetNumberOfSwapChains", 4), DM("Reset", 8), DMI("Present", 20, dev_Present),
    DMI("GetBackBuffer", 20, dev_GetBackBuffer), DM("GetRasterStatus", 12), DMI("SetDialogBoxMode", 8, dev_SetDialogBoxMode),
    DM("SetGammaRamp", 16), DM("GetGammaRamp", 12), DMI("CreateTexture", 36, dev_CreateTexture),
    DM("CreateVolumeTexture", 40), DM("CreateCubeTexture", 32), DM("CreateVertexBuffer", 28), DM("CreateIndexBuffer", 28),
    DM("CreateRenderTarget", 36), DM("CreateDepthStencilSurface", 36), DM("UpdateSurface", 20), DM("UpdateTexture", 12),
    DM("GetRenderTargetData", 12), DM("GetFrontBufferData", 12), DM("StretchRect", 24), DM("ColorFill", 16),
    DM("CreateOffscreenPlainSurface", 28), DMI("SetRenderTarget", 12, dev_SetRenderTarget), DM("GetRenderTarget", 12),
    DM("SetDepthStencilSurface", 8), DM("GetDepthStencilSurface", 8), DMI("BeginScene", 4, dev_BeginScene),
    DMI("EndScene", 4, dev_EndScene), DMI("Clear", 28, dev_Clear), DM("SetTransform", 12), DM("GetTransform", 12),
    DM("MultiplyTransform", 12), DM("SetViewport", 8), DM("GetViewport", 8), DM("SetMaterial", 8), DM("GetMaterial", 8),
    DM("SetLight", 12), DM("GetLight", 12), DM("LightEnable", 12), DM("GetLightEnable", 12), DM("SetClipPlane", 12),
    DM("GetClipPlane", 12), DMI("SetRenderState", 12, dev_SetRenderState), DM("GetRenderState", 12),
    DM("CreateStateBlock", 12), DM("BeginStateBlock", 4), DM("EndStateBlock", 8), DM("SetClipStatus", 8),
    DM("GetClipStatus", 8), DM("GetTexture", 12), DMI("SetTexture", 12, dev_SetTexture), DM("GetTextureStageState", 16),
    DMI("SetTextureStageState", 16, dev_SetTextureStageState), DM("GetSamplerState", 16),
    DMI("SetSamplerState", 16, dev_SetSamplerState), DM("ValidateDevice", 8), DM("SetPaletteEntries", 12),
    DM("GetPaletteEntries", 12), DM("SetCurrentTexturePalette", 8), DM("GetCurrentTexturePalette", 8),
    DM("SetScissorRect", 8), DM("GetScissorRect", 8), DM("SetSoftwareVertexProcessing", 8),
    DM("GetSoftwareVertexProcessing", 4), DM("SetNPatchMode", 8), DM("GetNPatchMode", 4), DM("DrawPrimitive", 16),
    DM("DrawIndexedPrimitive", 28), DM("DrawPrimitiveUP", 20), DMI("DrawIndexedPrimitiveUP", 36, dev_DrawIndexedPrimitiveUP),
    DM("ProcessVertices", 28), DM("CreateVertexDeclaration", 12), DM("SetVertexDeclaration", 8),
    DM("GetVertexDeclaration", 8), DMI("SetFVF", 8, dev_SetFVF), DM("GetFVF", 8), DM("CreateVertexShader", 12),
    DM("SetVertexShader", 8), DM("GetVertexShader", 8), DM("SetVertexShaderConstantF", 20),
    DM("GetVertexShaderConstantF", 20), DM("SetVertexShaderConstantI", 20), DM("GetVertexShaderConstantI", 20),
    DM("SetVertexShaderConstantB", 20), DM("GetVertexShaderConstantB", 20), DM("SetStreamSource", 20),
    DM("GetStreamSource", 20), DM("SetStreamSourceFreq", 12), DM("GetStreamSourceFreq", 12), DM("SetIndices", 8),
    DM("GetIndices", 8), DM("CreatePixelShader", 12), DM("SetPixelShader", 8), DM("GetPixelShader", 8),
    DM("SetPixelShaderConstantF", 20), DM("GetPixelShaderConstantF", 20), DM("SetPixelShaderConstantI", 20),
    DM("GetPixelShaderConstantI", 20), DM("SetPixelShaderConstantB", 20), DM("GetPixelShaderConstantB", 20),
    DM("DrawRectPatch", 16), DM("DrawTriPatch", 16), DM("DeletePatch", 8), DM("CreateQuery", 12),
};
static ComClass cls_dev = { DEV, dev_methods, sizeof dev_methods / sizeof dev_methods[0], NULL, 0 };

/* IDirect3D9::CreateDevice(this, adapter, type, focus window, flags, D3DPRESENT_PARAMETERS *, out) */
uint32_t hle_d3d9_CreateDevice(HleCtx *c)
{
    uint32_t pp = ARG(5), out = ARG(6);
    uint32_t w = rd32(pp), h = rd32(pp + 4), fmt = rd32(pp + 8), count = rd32(pp + 12), ms = rd32(pp + 16);
    uint32_t swap = rd32(pp + 24), windowed = rd32(pp + 32), depth = rd32(pp + 36), flags = rd32(pp + 44);
    uint32_t hz = rd32(pp + 48), interval = rd32(pp + 52);
    hle_log("  CreateDevice: back buffer %ux%u format %u count %u, multisample %u, swap effect %u, %s, depth buffer %u (format %u),"
            " flags 0x%x, %u Hz, interval 0x%x, behaviour flags 0x%x\n", w, h, fmt, count, ms, swap,
            windowed ? "windowed" : "full screen", depth, rd32(pp + 40), flags, hz, interval, ARG(4));
    trace_open();
    tr("CreateDevice %u %u format %u count %u multisample %u swap %u windowed %u depth %u flags %x hz %u interval %x behaviour %x",
       w, h, fmt, count, ms, swap, windowed, depth, flags, hz, interval, ARG(4));
    if (dev.obj) hle_stop("IDirect3D9::CreateDevice: a second device");
    if (ARG(1) != 0 || ARG(2) != 1) stopf("IDirect3D9::CreateDevice: adapter %u, device type %u", ARG(1), ARG(2));
    if (fmt == 0 && windowed) fmt = FMT_X8R8G8B8; /* "the desktop's format" */
    if (fmt != FMT_X8R8G8B8 && fmt != FMT_R5G6B5) stopf("IDirect3D9::CreateDevice: back buffer format %u is not implemented", fmt);
    if (depth) hle_stop("IDirect3D9::CreateDevice: a depth buffer is asked for, and the backend has none");
    if (ms) stopf("IDirect3D9::CreateDevice: multisample type %u", ms);
    if (!w || !h || w > 4096 || h > 4096) stopf("IDirect3D9::CreateDevice: back buffer size %ux%u", w, h);
    if (hle_gfx_init() != 0) hle_stop("IDirect3D9::CreateDevice: no host window or GL context");
    /* Direct3D 9 puts the calling thread's x87 into 24-bit precision, rounding to nearest, all
     * exceptions masked, unless D3DCREATE_FPU_PRESERVE (2) is asked for, and the game asks only
     * for 0x40. From here on the game's own arithmetic rounds to float: its damage figures
     * and life bars come out different otherwise (README, "Graphics").
     * MBR_D3D_FPU_PRESERVE=1 leaves the x87 alone, to see what the precision changes. */
    const char *keep = getenv("MBR_D3D_FPU_PRESERVE");
    if (!(ARG(4) & 2) && !(keep && atoi(keep))) {
        uint16_t was = cpu.fcw;
        fldcw_set((uint16_t)((cpu.fcw & ~0x0f3fu) | 0x003fu));
        hle_log("  CreateDevice: x87 control word %04x -> %04x (no D3DCREATE_FPU_PRESERVE)\n", was, cpu.fcw);
    }
    memset(&dev, 0, sizeof dev);
    dev.w = (int)w; dev.h = (int)h; dev.bb_fmt = fmt;
    dev.bb = gfx_target_new_fmt(dev.w, dev.h, fmt == FMT_R5G6B5 ? GFX_FMT_RGB565 : GFX_FMT_RGBA8);
    gfx_target_clear(dev.bb, 0, 0, dev.w, dev.h, 0xFF000000u);
    dev.cur = dev.bb; dev.cur_w = dev.w; dev.cur_h = dev.h;
    state_defaults();
    /* Direct3D writes back what it chose */
    wr32(pp + 8, fmt);
    if (!count) wr32(pp + 12, 1);
    dev.obj = com_new(&cls_dev, 0);
    wr32(out, dev.obj);
    hle_log("  device on a %dx%d back buffer, renderer %s\n", dev.w, dev.h, gfx_renderer_name());
    return D3D_OK;
}

/* ------------------------------------------------------------------ hle_gfx.h */
int hle_gfx_present_backbuffer(void)
{
    if (!dev.obj) return 0;
    show_backbuffer();
    shown_early = 1;
    return 1;
}

int hle_gfx_have_device(void) { return dev.obj != 0; }

/* The back buffer, for frame dumps: the picture the next Present shows. */
int hle_gfx_read_target(uint8_t **rgba, int *w, int *h)
{
    if (!dev.obj) return -1;
    uint8_t *px = scratch((size_t)dev.w * (size_t)dev.h * 4);
    gfx_target_read(dev.bb, px);
    *rgba = px;
    *w = dev.w;
    *h = dev.h;
    return 0;
}

void hle_gfx_stats(char *out, size_t n)
{
    unsigned long d, t, u;
    gfx_stats(&d, &t, &u);
    snprintf(out, n, "presents %u; textures created %u, freed %u; locks %u; draws %lu (%lu triangles) sent in %lu lots; "
             "texture uploads %lu; texture pixels in guest memory %.1f MiB, peak %.1f MiB; %u textures locked again after "
             "their first fill (%u such locks)", n_presents, n_tex_created, n_tex_freed, n_locks, d, t, gfx_flush_count(), u,
             tex_bytes / 1048576.0, tex_bytes_peak / 1048576.0, n_relocked, n_relocks);
    if (trace_f) fflush(trace_f);
    if (getenv("MBR_TEX_LIVE")) { /* the textures still there, oldest first: number, size, frame of creation */
        for (unsigned o = 1; o <= n_tex_created; o++)
            for (int i = 1; i < MAX_TEX; i++)
                if (texs[i].live && texs[i].ordinal == o)
                    fprintf(stderr, "  live texture t%u %dx%d%s created at present %u\n", o, texs[i].w, texs[i].h,
                            texs[i].rt ? " (drawn into)" : "", texs[i].born);
    }
}
