#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Manual HP-97 printed-listing transcriptions -> physical-key listings, closed loop.

A transcription (`*.transcription`) has one line per manual step, written in
the HP-97 printer's own mnemonics exactly as printed in the manual listing:

    # comment / citation lines
    @fix 2                 (optional, passed through to np-stamp-card)
    001 *LBLA
    002 STO1  # optional comment

An instruction that cannot be read reliably is written as `?` (optionally
`?RCL1/RCL7`); compilation refuses such a transcription, so an ambiguous
program can never be keyed by accident.

compile: transcription -> np-stamp-card listing using hp97-mnemonics.tsv, a
         table the ROM itself printed (tools/pac_mnemonic_table.py).
check:   compile, key into the stock HP-97 ROM, PRINT: PRGM, decode the paper
         glyphs and require every printed step to equal the transcription.

usage: pac_transcription.py compile <transcription> <out.listing>
       pac_transcription.py check <np-pac-listing-print> <97.kml> <transcription> [printed-out]
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TABLE = ROOT / 'pacs/manual-transcription/hp97-mnemonics.tsv'
GLYPHS = ROOT / 'pacs/manual-transcription/hp97-printer-glyphs.txt'


def table():
    rows = {}
    for line in TABLE.read_text().splitlines():
        if line.startswith('#'):
            continue
        mnemonic, keys = line.split('\t')
        rows[mnemonic] = keys
    return rows


def parse(path):
    steps, fix = [], None
    for number, line in enumerate(Path(path).read_text().splitlines(), 1):
        body = line.split('#', 1)[0].strip()
        if not body:
            continue
        if body.startswith('@fix '):
            assert not steps and fix is None, f'{path}:{number}: @fix must precede steps'
            fix = int(body.split()[1])
            continue
        m = re.fullmatch(r'(\d{3})\s+(\S+)', body)
        assert m, f'{path}:{number}: malformed line {line!r}'
        assert int(m.group(1)) == len(steps) + 1, f'{path}:{number}: step out of sequence'
        steps.append(m.group(2))
    assert steps and len(steps) <= 224, path
    return steps, fix


def compile_listing(path):
    steps, fix = parse(path)
    unresolved = [(i, s) for i, s in enumerate(steps, 1) if s.startswith('?')]
    if unresolved:
        raise SystemExit(f'{path}: unresolved steps {unresolved}; refusing to compile')
    keys = table()
    unknown = [(i, s) for i, s in enumerate(steps, 1) if s not in keys]
    if unknown:
        raise SystemExit(f'{path}: mnemonics not printed by the ROM table: {unknown}')
    text = f'# Compiled from {Path(path).name} via hp97-mnemonics.tsv (ROM-printed table).\n'
    if fix is not None:
        text += f'@fix {fix}\n'
    text += ''.join(f'{i:03}: {keys[s]}  # {s}\n' for i, s in enumerate(steps, 1))
    return steps, text


def check(tool, kml, path, printed_out=None):
    steps, text = compile_listing(path)
    with tempfile.TemporaryDirectory(prefix='np-transcription-') as d:
        listing = Path(d) / 'program.listing'
        listing.write_text(text)
        printed = Path(printed_out) if printed_out else Path(d) / 'printed.txt'
        result = subprocess.run([tool, kml, str(listing), str(printed), str(GLYPHS)],
                                capture_output=True, text=True, timeout=300)
        if result.returncode:
            raise SystemExit(result.stderr)
        lines = printed.read_text().splitlines()
    bad = []
    for i, step in enumerate(steps, 1):
        m = re.match(r'^(\d{3})\s+(\S+)\s', lines[i - 1] if i <= len(lines) else '')
        if not m or int(m.group(1)) != i or m.group(2) != step:
            bad.append((i, step, lines[i - 1] if i <= len(lines) else None))
    for b in bad:
        print('MISMATCH step %03d transcribed %s printed %r' % b)
    status = 'PASS' if not bad else 'FAIL'
    print(f'{Path(path).name}: {len(steps)} steps; ROM PRINT: PRGM equals transcription: {status}')
    return not bad


def main():
    if len(sys.argv) == 4 and sys.argv[1] == 'compile':
        Path(sys.argv[3]).write_text(compile_listing(sys.argv[2])[1])
    elif len(sys.argv) in (5, 6) and sys.argv[1] == 'check':
        sys.exit(0 if check(*sys.argv[2:]) else 1)
    else:
        raise SystemExit(__doc__)


if __name__ == '__main__':
    main()
