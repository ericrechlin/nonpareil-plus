#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Integrity plus intended output rejection; primary runtime tests are separate."""
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[1]
cards = root/'pacs/cards-hp67-97-clinical'
meta = json.loads((cards/'programs.json').read_text())
source = json.loads((cards/'provenance.json').read_text())
hash_file = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
manual = root/'pacs/manuals-hp67-97/67-clinical.pdf'
if manual.is_file():
    assert hash_file(manual) == source['manual_sha256']
for name, expected in source['source_hashes'].items():
    assert hash_file(cards/name) == expected, name
entries = ET.parse(cards/'manifest.xml').findall('card')
files = [e.findtext('file') for e in entries]
assert len(files) == len(set(files)) == meta['verified_side_count']
assert sorted(files) == sorted(f for p in meta['programs'] for f in p['card_files'])
numbers = sorted({p['number'] for p in meta['programs']})
assert meta['verified_program_count'] == len(numbers)
assert meta['remaining_programs'] == [n for n in range(1, 20) if n not in numbers]
# The first checkpoint (CL01/CL02/CL04, mnemonic-keycode listings) keeps its own checks;
# later programs come from printed listings (tools/test_manual_collections.py).
legacy = [p for p in meta['programs'] if p.get('legacy')]
assert [p['number'] for p in legacy] == [1, 2, 4] and sum(len(p['card_files']) for p in legacy) == 6
for p in legacy:
    mnemonic = (cards/(p['id']+'.mnemonics')).read_text().splitlines()
    listing = [line for line in (cards/(p['id']+'.listing')).read_text().splitlines()
               if line and not line.startswith(('#','@'))]
    assert len(mnemonic) == len(listing) == p['instruction_count']
    assert [int(line.split(':')[0]) for line in listing] == list(range(1,len(listing)+1))
print(f"Clinical integrity:{len(numbers)}/19 programs,{len(files)} primary-manual ROM-written sides; PASS")

binary, hp97 = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix='np-clinical-negative-') as directory:
    temporary = Path(directory)
    for suffix in ('setup','protein'):
        shutil.copyfile(cards/('CL02.'+suffix),temporary/('CL02.'+suffix))
    lines = (cards/'CL02.outputs').read_text().splitlines()
    assert lines[1].startswith('observe C ')
    for case in ('wrong-fraction','missing-paper-row'):
        # Restrict each negative control to the first observed percentage loop.
        changed = lines[:2]
        if case == 'wrong-fraction':
            changed[1] = changed[1].replace('3.70','3.71')
        else:
            fields = changed[1].split()
            fields[3] = ','.join(fields[3].split(',')[:-1])
            changed[1] = ' '.join(fields)
        plan = temporary/'negative.outputs'; plan.write_text('\n'.join(changed)+'\n')
        for model in (('67','97') if case == 'wrong-fraction' else ('97',)):
            kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
            result = subprocess.run([binary,kml,str(cards/'CL-02.xml'),str(cards/'CL-02-2.xml'),
                str(plan),str(temporary/(case+'-'+model))],capture_output=True,text=True,timeout=60)
            output = result.stdout + result.stderr
            assert result.returncode == 1, output
            assert not re.search(r'Sanitizer|runtime error:|DEADLYSIGNAL|Segmentation fault',output,re.I),output
            if case == 'missing-paper-row':
                assert 'PAPER 4 [12.04***]' in output and 'checked < count' in output,output
            elif model == '97':
                assert 'PAPER expected [3.71***], observed [3.70***]: FAIL' in output,output
            else:
                assert 'HP67 ordered pause displays 1/5' in output and 'seen == count' in output,output
            print(f'{model} rejects {case}: {result.stderr.strip()}')
print('Actual paper and timed-display negative controls: PASS')

# A correct paper stream must not mask an incorrect final-display oracle.
with tempfile.TemporaryDirectory(prefix='np-clinical-final-') as directory:
    temporary = Path(directory)
    shutil.copyfile(cards/'CL04.setup',temporary/'CL04.setup')
    plan = temporary/'wrong-final.outputs'
    plan.write_text('setup CL04.setup\nobserve C 1.78 1.78***\nfinal 1.79 1.79\n')
    for model in ('67','97'):
        kml = str(Path(hp97).parent.parent/model/(model+'.kml'))
        result = subprocess.run([binary,kml,str(cards/'CL-04.xml'),str(cards/'CL-04-2.xml'),
            str(plan),str(temporary/model)],capture_output=True,text=True,timeout=60)
        output = result.stdout + result.stderr
        assert result.returncode == 1, output
        assert not re.search(r'Sanitizer|runtime error:|DEADLYSIGNAL|Segmentation fault',output,re.I),output
        assert f'HP{model} final expected [1.79], observed [1.78]' in output,output
        assert '!strcmp(value, expected)' in output,output
        print(f'{model} rejects incorrect final display after correct output: PASS')
