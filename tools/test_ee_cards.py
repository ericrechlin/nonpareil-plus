#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pinned EE archive, exact member/card bytes and truthful partial inventory."""
import hashlib
import json
from pathlib import Path
import xml.etree.ElementTree as ET
import zipfile
import shutil
import subprocess
import sys
import tempfile
from import_teenix_card import decode, xml_bytes

root = Path(__file__).resolve().parents[1]
cards = root / 'pacs/cards-hp67-97-ee1'
source = root / 'pacs/sources/teenix'
audit = json.loads((cards/'archive-conversion.json').read_text())
meta = json.loads((cards/'programs.json').read_text())
archive = source/audit['archive']
expected = 'c28845575ac1e33f6b53dc5da0f2c7d4fa7b0cb1d842affe4790bc28766cc21f'
assert hashlib.sha256(archive.read_bytes()).hexdigest() == audit['sha256'] == expected
inventory = json.loads((source/'inventory.json').read_text())
assert next(x['sha256'] for x in inventory if x['archive_name'] == 'HP-67 EE Pac I.zip') == expected
entries = ET.parse(cards/'manifest.xml').findall('card')
files = [x.findtext('file') for x in entries]
assert len(files) == len(set(files)) == meta['verified_side_count'] == 37
assert len(audit['sides']) == meta['exact_archive_side_count'] == 35
assert len(audit['manual_sides']) == meta['manual_ROM_side_count'] == 2
assert sorted(files) == sorted(r['file'] for r in audit['sides'] + audit['manual_sides'])
assert sorted(files) == sorted(f for p in meta['programs'] for f in p['card_files'])
numbers = [p['number'] for p in meta['programs']]
assert len(numbers) == len(set(numbers)) == meta['verified_program_count']
assert sorted(numbers + meta['remaining_programs']) == list(range(1,19))
with zipfile.ZipFile(archive) as z:
    assert sum(n.endswith('.hpp') for n in z.namelist()) == 37
    assert len({r['member'] for r in audit['sides']}) == 35
    assert sorted(r['member'] for r in audit['sides'] + audit['excluded_archive_members']) == sorted(n for n in z.namelist() if n.endswith('.hpp'))
    for r in audit['sides']:
        data = z.read(r['member'])
        assert hashlib.sha256(data).hexdigest() == r['member_sha256'], 'source member mismatch'
        title, words = decode(data)
        assert title == r['source_title']
        payload = (cards/r['file']).read_bytes()
        assert hashlib.sha256(payload).hexdigest() == r['xml_sha256'], 'card file mismatch'
        assert payload == xml_bytes(words), 'source words changed'
    for r in audit['excluded_archive_members']:
        data = z.read(r['member'])
        assert hashlib.sha256(data).hexdigest() == r['member_sha256']
        _, words = decode(data)
        payload = (cards/'manual-output-source'/r['file']).read_bytes()
        assert hashlib.sha256(payload).hexdigest() == r['xml_sha256']
        assert payload == xml_bytes(words), 'excluded original was altered'
manual = cards/'manual-output-source'
provenance = json.loads((manual/'provenance.json').read_text())
assert hashlib.sha256((manual/'manual-mnemonics.txt').read_bytes()).hexdigest() == provenance['manual_mnemonics_sha256']
assert hashlib.sha256((cards/'EE1-01-output-manual.listing').read_bytes()).hexdigest() == provenance['manual_listing_sha256']
assert len((manual/'manual-mnemonics.txt').read_text().splitlines()) == provenance['instruction_count'] == 160
# These are integrity checks, not numerical/execution proof. CTest runs the
# separate primary-manual scenarios against the ROM on both models.
for r in audit['manual_sides']:
    assert hashlib.sha256((cards/r['file']).read_bytes()).hexdigest() == r['xml_sha256']
assert len(numbers) == 18
print('EE integrity: 18 programs, 35 exact archive sides + 2 primary-manual ROM-written sides; PASS')

# Reject the archived Output pair against the actual independent numerical
# example, and reject missing/mixed sides in the four-side filter workflow.
binary, hp97 = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix='np-ee-rejections-') as directory:
    temporary = Path(directory)
    for f in cards.glob('*.xml'):
        if f.name != 'manifest.xml': shutil.copyfile(f,temporary/f.name)
    for f in (cards/'manual-output-source').glob('EE1-01B2*.xml'):
        shutil.copyfile(f,temporary/f.name)
    cases = [
        ('EE1-01A1', (cards/'EE1-01A1.examples').read_text().replace('EE1-01-output-manual','EE1-01B2')),
        ('EE1-09A1', (cards/'EE1-09A1.examples').read_text().replace('card EE1-09A2-2.xml','card missing.xml')),
        ('EE1-09A1', (cards/'EE1-09A1.examples').read_text().replace('card EE1-09A2-2.xml','card EE1-17A-2.xml')),
    ]
    for model in ('67','97'):
        kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
        for ident, scenario_text in cases:
            scenario = temporary/'rejected.examples'; scenario.write_text(scenario_text)
            r = subprocess.run([binary,'--verify',kml,str(cards/'manifest.xml'),
                                ident+','+ident+'-2',str(scenario)],capture_output=True,text=True)
            assert r.returncode != 0, 'rejected archive/multiside case falsely passed'
            if ident == 'EE1-01A1':
                assert 'expected -0.02941, observed 34.00000: FAIL' in r.stderr, r.stderr
                print(r.stderr.strip())
print('Rejected EE01 archive Output and missing/wrong EE09 side on both models: PASS')
