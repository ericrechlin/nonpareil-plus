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
cards = root/'pacs/cards-hp67-97-me1'
audit = json.loads((cards/'archive-conversion.json').read_text())
meta = json.loads((cards/'programs.json').read_text())
archive = root/'pacs/sources/teenix'/audit['archive']
expected = '69f3b9cc851402af6751d143f79424e2bf9a7910c99746ed95e1032400cbffd4'
assert hashlib.sha256(archive.read_bytes()).hexdigest() == audit['sha256'] == expected
entries = ET.parse(cards/'manifest.xml').findall('card')
files = [x.findtext('file') for x in entries]
assert len(files) == len(set(files)) == meta['verified_side_count'] == len(audit['sides']) + len(audit['manual_sides'])
assert sorted(files) == sorted(r['file'] for r in audit['sides'] + audit['manual_sides'])
assert sorted(files) == sorted(f for p in meta['programs'] for f in p['card_files'])
assert len(files) == 50
numbers = [p['number'] for p in meta['programs']]
assert len(numbers) == 23 and not meta['remaining_programs']
assert len(numbers) == len(set(numbers)) == meta['verified_program_count']
assert sorted(numbers + meta['remaining_programs']) == list(range(1,24))
with zipfile.ZipFile(archive) as z:
    assert sum(n.endswith('.hpp') for n in z.namelist()) == audit['archive_side_count'] == 50
    assert len({r['member'] for r in audit['sides']}) == meta['exact_archive_side_count'] == 48
    for r in audit['sides'] + audit['excluded_archive_members']:
        raw = z.read(r['member'])
        assert hashlib.sha256(raw).hexdigest() == r['member_sha256'], 'source mismatch'
        title, words = decode(raw)
        assert title == r['source_title']
        base = cards if r in audit['sides'] else cards/'manual-slider-source'
        payload = (base/r['file']).read_bytes()
        assert hashlib.sha256(payload).hexdigest() == r['xml_sha256'], 'card mismatch'
        assert payload == xml_bytes(words), 'source instructions changed'
assert sorted(r['member'] for r in audit['sides'] + audit['excluded_archive_members']) == sorted(n for n in zipfile.ZipFile(archive).namelist() if n.endswith('.hpp'))
assert len(audit['manual_sides']) == meta['manual_ROM_side_count'] == 2
for r in audit['manual_sides']:
    assert hashlib.sha256((cards/r['file']).read_bytes()).hexdigest() == r['xml_sha256']
provenance = json.loads((cards/'manual-slider-source/provenance.json').read_text())
assert hashlib.sha256((cards/'ME1-12-manual.mnemonics').read_bytes()).hexdigest() == provenance['manual_mnemonics_sha256']
assert hashlib.sha256((cards/'ME1-12-manual.listing').read_bytes()).hexdigest() == provenance['manual_listing_sha256']
assert sum(not line.startswith('#') for line in (cards/'ME1-12-manual.mnemonics').read_text().splitlines()) == provenance['instruction_count'] == 192
assert (cards/'ME1-23A1.97.examples').read_text() == (cards/'ME1-23A1.examples').read_text().replace('expect Error\n', 'expect Error.\n')
print('Mechanical Engineering integrity:23 programs,48 exact archive +2 primary-manual ROM sides; PASS')

binary, hp97 = sys.argv[1:]
for model in ('67','97'):
    kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
    r = subprocess.run([binary, '--verify', kml, str(cards/'manifest.xml'),
        'ME1-05A,ME1-06A-2', str(cards/'ME1-05A.examples')],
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
with tempfile.TemporaryDirectory(prefix='np-me-multiside-') as directory:
    temporary = Path(directory)
    for f in cards.glob('*.xml'):
        if f.name != 'manifest.xml':
            shutil.copyfile(f, temporary/f.name)
    for ident, later in [('ME1-02A1', 'ME1-02A2-2.xml'),
                         ('ME1-10A1', 'ME1-10A2-2.xml'),
                         ('ME1-23A1', 'ME1-23A2-2.xml')]:
        for replacement in ('missing.xml', 'ME1-23A2.xml' if ident == 'ME1-23A1' else 'ME1-05A-2.xml'):
            text = (cards/(ident+'.examples')).read_text()
            assert 'card '+later in text
            scenario = temporary/'negative.examples'
            scenario.write_text(text.replace('card '+later, 'card '+replacement))
            for model in ('67','97'):
                kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
                scenario.write_text(text.replace('card '+later, 'card '+replacement).replace('expect Error\n', 'expect Error.\n') if model == '97' else text.replace('card '+later, 'card '+replacement))
                result = subprocess.run([binary, '--verify', kml,
                    str(cards/'manifest.xml'), ident+(','+ident+'-2' if (cards/(ident+'-2.xml')).exists() else ''), str(scenario)],
                    capture_output=True, text=True, timeout=60)
                clean_exit(result, 1)
                if replacement == 'missing.xml':
                    assert 'scenario card missing.xml: FAIL' in result.stderr, result.stderr
                else:
                    oracle = {'ME1-02A1': '56.25', 'ME1-10A1': '1.03', 'ME1-23A1': '39383.22'}[ident]
                    assert f'scenario card {replacement}: PASS' in result.stderr, result.stderr
                    assert re.search(rf'HP-{model} expected {re.escape(oracle)}, observed .+: FAIL', result.stderr), result.stderr
                print(f'{model} {ident} rejects {replacement}: {result.stderr.strip()}')
print('All three multi-program workflows reject missing/wrong later sides: PASS')

# The rejected archive remains exact source, but must fail the independent example.
with tempfile.TemporaryDirectory(prefix='np-me-slider-') as directory:
    temporary = Path(directory)
    shutil.copyfile(cards/'manifest.xml', temporary/'manifest.xml')
    for f in cards.glob('*.xml'):
        if f.name != 'manifest.xml':
            source = cards/'manual-slider-source'/f.name.replace('ME1-12-manual','ME1-12A') if f.name.startswith('ME1-12-manual') else f
            shutil.copyfile(source, temporary/f.name)
    for model in ('67','97'):
        kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
        result = subprocess.run([binary,'--verify',kml,str(temporary/'manifest.xml'),
            'ME1-12-manual,ME1-12-manual-2',str(cards/'ME1-12-manual.examples')],
            capture_output=True,text=True,timeout=60)
        clean_exit(result,1)
        assert f'HP-{model} expected 143.62, observed 0.08: FAIL' in result.stderr, result.stderr
        print(f'{model} rejects original slider archive: {result.stderr.strip()}')
