#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check pinned Math source and the independently keyed MA02 manual oracle."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import shutil
import xml.etree.ElementTree as ET
import zipfile
from import_teenix_card import decode, xml_bytes

root = Path(__file__).resolve().parents[1]
cards = root / 'pacs/cards-hp67-97-math'
source = root / 'pacs/sources/teenix'
audit = json.loads((cards / 'archive-conversion.json').read_text())
archive = source / audit['archive']
inventory = json.loads((source / 'inventory.json').read_text())
digest = hashlib.sha256(archive.read_bytes()).hexdigest()
assert digest == audit['sha256'] == next(x['sha256'] for x in inventory if x['archive_name'] == 'HP-67 Math Pac I.zip')
meta = json.loads((cards/'programs.json').read_text())
manifest_files = [c.findtext('file') for c in ET.parse(cards/'manifest.xml').findall('card')]
assert len(audit['sides']) == len(manifest_files) == meta['verified_side_count'] == 39
assert meta['verified_program_count'] == len(meta['programs']) == 19
assert sorted(p['number'] for p in meta['programs']) == list(range(1,20))
assert sorted(manifest_files) == sorted(r['file'] for r in audit['sides'])
assert sorted(manifest_files) == sorted(f for p in meta['programs'] for f in p['card_files'])
with zipfile.ZipFile(archive) as z:
    assert sorted(r['member'] for r in audit['sides']) == sorted(n for n in z.namelist() if n.endswith('.hpp'))
    for record in audit['sides']:
        data = z.read(record['member'])
        assert hashlib.sha256(data).hexdigest() == record['member_sha256']
        _, words = decode(data)
        payload = (cards / record['file']).read_bytes()
        assert hashlib.sha256(payload).hexdigest() == record['xml_sha256']
        assert payload == xml_bytes(words)  # Integrity, not an execution oracle.
    original = z.read('HP-67 Math Pac I/67-Math L02b.hpp')
    lines = bytes(x ^ 85 for x in original).decode('ascii').splitlines()
    def envelope(changed):
        for _ in range(10):
            text = '\r\n'.join(changed) + '\r\n'
            size = str(len(text) - 9)
            if changed[1] == size:
                return bytes(x ^ 85 for x in text.encode('ascii'))
            changed[1] = size
        raise AssertionError('length did not converge')
    # Reject nonzero prefix word0, either unequal checksum copy, and a
    # checksum duplicate mismatch, even with a valid envelope length.
    for index in (5, 12, 19, 270):
        changed = lines.copy()
        changed[index] = str((int(changed[index]) + 1) % 16)
        try:
            decode(envelope(changed))
        except ValueError:
            pass
        else:
            raise AssertionError('unsupported prefix/checksum accepted')

oracle = source / 'math-ma02-oracle'
comparison = json.loads((oracle / 'comparison.json').read_text())
for record in comparison['word_comparisons']:
    legacy = record['file']
    current = next(c.findtext('file') for c in ET.parse(cards / 'manifest.xml').findall('card')
                   if c.findtext('id') == Path(legacy).stem)
    a = cards / current; b = oracle / legacy
    assert hashlib.sha256(a.read_bytes()).hexdigest() == record['source_sha256']
    assert hashlib.sha256(b.read_bytes()).hexdigest() == record['manual_sha256']
    words = [[int(x.text, 16) for x in ET.parse(p).getroot()] for p in (a,b)]
    diffs = [dict(word=i,source=f'{x:07x}',manual=f'{y:07x}')
             for i,(x,y) in enumerate(zip(*words)) if x != y]
    assert diffs == record['different_words']
    assert all(x['word'] in (0,33) for x in diffs), 'program payload mismatch'
# The primary-manual ROM-written card is independent of HPP unpacking.
# Compare all ROM SST slots, not a decode/re-encode roundtrip or OCR text.
binary, hp97 = sys.argv[1:]
dumps = []
for manifest in (cards/'manifest.xml', oracle/'manifest.xml'):
    result = subprocess.run([binary,'--dump',hp97,str(manifest),'MA02A,MA02A-2'],
                            capture_output=True,text=True,check=True)
    dumps.append([re.findall(r'-?\d+', line) for line in result.stdout.splitlines()])
assert len(dumps[0]) == len(dumps[1]) == 224
assert dumps[0] == dumps[1], 'primary-manual instruction mismatch'
print('Math source pins, prefix rejection and independent MA02 ROM oracle: PASS')

# A matrix pipeline must fail if the Solutions second side is absent or comes
# from another program. Use primary numerical assertions, not byte roundtrips.
with tempfile.TemporaryDirectory(prefix='np-matrix-negative-') as directory:
    temporary = Path(directory)
    for name in ('MA-07A.xml','MA-07A-2.xml','MA-07A-3.xml','MA-07A-4.xml','MA-06A-2.xml'):
        shutil.copyfile(cards/name,temporary/name)
    original = (cards/'MA07A.examples').read_text()
    for model in ('67','97'):
        kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
        for replacement in ('missing.xml','MA-06A-2.xml'):
            scenario = temporary/'wrong.examples'
            scenario.write_text(original.replace('card MA-07A-4.xml','card '+replacement))
            result = subprocess.run([binary,'--verify',kml,str(cards/'manifest.xml'),
                                     'MA07A,MA07A-2',str(scenario)],capture_output=True,text=True)
            assert result.returncode != 0, 'broken matrix side falsely passed'
print('Matrix missing/wrong Solutions side rejected on both models: PASS')
