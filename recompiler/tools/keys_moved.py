#!/usr/bin/env python3
"""A port input script with its later keys moved, so that a port run follows one run of the real game.

    tools/keys_moved.py SCRIPT FROM BY [--drop LO HI]

SCRIPT is an MBR_INPUT script of "FRAME press KEY [HOLD]" lines (tests/input/). Prints it with
every key at frame FROM or later BY frames earlier, and without the keys from LO to HI.

Why: keys given to the real game by frame number (tools/probe_keys.py) are in step with the port
only up to the first load. The real game's load takes some frames, a different number each run,
and a headless port run's takes none; so after the load the real game got its keys that much
earlier in the match than the port did. Measure how far apart the two are after the load
(tools/sound_compare.py on the real run and a port run of the unmoved script prints it:
"the port -16 frames" against "-1" before the load is 15), move the keys after the load by that
much, and the port plays the match the real game played (README, "Against the real game").
--drop is for keys the real game got while it was still loading and did nothing with.
"""
import argparse
import sys


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('script')
    ap.add_argument('start', type=int, metavar='FROM')
    ap.add_argument('by', type=int, metavar='BY')
    ap.add_argument('--drop', type=int, nargs=2, metavar=('LO', 'HI'))
    o = ap.parse_args()
    for line in open(o.script):
        w = line.split()
        if not w or w[0].startswith('#'):
            continue
        f = int(w[0])
        if o.drop and o.drop[0] <= f <= o.drop[1]:
            continue
        if f >= o.start:
            f -= o.by
        print(f, *w[1:])
    return 0


if __name__ == '__main__':
    sys.exit(main())
