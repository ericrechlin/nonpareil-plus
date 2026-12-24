#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pac descriptive text keeps its spaces and each pac has one name (130).

Scans every pacs/*/manifest.xml: the provenance and title of each card, and
the name of each pac, must not fuse a word to its number or numeral
("all34", "steps67", "MathI", "on67"). Greek variable names (phi1, theta2)
and the Stat1/Math2 designations are exempt. Key labels are not scanned:
they mirror the printed card labels, which the card itself settles.

A pac id declared by several collections (games67 in two manifests, the
grouping the Card Library shows as one pac) must carry one name in
all of them. A new collection that reuses a pac id with another name fails.
"""
import re
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SEP = r'(?<![\w/.\-])'
FUSED = re.compile(SEP + r'(?!(?:phi|theta)\d)(?!(?:Stat|Math)\d)([A-Za-z]*[a-z]{3,})(\d+)')
ON = re.compile(SEP + r'(on)(\d{2,})')
ROMAN = re.compile(SEP + r'([A-Za-z]*[a-z]{3,}|Math)(I|II|III)(?![\w\-/.])')
PATTERNS = (FUSED, ON, ROMAN)

failures = []
names = {}
for manifest in sorted((ROOT / 'pacs').glob('*/manifest.xml')):
    root = ET.parse(manifest).getroot()
    rel = manifest.relative_to(ROOT)
    for pac in root.findall('pac'):
        pid, name = pac.get('id'), pac.get('name', '')
        names.setdefault(pid, {}).setdefault(name, set()).add(str(rel))
        for pattern in PATTERNS:
            for m in pattern.finditer(name):
                failures.append(f'{rel}: pac {pid} name {name!r} fuses {m.group(0)!r}')
    for card in root.findall('card'):
        for tag in ('provenance', 'title'):
            text = card.findtext(tag) or ''
            for pattern in PATTERNS:
                for m in pattern.finditer(text):
                    failures.append(f'{rel}: {tag} {text[:60]!r}... fuses {m.group(0)!r}')

for pid, by_name in sorted(names.items()):
    if len(by_name) > 1:
        detail = '; '.join(f'{n!r} in {", ".join(sorted(f))}' for n, f in by_name.items())
        failures.append(f'pac {pid} has {len(by_name)} names: {detail}')

for f in failures:
    print('FAIL', f)
if failures:
    sys.exit(1)
print(f'PASS {len(names)} pac ids, one name each; no fused words in pac text')
