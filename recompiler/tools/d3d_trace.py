#!/usr/bin/env python3
"""Compare the port's Direct3D 9 calls with a Wine +d3d9 log of the real game.

    tools/d3d_trace.py WINE_LOG PORT_TRACE [--frames N] [--show FRAME]

PORT_TRACE is what a run writes with MBR_D3D_TRACE=file (runtime/hle_d3d9_device.c). The Wine
log is reduced to the same lines: one per device or texture call, textures named t1, t2, ... in
the order they were created. Calls the port does not trace (reference counting, descriptions,
TestCooperativeLevel) are dropped from the Wine side, and Wine's own second Direct3D object
(its DxDiag) never reaches the device calls compared here.

The two runs are not in step frame for frame: how long a screen stays up depends on real time
on the Wine side (loading, the opening movie) and on the virtual clock here. So the comparison
is made on what does not depend on that:
  1. the calls before the first Present, in order;
  2. the textures, in creation order: size, levels, usage, format, pool;
  3. the distinct frames (a frame = the calls between two Presents, without the texture
     numbers), in order of first appearance.
"""
import re
import sys


def wine_lines(path):
    tex = {}
    out = []
    pending = None  # a CreateTexture waiting for its "Created texture" line
    pat = re.compile(rb'trace:d3d9:(\w+) (.*)')
    for raw in open(path, 'rb'):
        m = pat.search(raw)
        if not m:
            continue
        fn, rest = m.group(1).decode(), m.group(2).decode('latin-1').strip()

        def num(name, base=0):
            mm = re.search(name + r' (0x[0-9a-fA-F]+|[0-9A-Fa-f]+)', rest)
            return int(mm.group(1), base or (16 if mm.group(1).startswith('0x') else 10))

        def ptr(name):
            return re.search(name + r' ([0-9A-Fa-f]{8})', rest).group(1)

        if fn == 'd3d9_device_CreateTexture':
            if rest.startswith('Created texture'):
                tex[rest.split()[2].rstrip('.')] = len(tex) + 1
                continue
            out.append('CreateTexture %d %d levels %d usage %x format %d pool %d' % (
                num('width'), num('height'), num('levels'), num('usage'), num('format'), num('pool')))
        elif fn == 'd3d9_texture_2d_LockRect':
            whole = re.search(r'rect (\S+),', rest.split('locked_rect')[1].split(',', 1)[1]).group(1) in ('00000000', '(null)')
            out.append('LockRect t%d %s flags %x' % (tex[ptr('iface')], 'whole' if whole else 'rect', num('flags')))
        elif fn == 'd3d9_texture_2d_UnlockRect':
            out.append('UnlockRect t%d' % tex[ptr('iface')])
        elif fn == 'd3d9_device_SetTexture':
            t = ptr('texture')
            out.append('SetTexture %d %s' % (num('stage'), 'none' if t == '00000000' else 't%d' % tex[t]))
        elif fn == 'd3d9_device_SetRenderState':
            out.append('SetRenderState %d %x' % (num('state'), num('value')))
        elif fn == 'd3d9_device_SetSamplerState':
            out.append('SetSamplerState %d %d %x' % (num('sampler'), num('state'), num('value')))
        elif fn == 'd3d9_device_SetTextureStageState':
            out.append('SetTextureStageState %d %d %x' % (num('stage'), num('state'), num('value')))
        elif fn == 'd3d9_device_SetFVF':
            out.append('SetFVF %x' % num('fvf'))
        elif fn == 'd3d9_device_Clear':
            out.append('Clear rects %d flags %x color %08x' % (num('rect_count'), num('flags'), num('color')))
        elif fn == 'd3d9_device_DrawIndexedPrimitiveUP':
            out.append('DrawIndexedPrimitiveUP type %d verts %d prims %d' % (
                num('primitive_type'), num('vertex_count'), num('primitive_count')))
        elif fn == 'd3d9_device_SetDialogBoxMode':
            out.append('SetDialogBoxMode %d' % num('enable'))
        elif fn == 'd3d9_device_SetRenderTarget':
            out.append('SetRenderTarget ?')
        elif fn in ('d3d9_device_BeginScene', 'd3d9_device_EndScene', 'd3d9_device_Present', 'd3d9_device_GetBackBuffer'):
            out.append(fn[len('d3d9_device_'):])
    return out


def port_lines(path):
    out = []
    for l in open(path):
        l = l.rstrip('\n')
        if l.startswith(('CreateDevice', 'Release')):
            continue
        out.append(l)
    return out


def frames(lines):
    """[calls before the first Present], then one list per frame; texture numbers removed."""
    fs, cur = [], []
    for l in lines:
        if l == 'Present':
            fs.append(cur)
            cur = []
        elif not l.startswith(('CreateTexture', 'LockRect', 'UnlockRect')):
            cur.append(re.sub(r' t\d+$', ' t', l))
    return fs


def first_seen(fs):
    seen, order = set(), []
    for f in fs:
        k = '\n'.join(f)
        if k not in seen:
            seen.add(k)
            order.append(f)
    return order


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    w, p = wine_lines(args[0]), port_lines(args[1])
    ok = True

    def report(name, a, b, limit=None):
        nonlocal ok
        n = min(len(a), len(b)) if limit is None else limit
        for i in range(n):
            if i >= len(a) or i >= len(b) or a[i] != b[i]:
                ok = False
                print('%s: DIFFER at %d\n   wine: %s\n   port: %s' % (
                    name, i + 1, a[i] if i < len(a) else '(end)', b[i] if i < len(b) else '(end)'))
                return
        print('%s: same for %d (wine has %d, port has %d)' % (name, n, len(a), len(b)))

    # 1. before the first Present (texture work left out: it runs on a loader's own time)
    def head(ls):
        h = ls[:ls.index('Present')]
        return [l for l in h if not l.startswith(('CreateTexture', 'LockRect', 'UnlockRect', 'SetTexture'))]
    hw, hp = head(w), head(p)
    report('calls before the first Present', hw, hp, max(len(hw), len(hp)))

    # 2. textures in creation order
    cw = [l for l in w if l.startswith('CreateTexture')]
    cp = [l for l in p if l.startswith('CreateTexture')]
    report('textures in creation order', cw, cp)

    # 3. distinct frames in order of first appearance
    fw, fp = frames(w)[1:], frames(p)[1:]
    dw, dp = first_seen(fw), first_seen(fp)
    kw = {'\n'.join(f) for f in dw}
    kp = {'\n'.join(f) for f in dp}
    missing = [f for f in dw if '\n'.join(f) not in kp]
    print('frames: wine %d (%d distinct), port %d (%d distinct); wine frames the port never draws: %d' % (
        len(fw), len(dw), len(fp), len(dp), len(missing)))
    if missing:
        ok = False
        f = missing[0]
        print('   first such frame is wine frame %d, %d calls:' % (fw.index(f) + 1, len(f)))
        for l in f[:40]:
            print('      ' + l)
    states = lambda ls: sorted({l for l in ls if l.startswith(('SetRenderState', 'SetSamplerState', 'SetTextureStageState',
                                                              'Clear', 'DrawIndexedPrimitiveUP', 'SetFVF'))})
    only_w = [s for s in states(w) if s not in set(states(p))]
    print('state and draw lines wine has and the port never has: %d' % len(only_w))
    for s in only_w[:20]:
        ok = False
        print('      ' + s)
    print('RESULT:', 'PASS' if ok else 'DIFFERENCES')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
