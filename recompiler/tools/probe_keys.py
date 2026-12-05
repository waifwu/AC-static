#!/usr/bin/env python3
"""A port input script as the real game's key list.

    tools/probe_keys.py SCRIPT [--shift 2] [--from F] [--to T]

SCRIPT is an MBR_INPUT script of "FRAME press KEY [HOLD]" lines (tests/input/). Prints the value
for MBACPROBE_KEYS (port-work/tools/mbacprobe): first 903:0x31:6, the N that ends the wait where
the opening movie cannot play under Wine, then every key --shift frames later than the port gets
it, which is how far behind the port the real game runs from frame 918 on (README, "Against the
real game's pictures"). After a match has loaded the real game is further behind, by as long as
the load took, so keys given by frame number are only in step up to the first load.
"""
import argparse
import sys

DIK = {'N': 0x31, 'M': 0x32, 'COMMA': 0x33, 'PERIOD': 0x34, 'J': 0x24, 'K': 0x25, 'L': 0x26,
       'Z': 0x2C, 'X': 0x2D, 'C': 0x2E, 'V': 0x2F, 'A': 0x1E, 'S': 0x1F, 'D': 0x20,
       'F': 0x21, 'G': 0x22, 'H': 0x23, 'T': 0x14,
       'UP': 0xC8, 'DOWN': 0xD0, 'LEFT': 0xCB, 'RIGHT': 0xCD, 'F5': 0x3F, 'F12': 0x58, 'ESC': 0x01}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('script')
    ap.add_argument('--shift', type=int, default=2)
    ap.add_argument('--from', dest='lo', type=int, default=0)
    ap.add_argument('--to', dest='hi', type=int, default=10**9)
    o = ap.parse_args()
    out = ['903:0x31:6']
    for line in open(o.script):
        w = line.split('#')[0].split()
        if not w:
            continue
        if len(w) < 3 or w[1] != 'press' or w[2] not in DIK:
            sys.exit(f'{o.script}: not a line this tool handles: {line.strip()}')
        f = int(w[0])
        if o.lo <= f <= o.hi:
            out.append(f'{f + o.shift}:0x{DIK[w[2]]:02X}:{w[3] if len(w) > 3 else 6}')
    print(','.join(out))


if __name__ == '__main__':
    main()
