#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate ncd/95c/95c-ptab.asm, the reconstructed HP-95C's printed step
mnemonics (spec D34).

Source of truth: ncd/95c/95c-steps.tsv, its `print` column. Regenerate and commit:

    python3 tools/gen_95c_ptab.py
    python3 tools/gen_95c_ptab.py --check     # the committed file is current

Where it runs: ROM bank 3 (D36), pages 1 and 3, blocks @04-@07, @14, @15 (the
first stage and the builder are in block @16, 95c-prt.asm; @6034 is the exit pad). The
line builder (ncd/95c/95c-prt.asm) has the step's byte in A[1:0], C preset to
`PRESET` (below: six blanks and the terminator, as a `pick print 6` word) and
the return stack one level deep. It does `a -> rom address` through two table
stages (the high digit picks a block, then the byte its handler, exactly as the
display's, tools/gen_95c_dtab.py) and the handler returns with

    C    the mnemonic's `pick print 6` word: a six-column field, the mnemonic
         right-aligned (its operand, if any, is the rightmost column),
    s5   set if the mnemonic has an operand sent apart: the builder then sends
         the operand first (a digit or letter, A[0] = its printer code's low
         nibble, s6 = 1 for a letter, class 0) and the handler's word holds the
         five columns before it.

Printer codes are src/pick.c's 64 (glyph map below); a char's 6-bit group is
((ch & 0x30) >> 4) | ((ch & 0x0f) << 2), and group k is bits 6k..6k+5 of C. A
run of ten bytes xx0-xx9 whose operand is the low digit shares one handler.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
STEPS = ROOT / 'ncd/95c/95c-steps.tsv'
OUT = ROOT / 'ncd/95c/95c-ptab.asm'
OUT2 = ROOT / 'ncd/95c/95c-psc.asm'

GLYPH = {**{c: 0x0a + i for i, c in enumerate('ABCDE')}, 'I': 0x0f,
         'N': 0, 'L': 1, 'G': 2, 'O': 3, 'P': 4, 'R': 5, 'S': 6, 'T': 7, '%': 8, 'W': 9,
         'Y': 16, 'M': 17, '⁻¹': 18, 'H': 19, '√': 20, 'F': 21, 'J': 22, '→': 23, '²': 24,
         'ˣ': 25, 'π': 26, 'ŷ': 27, 'Δ': 28, 'e': 30, 'i': 31, '=': 32, '≠': 33, '>': 34,
         '≤': 35, 'X': 36, 'Z': 37, 'x̄': 38, '⇄': 39, 'Σ': 40, '<': 41, '!': 42, '/': 43,
         '÷': 44, '↑': 45, '↓': 46, '×': 47, '.': 58, '-': 59, '+': 60, '*': 61, ' ': 62}
GLYPH.update({str(d): 48 + d for d in range(10)})
BLANK = 62
STALE = []


def read_steps():
    out = {}
    for l in STEPS.read_text(encoding='utf-8').splitlines():
        if not l or l.startswith(('#', 'code')):
            continue
        f = l.split('\t')
        out[int(f[0], 16)] = f[1]
    assert sorted(out) == list(range(256))
    return out


def tokens(s):
    """The printer codes of a printed mnemonic, in reading order."""
    out, i = [], 0
    while i < len(s):
        for tok in ('⁻¹', 'x̄'):
            if s.startswith(tok, i):
                out.append(GLYPH[tok]); i += len(tok); break
        else:
            out.append(GLYPH[s[i]]); i += 1
    return out


def split(p):
    m = re.match(r'^(JP\+\d/)(\d)$', p)
    if m:
        return m.group(1), m.group(2)
    m = re.match(r'^(S[+\-×÷.]|R\.|S |R |GTO|GSB|LBL|FIX|SCI|ENG)([0-9A-DI])$', p)
    if m:
        return m.group(1), m.group(2)
    return p, ''


def group(ch):
    return ((ch & 0x30) >> 4) | ((ch & 0x0f) << 2)


def pack(groups):
    """Nibbles (low first) of the 6-bit groups, lowest group first."""
    bits = 0
    for k, g in enumerate(groups):
        bits |= g << (6 * k)
    n = (6 * len(groups) + 3) // 4
    return [(bits >> (4 * i)) & 0xf for i in range(n)]


FIELD = 6
# The builder presets C to all f. A handler loads the nibbles that are not f: the groups of the text
# (left-justified as the book prints it: a one-character symbol is indented by two blanks), the
# terminator 3f, and for a run of ten (STO 0-9 ...) the operand digit as the rightmost group with d = 0;
# the shared tail pm_pa adds 4d to C[1:0] (the digit's group is 3 + 4d at bit 0).


def handler_nibbles(codes, operand):
    if len(codes) == 1 and not operand:
        # The book's tapes (OH PDF 29, 90, 125, 139-143, 170): the arithmetic keys and the decimal point
        # sit in the third cell of the name field (+ - x / .), a digit step in the fourth, every other one-glyph
        # name (pi, x-bar, s, y-hat, %, I, A-D) in the second
        c = codes[0]
        blanks = 3 if 0x30 <= c <= 0x39 else 2 if c in (0x3c, 0x3b, 0x2f, 0x2c, 0x3a) else 1
        codes = [BLANK] * blanks + codes
    groups = [group(c) for c in reversed(codes)]
    if operand:
        groups = [group(0x30)] + groups
    groups.append(0x3f)
    bits = 0
    for k, g in enumerate(groups):
        bits |= g << (6 * k)
    bits |= ((1 << 56) - 1) & ~((1 << (6 * len(groups))) - 1)       # f above
    return [(bits >> (4 * i)) & 0xf for i in range(14)], len(groups) - 1


def lines_for(text_glyphs, has_operand):
    nibs, _ = handler_nibbles(text_glyphs, has_operand)
    hi = max(i for i in range(14) if nibs[i] != 15)
    out = [f'p <- {hi}'] + [f'load constant {nibs[i]}' for i in range(hi, -1, -1)]
    return out + (['delayed rom @10', 'go to pm_pa'] if has_operand else ['return'])


def text_length(codes, operand):
    """The characters a handler sends: the text (indented if one) and the digit."""
    return handler_nibbles(codes, operand)[1]


def runs_of(steps):
    runs = {}
    for s in range(0, 256, 16):
        ok, base0 = True, None
        for n in range(10):
            b, o = split(steps[s + n])
            if o != str(n) or (base0 is not None and b != base0):
                ok = False
                break
            base0 = b
        if ok:
            runs[s] = base0
    return runs


def size(items):
    return sum(1 for i in items if not i.endswith(':'))


# bank 3 blocks that hold the handlers (block, reserved offsets). Block @14's offset 0o34
# (@6034) is the exit pad (bank3 off, then bank 1's return). The last block of the tables
# is @14, so the "go to" in the last word (offset 255) of its table lands in @15, where
# byte ff's handler is. Order = the order the high digits are assigned.
BLOCKS = [(0o04, []), (0o05, []), (0o06, []), (0o07, []), (0o15, []), (0o17, []), (0o14, [0o34])]   # @17 from @7400: 95c-prt2.asm (pl_num)


def handler_ins(b, steps, runs, covered):
    if b in covered:
        s = b & ~0xf
        return lines_for(tokens(runs[s]), True)
    base, op = split(steps[b])
    return lines_for(tokens(base + op), False)


def place(blk, reserved, groups, chunks, entry, out):
    taken = set(reserved) | {255}
    assert not any(r in {16 * g + o for g in groups for o in range(16)} for r in reserved), 'a table slice overlaps reserved words'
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
                first = True
                for i in items:
                    slot[at] = ([name + ':'] if first else [], i)
                    first = False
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
    entry, chunks_by_group = {}, {g: [] for g in range(16)}
    for b in range(256):
        g = b >> 4
        if b in covered:
            s = b & ~0xf
            entry[b] = f'pm_r{s:02x}'
            if b == s:
                chunks_by_group[g].append((f'pm_r{s:02x}', handler_ins(b, steps, runs, covered)))
            continue
        entry[b] = f'pm_{b:02x}'
        chunks_by_group[g].append((f'pm_{b:02x}', handler_ins(b, steps, runs, covered)))
    spill = [c for c in chunks_by_group[15] if c[0] == 'pm_ff']
    chunks_by_group[15] = [c for c in chunks_by_group[15] if c[0] != 'pm_ff']
    assert len(spill) == 1

    def needs(groups):
        return sum(16 + sum(size(c[1]) for c in chunks_by_group[g]) for g in groups)

    # first-fit decreasing: the high digits go to the blocks in any order (the first stage
    # maps each high digit to its block). Group 15 goes to block @14, whose next block @15
    # holds byte ff's handler (a "go to" in the last word of a block lands in the next one).
    cap = {blk: 256 - len(res) - 1 for blk, res in BLOCKS}
    cap[0o15] -= len(spill[0][1]) + 12
    used = {blk: 0 for blk, _ in BLOCKS}
    where = {}
    order = [15] + [g for g in sorted(range(16), key=lambda g: -needs([g])) if g != 15]
    for g in order:
        need = needs([g])
        for blk, _ in (BLOCKS if g != 15 else [(0o14, [])]):
            res = dict(BLOCKS)[blk]
            if any(16 * g <= r < 16 * g + 16 for r in res):
                continue                   # the group's table slice would overlap the reserved words
            if used[blk] + need <= cap[blk] - 14:
                used[blk] += need; where[g] = blk; break
        else:
            raise SystemExit(f'out of blocks for the high digit {g}')
    assign = [sorted(g for g in where if where[g] == blk) for blk, _ in BLOCKS]
    out = ['; HP-95C (reconstructed) printed mnemonics. GENERATED by',
           '; tools/gen_95c_ptab.py from ncd/95c/95c-steps.tsv; do not edit. Included in ROM',
           '; bank 3 (D36) by 95c.asm; see the generator for the format.', '']
    block_of, summary = {}, {}
    last_blk = None
    for idx, (blk, reserved) in enumerate(BLOCKS):
        groups = assign[idx] if idx < len(assign) else []
        for g in groups:
            block_of[g] = blk
        chunks = []
        for g in groups:
            chunks += chunks_by_group[g]
        if 15 in groups:
            last_blk = blk
        summary[blk] = [groups, chunks]
    # byte ff's handler goes to the block after the one with group 15's table
    nxt = last_blk + 1
    assert nxt in [b for b, _ in BLOCKS], 'the block after the last table must be a handler block'
    summary[nxt][1] = summary[nxt][1] + spill
    for blk, reserved in BLOCKS:
        groups, chunks = summary[blk]
        n = place(blk, reserved, groups, chunks, entry, out)
        summary[blk] = (groups, n)
    out.append('\t.org @7000\t; block @16: the table of the high digits (the builder is 95c-prt.asm)')
    for g in range(16):
        out.append(f'\tgo to pst_{block_of[g]:o}')
    for blk in sorted(set(block_of.values())):
        out.append(f'pst_{blk:o}:\tshift left a[x]\t; A[2:1] = the byte again')
        out.append(f'\tdelayed rom @{blk:o}')
        out.append('\ta -> rom address')
    out.append('')
    return '\n'.join(out), summary


def highest_zero(v):
    return max(i for i in range(4) if not v >> i & 1)


def build_scan():
    """95c-psc.asm: bank 3 block @11 (@4400): sc_len, which finds the length L of a handler word in C (the
    characters before its terminator group) and leaves P = L and B = the word; its table (the offset is the
    number n of leading f nibbles and the first other nibble v: L from the position of the highest zero bit)
    and the stubs that set P. It never sees a word that is not from a handler."""
    out = ['; HP-95C (reconstructed): the length of a printer handler word. GENERATED by',
           '; tools/gen_95c_ptab.py; do not edit. ROM bank 3, block @11 (@4400-@4777); see the generator.', '',
           '\t.org @4400', '',
           'sc_len:\tc -> a[w]\t\t; A = the word',
           '\tb exchange c[w]\t; B = the word',
           '\t0 -> c[w]\t\t; C[2] counts the leading f nibbles',
           'sc_1:\ta + 1 -> a[s]\t\t; carry if the top nibble is f',
           '\tif n/c go to sc_2',
           '\tshift left a[w]\t\t; drop it',
           '\tp <- 2', '\tc + 1 -> c[p]', '\tnop', '\tgo to sc_1',
           'sc_2:\ta - 1 -> a[s]\t\t; the nibble v back',
           '\trotate left a', '\trotate left a\t\t; A[1] = v',
           '\tp <- 2', '\ta exchange c[p]\t; A[2] = n',
           '\tdelayed rom @11', '\ta -> rom address\t; the table: offset 16 n + v', '']
    lens = set()
    table = {}
    for n in range(2, 14):
        hi = 13 - n
        for v in range(15):
            z = 4 * hi + highest_zero(v)
            L = z // 6 + 1
            lens.add(L)
            table[16 * n + v] = L
    out.append('\t.fillnop @4440\t\t; the table: rows n = 2 .. 13, v = 0 .. e (offset 16 n + v)')
    for off in range(32, 224):
        if off in table:
            out.append(f'\tgo to sl_{table[off]}')
        else:
            out.append('\tnop')
    out.append('\t.fillnop @4740')
    for L in sorted(lens):
        out += [f'sl_{L}:\tp <- {L}', '\treturn']
    out += ['\t.fillnop @5000', '']
    return '\n'.join(out)


def WRITE(path, text):
    if '--check' in sys.argv:
        if not path.exists() or path.read_text(encoding='utf-8') != text:
            STALE.append(str(path.relative_to(ROOT)))
    else:
        path.write_text(text, encoding='utf-8')


if __name__ == '__main__':
    text, summary = build()
    WRITE(OUT, text)
    WRITE(OUT2, build_scan())
    if STALE:
        sys.exit('stale (run tools/gen_95c_ptab.py): ' + ', '.join(STALE))
    print('95C print table:', ', '.join(f'@{b:02o}: groups {gs}, {n} handler words' for b, (gs, n) in summary.items()))
