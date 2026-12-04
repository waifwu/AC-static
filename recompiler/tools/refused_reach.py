#!/usr/bin/env python3
"""Can the instructions the lifter refuses ever run?  (make refused)

mbrecomp turns every instruction it cannot lift into a trap that stops the run. In mbacPC.exe
Ver.1.03A those are almost all MMX, 3DNow, SSE and SSE2 code of two statically linked
libraries, D3DX 9's maths and the Visual C++ runtime, both of which pick such code only
after asking what the CPU can do. The runtime answers "a plain x87 CPU" (hle_cpuid in rt.c,
IsProcessorFeaturePresent in hle_kernel32.c), so that code should be dead. This script checks
the claim statically, so that it is re-checked whenever the lifter or the seeds change:

  1. Build an over-approximate reference graph of the lifted functions: every direct call or
     jump objdump decodes, every byte position in .text that reads as a 32-bit relative call
     or jump (E8, E9, 0F 80..8F) into .text, and every dword inside a function's bytes that
     equals a function start (a stored routine address). The byte scan is there because
     objdump's linear disassembly can lose its place after a jump table; a position strictly
     inside an instruction the lifter decoded is not counted (those bytes are an operand:
     the lifted C is what runs, and it has that instruction and no other there).
     Roots: the PE entry point, seeds.txt, every dword outside .text that equals a function
     start, and whatever the bytes the lifter did not decode refer to, by a relative call
     or jump or by a stored address: nothing is known about who runs those bytes, so they
     are taken as running. The exception among them is a dword holding the address of a
     lifted instruction: that is a jump-table entry, data that objdump tends to read as a
     short jump, and no call or jump is taken to start inside one.
     Left out: 8-bit relative jumps that objdump does not decode (they cannot leave a
     function's neighbourhood), and addresses computed at run time.
  2. Drop the edges listed in CUT_ALL_IMMEDIATES, CUT_EDGES and CUT_CALLS below: places that
     hand out a routine's address, or call it, only after a CPU test. Each entry says where the test is and what
     it asks.
  3. Every function with refused instructions must then be unreachable, or be listed in
     INTERNAL: reachable functions whose refused instructions sit on a branch behind a flag
     the same kind of test sets. For those the number and address range of the refused
     instructions must be exactly as recorded.

Anything else is reported and the exit status is 1. The check is about reachability only: it
does not prove the tests behave as described (they were read in the disassembly on
2026-12-04), and if the claim is ever wrong at run time the trap names the instruction.

usage: refused_reach.py EXE GEN_DIR SEEDS   (GEN_DIR holds report.txt and gen.h)
"""
import bisect
import collections
import glob
import re
import struct
import subprocess
import sys

import iced_x86

# Functions whose stored routine addresses are not followed: D3DX's three table installers,
# called from its dispatcher 0x465e08, which starts from the plain x87 table (0x4b5268).
CUT_ALL_IMMEDIATES = {
    0x466f33: '3DNow! table: called at 0x465eb3 only if IsProcessorFeaturePresent(7)',
    0x466ceb: 'SSE2 table: called at 0x465ed2 only if 0x465d63 finds CPUID.1:EDX bit 26',
    0x466b7d: 'SSE table: called at 0x465ee8 only if IsProcessorFeaturePresent(6)',
}
# Single stored addresses that are not followed.
CUT_EDGES = {
    (0x461b90, 0x461a78): 'MMX routine: chosen only if 0x465cb3 finds CPUID.1:EDX bit 23',
    (0x461bc8, 0x461a78): 'MMX routine: chosen only if 0x465cb3 finds CPUID.1:EDX bit 23',
}
# Direct calls that are not followed.
CUT_CALLS = {
    (0x4902a3, 0x49026e): 'the C runtime\'s "does the OS keep SSE2 state" probe (one movapd): called at 0x490304 '
                          'only if CPUID.1:EDX bit 26 (tested at 0x4902fe)',
}
# Reachable functions with refused instructions behind a flag: (count, first, last, why).
INTERNAL = {
    0x465cb3: (1, 0x465d4f, 0x465d4f, 'emms, after 0x465c8e found CPUID.1:EDX bit 23 (MMX)'),
    0x48a760: (1, 0x48a76c, 0x48a76c, 'SSE2 maths behind [0x94b210], set at 0x49035d only with CPUID.1:EDX bit 26'),
    0x48a9b0: (24, 0x48a9c0, 0x48aac6, 'SSE2 maths behind [0x94b210]'),
    0x48b4e0: (23, 0x48b4f0, 0x48b5f2, 'SSE2 maths behind [0x94b210]'),
    0x490399: (332, 0x490399, 0x490eac, 'SSE2 pow: entered from 0x48a75a and 0x48a796 (via 0x490380), both behind [0x94b210]'),
    0x494956: (2, 0x494b43, 0x494b52, 'fnstenv/fldenv on the Pentium FDIV-bug path, behind [0x945770] == 1 '
                                      '(IsProcessorFeaturePresent(0), or the C runtime\'s own division test)'),
}
# What the answers above rely on; printed so a change to the runtime's answers is noticed.
RELIES_ON = [
    'hle_cpuid: leaf 1 EDX without bits 23 (MMX), 25 (SSE), 26 (SSE2); leaf 0x80000001 EDX without bits 22, 30, 31',
    'IsProcessorFeaturePresent: 0 for features 0 (FDIV errata), 6 (SSE) and 7 (3DNow!)',
    'correct x87 division (the C runtime\'s FDIV test, if IsProcessorFeaturePresent cannot be looked up)',
]


def main():
    exe, gen, seeds_path = sys.argv[1:4]
    refused = collections.defaultdict(list)
    for line in open(gen + '/report.txt'):
        m = re.match(r'\s+in (0x[0-9a-f]+) at (0x[0-9a-f]+): (.*?)\s+\[(\S+)', line)
        if m:
            refused[int(m.group(1), 16)].append((int(m.group(2), 16), m.group(4)))
    starts = sorted(int(m, 16) for m in re.findall(r'void f_([0-9a-f]{6,8})\(void\)', open(gen + '/gen.h').read()))
    start_set = set(starts)

    def owner(a):
        i = bisect.bisect_right(starts, a) - 1
        return starts[i] if i >= 0 else None

    data = open(exe, 'rb').read()
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    nsec, optsz = struct.unpack_from('<H', data, pe + 6)[0], struct.unpack_from('<H', data, pe + 20)[0]
    base = struct.unpack_from('<I', data, pe + 24 + 28)[0]
    entry = base + struct.unpack_from('<I', data, pe + 24 + 16)[0]
    sections = []
    for i in range(nsec):
        o = pe + 24 + optsz + 40 * i
        name = data[o:o + 8].rstrip(b'\0').decode()
        vsize, va, rsize, roff = struct.unpack_from('<IIII', data, o + 8)
        sections.append((name, base + va, vsize, roff, rsize))
    text = next(s for s in sections if s[0] == '.text')

    # Where the lifter decoded instructions: gen's "/* addr: text */" comment before each one.
    code = data[text[3]:text[3] + min(text[2], text[4])]
    lifted, interior, undiscovered = set(), bytearray(len(code)), bytearray(b'\1' * len(code))
    for path in glob.glob(gen + '/funcs_*.c'):
        lifted.update(int(m, 16) for m in re.findall(r'/\* ([0-9a-f]{6,8}): ', open(path).read()))
    dec = iced_x86.Decoder(32, code, ip=text[1])
    for a in lifted:
        dec.position, dec.ip = a - text[1], a
        n = dec.decode().len
        undiscovered[a - text[1]:a - text[1] + n] = bytes(n)
        interior[a - text[1] + 1:a - text[1] + n] = b'\1' * (n - 1)

    # Jump tables sit in .text between functions. A dword among the bytes the lifter did not
    # decode that holds the address of an instruction it did decode is such an entry (or an
    # operand): data, not the start of an instruction. objdump reads many of them as short jumps.
    address = bytearray(len(code))
    for i in range(len(code) - 3):
        if undiscovered[i:i + 4] == b'\1\1\1\1' and struct.unpack_from('<I', code, i)[0] in lifted:
            address[i:i + 4] = b'\1\1\1\1'

    edges = collections.defaultdict(set)
    loose = set()  # functions referred to from bytes the lifter never reached

    def link(site, target):
        # A target among the bytes the lifter never reached belongs to no lifted function.
        if not (text[1] <= target < text[1] + len(code)) or undiscovered[target - text[1]] or owner(target) is None:
            return
        if text[1] <= site < text[1] + len(code) and address[site - text[1]]:
            return
        if not (text[1] <= site < text[1] + len(code)) or undiscovered[site - text[1]]:
            loose.add(owner(target))
        elif owner(site) is not None:
            edges[owner(site)].add(('call', owner(target)))

    dis = subprocess.run(['i686-w64-mingw32-objdump', '-d', '-M', 'intel', exe], capture_output=True, text=True, check=True).stdout
    for line in dis.split('\n'):
        p = line.split('\t')
        if len(p) < 3:
            continue
        m = re.match(r'(call|jmp|j[a-z]+|loop[a-z]*)\s+0x([0-9a-f]+)$', p[2].strip())
        if m:
            site, target = int(p[0].strip().rstrip(':'), 16), int(m.group(2), 16)
            link(site, target)
    for i in range(len(code) - 3):
        v = struct.unpack_from('<I', code, i)[0]
        if v in start_set:
            if undiscovered[i]:
                loose.add(v)
            elif owner(text[1] + i) is not None:
                edges[owner(text[1] + i)].add(('stored', v))
    for i in range(len(code) - 5):  # anything that reads as a rel32 transfer
        n = 1 if code[i] in (0xE8, 0xE9) else 2 if code[i] == 0x0F and 0x80 <= code[i + 1] <= 0x8F else 0
        if n and not (interior[i] and text[1] + i not in lifted):
            target = (text[1] + i + n + 4 + struct.unpack_from('<i', code, i + n)[0]) & 0xFFFFFFFF
            link(text[1] + i, target)

    roots, parent = {entry}, {}
    for line in open(seeds_path):
        if line.startswith('0x'):
            roots.add(int(line.split()[0], 16))
    for name, va, vsize, roff, rsize in sections:
        if name != '.text':
            for o in range(0, min(vsize, rsize) - 3):
                v = struct.unpack_from('<I', data, roff + o)[0]
                if v in start_set:
                    roots.add(v)

    for f in loose - roots:
        parent[f] = None
    roots |= loose

    seen, stack = set(), list(roots)
    while stack:
        f = stack.pop()
        if f in seen:
            continue
        seen.add(f)
        for kind, t in edges[f]:
            if kind == 'stored' and (f in CUT_ALL_IMMEDIATES or (f, t) in CUT_EDGES):
                continue
            if kind == 'call' and (f, t) in CUT_CALLS:
                continue
            if t not in seen:
                parent.setdefault(t, (f, kind))
                stack.append(t)

    total = sum(len(v) for v in refused.values())
    reach = sorted(f for f in refused if f in seen)
    dead = sum(len(refused[f]) for f in refused if f not in seen)
    print('refused instructions: %d in %d functions' % (total, len(refused)))
    print('  .text bytes the lifter did not decode: %d, of which %d hold addresses of lifted code (jump tables);'
          % (sum(undiscovered), sum(address)))
    print('    the rest is taken as code that runs, and refers to %d lifted functions' % len(loose))
    print('  unreachable once the CPU-specific tables are cut off: %d instructions in %d functions'
          % (dead, len(refused) - len(reach)))
    bad = 0
    for f in reach:
        addrs = sorted(a for a, _ in refused[f])
        got = (len(addrs), addrs[0], addrs[-1])
        if f in INTERNAL and got == INTERNAL[f][:3]:
            print('  behind a flag: %#x, %d (%s)' % (f, got[0], INTERNAL[f][3]))
            continue
        bad += 1
        chain, x = [], f
        while parent.get(x) and len(chain) < 6:
            x, kind = parent[x]
            chain.append('%#x (%s)' % (x, kind))
        if x in parent and parent[x] is None:
            chain.append('bytes the lifter never reached')
        names = collections.Counter(n for _, n in refused[f]).most_common(4)
        why = 'not as recorded in INTERNAL: %d, %#x..%#x' % got if f in INTERNAL else 'reachable'
        print('  UNEXPECTED %#x: %s; %s; from %s' % (f, why, ', '.join('%s x%d' % n for n in names),
                                                 ' <- '.join(chain) or 'a root (its address is stored in data)'))
    for f in INTERNAL:
        if f not in refused:
            print('  note: %#x is listed in INTERNAL but has no refused instruction any more' % f)
    print('relies on:')
    for r in RELIES_ON:
        print('  ' + r)
    print('RESULT: %s' % ('FAIL: %d function(s) with refused instructions can be reached' % bad if bad else
                          'PASS: no refused instruction is reachable without a CPU feature the runtime denies'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
