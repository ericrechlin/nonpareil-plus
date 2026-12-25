#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run committed HP65 manual scenarios using the new standalone ROM runner.

Configure/build nonpareil_core first. Arguments: build directory, HP65 KML.
Run from any directory; the scenario paths are relative to the repository root.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import math
from import_hp65_hpp import ROOT, SOURCES, convert
from sanitized_core import core_flags

# A program folder of its own for each run: CTest runs several of these at once.
SCRATCH = tempfile.TemporaryDirectory(prefix='np-hp65-')

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('build', type=Path)
p.add_argument('kml', type=Path)
a = p.parse_args()
build, kml = a.build.resolve(), a.kml.resolve()
binary = Path(SCRATCH.name) / 'np-hp65-pac-examples'
subprocess.run(['cc', *core_flags(build), '-Wall', '-Wextra', '-Werror', '-DNP_NATIVE', '-DHAS_DEBUGGER',
                '-I'+str(ROOT/'src'), '-I'+str(ROOT/'native'), '-I'+str(build),
                '-I/usr/include/libxml2', str(ROOT/'tests/hp65_pac_examples.c'),
                str(build/'libnonpareil_core.a'), '-lxml2', '-lm', '-o', str(binary)], check=True)
programs = 0
for directory in ['cards-hp65-aviation','cards-hp65-math1','cards-hp65-ee1']:
    folder = ROOT/'pacs'/directory
    evidence = json.loads((folder/'evidence.json').read_text())
    for item in evidence['programs']:
        for artifact, sha in item['sha256'].items():
            assert hashlib.sha256((folder/artifact).read_bytes()).hexdigest() == sha, artifact
        for card, source in item.get('hpp_sources', {}).items():
            assert (folder/card).read_bytes() == convert((SOURCES/source).read_bytes()), card
        if 'source_corrections' in item:
            correction = item['source_corrections']
            lines = convert((SOURCES/correction['member']).read_bytes()).decode().splitlines()
            for step, code in correction['steps'].items():
                lines[int(step)] = f'{int(step):03}: {code}'
            assert (folder/item['card_files'][0]).read_text() == '\n'.join(lines)+'\n'
        subprocess.run([str(binary), str(kml), str(folder/item['scenario'])], cwd=ROOT, check=True)
        programs += 1
print(f'PASS: {programs} HP65 programs with selected numerical scenarios (not exhaustive branch coverage)')

# Independent manual equations for sunset (printed Aviation pp.75-76).
# Published p77 examples exercise sunrise only. GMT is reduced modulo 24h.
for month, expected in [(12, '0.51'), (6, '3.30')]:
    t = .988 * (25 - 1 + 30.3 * (month - 1))
    declination = -23.5 * math.cos(math.radians(t + 10))
    equation = .123 * math.cos(math.radians(t + 87)) - math.sin(math.radians(2*t + 20))/6
    hour_angle = math.degrees(math.acos(-math.tan(math.radians(declination)) * math.tan(math.radians(37 + 37/60))))
    hours = ((122 + 23/60 + hour_angle)/15 - equation + 12) % 24
    minutes = round(hours * 60)
    assert f'{minutes//60}.{minutes%60:02}' == expected

# Original defective/alternate sources must fail their manual scenarios, not
# merely fail loading. All remain archived and excluded from manifests.
for group, scenario, accepted, member, marker in [
    ('aviation', 'AV1-25A.examples', 'AV1-25A.prog', 'AVPac1/AV1-25A.hpp', 'expected 96.93; ROM 85.50'),
    ('math1', 'Math1-08A.examples', 'Math1-08A.prog', 'MathPac1/Math1-08A.hpp', 'expected -1.00; ROM 10.81'),
    ('math1', 'Math1-13A.examples', 'Math1-13A.prog', 'MathPac1/Math1-13A.hpp', 'expected 7.07; ROM 53.13'),
    ('math1', 'Math1-14A.examples', 'Math1-14A.prog', 'MathPac1/Math1-14A.hpp', 'expected -10.61; ROM 2.00'),
    ('math1', 'Math1-33A.examples', 'Math1-33A.prog', 'MathPac1/Math1-33A.hpp', 'expected -0.08; ROM -46.34'),
    ('math1', 'Math1-03A.examples', 'Math1-03A.prog', 'MathPac1/Math1-3A.hpp', 'expected 17.00; ROM ')]:
    folder = ROOT/'pacs'/('cards-hp65-'+group)
    with tempfile.TemporaryDirectory() as directory:
        card = Path(directory)/'rejected.prog'
        card.write_bytes(convert((SOURCES/member).read_bytes()))
        script = Path(directory)/'rejected.examples'
        script.write_text((folder/scenario).read_text().replace(str((folder/accepted).relative_to(ROOT)), str(card)))
        result = subprocess.run([str(binary), str(kml), str(script)], cwd=ROOT, capture_output=True, text=True)
        assert result.returncode == 1 and marker in result.stderr, result.stderr
print('PASS: independent sunset equations and six original-source numerical negative controls')
