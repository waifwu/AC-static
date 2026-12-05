#!/usr/bin/env python3
"""Compare frame pictures of the real game with the port's.

    tools/frame_compare.py REF_DIR PORT_DIR [--window N] [--offset K] [--from F] [--to T] [--diff DIR] [--list]

REF_DIR holds frame_NNNNNN.bmp files written by the probe (port-work/tools/mbacprobe: the real
game's back buffer at its frame limiter), PORT_DIR frame_NNNNNN.png files of a port run
(MBR_OUT with MBR_DUMP_EVERY or MBR_DUMP_AT: the port's back buffer at the same point). Both
count frames the same way, so frame N is first compared with frame N. Where they differ, the
port's frames within --window (default 0) on either side are tried too, and the closest one is
reported with its offset: that tells a picture that is wrong from one that is only early or late.
--offset K compares the real game's frame N with the port's frame N + K instead (after a load
the two are a fixed number of frames apart: a load takes the real game as long as it takes, and
an unattended port run no frames at all); --from and --to limit the real game's frames compared.

Only the three colour channels are compared. A difference of one or two levels in a blended
area is rounding (the two sides blend in different hardware); the count of pixels that differ
by more than 2 levels is what to look at. --diff writes, for each frame that differs by more
than that, the reference, the port's picture and their difference (x16) side by side.
"""
import argparse
import glob
import os
import sys

import numpy as np
from PIL import Image


def load(path):
    return np.asarray(Image.open(path).convert('RGB')).astype(np.int16)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ref')
    ap.add_argument('port')
    ap.add_argument('--window', type=int, default=0)
    ap.add_argument('--offset', type=int, default=0)
    ap.add_argument('--from', dest='lo', type=int, default=0)
    ap.add_argument('--to', dest='hi', type=int, default=1 << 30)
    ap.add_argument('--diff')
    ap.add_argument('--list', action='store_true', help='one line per frame, not only those that differ')
    a = ap.parse_args()
    refs = sorted(glob.glob(os.path.join(a.ref, 'frame_*.bmp')))
    if not refs:
        sys.exit('no frame_*.bmp in ' + a.ref)
    if a.diff:
        os.makedirs(a.diff, exist_ok=True)
    port = lambda n: os.path.join(a.port, 'frame_%06d.png' % n)
    exact = rounding = wrong = missing = shifted = 0
    worst = []
    for f in refs:
        ref_n = int(os.path.basename(f)[6:12])
        if ref_n < a.lo or ref_n > a.hi:
            continue
        n = ref_n + a.offset
        if not os.path.exists(port(n)):
            missing += 1
            continue
        r = load(f)

        def score(m):
            d = np.abs(r - load(port(m))).max(axis=2)
            return int((d > 2).sum()), int((d > 0).sum()), int(d.max())
        best, at = score(n), n
        if best[1] and a.window:
            for k in range(1, a.window + 1):
                for m in (n - k, n + k):
                    if m >= 1 and os.path.exists(port(m)):
                        s = score(m)
                        if s < best:
                            best, at = s, m
                if not best[1]:
                    break
        big, any_, mx = best
        kind = 'same' if not any_ else 'rounding' if not big else 'DIFFERENT'
        if at != n:
            shifted += 1
        if not any_:
            exact += 1
        elif not big:
            rounding += 1
        else:
            wrong += 1
            worst.append((big, ref_n, at, mx))
        if a.list or big or at != n:
            print('frame %5d: %-9s port frame %5d (offset %+d): %6d pixels differ, %6d by more than 2 levels, largest %d' % (
                ref_n, kind, at, at - ref_n, any_, big, mx))
        if a.diff and big:
            p = load(port(at))
            d = np.clip(np.abs(r - p) * 16, 0, 255)
            sheet = np.concatenate([r, p, d], axis=1).astype(np.uint8)
            Image.fromarray(sheet).save(os.path.join(a.diff, 'diff_%06d.png' % ref_n))
    total = exact + rounding + wrong
    print('%d frames compared: %d the same, %d within 2 levels, %d different; %d matched at another frame number; %d without a port picture' % (
        total, exact, rounding, wrong, shifted, missing))
    for big, n, at, mx in sorted(worst, reverse=True)[:10]:
        print('   frame %d (port %d): %d pixels by more than 2 levels, largest %d' % (n, at, big, mx))
    print('RESULT:', 'PASS' if total and not wrong and not missing else 'DIFFERENCES')
    return 0 if total and not wrong and not missing else 1


if __name__ == '__main__':
    sys.exit(main())
