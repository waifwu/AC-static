#!/usr/bin/env python3
"""Compare the files two runs of the port wrote: the same names and the same bytes.

    tools/files_equal.py DIR_A DIR_B

DIR_A is a native run's overlay folder (MBR_OVERLAY), DIR_B the files a browser run's page sent
back from its user area (tools/webrun.mjs: out/webrun/NAME/user). Names are compared without
regard to letter case, as the game sees them (the game writes .\\replay, the folder is Replay).
Empty folders are not compared. Prints one line; exit status 0 when both hold the same files.
"""
import os
import sys


def tree(root):
    out = {}
    for d, _, files in os.walk(root):
        for f in files:
            p = os.path.join(d, f)
            with open(p, 'rb') as fh:
                out[os.path.relpath(p, root).replace(os.sep, '/').lower()] = fh.read()
    return out


def main():
    a, b = tree(sys.argv[1]), tree(sys.argv[2])
    only_a, only_b = sorted(set(a) - set(b)), sorted(set(b) - set(a))
    other = sorted(n for n in a if n in b and a[n] != b[n])
    if not (only_a or only_b or other):
        print(f'the same {len(a)} files ({sum(map(len, a.values()))} bytes): {", ".join(sorted(a))}')
        return 0
    parts = []
    if only_a:
        parts.append('only in the first: ' + ', '.join(only_a))
    if only_b:
        parts.append('only in the second: ' + ', '.join(only_b))
    if other:
        parts.append('ANOTHER content: ' + ', '.join(f'{n} ({len(a[n])} and {len(b[n])} bytes)' for n in other))
    print('; '.join(parts))
    return 1


if __name__ == '__main__':
    sys.exit(main())
