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
cards = root/'pacs/cards-hp67-97-ce1'
audit = json.loads((cards/'archive-conversion.json').read_text())
meta = json.loads((cards/'programs.json').read_text())
archive = root/'pacs/sources/teenix'/audit['archive']
expected = '3590b6d422f307ff55827801ca36a849b9df69f9ba4bb90c2820cb98b7341ad5'
assert hashlib.sha256(archive.read_bytes()).hexdigest() == audit['sha256'] == expected
entries = ET.parse(cards/'manifest.xml').findall('card')
files = [x.findtext('file') for x in entries]
assert len(files) == len(set(files)) == meta['verified_side_count'] == len(audit['sides']) + len(audit['manual_sides'])
assert sorted(files) == sorted(r['file'] for r in audit['sides'] + audit['manual_sides'])
assert sorted(files) == sorted(f for p in meta['programs'] for f in p['card_files'])
assert len(files) == 35
numbers = [p['number'] for p in meta['programs']]
assert len(numbers) == 18 and not meta['remaining_programs']
assert len(numbers) == len(set(numbers)) == meta['verified_program_count']
assert sorted(numbers + meta['remaining_programs']) == list(range(1,19))
with zipfile.ZipFile(archive) as z:
    assert sum(n.endswith('.hpp') for n in z.namelist()) == audit['archive_side_count'] == 35
    assert len({r['member'] for r in audit['sides']}) == meta['exact_archive_side_count'] == 33
    for r in audit['sides'] + audit['excluded_archive_members']:
        raw = z.read(r['member'])
        assert hashlib.sha256(raw).hexdigest() == r['member_sha256'], 'source mismatch'
        title, words = decode(raw)
        assert title == r['source_title']
        base = cards if r in audit['sides'] else cards/'manual-concrete-source'
        payload = (base/r['file']).read_bytes()
        assert hashlib.sha256(payload).hexdigest() == r['xml_sha256'], 'card mismatch'
        assert payload == xml_bytes(words), 'source instructions changed'
assert sorted(r['member'] for r in audit['sides'] + audit['excluded_archive_members']) == sorted(n for n in zipfile.ZipFile(archive).namelist() if n.endswith('.hpp'))
assert len(audit['manual_sides']) == meta['manual_ROM_side_count'] == 2
for r in audit['manual_sides']:
    assert hashlib.sha256((cards/r['file']).read_bytes()).hexdigest() == r['xml_sha256']
provenance = json.loads((cards/'manual-concrete-source/provenance.json').read_text())
assert hashlib.sha256((cards/'CE1-17-manual.mnemonics').read_bytes()).hexdigest() == provenance['manual_mnemonics_sha256']
assert hashlib.sha256((cards/'CE1-17-manual.listing').read_bytes()).hexdigest() == provenance['manual_listing_sha256']
assert sum(not line.startswith('#') for line in (cards/'CE1-17-manual.mnemonics').read_text().splitlines()) == provenance['instruction_count'] == 223
print('Civil Engineering integrity:18 programs,33 exact archive +2 primary-manual ROM sides; PASS')

binary, hp97 = sys.argv[1:]
for model in ('67','97'):
    kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
    r = subprocess.run([binary, '--verify', kml, str(cards/'manifest.xml'),
        'CE1-07A,CE1-09A-2', str(cards/'CE1-07A.examples')],
        capture_output=True, text=True, timeout=60)
    assert r.returncode == 1, r.stderr
    assert not re.search(r'Sanitizer|runtime error:|DEADLYSIGNAL|Segmentation fault', r.stdout+r.stderr, re.I)
    assert re.search(rf'HP-{model} expected 5\.211-03, observed .+: FAIL', r.stderr), r.stderr
    print(f'{model} rejects wrong second side: {r.stderr.strip()}')
print('Wrong second-side numerical controls: PASS')

def clean_exit(result, expected):
    output = result.stdout + result.stderr
    assert result.returncode == expected, output
    assert not re.search(r'Sanitizer|runtime error:|DEADLYSIGNAL|Segmentation fault', output, re.I), output

# Later source cards must be present and correct in every multi-program workflow.
with tempfile.TemporaryDirectory(prefix='np-ce-multiside-') as directory:
    temporary = Path(directory)
    for f in cards.glob('*.xml'):
        if f.name != 'manifest.xml':
            shutil.copyfile(f, temporary/f.name)
    for ident, later in [('CE1-02A1', 'CE1-02B2-2.xml')]:
        for replacement in ('missing.xml', 'CE1-09A-2.xml'):
            text = (cards/(ident+'.examples')).read_text()
            assert 'card '+later in text
            scenario = temporary/'negative.examples'
            scenario.write_text(text.replace('card '+later, 'card '+replacement))
            for model in ('67','97'):
                kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
                result = subprocess.run([binary, '--verify', kml,
                    str(cards/'manifest.xml'), ident+(','+ident+'-2' if (cards/(ident+'-2.xml')).exists() else ''), str(scenario)],
                    capture_output=True, text=True, timeout=60)
                clean_exit(result, 1)
                if replacement == 'missing.xml':
                    assert 'scenario card missing.xml: FAIL' in result.stderr, result.stderr
                else:
                    oracle = {'CE1-02A1': '11.25'}[ident]
                    assert f'scenario card {replacement}: PASS' in result.stderr, result.stderr
                    assert re.search(rf'HP-{model} expected {re.escape(oracle)}, observed .+: FAIL', result.stderr), result.stderr
                print(f'{model} {ident} rejects {replacement}: {result.stderr.strip()}')
print('Full section-properties workflow reject missing/wrong later sides: PASS')

# The rejected archive remains exact source, but must fail the independent example.
with tempfile.TemporaryDirectory(prefix='np-ce-concrete-') as directory:
    temporary = Path(directory)
    shutil.copyfile(cards/'manifest.xml', temporary/'manifest.xml')
    for f in cards.glob('*.xml'):
        if f.name != 'manifest.xml':
            source = cards/'manual-concrete-source'/f.name.replace('CE1-17-manual','CE1-17B') if f.name.startswith('CE1-17-manual') else f
            shutil.copyfile(source, temporary/f.name)
    for model in ('67','97'):
        kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
        result = subprocess.run([binary,'--verify',kml,str(temporary/'manifest.xml'),
            'CE1-17-manual,CE1-17-manual-2',str(cards/'CE1-17-manual.examples')],
            capture_output=True,text=True,timeout=60)
        clean_exit(result,1)
        assert f'HP-{model} expected 1.93500, observed 1.00000: FAIL' in result.stderr, result.stderr
        print(f'{model} rejects original concrete archive: {result.stderr.strip()}')
