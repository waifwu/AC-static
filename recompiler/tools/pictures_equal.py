#!/usr/bin/env python3
"""Compare same-named PNG pictures of two runs pixel by pixel.

    tools/pictures_equal.py DIR_A DIR_B [--prefix frame_] [--levels 2]

For two builds of the port run with the same settings (native and browser: tools/web_check.sh).
Prints how many pictures are identical in every pixel and lists the others with the number of
pixels that differ at all, the number that differ by more than --levels in a colour channel, and
the largest difference. One or two levels in a blended area is rounding: the two builds blend on
different graphics back ends. Exit status 0 when no picture is missing and none differs by more
than --levels.
"""
import argparse
import glob
import os
import sys

import numpy as np
from PIL import Image


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a')
    ap.add_argument('b')
    ap.add_argument('--prefix', default='frame_')
    ap.add_argument('--levels', type=int, default=2)
    o = ap.parse_args()
    names = sorted(os.path.basename(p) for p in glob.glob(os.path.join(o.a, o.prefix + '*.png')))
    same, close, bad, missing = 0, [], [], 0
    for n in names:
        pb = os.path.join(o.b, n)
        if not os.path.exists(pb):
            missing += 1
            continue
        x = np.asarray(Image.open(os.path.join(o.a, n)).convert('RGB')).astype(np.int16)
        y = np.asarray(Image.open(pb).convert('RGB')).astype(np.int16)
        if x.shape != y.shape:
            bad.append((n, f'sizes {x.shape[1]}x{x.shape[0]} and {y.shape[1]}x{y.shape[0]}'))
            continue
        d = np.abs(x - y).max(axis=2)
        if not d.any():
            same += 1
            continue
        over = int((d > o.levels).sum())
        (bad if over else close).append((n, f'{int((d > 0).sum())} pixels differ, {over} by more than {o.levels} levels, largest {int(d.max())}'))
    print(f'{same} of {len(names)} pictures identical in every pixel'
          + (f'; {len(close)} differ by at most {o.levels} levels (at most {max(int(w.split()[0]) for _, w in close)} pixels)' if close else '')
          + (f'; {len(bad)} DIFFER' if bad else '') + (f'; {missing} MISSING from {o.b}' if missing else ''))
    for n, w in bad[:10]:
        print(f'   {n}: {w}')
    if not names:
        print(f'no {o.prefix}*.png in {o.a}')
    return 0 if names and not bad and not missing else 1


if __name__ == '__main__':
    sys.exit(main())
