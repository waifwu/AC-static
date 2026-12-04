"""mbrecomp: static recompiler for the MELTY BLOOD Act Cadenza Ver.1.03A (English v1.1) mbacPC.exe.

    python -m mbrecomp --exe /path/to/mbacPC.exe --out out/gen [--ghidra DIR] [--seeds FILE]

Writes C sources into --out (generated from the user's own exe; never commit them):
    gen.h          prototypes
    funcs_NNN.c    lifted functions
    tables.c       guest function table (dispatch) and import table
    report.txt     discovery and lifting report
Output is deterministic for a given exe and seed set.
"""
import argparse
import collections
import os
import struct
import sys

import iced_x86 as X

from .pe import load_pe
from .discover import Discovery, load_ghidra_starts
from .lift import FuncLifter

KNOWN_SHA256 = '7a0a30ee9a3a7c9f0b26809e274d256a3a5ba91683930ad3ba2077f1da1f70f7'
HERE = os.path.dirname(os.path.abspath(__file__))
FUNCS_PER_FILE = 40


def load_argbytes():
    table = {}
    for line in open(os.path.join(HERE, 'winapi_argbytes.txt')):
        if line.startswith('#') or not line.strip():
            continue
        dll, *syms = line.split()
        for s in syms:
            n, b = s.rsplit('@', 1)
            table[(dll, n)] = int(b)
    return table


ORDINAL_NAMES = {('DSOUND.DLL', 11): 'DirectSoundCreate8',
                 ('OLEAUT32.DLL', 8): 'VariantInit', ('OLEAUT32.DLL', 9): 'VariantClear'}


class LiftContext:
    def __init__(self, pe, disc, func_entries):
        self.pe = pe
        self.disc = disc
        self.func_entries = func_entries
        self.formatter = X.Formatter(X.FormatterSyntax.INTEL)
        self.formatter.hex_prefix = '0x'
        self.formatter.hex_suffix = ''
        self.formatter.uppercase_hex = False
        self.slot_index = {imp.slot: i for i, imp in enumerate(pe.imports)}
        self.mnames = {}
        for n in dir(X.Mnemonic):
            if n.isupper():
                self.mnames[getattr(X.Mnemonic, n)] = n.lower()

    def mnem_name(self, m):
        return self.mnames.get(m, 'unknown%d' % m)

    def fmt(self, ins):
        return self.formatter.format(ins).replace('*/', '* /')

    def import_index(self, ins):
        if ins.op_count >= 1 and ins.op0_kind == X.OpKind.MEMORY and ins.memory_base == X.Register.NONE \
                and ins.memory_index == X.Register.NONE:
            return self.slot_index.get(ins.memory_displacement)
        return None


def read_seed_file(path):
    seeds = {}
    for line in open(path):
        line = line.split('#', 1)[0].strip()
        if not line:
            continue
        parts = line.split(None, 1)
        seeds[int(parts[0], 16)] = parts[1] if len(parts) > 1 else 'seed file'
    return seeds


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--exe', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--ghidra', help='REA/Ghidra decompile_all export dir (functions/0x*.c) for extra seeds')
    ap.add_argument('--seeds', default=os.path.join(HERE, '..', 'seeds.txt'))
    ap.add_argument('--no-data-seeds', action='store_true')
    args = ap.parse_args(argv)

    pe = load_pe(args.exe)
    if pe.sha256 != KNOWN_SHA256:
        print('warning: exe SHA-256 %s is not the Ver.1.03A (English v1.1) build this was written for' % pe.sha256)
    os.makedirs(args.out, exist_ok=True)
    rep = []

    def log(s):
        print(s)
        rep.append(s)

    disc = discover_program(pe, args.seeds, args.ghidra, not args.no_data_seeds, log)

    funcs = disc.funcs
    entries = sorted(funcs)
    func_entries = set(entries)
    ctx = LiftContext(pe, disc, func_entries)

    # ---- coverage report
    text = pe.text
    covered = bytearray(text.vsize)
    for f in funcs.values():
        for a, ins in f.insns.items():
            for b in range(a, a + ins.len):
                covered[b - text.va] = 1
    for f in funcs.values():   # jump tables inside .text count as data, not as gaps
        for (disp, targets, how) in f.jtables.values():
            pass
    n_cov = sum(covered)
    log('')
    log('== discovery ==')
    log('functions: %d' % len(funcs))
    reasons = collections.Counter(w.split(' at ')[0] for w in disc.seed_reasons.values())
    for k, v in sorted(reasons.items()):
        log('  seeds from %-22s %d' % (k + ':', v))
    log('instruction bytes covered: %d of %d .text bytes (%.2f%%)' % (n_cov, text.vsize, 100.0 * n_cov / text.vsize))
    log('no-return functions: %s' % ', '.join('%#x' % a for a in sorted(disc.noreturn)))
    gaps, other_runs = classify_gaps(pe, covered, funcs)
    log('uncovered .text bytes by kind:')
    for k, v in sorted(gaps.items(), key=lambda kv: -kv[1][0] if not isinstance(kv[1], list) or True else 0):
        log('  %-34s %7d bytes in %d runs' % (k, v[0], v[1]))
    log('largest "other" runs (start, bytes, first instructions as decoded there):')
    for a, n in sorted(other_runs, key=lambda r: -r[1])[:12]:
        dec = X.Decoder(32, pe.bytes_at(a, min(n, 24)), ip=a)
        first = ' ; '.join(ctx_fmt(i) for i, _ in zip(dec, range(3)))
        log('  %#x %5d  %s' % (a, n, first))
    log('jump tables: %d (%s)' % (sum(len(f.jtables) for f in funcs.values()),
                                  ', '.join('%s: %d' % kv for kv in sorted(collections.Counter(
                                      jt[2].split(',')[0].split(' %')[0].split(' 0x')[0]
                                      for f in funcs.values() for jt in f.jtables.values()).items()))))

    # ---- flags returned by callees: callers that branch on flags right after a call
    ctx.ret_flags = compute_ret_flags(ctx, funcs, entries)
    log('functions returning flags to their callers: %s' % (', '.join('%#x' % e for e in sorted(ctx.ret_flags)) or 'none'))

    # ---- lift
    argbytes = load_argbytes()
    unsupported = []
    warnings = []
    chunks = [entries[i:i + FUNCS_PER_FILE] for i in range(0, len(entries), FUNCS_PER_FILE)]
    for ci, chunk in enumerate(chunks):
        lines = ['/* Generated by mbrecomp from the user\'s mbacPC.exe. Do not commit. */',
                 '#include "rt.h"', '#include "gen.h"', '']
        for e in chunk:
            fl = FuncLifter(ctx, funcs[e])
            code = fl.lift()
            lines.append(code)
            unsupported += [(e,) + u for u in fl.unsupported]
            warnings += ['%#x: %s' % (e, w) for w in fl.warnings]
            for p in funcs[e].problems:
                warnings.append('%#x: %s' % (e, p))
        write_if_changed(os.path.join(args.out, 'funcs_%03d.c' % ci), '\n'.join(lines))

    gen_h = ['/* Generated by mbrecomp. Do not commit. */', '#pragma once', '']
    gen_h += ['void f_%06x(void);' % e for e in entries]
    gen_h.append('')
    write_if_changed(os.path.join(args.out, 'gen.h'), '\n'.join(gen_h))

    tl = ['/* Generated by mbrecomp. Do not commit. */', '#include "rt.h"', '#include "gen.h"', '',
          'const char g_gen_exe_sha256[] = "%s";' % pe.sha256,
          'const uint32_t g_gen_image_base = 0x%xu;' % pe.image_base,
          'const uint32_t g_gen_entry = 0x%xu;' % pe.entry, '',
          'const GuestFunc g_guest_funcs[] = {']
    tl += ['    { 0x%xu, f_%06x },' % (e, e) for e in entries]
    tl += ['};', 'const size_t g_guest_func_count = %d;' % len(entries), '',
           'const ImportDesc g_imports[] = {']
    for i, imp in enumerate(pe.imports):
        name = ORDINAL_NAMES.get((imp.dll, imp.ordinal), imp.name)
        b = argbytes.get((imp.dll, name))
        if b is None:
            log('warning: no argument size for %s!%s' % (imp.dll, name))
            b = -1
        tl.append('    { 0x%xu, "%s", "%s", %d },  /* %d */' % (imp.slot, imp.dll, name, b, i))
    tl += ['};', 'const size_t g_import_count = %d;' % len(pe.imports), '']
    write_if_changed(os.path.join(args.out, 'tables.c'), '\n'.join(tl))

    log('')
    log('== lifting ==')
    log('functions lifted: %d into %d files' % (len(entries), len(chunks)))
    log('instructions refused (emitted as traps): %d' % len(unsupported))
    for e, a, why, txt in unsupported:
        log('  in %#x at %#x: %s  [%s]' % (e, a, why, txt))
    log('warnings: %d' % len(warnings))
    for w in warnings:
        log('  ' + w)
    open(os.path.join(args.out, 'report.txt'), 'w').write('\n'.join(rep) + '\n')
    return 0


def discover_program(pe, seed_file, ghidra, use_data_pointers, log):
    """Discovery exactly as the generator runs it: seeds, Ghidra starts, data pointers."""
    seeds = {pe.entry: 'PE entry point'}
    if seed_file and os.path.exists(seed_file):
        for a, w in read_seed_file(seed_file).items():
            seeds.setdefault(a, w)
    if ghidra:
        for a, w in load_ghidra_starts(ghidra).items():
            seeds.setdefault(a, w)

    disc = Discovery(pe, log=log)
    disc.run(seeds)

    # code pointers stored in data (CRT initializer tables, SEH scope tables, function pointer tables)
    data_seeds = []
    if use_data_pointers:
        starts = {}
        covered = {}
        for f in disc.funcs.values():
            for a, ins in f.insns.items():
                starts[a] = True
                for b in range(a + 1, a + ins.len):
                    covered[b] = True
        ptrs = disc.scan_data_pointers()
        pset = {w for w, v in ptrs}
        rejected = 0
        why_not = []            # (where, value, reason): listed in the report, each one may be a real routine
        for where, v in ptrs:
            if v in disc.funcs:
                continue        # already a function entry
            in_table = (where - 4 in pset) or (where + 4 in pset)
            if (v & 0xFFFF) < 0x100 and not after_boundary(pe, v):
                # 0x00450045 is also "EE" in UTF-16: mbacPC.exe's .data has tables of 16-bit
                # values that read as addresses, several in a row. A routine's address that
                # happens to look like that still follows a ret, a jmp or padding.
                rejected += 1
                why_not.append((where, v, 'reads as two 16-bit characters and follows no ret, jmp or padding'))
                continue
            # An isolated value counts if it is 16-aligned (the game's own routines are) or starts
            # right after a ret, jmp or padding (library routines are not aligned: the C runtime's
            # exit-time routine at 0x495cdf, and the unwind entries of its SEH scope tables).
            plausible = in_table or v % 16 == 0 or (after_boundary(pe, v) and pe.u8(v) != 0xCC)
            if v in covered or not plausible:
                rejected += 1   # middle of an instruction, or an isolated value that starts nothing (strings, floats)
                why_not.append((where, v, 'inside a lifted instruction' if v in covered else
                                'isolated, not 16-aligned and not after a ret, jmp or padding'))
                continue
            ins = disc.decode(v)
            if ins is None or ins.is_invalid:
                rejected += 1
                why_not.append((where, v, 'does not decode'))
                continue
            if v not in starts:
                # unknown territory: require a clean decode up to a ret/jmp. The window is long
                # because straight-line x87 code is: mbacPC.exe's D3DX matrix routines, its
                # Vorbis decoder's and a C runtime initialiser run for hundreds of instructions
                # before their first ret, and all of them are reached only through tables.
                ok, a = False, v
                for _ in range(DATA_POINTER_WINDOW):
                    i2 = disc.decode(a)
                    if i2 is None or i2.is_invalid or a in covered:
                        break
                    if i2.flow_control in (X.FlowControl.RETURN, X.FlowControl.UNCONDITIONAL_BRANCH,
                                           X.FlowControl.INDIRECT_BRANCH):
                        ok = True
                        break
                    a += i2.len
                if not ok:
                    rejected += 1
                    why_not.append((where, v, 'no ret or jmp within %d instructions' % DATA_POINTER_WINDOW))
                    continue
            elif not in_table:
                rejected += 1   # isolated pointer into the middle of a known function
                why_not.append((where, v, 'isolated pointer into a lifted function'))
                continue
            data_seeds.append((where, v))
        log('data dwords pointing into .text: %d; accepted as seeds: %d; rejected: %d' %
            (len(ptrs), len(data_seeds), rejected))
        for where, v, why in why_not:
            log('  rejected data pointer %#x at %#x: %s' % (v, where, why))
        if data_seeds:
            more = dict(seeds)
            for k, v in disc.seed_reasons.items():
                more.setdefault(k, v)
            for where, v in data_seeds:
                more.setdefault(v, 'data pointer at %#x' % where)
            disc = Discovery(pe, log=log)
            disc.run(more)

    return disc


def after_boundary(pe, v):
    """Do the bytes before v end a routine: a ret, a jmp, int3 or the compiler's padding?"""
    p = struct.pack('<II', pe.u32(v - 8), pe.u32(v - 4))
    if p[-1] in (0xCC, 0x90, 0xC3) or (p[-3] == 0xC2 and p[-1] == 0):
        return True
    if p[-5] == 0xE9 or p[-2] == 0xEB or p[-6:-4] == b'\xff\x25' or (p[-2] == 0xFF and 0xE0 <= p[-1] <= 0xE7):
        return True
    return p.endswith((b'\x8d\x49\x00', b'\x8b\xff', b'\x8d\xa4\x24\x00\x00\x00\x00', b'\x8d\x9b\x00\x00\x00\x00',
                       b'\x8d\x64\x24\x00', b'\x8b\xc0', b'\x8d\x40\x00', b'\x8d\x80\x00\x00\x00\x00',
                       b'\x8d\xb6\x00\x00\x00\x00', b'\x8d\xbf\x00\x00\x00\x00', b'\x8d\x76\x00'))


DATA_POINTER_WINDOW = 4096   # instructions a routine known only from a data pointer may run before a ret or jmp


def compute_ret_flags(ctx, funcs, entries):
    """Flags each function must hand back through cpu.flags at its ret: a caller branches on
    them right after calling it (fixpoint over callers and tail calls).

    The same pass fills ctx.entry_flags, the other direction: flags a function reads before
    setting any, which its direct callers and tail jumps hand over in cpu.flags. Each feeds
    the other (a flag one callee returns can be the flag the next callee reads), so they
    share the fixpoint."""
    ret_flags = {}
    entry_flags = {}
    ctx.ret_flags = ret_flags            # FuncLifter reads both while the fixpoint runs
    ctx.entry_flags = entry_flags
    for _ in range(10):
        before = (dict(ret_flags), dict(entry_flags))
        for e in entries:
            fl = FuncLifter(ctx, funcs[e])
            fl.liveness()
            if fl.entry_live:
                entry_flags[e] = entry_flags.get(e, 0) | fl.entry_live
            for a, (t, bits) in fl.flags_after_call.items():
                if t in ctx.func_entries:
                    ret_flags[t] = ret_flags.get(t, 0) | bits
        for e in list(ret_flags):
            for t in funcs[e].tails:
                if t in ctx.func_entries:
                    ret_flags[t] = ret_flags.get(t, 0) | ret_flags[e]
        if (ret_flags, entry_flags) == before:
            break
    return ret_flags


def ctx_fmt(ins):
    f = X.Formatter(X.FormatterSyntax.INTEL)
    return f.format(ins)


def classify_gaps(pe, covered, funcs):
    """Split uncovered .text bytes into padding, in-code tables, and other."""
    text = pe.text
    tables = bytearray(text.vsize)
    for f in funcs.values():
        for (disp, targets, how) in f.jtables.values():
            # mark the dword table entries we know about
            for i in range(-64, 512):
                a = disp + 4 * i
                if not (text.va <= a < text.va + text.vsize - 3):
                    continue
                v = pe.u32(a)
                if v in targets:
                    for b in range(a, a + 4):
                        tables[b - text.va] = 1
            if 'byte table' in how:
                bt = int(how.split('byte table ')[1].split('[')[0], 16)
                n = int(how.split('[')[1].split(']')[0])
                for b in range(bt, bt + n):
                    if text.va <= b < text.va + text.vsize:
                        tables[b - text.va] = 2
    out = collections.defaultdict(lambda: [0, 0])
    other_runs = []
    i = 0
    n = text.vsize
    while i < n:
        if covered[i]:
            i += 1
            continue
        j = i
        while j < n and not covered[j]:
            j += 1
        run = pe.bytes_at(text.va + i, j - i)
        k = 0
        while k < len(run):
            off = i + k
            if tables[off]:
                kind = 'jump-table dwords' if tables[off] == 1 else 'jump-table index bytes'
                l = 1
                while k + l < len(run) and tables[off + l] == tables[off]:
                    l += 1
            elif run[k] in (0x90, 0xCC):
                kind = 'padding (nop/int3)'
                l = 1
                while k + l < len(run) and run[k + l] == run[k] and not tables[off + l]:
                    l += 1
            elif run[k] == 0x8D and k + 1 < len(run) and run[k + 1] in (0x49, 0x9B, 0xA4, 0x64, 0x76, 0xBF, 0x74):
                kind = 'padding (lea nop)'
                l = {0x49: 3, 0x64: 4, 0x74: 4, 0x76: 3, 0xA4: 7, 0x9B: 6, 0xBF: 6}.get(run[k + 1], 3)
                l = min(l, len(run) - k)
            elif run[k] == 0:
                kind = 'zero bytes'
                l = 1
                while k + l < len(run) and run[k + l] == 0 and not tables[off + l]:
                    l += 1
            else:
                kind = 'other (undiscovered code or data)'
                l = 1
                while k + l < len(run) and not tables[off + l] and run[k + l] not in (0x90, 0xCC):
                    l += 1
            out[kind][0] += l
            out[kind][1] += 1
            if kind.startswith('other'):
                other_runs.append((text.va + off, l))
            k += l
        i = j
    return out, other_runs


def write_if_changed(path, content):
    if os.path.exists(path) and open(path).read() == content:
        return
    with open(path, 'w') as f:
        f.write(content)


if __name__ == '__main__':
    sys.exit(main())
