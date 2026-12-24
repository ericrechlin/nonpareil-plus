#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Count how often opcodes are executed (and appear at all) in every Woodstock/Topcat/Spice
ROM the repository builds (build/**/*.ncd with arch="Woodstock"): the evidence that an
opcode is free for the reconstructed HP-95C's overlays (hp95c-spec D28, D36).

    python3 tools/scan_woodstock_opcodes.py 0200 0600 1510 1560

A linear sweep of each bank skips the second word of two-word instructions (the tests
and conditional arithmetic), so operands and data are not counted as executed. Octal args.
"""
import collections
import glob
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
models = {}
for f in sorted(glob.glob(str(ROOT / 'build/**/*.ncd'), recursive=True)):
    t = open(f, errors='replace').read()
    if 'arch="Woodstock"' not in t:
        continue
    key = re.search(r'model="([^"]+)"', t).group(1)
    if key in models:
        continue
    words = {}
    for m in re.finditer(r'<memory addr_space="inst"([^>]*)>(.*?)</memory>', t, re.S):
        bank = int(re.search(r'banks="(\d+)"', m.group(1)).group(1)) if 'banks=' in m.group(1) else 0
        for a, d in re.findall(r'<loc addr="([0-7]+)" data="([0-7]+)"', m.group(2)):
            words[(bank, int(a, 8))] = int(d, 8)
    models[key] = words


def two_word(op):
    if op & 3 == 2:
        return ((op >> 5) & 0x1f) in range(22, 28) or ((op >> 5) & 0x1f) in range(0o26, 0o34)
    if op & 3 == 0:
        m = op & 0o74
        return bool(m & 4) and 0o24 <= m <= 0o54
    return False


executed = collections.defaultdict(collections.Counter)
raw = collections.defaultdict(collections.Counter)
for key, w in models.items():
    for b in sorted({b for b, _ in w}):
        addrs = sorted(a for bb, a in w if bb == b)
        i = 0
        while i < len(addrs):
            op = w[(b, addrs[i])]
            executed[key][op] += 1
            i += 2 if two_word(op) else 1
        for a in addrs:
            raw[key][w[(b, a)]] += 1
print(len(models), 'models:', ' '.join(sorted(models)))
for arg in sys.argv[1:]:
    op = int(arg, 8)
    ex = {k: executed[k][op] for k in models if executed[k][op]}
    rw = {k: raw[k][op] for k in models if raw[k][op]}
    print(f'{op:05o}: executed {sum(ex.values())} {ex}; raw words {sum(rw.values())} {rw}')
