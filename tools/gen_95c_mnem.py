#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The reconstructed HP-95C's printed step mnemonics.

Source of truth: ncd/95c/95c-steps.tsv (the `print` column). This tool splits
every mnemonic into a base and an operand, so the ROM can store each base once
and compose the operand families (STO n, GSB n, FIX n, JUMP k/n ...), and
reports what the table costs in ROM words. It is the first step of the shared
step decoder (spec D24); the ROM does not use its output yet.

    python3 tools/gen_95c_mnem.py            # print the report
    python3 tools/gen_95c_mnem.py --check    # the split reproduces every mnemonic

Cost model (Woodstock/Topcat): ROM cannot be read as data, so a character is
at least one `load constant` word; a base also needs its table slot (1 word)
and a return/jump (1 word).
"""
import collections
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
STEPS = ROOT / 'ncd/95c/95c-steps.tsv'

# operand families: printed prefix -> (operand kind)
FAMILIES = ('S ', 'R ', 'S+', 'S-', 'S×', 'S÷', 'S.', 'R.', 'GTO', 'GSB', 'LBL', 'FIX', 'SCI', 'ENG')


def rows():
    out = []
    for l in STEPS.read_text(encoding='utf-8').splitlines():
        if not l or l.startswith(('#', 'code')):
            continue
        f = l.split('\t')
        out.append((int(f[0], 16), f[1]))
    assert len(out) == 256
    return out


def split(p):
    """(base, operand) of a printed mnemonic; operand '' for a plain step."""
    m = re.match(r'^(JP\+\d/)(\d)$', p)
    if m:
        return m.group(1), m.group(2)
    m = re.match(r'^(S[+\-×÷.]|R\.|S |R |GTO|GSB|LBL|FIX|SCI|ENG)([0-9A-DI])$', p)
    if m:
        return m.group(1), m.group(2)
    return p, ''


def tables():
    base = collections.OrderedDict()
    for code, p in rows():
        b, o = split(p)
        base.setdefault(b, []).append((code, o))
        assert b + o == p, (p, b, o)
    return base


def report():
    base = tables()
    chars = sum(len(b) for b in base)
    alphabet = sorted(set(''.join(base) + '0123456789ABCDI'))
    print(f'{len(base)} bases, {chars} characters, {len(alphabet)} distinct characters')
    print('alphabet:', ''.join(alphabet))
    cost = chars + 2 * len(base)
    print(f'estimated words: {cost} ({chars} characters + 2 per base), before sharing tails')
    fam = {b: v for b, v in base.items() if len(v) > 1}
    print('operand families:', ', '.join(f'{b.strip()}({len(v)})' for b, v in fam.items()))


if __name__ == '__main__':
    if '--check' in sys.argv:
        tables()
        print('ok')
    else:
        report()
