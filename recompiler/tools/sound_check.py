#!/usr/bin/env python3
"""Checks a sound capture of the port against its own sound log.

    .venv/bin/python tools/sound_check.py RUN_DIR [--paced]

RUN_DIR holds, from one run with MBR_SOUND=1, MBR_OUT=RUN_DIR and MBR_SOUND_LOG=1:
  sound.log     every sound event, with the frame and the output sample it took effect at
  capture.wav   MBR_SOUND_CAPTURE: what the mixer produced
  writes.raw    MBR_SOUND_WRITES: the bytes of every buffer write, in the order of the log

1. Requests. The game asks for an effect by setting a byte of its request table during a
   frame's logic and plays what was asked right after the frame limiter (game.h). Every
   request for an effect that is loaded must be followed by a Play of its buffer in the same
   frame, starting at that frame's first sample. With --paced, for a run on the real-time clock
   (MBR_PACE=1), where the game's code takes time, within the first 1/60 s of the frame.
2. The mix. The capture is made again here from the log and the bytes alone: each buffer from
   its Play to its Stop, end or release, at its rate, position and volume, in the arithmetic
   of runtime/hle_dsound.c written a second time (linear interpolation in 16.16, gain in Q16,
   sum, clip). The two must be the same sample for sample. This checks the mixer and the log
   against each other, for every buffer format the run used; it says nothing about how
   DirectSound would have mixed the same calls. While the opening movie plays, its sound is
   added to the mix from outside the log (`extra on` to `extra off`): those samples are left
   out of the comparison, and the buffers must be silent there for that to lose nothing.
3. Levels: peak of the sum before clipping, how many samples clip and where the most do.

That the events themselves are the real game's is tools/sound_compare.py's subject.
numpy is needed (.venv). Everything it reads is derived from the game: it stays in out/."""
import os
import sys
import wave

import numpy as np

SR = 44100


def gain_table():
    """hle_dsound.c gain_init(), the same IEEE arithmetic"""
    g, step, t = 1.0, float.fromhex('0x1.ff692f4303d67p-1'), []
    for _ in range(10001):
        t.append(int(g * 65536.0 + 0.5))
        g *= step
    t[10000] = 0
    return t


GAIN = gain_table()


def read_log(path):
    ev = []
    for line in open(path):
        if line.startswith('#'):
            continue
        f = line.split()
        ev.append((int(f[0]), int(f[1]), f[2], f[3:]))
    return ev


def check_requests(ev, paced):
    print('== requests and plays')
    req, plays, boundary = {}, {}, {}
    for frame, sample, kind, rest in ev:
        if kind == 'request':
            req[frame] = [tuple(x.split(':')) for x in rest]
            boundary[frame] = sample
        elif kind == 'play':
            plays.setdefault(frame, []).append((rest[0], sample))
    n_req = n_loaded = missing = late = worst = 0
    asked = set()
    for frame, items in sorted(req.items()):
        got = dict(plays.get(frame, []))
        for ident, buf in items:
            n_req += 1
            if buf == '-':
                continue  # the effect is not loaded: the game skips it
            n_loaded += 1
            asked.add((frame, buf))
            if buf not in got:
                missing += 1
                print('  frame %d: effect %s (buffer %s) requested and loaded but not played' % (frame, ident, buf))
            elif got[buf] - boundary[frame] != 0 and not (paced and 0 < got[buf] - boundary[frame] < SR // 60):
                late += 1
                print('  frame %d: effect %s starts at sample %d, the frame begins at %d' % (frame, ident, got[buf], boundary[frame]))
            else:
                worst = max(worst, got[buf] - boundary[frame])
    n_play = sum(len(v) for v in plays.values())
    direct = sum(1 for fr, v in plays.items() for b, _ in v if (fr, b) not in asked)
    print('  %d requests in %d frames, %d of them for a loaded effect; not played %d, %s %d' % (
        n_req, len(req), n_loaded, missing, 'not within 1/60 s of the frame\'s start' if paced else 'not at the frame\'s first sample', late))
    if paced:
        print('  the latest start: %d samples (%.1f ms) into its frame' % (worst, worst * 1000.0 / SR))
    print('  %d plays in all, %d of them not through the request table (music, and sounds the game starts itself)' % (n_play, direct))
    return missing + late == 0


class Voice:
    __slots__ = ('rate', 'ch', 'align', 'nframes', 'data', 'pos', 'step', 'gain', 'playing', 'looping')


def render(v, out, a, b):
    """mix voice v into out[a:b]; returns the output frame it ended at, or None"""
    n = b - a
    total = v.nframes << 32
    k = np.arange(n, dtype=np.uint64)
    ended = None
    if v.looping:
        pos = (np.uint64(v.pos) + k * np.uint64(v.step)) % np.uint64(total)
        newpos = (v.pos + n * v.step) % total
    else:
        left = (total - v.pos + v.step - 1) // v.step  # output frames until the position passes the end
        if left <= n:
            n, ended = left, a + left
            k = k[:n]
        pos = np.uint64(v.pos) + k * np.uint64(v.step)
        newpos = 0 if ended is not None else v.pos + n * v.step
    idx = (pos >> np.uint64(32)).astype(np.int64)
    frac = ((pos >> np.uint64(16)) & np.uint64(0xFFFF)).astype(np.int64)
    nxt = idx + 1
    over = nxt >= v.nframes
    nxt[over] = 0 if v.looping else v.nframes - 1
    s = v.data
    for c in range(2):
        col = s[:, c if v.ch == 2 else 0]
        x = col[idx]
        x = x + (((col[nxt] - x) * frac) >> 16)
        out[a:a + n, c] += (x * v.gain) >> 16
    v.pos = newpos
    if ended is not None:
        v.playing = False
    return ended


def check_mix(run, ev):
    print('== the mix, made again from the log')
    w = wave.open(os.path.join(run, 'capture.wav'))
    total = w.getnframes()
    cap = np.frombuffer(w.readframes(total), dtype='<i2').reshape(-1, 2).astype(np.int64)
    w.close()
    raw = np.memmap(os.path.join(run, 'writes.raw'), dtype=np.uint8, mode='r')
    raw_at = 0
    out = np.zeros((total, 2), dtype=np.int64)
    voices, ends_logged, ends_made, formats = {}, [], [], {}
    events = [e for e in ev if e[2] in ('create', 'unlock', 'play', 'stop', 'setpos', 'volume', 'release')]
    events.append((0, total, 'finish', []))
    ends_logged = [(sample, rest[0]) for _, sample, kind, rest in ev if kind == 'end']
    at = 0

    def advance(to):
        nonlocal at
        to = min(to, total)
        while at < to:
            nxt = to
            for key, v in voices.items():
                if not v.playing or not v.nframes:
                    continue
                e = render(v, out, at, nxt)
                if e is not None:
                    ends_made.append((e, key))
            at = nxt

    for frame, sample, kind, rest in events:
        if kind != 'unlock':
            advance(sample)
        else:
            advance(sample)  # what was mixed before the write used the old bytes
        b = rest[0] if rest else None
        if kind == 'create':
            v = Voice()
            v.rate, v.ch, bits = int(rest[7]), int(rest[9]), int(rest[11])
            size = int(rest[5])
            v.align = v.ch * bits // 8 if v.ch else 0
            v.nframes = size // v.align if v.align else 0
            if v.nframes and bits != 16:
                raise SystemExit('buffer %s: %d-bit samples are not handled here' % (b, bits))
            v.data = np.zeros((max(v.nframes, 1), max(v.ch, 1)), dtype=np.int64)
            v.pos, v.step, v.gain, v.playing, v.looping = 0, (v.rate << 32) // SR, GAIN[0], False, False
            voices[b] = v
            if v.nframes:
                formats[(v.rate, v.ch, bits)] = formats.get((v.rate, v.ch, bits), 0) + 1
        elif kind == 'unlock':
            v, off, n = voices[b], int(rest[2]), int(rest[3])
            chunk = np.frombuffer(raw[raw_at:raw_at + n].tobytes(), dtype='<i2').reshape(-1, v.ch)
            raw_at += n
            v.data[off // v.align:off // v.align + len(chunk)] = chunk
        elif kind == 'play':
            v = voices[b]
            v.playing, v.looping = True, rest[5] == '1'
        elif kind in ('stop', 'release'):
            if b in voices:
                voices[b].playing = False
            if kind == 'release':
                voices.pop(b, None)
        elif kind == 'setpos':
            voices[b].pos = (int(rest[2]) // voices[b].align) << 32
        elif kind == 'volume':
            voices[b].gain = GAIN[-int(rest[2])]
    peak = int(np.abs(out).max()) if total else 0
    clipped_frames = (np.abs(out) > 32767).any(axis=1)
    mine = np.clip(out, -32768, 32767)
    differs = (mine != cap).any(axis=1)
    spans, on = [], None
    for _, sample, kind, rest in ev:
        if kind == 'extra':
            if rest[0] == 'on':
                on = sample
            elif on is not None:
                spans.append((on, min(sample, total)))
                on = None
    if on is not None:
        spans.append((on, total))
    movie_ok = True
    for a, b in spans:
        quiet = not out[a:b].any()
        movie_ok = movie_ok and quiet
        print('  movie sound from sample %d to %d (%.2f s), left out: %d frames differ there; the buffers are %s meanwhile' % (
            a, b, (b - a) / SR, int(differs[a:b].sum()), 'silent' if quiet else 'NOT silent'))
        differs[a:b] = False
    diff = np.nonzero(differs)[0]
    print('  %d output frames (%.1f s), formats: %s' % (total, total / SR, ', '.join(
        '%d Hz %d ch %d-bit x%d' % (k + (n,)) for k, n in sorted(formats.items()))))
    if len(diff):
        print('  %d frames differ from the capture, the first at sample %d (%.3f s): capture %s, made again %s' % (
            len(diff), diff[0], diff[0] / SR, cap[diff[0]].tolist(), mine[diff[0]].tolist()))
    else:
        print('  the same as the capture, sample for sample' + (' outside the movie' if spans else ''))
    made = sorted(ends_made)
    logged = sorted(ends_logged)
    ends_ok = made == logged
    print('  buffers that played to their end: %d here, %d in the log, %s' % (
        len(made), len(logged), 'at the same samples' if ends_ok else 'NOT the same'))
    print('== levels')
    print('  peak of the sum %d (full scale 32767), %d of %d frames clipped (%.2f%%)' % (
        peak, int(clipped_frames.sum()), total, 100.0 * clipped_frames.sum() / max(total, 1)))
    if clipped_frames.any():
        per = np.add.reduceat(clipped_frames, np.arange(0, total, SR))
        worst = int(per.argmax())
        print('  the second with the most: %d s into the capture, %d frames clipped' % (worst, int(per[worst])))
    return not len(diff) and ends_ok and movie_ok


def main():
    args = [a for a in sys.argv[1:] if a != '--paced']
    if len(args) != 1:
        sys.exit(__doc__)
    run = args[0]
    ev = read_log(os.path.join(run, 'sound.log'))
    ok = check_requests(ev, '--paced' in sys.argv[1:])
    ok = check_mix(run, ev) and ok
    print('RESULT:', 'PASS' if ok else 'FAIL')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
