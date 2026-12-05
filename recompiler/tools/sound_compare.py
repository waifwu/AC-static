#!/usr/bin/env python3
"""Compare what the real game does with DirectSound with what the port's game does.

    tools/sound_compare.py REF_DIR PORT_DIR [--slack N] [--list]

REF_DIR holds the sound.log of a probe run with MBACPROBE_SOUND=1 (port-work/tools/mbacprobe:
the real game, its DirectSound replaced by a recorder), PORT_DIR the sound.log of a port run
with MBR_SOUND=1 and MBR_SOUND_LOG=1, both with the same date and the same keys.

Compared, each as a sequence in the order it happened:
  buffers   every CreateSoundBuffer: number, flags, size, rate, channels, sample size
  bytes     every Unlock: buffer, offset, length and the CRC-32 of the bytes written, in each
            buffer's own order. This is the game's own decoder (Ogg Vorbis, lifted in the
            port) and its stream refills.
  plays     every Play: buffer, position, looping, volume
  stops     every Stop of a playing buffer and where its cursor was (within --slack frames
            of sound: a Stop a frame later finds the cursor a frame further), every rewind of a buffer
            that was stopped part way, every end of a buffer that does not loop, every volume
            change, every release
The two runs are not in step by frame number: a load takes the real game as long as it takes
and an unattended port run no frames at all. So an event must be the same and in the same
place in its sequence, and between two loads the number of frames the two sides are apart
must stay the same within --slack frames (default 2).

Not compared: what DirectSound itself does. The recorder decides when a buffer ends and when a
notification fires by the port's own rule, so `end` and `notify` agreeing says only that the
two runs asked for the same things at the same pace.
"""
import argparse
import os
import sys


def load(path, port):
    ev = {'create': [], 'unlock': [], 'play': [], 'stop': [], 'setpos': [], 'end': [], 'volume': [], 'release': [],
          'notify': [], 'other': []}
    with open(path) as f:
        for line in f:
            if line.startswith('#'):
                continue
            t = line.split()
            if port:
                # frame sample event buffer where details...
                if len(t) < 4 or t[2] not in ev and t[2] not in ('refill', 'request', 'sample'):
                    continue
                frame, kind, rest = int(t[0]), t[2], t[3:]
                if kind == 'create':        # idx where flags F bytes N rate R ch C bits B
                    ev[kind].append((frame, (rest[0], rest[3], rest[5], rest[7], rest[9], rest[11])))
                elif kind == 'unlock':      # idx where off len crc
                    ev[kind].append((frame, (rest[0], rest[2], rest[3], rest[4])))
                elif kind == 'play':        # idx where pos P loop L vol V
                    ev[kind].append((frame, (rest[0], rest[3], rest[5], rest[7])))
                elif kind == 'stop':        # idx where pos P
                    ev[kind].append((frame, (rest[0], rest[3])))
                elif kind in ('volume', 'setpos'):  # idx where V
                    ev[kind].append((frame, (rest[0], rest[2])))
                elif kind in ('end', 'release'):
                    ev[kind].append((frame, (rest[0],)))
                elif kind == 'notify':      # idx where offset N
                    ev[kind].append((frame, (rest[0], rest[3])))
            else:
                frame, kind, rest = int(t[0]), t[1], t[2:]
                if kind == 'create':        # idx flags F bytes N rate R ch C bits B
                    ev[kind].append((frame, (rest[0], rest[2], rest[4], rest[6], rest[8], rest[10])))
                elif kind == 'unlock':
                    ev[kind].append((frame, tuple(rest[:4])))
                elif kind == 'play':        # idx pos P loop L vol V
                    ev[kind].append((frame, (rest[0], rest[2], rest[4], rest[6])))
                elif kind == 'stop':
                    ev[kind].append((frame, (rest[0], rest[2])))
                elif kind in ('volume', 'setpos'):
                    ev[kind].append((frame, (rest[0], rest[1])))
                elif kind in ('end', 'release'):
                    ev[kind].append((frame, (rest[0],)))
                elif kind == 'notify':
                    ev[kind].append((frame, (rest[0], rest[1])))
                elif kind == 'other':
                    ev[kind].append((frame, tuple(rest)))
    return ev


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ref')
    ap.add_argument('port')
    ap.add_argument('--slack', type=int, default=2)
    ap.add_argument('--list', action='store_true', help='print every difference, not the first 10 of each kind')
    a = ap.parse_args()
    ref = load(os.path.join(a.ref, 'sound.log'), False)
    port = load(os.path.join(a.port, 'sound.log'), True)
    bad = 0
    names = {'create': 'buffers', 'unlock': 'bytes written', 'play': 'plays', 'stop': 'stops', 'setpos': 'rewinds',
             'end': 'ends', 'volume': 'volume changes', 'release': 'releases', 'notify': 'notifications'}
    timed = []  # (real frame, port frame, kind) of every event that is the same on both sides
    for side in (ref, port):
        # The writes of one buffer are a sequence; those of different buffers are not: the music
        # stream's thread refills its buffer while the main thread loads voices, and which comes
        # first is a matter of real time. So they are compared buffer by buffer (a number that is
        # used again is a new buffer).
        seen, per = {}, {}
        events = sorted([(f, 0, i, t) for i, (f, t) in enumerate(side['create'])] +
                        [(f, 1, i, t) for i, (f, t) in enumerate(side['unlock'])])
        for f, is_unlock, i, t in events:
            if not is_unlock:
                seen[t[0]] = seen.get(t[0], 0) + 1
            else:
                per.setdefault((int(t[0]), seen.get(t[0], 0)), []).append((f, t))
        side['writes'] = per
        side['rate'] = {t[0]: int(t[3]) * int(t[4]) * int(t[5]) // 8 for _, t in side['create']}  # bytes per second

    def same(kind, x, y):
        if kind != 'stop':
            return x == y
        # a looping buffer's cursor at a Stop moves with the frame the Stop falls in
        per_frame = ref['rate'].get(x[0], 0) / 60.0
        return x[0] == y[0] and abs(int(x[1]) - int(y[1])) <= per_frame * (a.slack + 1) + 8

    for kind in ('create', 'unlock', 'play', 'stop', 'setpos', 'end', 'volume', 'release', 'notify'):
        if kind == 'unlock':
            ok = wrong = more = 0
            shown = []
            for key in sorted(set(ref['writes']) | set(port['writes'])):
                r, p = ref['writes'].get(key, []), port['writes'].get(key, [])
                n = min(len(r), len(p))
                for i in range(n):
                    if r[i][1] == p[i][1]:
                        ok += 1
                        timed.append((r[i][0], p[i][0], kind))
                    else:
                        wrong += 1
                        shown.append('    buffer %d, write %d: real frame %d %s, port frame %d %s' % (
                            key[0], i, r[i][0], ' '.join(r[i][1][1:]), p[i][0], ' '.join(p[i][1][1:])))
                # a stream that was still playing when the runs ended has a refill more on one side
                if abs(len(r) - len(p)) > (2 if n > 2 else 0):
                    more += 1
                    shown.append('    buffer %d: the real game wrote it %d times, the port %d times' % (key[0], len(r), len(p)))
            print('%-15s %5d the same, %d different; %d buffers written a different number of times' % (
                names[kind] + ':', ok, wrong, more))
            for line in (shown if a.list else shown[:10]):
                print(line)
            bad += bool(wrong or more)
            continue
        r, p = ref[kind], port[kind]
        n = min(len(r), len(p))
        diff = [i for i in range(n) if not same(kind, r[i][1], p[i][1])]
        timed += [(r[i][0], p[i][0], kind) for i in range(n) if same(kind, r[i][1], p[i][1])]
        short = '' if len(r) == len(p) else ' (the real game has %d, the port %d: the first %d compared)' % (len(r), len(p), n)
        print('%-15s %5d the same, %d different%s' % (names[kind] + ':', n - len(diff), len(diff), short))
        for i in (diff if a.list else diff[:10]):
            print('    #%d: real frame %d %s, port frame %d %s' % (i, r[i][0], ' '.join(r[i][1]), p[i][0], ' '.join(p[i][1])))
        # an event missing on one side at the very end is the two runs ending a few frames apart
        tail = abs(len(r) - len(p))
        if diff or (tail > 2 if kind in ('create', 'unlock') else tail > 8):
            bad += 1
    # Timing. While the game loads sound (creates and writes buffers) the two sides are not in
    # step: a load takes the real game as long as it takes, and an unattended port run no frames
    # at all. Everything else must keep the number of frames between the two sides that the last
    # load left, within --slack.
    timed.sort()
    stretches, cur, off_step = [], None, 0
    for rf, pf, kind in timed:
        if kind == 'create':
            cur = None
            continue
        if kind == 'unlock':
            continue
        d = pf - rf
        if cur is None or abs(d - cur[2]) > a.slack and cur[5]:
            if cur is not None:
                cur[5] = 0
            cur = [rf, rf, d, d, 1, 1]
            stretches.append(cur)
        else:
            cur[1] = rf
            cur[2] = min(cur[2], d)
            cur[3] = max(cur[3], d)
            cur[4] += 1
    merged = []
    for st in stretches:  # loads that left the two sides as far apart as before are one stretch
        if merged and merged[-1][5] and (merged[-1][2], merged[-1][3]) == (st[2], st[3]):
            merged[-1][1] = st[1]
            merged[-1][4] += st[4]
        else:
            merged.append(st)
    print('timing of plays, stops, rewinds, ends, volume changes, releases and notifications, between loads:')
    for lo, hi, dmin, dmax, cnt, ok in merged:
        ok = ok and dmax - dmin <= a.slack
        off_step += not ok
        print('    real frames %d to %d: %d events, the port %s%s' % (
            lo, hi, cnt, ('%+d frames' % dmin) if dmin == dmax else ('%+d to %+d frames' % (dmin, dmax)),
            '' if ok else '   <-- not in step'))
    if off_step:
        bad += 1
    if ref['other']:
        seen = {}
        for _, t in ref['other']:
            k = ' '.join(t[:1] if t[0] != 'unimplemented' else t[:2])
            seen[k] = seen.get(k, 0) + 1
        print('other calls of the real game: ' + ', '.join('%s x%d' % kv for kv in sorted(seen.items())))
        if any(t[0] == 'unimplemented' for _, t in ref['other']):
            print('    the recorder answered E_NOTIMPL to some of them: the real game may have taken another path')
            bad += 1
    print('RESULT:', 'PASS' if not bad else 'DIFFERENCES')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
