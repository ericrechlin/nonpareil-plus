#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate ncd/95c/95c-dtab.asm, the reconstructed HP-95C's PRGM-mode keycode
display table (spec D27, D28).

Source of truth: ncd/95c/95c-steps.tsv, its `display` column (the keycodes the
handbook shows for each step byte, PDF 113 and D1/D22). Regenerate and commit
after changing it:

    python3 tools/gen_95c_dtab.py
    python3 tools/gen_95c_dtab.py --check     # the committed file is current

Where it runs: ROM bank 2 (D28), page 1 (@2000-@3777), blocks @04-@07. The
display builder (ncd/95c/95c-dsp.asm, bank 2 block @16) has the step's byte in
A[2:1], A[13] and B[13] the program (0-3), C[8:0] filled with 15 (blank), binary
arithmetic, and the return stack one level deep. It jumps (a -> rom address) to
the handler of that byte, which fills C and returns to it. The table of block
@(04+k) holds the bytes 64k..64k+63, at the offset of the byte: each entry is a
"go to" the byte's handler. A handler may use A and C[13:9], and goes on by
"go to" only (the stack has no level left).

Display fields, right-justified in C[8:0]: C[1:0] the last token of the
keycodes, C[4:3] the one before, C[7:6] the one before that, 15 elsewhere.
A one-digit token (an operand, a digit key, a letter A b C d) is in the low
digit of its field. A, b, C, d are the display digits 10, 11, 12, 13 (the
95C's character generator).

A run of ten bytes xx0..xx9 whose operand is the low digit of the byte has one
handler (hr_xx); every other byte has its own. JUMP bytes (aa-ef) show the
letter of the program k on from this one (jx1-jx3 add k to A[13], the program).

Handlers return with "return" or go to a prefix tail (pf_*), which loads the
tokens before the last one and returns. Tails and jx are copied into every
block that uses them, as a "go to" stays within its 256-word block.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
STEPS = ROOT / 'ncd/95c/95c-steps.tsv'
OUT = ROOT / 'ncd/95c/95c-dtab.asm'

LETTER = {'A': 10, 'b': 11, 'C': 12, 'd': 13}
FIELD_HI = [1, 4, 7]          # the high digit of the last, the one before, the one before that
STALE = []


def read_steps():
    steps = {}
    for line in STEPS.read_text(encoding='utf-8').splitlines():
        if not line or line.startswith('#') or line.startswith('code\t'):
            continue
        f = line.split('\t')
        steps[int(f[0], 16)] = (f[1], f[2])
    assert sorted(steps) == list(range(256)), 'every byte is a step'
    return steps


def token_digits(tok):
    if tok in LETTER:
        return [LETTER[tok]]
    assert tok.isdigit() and len(tok) <= 2, tok
    return [int(c) for c in tok]


def field_lines(tok, i):
    """Instructions loading token tok into the field i places from the right (0 = last)."""
    digs = token_digits(tok)
    hi = FIELD_HI[i]
    if len(digs) == 2:
        return [f'p <- {hi}'] + [f'load constant {d}' for d in digs]
    return [f'p <- {hi - 1}', f'load constant {digs[0]}']


def tail_name(pre, k):
    return 'pf_' + '_'.join(pre) + f'_{k}'


def prefix_tail(pre):
    ins = []
    for j in range(len(pre)):
        ins += field_lines(pre[j], len(pre) - j)
    return ins + ['return']


def runs_of(steps):
    runs = {}
    for s in range(0, 256, 16):
        toks = [steps[s + n][1].split() for n in range(10)]
        pre = toks[0][:-1]
        if all(t[:-1] == pre and t[-1] == str(n) for n, t in enumerate(toks)):
            runs[s] = pre
    return runs


# a chunk is a list of items: 'label:' or an instruction ("if a >= c[p]" and its
# "then go to" are two words)
def jx_chunk(k):
    s = f'_{k:o}'
    pf = tail_name(['62', '63'], k)
    return [f'jx3{s}:', 'p <- 13', 'a + 1 -> a[p]',
            f'jx2{s}:', 'p <- 13', 'a + 1 -> a[p]',
            f'jx1{s}:', 'p <- 13', 'a + 1 -> a[p]',
            'p <- 13', 'load constant 4', 'p <- 13', 'if a >= c[p]', f'  then go to jxw{s}',
            f'jxd{s}:', 'p <- 13', 'load constant 10', 'p <- 13', 'a + c -> a[p]',
            'rotate left a', 'rotate left a', 'p <- 1', 'a exchange c[p]', f'go to {pf}',
            f'jxw{s}:', 'p <- 13', 'load constant 4', 'p <- 13', 'a - c -> a[p]', 'p <- 13', f'go to jxd{s}']


def generate():
    steps = read_steps()
    runs = runs_of(steps)
    covered = {s + n for s in runs for n in range(10)}
    chunks = {k: [] for k in range(4)}      # block -> [(name, items)]
    tails = {k: set() for k in range(4)}
    jx = {k: False for k in range(4)}
    entry = {}

    def end(k, pre):
        if not pre:
            return ['return']
        tails[k].add(tuple(pre))
        return [f'go to {tail_name(pre, k)}']

    for b in range(256):
        k = b >> 6
        if b in covered:
            s = b & ~0xf
            entry[b] = f'hr_{s:02x}'
            if b == s:
                chunks[k].append((f'hr_{s:02x}', ['shift right a[x]', 'p <- 0', 'a exchange c[p]'] + end(k, runs[s])))
            continue
        name, disp = steps[b]
        toks = disp.split()
        last, pre = toks[-1], toks[:-1]
        m = re.fullmatch(r'JP\+(\d)/(\d)', name)
        if m:
            kk, n = int(m.group(1)), int(m.group(2))
            assert last == f'X{n}' and pre == ['62', '63'], (name, disp)
            jx[k] = True
            tails[k].add(tuple(pre))
            body = ['p <- 0', f'load constant {n}', f'go to jx{kk}_{k}']
        else:
            body = field_lines(last, 0) + end(k, pre)
        entry[b] = f'h_{b:02x}'
        chunks[k].append((f'h_{b:02x}', body))
    for k in range(4):
        for pre in sorted(tails[k]):
            chunks[k].append((tail_name(list(pre), k), prefix_tail(list(pre))))
        if jx[k]:
            chunks[k].append((f'jx_{k}', jx_chunk(k)))
    return chunks, entry


def size(items):
    return sum(1 for i in items if isinstance(i, tuple) or not i.endswith(':'))


# The ROM blocks (bank 2) that hold the handlers: page 1 (@2000-@3777) and
# page 3 (@6000-@7777) but block @16, which has the builder. block -> reserved
# offsets (words other code uses: b2_probe's body and exit, 95c.asm).
BLOCKS = [(0o04, []), (0o05, []), (0o06, []), (0o07, [246, 247, 255]), (0o14, list(range(0o30, 0o36))), (0o15, list(range(10, 256))), (0o17, [])]   # @15 from @6412 is CLEAR's (95c-clrlib.asm)
# A "go to" in the last word of a block (offset 255) lands in the next block, as
# the PC has already moved on: byte ff's table entry therefore goes to the block
# after the one with its table, where its handler (and a copy of its tail) is.
# Nothing else uses offset 255.


def chunk_lines(blk, name, body, pre, tails):
    b = list(body)
    last = b[-1]
    if isinstance(last, tuple):
        b[-1] = f'go to jx{last[1]}_{blk:o}'
        tails.add(('62', '63'))
    elif pre:
        tails.add(tuple(pre))
        b.append(f'go to {tail_name(pre, blk)}')
    else:
        b.append('return')
    return (name, b)


def place(blk, reserved, groups, chunks, entry, out):
    """Emit block blk: the table slices of its groups, the chunks around them."""
    taken = set(reserved) | {255}
    slot = {}
    for g in groups:
        for b in range(16 * g, 16 * g + 16):
            slot[b] = (None, f'go to {entry[b]}')
            taken.add(b)
    free = [a for a in range(256) if a not in taken]
    gaps = []
    for a in free:
        if gaps and gaps[-1][1] == a:
            gaps[-1][1] = a + 1
        else:
            gaps.append([a, a + 1])
    for name, items in sorted(chunks, key=lambda c: -size(c[1])):
        for gp in gaps:
            if gp[1] - gp[0] >= size(items):
                at = gp[0]
                gp[0] += size(items)
                pend = [name + ':']
                for i in items:
                    if i.endswith(':'):
                        pend.append(i)
                        continue
                    slot[at] = (pend, i)
                    pend = []
                    at += 1
                break
        else:
            raise SystemExit(f'block @{blk:02o}: {name} ({size(items)} words) does not fit')
    table = {16 * g + o for g in groups for o in range(16)}
    words = sum(1 for a in slot if a not in table)
    if 255 in table:
        slot[255] = (None, f'go to {entry[255]}')
    out.append(f'\t.org @{blk << 8:o}\t; block @{blk:02o}: bytes {", ".join(f"{16 * g:02x}-{16 * g + 15:02x}" for g in groups) or "(none)"}')
    a = 0
    while a < 256:
        if a in reserved:
            a += 1
            if a < 256 and a not in reserved:
                out.append(f'\t.org @{(blk << 8) + a:o}')
            continue
        labels, ins = slot.get(a, (None, 'nop'))
        for l in labels or []:
            out.append(l)
        out.append('\t' + ins)
        a += 1
    return words


def build():
    steps = read_steps()
    runs = runs_of(steps)
    covered = {s + n for s in runs for n in range(10)}
    entry = {}
    group_chunks = {g: [] for g in range(16)}     # high digit -> [(name, body, prefix)]
    group_jx = {g: False for g in range(16)}

    for b in range(256):
        g = b >> 4
        if b in covered:
            s = b & ~0xf
            entry[b] = f'hr_{s:02x}'
            if b == s:
                group_chunks[g].append((f'hr_{s:02x}', ['shift right a[x]', 'p <- 0', 'a exchange c[p]'], runs[s]))
            continue
        name, disp = steps[b]
        toks = disp.split()
        last, pre = toks[-1], toks[:-1]
        entry[b] = f'h_{b:02x}'
        m = re.fullmatch(r'JP\+(\d)/(\d)', name)
        if m:
            kk, n = int(m.group(1)), int(m.group(2))
            assert last == f'X{n}' and pre == ['62', '63'], (name, disp)
            group_chunks[g].append((f'h_{b:02x}', ['p <- 0', f'load constant {n}', ('jx', kk)], None))
            group_jx[g] = True
        else:
            group_chunks[g].append((f'h_{b:02x}', field_lines(last, 0), pre))
    # byte ff's handler goes to the next block (see BLOCKS)
    spill = [c for c in group_chunks[15] if c[0] == 'h_ff']
    group_chunks[15] = [c for c in group_chunks[15] if c[0] != 'h_ff']
    assert len(spill) == 1

    def needs(groups):
        tails, jx, words = set(), False, 0
        for g in groups:
            words += 16
            for name, body, pre in group_chunks[g]:
                words += size(body) + (0 if isinstance(body[-1], tuple) else 1)
                if pre:
                    tails.add(tuple(pre))
            if group_jx[g]:
                jx = True
                tails.add(('62', '63'))
        words += sum(size(prefix_tail(list(p))) for p in tails)
        return words + (size(jx_chunk(0)) if jx else 0)

    assign, cur, bi = [], [], 0
    for g in range(16):
        capacity = 256 - len(BLOCKS[bi][1]) - 1
        if needs(cur + [g]) > capacity - 8:           # slack for gaps
            assign.append(cur)
            cur, bi = [], bi + 1
            if bi >= len(BLOCKS):
                raise SystemExit('out of blocks')
        cur.append(g)
    assign.append(cur)

    out = ['; HP-95C (reconstructed) PRGM keycode display table. GENERATED',
           '; by tools/gen_95c_dtab.py from ncd/95c/95c-steps.tsv; do not edit. Included in',
           '; ROM bank 2 (D28) by 95c.asm; see the generator for the format.', '']
    block_of, summary = {}, {}
    for idx, (blk, reserved) in enumerate(BLOCKS):
        groups = assign[idx] if idx < len(assign) else []
        extra = []
        for g in groups:
            block_of[g] = blk
        chunks, tails, jx = [], set(), False
        for g in groups:
            for name, body, pre in group_chunks[g]:
                chunks.append(chunk_lines(blk, name, body, pre, tails))
            jx = jx or group_jx[g]
        if 15 in groups:
            nxt = BLOCKS[idx + 1][0]
            assert nxt == blk + 1 and not assign[idx + 1:] , 'the block after the last table must be free'
        if idx > 0 and 15 in (assign[idx - 1] if idx - 1 < len(assign) else []):
            for name, body, pre in spill:
                chunks.append(chunk_lines(blk, name, body, pre, tails))
        for pre in sorted(tails):
            chunks.append((tail_name(list(pre), blk), prefix_tail(list(pre))))
        if jx:
            chunks.append((f'jx_{blk:o}', jx_chunk(blk)))
        if not chunks and not groups:
            continue
        summary[blk] = (groups, place(blk, reserved, groups, chunks, entry, out))
    # the first stage, in block @16: the high digit of the byte selects the block
    out.append('\t.org @7000\t; block @16: the table of the high digits (the builder is 95c-dsp.asm)')
    for g in range(16):
        out.append(f'\tgo to st_{block_of[g]:o}')
    for blk in sorted(set(block_of.values())):
        out.append(f'st_{blk:o}:\tshift left a[x]\t; A[2:1] = the byte again')
        out.append(f'\tdelayed rom @{blk:o}')
        out.append('\ta -> rom address')
    out.append('')
    return '\n'.join(out), summary


def WRITE(path, text):
    if '--check' in sys.argv:
        if not path.exists() or path.read_text(encoding='utf-8') != text:
            STALE.append(str(path.relative_to(ROOT)))
    else:
        path.write_text(text, encoding='utf-8')


if __name__ == '__main__':
    text, summary = build()
    WRITE(OUT, text)
    if STALE:
        sys.exit('stale (run tools/gen_95c_dtab.py): ' + ', '.join(STALE))
    print('95C display table:', ', '.join(f'@{b:02o}: groups {gs}, {n} handler words' for b, (gs, n) in summary.items()))
