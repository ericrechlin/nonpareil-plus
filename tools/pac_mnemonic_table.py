#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Derive the HP-97 printed-mnemonic -> physical-key table from the stock ROM.

Candidate key sequences are keyed in PRGM mode through np-pac-listing-print,
which makes the ROM print its own program (PRINT: PRGM). Every table row is
what the ROM printed for a keyed step; nothing is inferred from documentation.

usage: pac_mnemonic_table.py <np-pac-listing-print> <97.kml> <glyphs.txt> <out.tsv>
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor

DIGITS = [str(d) for d in range(10)]
LETTERS = ['11', '12', '13', '14', '15']
SHIFT = '16'
NON_RECORDING = {'25', '26'}                    # BST, SST
NON_RECORDING_F = {'1', '3'}                     # f 1 = DEL, f 3 = CL PRGM (digit tokens)
PREFIX = {'21', '22', '23', '35', '36', '-63', '16 21', '16 22', '16 23'}
PHYSICAL = (['11', '12', '13', '14', '15', '21', '22', '23', '24', '25', '26'] +
            [str(x) for x in range(31, 37)] + [str(x) for x in range(41, 47)] +
            [str(x) for x in range(51, 57)] + ['-11', '-12', '-13', '-14', '-21', '-22',
            '-23', '-24', '-31', '-35', '-41', '-45', '-51', '-55', '-62', '-63'] + DIGITS)


def candidates():
    out = []
    for k in PHYSICAL:
        if k not in NON_RECORDING and k not in PREFIX:
            out.append(k)
        if k not in NON_RECORDING_F and f'16 {k}' not in PREFIX:
            out.append(f'16 {k}')
    registers = DIGITS + LETTERS + ['45', '46']
    for p in ('35', '36'):
        out += [f'{p} {r}' for r in registers]
    for op in ('-55', '-45', '-35', '-24'):
        out += [f'35 {op} {r}' for r in DIGITS + LETTERS + ['45']]
    for p in ('21', '22', '23'):
        out += [f'{p} {r}' for r in DIGITS + LETTERS]
        out += [f'{p} 16 {r}' for r in LETTERS]
    out += ['22 45', '23 45', '36 56']             # GTO (i), GSB (i), RCL Σ+
    out += [f'16 {k} {r}' for k in ('25', '26') for r in ('45', '46')]
    out += [f'-63 {d}' for d in DIGITS + ['45']]
    for p in ('16 21', '16 22', '16 23'):
        out += [f'{p} {d}' for d in ('0', '1', '2', '3')]
    return out


def run(tool, kml, glyphs, sequence):
    """Key one candidate alone; return its printed line or None if no step recorded."""
    with tempfile.TemporaryDirectory(prefix='np-mnemonic-table-') as d:
        listing = Path(d) / 'candidate.listing'
        listing.write_text(f'001: {sequence}\n')
        printed = Path(d) / 'printed.txt'
        result = subprocess.run([tool, kml, str(listing), str(printed), glyphs],
                                capture_output=True, text=True, timeout=120)
        if result.returncode:
            raise SystemExit(result.stderr)
        lines = printed.read_text().splitlines()
        # A recorded step prints 001 then the default 002 R/S fill.
        if len(lines) != 2 or not re.match(r'^002\s+R/S\s+51$', lines[1]):
            return None, lines
        return lines[0], lines


LINE = re.compile(r'^(\d{3})\s+(\S+)\s+((?:-?\d\d\s*){1,3})$')


def main():
    tool, kml, glyphs, out = sys.argv[1:]
    sequences = candidates()
    with ThreadPoolExecutor(8) as pool:
        results = list(pool.map(lambda s: run(tool, kml, glyphs, s), sequences))
    table, skipped = {}, []
    for sequence, (text, lines) in zip(sequences, results):
        if text is None and sequence == '51' and lines == ['001    R/S        51']:
            text = lines[0]       # R/S is keyed; PRINT: PRGM ends at the first R/S fill.
        if text is None:
            skipped.append((sequence, lines)); continue
        m = LINE.match(text)
        assert m and m.group(1) == '001', (text, sequence)
        mnemonic, codes = m.group(2), re.findall(r'-?\d\d', m.group(3))
        keys = ' '.join(str(int(c)) if c.startswith('0') else c for c in codes)
        if mnemonic in table:
            assert table[mnemonic] == keys, (mnemonic, table[mnemonic], keys)
        table[mnemonic] = keys
    Path(out).write_text('# printed-mnemonic\tROM keycodes (each from PRINT: PRGM of one keyed candidate)\n' +
                         ''.join(f'{m}\t{k}\n' for m, k in sorted(table.items())))
    for sequence, lines in skipped:
        print(f'not a single recorded step: {sequence!r} -> {lines[:2]}')
    print(f'{len(table)} mnemonics from {len(sequences)} keyed candidates')


if __name__ == '__main__':
    main()
