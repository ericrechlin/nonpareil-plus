#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pin HP65 Standard archive/revisions and run selected primary manual examples.

Arguments: build directory containing libnonpareil_core.a, HP65 KML.
Optional --manual and --revised-manual verify the locally supplied pinned PDFs.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

from import_hp65_hpp import ROOT, SOURCES, convert
from sanitized_core import core_flags

# A program folder of its own for each run: CTest runs several of these at once.
SCRATCH = tempfile.TemporaryDirectory(prefix='np-hp65-')


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def steps(raw):
    lines = raw.decode().splitlines()
    assert lines[0] == 'PROG 100' and len(lines) >= 101
    result = []
    for i, line in enumerate(lines[1:101], 1):
        index, code = line.split(':', 1)
        assert int(index) == i
        result.append(code.strip())
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('kml', type=Path)
    parser.add_argument('--manual', type=Path)
    parser.add_argument('--revised-manual', type=Path)
    args = parser.parse_args()
    build, kml = args.build.resolve(), args.kml.resolve()
    folder = ROOT/'pacs/verification-hp65-standard'
    inventory = json.loads((folder/'inventory.json').read_text())
    cards = {c['id']: c for c in inventory['cards']}
    assert inventory['manual_numbered_program_count'] == 19
    assert inventory['revised_manual']['numbered_program_count'] == 19
    assert inventory['archived_side_count'] == len(cards) == 20
    assert {c['number'] for c in cards.values()} == set(range(1, 20))
    assert {c['id'] for c in cards.values() if c['number'] == 1} == {'STD01A', 'STD01B'}
    assert cards['STD01A']['title'] == 'Personal Investment'
    assert cards['STD01B']['title'] == 'Day of the Week'
    if args.manual:
        assert sha(args.manual) == inventory['manual_sha256']
    if args.revised_manual:
        assert sha(args.revised_manual) == inventory['revised_manual']['sha256']
        assert args.revised_manual.stat().st_size == inventory['revised_manual']['bytes']
    overlap = 0
    for c in cards.values():
        assert sha(ROOT/c['card_file']) == c['sha256'], c['id']
        if c['hpp_source']:
            assert steps((ROOT/c['card_file']).read_bytes()) == steps(convert((SOURCES/c['hpp_source']).read_bytes())), c['id']
            overlap += 1
    assert overlap == 19 and cards['STD01A']['hpp_source'] is None
    evidence = json.loads((folder/'evidence.json').read_text())['programs']
    assert len(evidence) == 20 and {p['id'] for p in evidence} == set(cards)
    assert {p['id'] for p in evidence if p['manual'] == 'rev674'} == {'STD01B', 'STD04B', 'STD07B', 'STD14A', 'STD15A'}
    assertions = 0
    for p in evidence:
        c = cards[p['id']]
        assert p['status'] == c['status'] == 'verified-selected-published-examples'
        assert p['manual'] == c['verification_manual']
        assert p['card_files'] == [c['card_file']]
        assert set(p['sha256']) == {p['scenario'], c['card_file']}
        for path, digest in p['sha256'].items():
            assert sha(ROOT/path) == digest, path
        script = (ROOT/p['scenario']).read_text()
        assert [s[5:] for s in script.splitlines() if s.startswith('card ')] == p['card_files']
        count = sum(s.startswith('expect ') for s in script.splitlines())
        assert count == p['display_assertion_count'] and count > 0
        assertions += count
    assert {p.name for p in folder.glob('*.examples')} == {Path(p['scenario']).name for p in evidence}
    binary = Path(SCRATCH.name)/'np-hp65-standard-examples'
    subprocess.run(['cc', *core_flags(build), '-Wall', '-Wextra', '-Werror', '-DNP_NATIVE', '-DHAS_DEBUGGER',
                    '-I'+str(ROOT/'src'), '-I'+str(ROOT/'native'), '-I'+str(build),
                    '-I/usr/include/libxml2', str(ROOT/'tests/hp65_pac_examples.c'),
                    str(build/'libnonpareil_core.a'), '-lxml2', '-lm', '-o', str(binary)], check=True)
    for p in evidence:
        subprocess.run([str(binary), str(kml), str(ROOT/p['scenario'])], cwd=ROOT, check=True)
    # Preserve the revision distinction: old 07A workflow is not valid for 07B.
    controls = [
        ('card pacs/cards-hp65-standard/STD-07B.prog\nkeys 72 82 82 82 82 11 63 83 72 73 13 63 83 52 63 13 63 82 82 14 15\nexpect 9987.34\n',
         'expected 9987.34; ROM 9987.64'),
        ((folder/'STD15A.examples').read_text().replace('expect -1.50', 'expect -1.00', 1),
         'expected -1.00; ROM -1.50'),
    ]
    for script, marker in controls:
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary)/'revision-control.examples'
            path.write_text(script)
            result = subprocess.run([str(binary), str(kml), str(path)], cwd=ROOT, capture_output=True, text=True)
            assert result.returncode == 1 and marker in result.stderr, result.stderr
    print(f'PASS: 20 distinct archived programs; 19 numbered positions across two editions; {assertions} exact ROM assertions')
    print('PASS: 20 immutable archive hashes; 19 Teenix step overlaps; 2 old-edition numerical failure controls')
    print('Selected published examples only; not exhaustive branch or input-domain coverage.')


if __name__ == '__main__':
    main()
