#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check HP65 EE1 inventory/integrity, then execute selected manual examples.

Arguments: build directory containing libnonpareil_core.a, HP65 KML.
Optional --manual checks the local read-only PDF against its pinned SHA256.
No legacy payload, ROM, or shared catalog is changed.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import xml.etree.ElementTree as ET

from import_hp65_hpp import ROOT, SOURCES, convert
from sanitized_core import core_flags

# A program folder of its own for each run: CTest runs several of these at once.
SCRATCH = tempfile.TemporaryDirectory(prefix='np-hp65-')


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def steps(raw):
    lines = raw.decode().splitlines()
    assert lines[0] == 'PROG 100'
    assert len(lines) >= 101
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
    args = parser.parse_args()
    build, kml = args.build.resolve(), args.kml.resolve()
    folder = ROOT / 'pacs/verification-hp65-ee1'
    inventory = json.loads((folder/'inventory.json').read_text())
    assert inventory['program_count'] == 35
    assert inventory['official_side_count'] == 40
    assert [p['number'] for p in inventory['programs']] == list(range(1, 36))
    legacy = {path: digest for p in inventory['programs'] for path, digest in p['legacy_cards'].items()}
    assert len(legacy) == 29
    for path, digest in legacy.items():
        assert sha(ROOT/path) == digest, path
    if args.manual:
        assert sha(args.manual) == inventory['manual_sha256']
    assert [p['number'] for p in inventory['programs'] if p['quarantined_teenix']] == [9, 14, 16]

    evidence = json.loads((folder/'evidence.json').read_text())['programs']
    assert len(evidence) == 34
    assert {p['number'] for p in evidence} == set(range(1, 36)) - {20}
    accepted = set()
    assertions = 0
    for item in evidence:
        assert inventory['programs'][item['number']-1]['status'] == item['status']
        for path, digest in item['sha256'].items():
            assert sha(ROOT/path) == digest, path
        for path in item['card_files']:
            assert path in item['sha256']
            accepted.add(path)
        script = (ROOT/item['scenario']).read_text()
        assert item['scenario'] in item['sha256']
        assert {s[5:] for s in script.splitlines() if s.startswith('card ')} == set(item['card_files'])
        count = sum(s.startswith('expect ') for s in script.splitlines())
        assert count > 0 and count == item['display_assertion_count']
        assertions += count
        for path, member in item['hpp_sources'].items():
            assert steps((ROOT/path).read_bytes()) == steps(convert((SOURCES/member).read_bytes())), path
        for path, correction in item.get('source_corrections', {}).items():
            converted = convert((SOURCES/correction['member']).read_bytes()).decode().splitlines()
            for index, code in correction['steps'].items():
                converted[int(index)] = f'{int(index):03}: {code}'
            assert (ROOT/path).read_text() == '\n'.join(converted)+'\n', path

    additions = ROOT/'pacs/cards-hp65-ee1'
    manifest = ET.parse(additions/'manifest.xml').getroot()
    assert manifest.tag == 'library' and manifest.get('version') == '1'
    summary = json.loads((additions/'teenix-programs.json').read_text())
    assert summary['new_numbered_program_count'] == summary['new_official_side_count'] == 9
    assert summary['alternative_card_count'] == 1 and summary['manifest_side_count'] == 10
    cards = [c for c in manifest.findall('card') if c.findtext('id').startswith('EE1-')]
    assert len(cards) == 10
    assert {c.findtext('id') for c in cards} == {f'EE1-{n:02}A' for n in range(27, 36)} | {'EE1-18A-corrected'}
    for card in cards:
        assert [e.get('key') for e in card.findall('label')] == list('ABCDE')
        assert str((additions/card.findtext('file')).relative_to(ROOT)) in accepted
    assert {p.name for p in additions.glob('*.prog')} == {c.findtext('file') for c in manifest.findall('card')}

    binary = Path(SCRATCH.name)/'np-hp65-ee1-examples'
    subprocess.run(['cc', *core_flags(build), '-Wall', '-Wextra', '-Werror', '-DNP_NATIVE', '-DHAS_DEBUGGER',
                    '-I'+str(ROOT/'src'), '-I'+str(ROOT/'native'), '-I'+str(build),
                    '-I/usr/include/libxml2', str(ROOT/'tests/hp65_pac_examples.c'),
                    str(build/'libnonpareil_core.a'), '-lxml2', '-lm', '-o', str(binary)], check=True)
    for item in evidence:
        subprocess.run([str(binary), str(kml), str(ROOT/item['scenario'])], cwd=ROOT, check=True)

    # Reuse, do not duplicate or mutate, the accepted two-card Reed Relay oracle.
    reed = ROOT/'pacs/cards-hp65-ee1'
    record = json.loads((reed/'evidence.json').read_text())['programs'][0]
    assert record['number'] == 20
    for path, digest in record['sha256'].items():
        assert sha(reed/path) == digest
    for path, member in record['hpp_sources'].items():
        assert steps((reed/path).read_bytes()) == steps(convert((SOURCES/member).read_bytes()))
    subprocess.run([str(binary), str(kml), str(reed/record['scenario'])], cwd=ROOT, check=True)
    assertions += sum(s.startswith('expect ') for s in (reed/record['scenario']).read_text().splitlines())

    # Failures must be numerical, not missing files, malformed cards, or crashes.
    controls = [
        (9, 'pacs/cards-hp65-ee1/EE1-09A.prog', 'EEPac1/EE1-09A.hpp', 'expected 2.4006-09; ROM 0.000000'),
        (14, 'pacs/cards-hp65-ee1/EE1-14A2.prog', 'EEPac1/EE1-14A2.hpp', 'expected 2.086-09; ROM 5.214-06'),
        (16, 'pacs/cards-hp65-ee1/EE1-16A.prog', 'EEPac1/EE1-16A.hpp', 'expected 0.15; ROM 0.00'),
        (18, 'pacs/cards-hp65-ee1/EE1-18A-corrected.prog', 'EEPac1/EE1-18A.hpp', 'expected 1.0805; ROM 1.0802'),
    ]
    for number, accepted_path, source, marker in controls:
        with tempfile.TemporaryDirectory() as temporary:
            card = Path(temporary)/'original.prog'
            card.write_bytes(convert((SOURCES/source).read_bytes()))
            script = Path(temporary)/'original.examples'
            scenario = folder/f'EE1-{number:02}A.examples'
            script.write_text(scenario.read_text().replace(accepted_path, str(card)))
            result = subprocess.run([str(binary), str(kml), str(script)], cwd=ROOT, capture_output=True, text=True)
            assert result.returncode == 1 and marker in result.stderr, result.stderr
    print(f'PASS: 35/35 EE1 programs with selected numerical evidence; {assertions} exact ROM display assertions')
    print('PASS: 29 legacy hashes unchanged; 9 missing sides + 1 corrected alternative; 4 original-source numerical failures')
    print('Coverage is selected examples, not exhaustive branches, input domains, or all published examples.')


if __name__ == '__main__':
    main()
