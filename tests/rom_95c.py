# SPDX-License-Identifier: GPL-2.0-or-later
"""The reconstructed HP-95C ROM (ncd/95c) assembles cleanly.

uasm reports a jump into the wrong ROM block only as a warning (and still
counts "0 warnings"), and lets two .org sections write the same address
without a word. Either would make a ROM that runs wrong code, so this test
fails on any uasm diagnostic and on any address written twice.

The 97's execute dispatch reaches its tables by position (a -> rom
address), so each "; addr NNNN: dispatch table" in 95c.asm must still
assemble at NNNN: code added or removed before one moves it silently.

usage: rom_95c.py UASM
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

uasm = str(Path(sys.argv[1]).resolve())
source = Path(__file__).resolve().parent.parent / 'ncd/95c/95c.asm'
with tempfile.TemporaryDirectory(prefix='np-rom-95c-') as directory:
    obj = Path(directory) / '95c.obj'
    listing = Path(directory) / '95c.lst'
    run = subprocess.run([uasm, '-o', str(obj), '-l', str(listing), source.name], cwd=source.parent,
                         capture_output=True, text=True)
    log = run.stdout + run.stderr
    problems = [l for l in log.splitlines() if re.search(r'warning in|error in|undefined', l, re.I)]
    if run.returncode or problems or not obj.exists():
        sys.exit('95C ROM: uasm diagnostics:\n' + '\n'.join(problems or [log]))
    seen = {}
    for line in obj.read_text().splitlines():
        m = re.match(r'^\[(\d+)\]([0-7]+):([0-7]+)$', line.strip())
        if m:
            key = (m.group(1), m.group(2))
            if key in seen:
                sys.exit(f'95C ROM: bank {key[0]} address {key[1]} written twice')
            seen[key] = m.group(3)
    if not seen:
        sys.exit('95C ROM: no words')
    tables, want = 0, None
    for line in listing.read_text(errors='replace').splitlines():
        m = re.search(r'; addr ([0-7]{4}): dispatch table', line)
        if m:
            want = m.group(1)
            continue
        m = re.match(r'^\s*\d+\s+([0-7]{4}):\s+[0-7]{6}', line)
        if m and want:
            if m.group(1) != want:
                sys.exit(f'95C ROM: the dispatch table for @{want} is at @{m.group(1)}')
            tables, want = tables + 1, None
    if tables < 5:
        sys.exit(f'95C ROM: only {tables} dispatch tables found in the listing')
    print(f'95C ROM: {len(seen)} words, no diagnostics, no address written twice, '
          f'{tables} dispatch tables in place')
