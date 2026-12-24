#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Source integrity is separate from independent published execution oracles."""
import hashlib
import json
import re
from pathlib import Path
import shutil
import tempfile
import subprocess
import sys
import xml.etree.ElementTree as ET
import zipfile
from import_teenix_card import decode, xml_bytes

root = Path(__file__).resolve().parents[1]
cards = root/'pacs/cards-hp67-97-stat1'
audit = json.loads((cards/'archive-conversion.json').read_text())
meta = json.loads((cards/'programs.json').read_text())
archive = root/'pacs/sources/teenix'/audit['archive']
expected = '6f0ff18599552216d70d03d1ff215c22194fba5836973da77114e082da2277be'
assert hashlib.sha256(archive.read_bytes()).hexdigest() == audit['sha256'] == expected
entries = ET.parse(cards/'manifest.xml').findall('card')
files = [x.findtext('file') for x in entries]
assert len(files) == len(set(files)) == meta['verified_side_count'] == len(audit['sides'])
assert sorted(files) == sorted(r['file'] for r in audit['sides'])
assert sorted(files) == sorted(f for p in meta['programs'] for f in p['card_files'])
assert len(files) == 46
numbers = [p['number'] for p in meta['programs']]
assert len(numbers) == 21 and not meta['remaining_programs']
assert len(numbers) == len(set(numbers)) == meta['verified_program_count']
assert sorted(numbers + meta['remaining_programs']) == list(range(1,22))
with zipfile.ZipFile(archive) as z:
    assert sum(n.endswith('.hpp') for n in z.namelist()) == audit['archive_side_count'] == 46
    assert len({r['member'] for r in audit['sides']}) == len(files)
    for r in audit['sides']:
        raw = z.read(r['member'])
        assert hashlib.sha256(raw).hexdigest() == r['member_sha256'], 'source mismatch'
        title, words = decode(raw)
        assert title == r['source_title']
        payload = (cards/r['file']).read_bytes()
        assert hashlib.sha256(payload).hexdigest() == r['xml_sha256'], 'card mismatch'
        assert payload == xml_bytes(words), 'source instructions changed'
print(f'Statistics integrity: {len(numbers)} programs, {len(files)} exact sides; PASS')

def clean_exit(result, expected):
    output = result.stdout + result.stderr
    assert result.returncode == expected, output
    assert not re.search(r'Sanitizer|runtime error:|DEADLYSIGNAL|Segmentation fault', output, re.I), output

binary, hp97 = sys.argv[1:]
for model in ('67','97'):
    kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
    for ids, accepted in (('ST10A,ST11A-2', False), ('ST10A-2,ST10A', True)):
        result = subprocess.run([binary, '--verify', kml, str(cards/'manifest.xml'),
                                 ids, str(cards/'ST10A.examples')],
                                capture_output=True, text=True, timeout=60)
        clean_exit(result, 0 if accepted else 1)
        if not accepted:
            assert 'FAIL' in result.stderr, result.stderr
        print(f'{model} {ids}, expected accepted={accepted}: {result.stderr.strip()}')
print('Wrong second-side rejection and header-directed reverse-order loading: PASS')

# Later source cards must be present and correct in every multi-program workflow.
with tempfile.TemporaryDirectory(prefix='np-stat-multiside-') as directory:
    temporary = Path(directory)
    for f in cards.glob('*.xml'):
        if f.name != 'manifest.xml':
            shutil.copyfile(f, temporary/f.name)
    for ident, later in [('ST08A1', 'ST-08A2.xml'),
                         ('ST09A1', 'ST-09A2-2.xml'),
                         ('ST14A1', 'ST-14A2-2.xml')]:
        for replacement in ('missing.xml', 'ST-10A-2.xml'):
            text = (cards/(ident+'.examples')).read_text()
            assert 'card '+later in text
            scenario = temporary/'negative.examples'
            scenario.write_text(text.replace('card '+later, 'card '+replacement))
            for model in ('67','97'):
                kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
                result = subprocess.run([binary, '--verify', kml,
                    str(cards/'manifest.xml'), ident+','+ident+'-2', str(scenario)],
                    capture_output=True, text=True, timeout=60)
                clean_exit(result, 1)
                if replacement == 'missing.xml':
                    assert 'scenario card missing.xml: FAIL' in result.stderr, result.stderr
                else:
                    oracle = {'ST08A1': '27.00', 'ST09A1': '0.20', 'ST14A1': '-1.79'}[ident]
                    assert f'scenario card {replacement}: PASS' in result.stderr, result.stderr
                    assert re.search(rf'HP-{model} expected {re.escape(oracle)}, observed .+: FAIL', result.stderr), result.stderr
                print(f'{model} {ident} rejects {replacement}: {result.stderr.strip()}')
print('All three multi-program workflows reject missing/wrong later sides: PASS')
