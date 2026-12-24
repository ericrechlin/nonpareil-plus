#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Model names and Variant labels in the prepared catalog (143, 144, 150, 163).

    test_menu_names.py CATALOG          (default: build/all-calculators)

Every model's title is its descriptive name, never its bare id (the title bar
and Choose Calculator show it), and every staged face of a model has that same
title, except for Collector's Edition variants, whose names are explicit.
Other variant labels carry no model number: the HP-01's "Gold, black keys"
(the default), "Gold, bronze keys", "Silver, black keys" and "Silver, bronze
keys", the 41s' "Default" and "Blanknut" (the 41CX "DM Style" too), the HP-35's "Version 1" to
"Version 4", the versions listed newest after the default face.
The default face of each model has a label. The HP-95C's full
name is "95C Programmable Scientific Printing Calculator (reconstructed)"; the HP-10, which runs
Tony Nixon's replacement firmware, is "10 Printing Calculator (reconstructed)".
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
catalog = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build/all-calculators'
models = {m['id']: m for m in json.loads((catalog / 'models.json').read_text())['models']}
failures = []
CE_TITLES = {'15c': 'HP 15c CE', '16c': 'HP 16c CE'}

def kml_field(path, key):
    text = path.read_text(encoding='utf-8')
    found = re.search(r'^\s*' + key + r'\s+"([^"\n]*)"', text, re.M)
    return found.group(1) if found else None

for model_id, entry in models.items():
    title = entry.get('title')
    if not title or title == model_id:
        failures.append(f'{model_id}: title {title!r} is not a descriptive name')
    faces = [entry.get('adaptive')] + (entry.get('appearance_variants') or [])
    for face in faces:
        if not face:
            continue
        folder = catalog / (model_id + '-' + face['variant'] if face['variant'] != 'adaptive' else model_id + '-adaptive')
        kml = folder / (model_id + '.kml')
        if not kml.is_file():
            failures.append(f'{model_id}/{face["variant"]}: {kml} missing')
            continue
        ce_title = CE_TITLES.get(model_id) if face['variant'] == 'ce' else None
        expected_title = ce_title or title
        if kml_field(kml, 'title') != expected_title:
            failures.append(f'{kml}: title {kml_field(kml, "title")!r}, expected {expected_title!r}')
        label = kml_field(kml, 'label')
        if label != face['display_label']:
            failures.append(f'{kml}: label {label!r}, catalog {face["display_label"]!r}')
        if not ce_title and re.search(r'\b\d{1,3}[A-Z]{0,2}\b', label or '') and not label.startswith('Version'):
            failures.append(f'{kml}: label {face["display_label"]!r} names a model')

def labels(model_id):
    entry = models[model_id]
    return (entry['adaptive']['display_label'],
            [v['display_label'] for v in entry.get('appearance_variants') or []])

expect = {'01': ('Gold, black keys', ['Gold, bronze keys', 'Silver, black keys', 'Silver, bronze keys']),
          '35': ('Version 4', ['Version 3', 'Version 2', 'Version 1']),
          **{model: ('Default', ['DM Style', title]) for model, title in CE_TITLES.items()},
          '41cv': ('Default', ['Blanknut']), '41cx': ('Default', ['DM Style', 'Blanknut']), '41c': ('Default', ['Blanknut'])}
for model_id, (default, variants) in expect.items():
    if model_id not in models:
        failures.append(f'{model_id}: missing from the catalog')
        continue
    got = labels(model_id)
    if got != (default, variants):
        failures.append(f'{model_id}: variant labels {got}, expected {(default, variants)}')

if models.get('95c', {}).get('title') != '95C Programmable Scientific Printing Calculator (reconstructed)':
    failures.append(f'95c: title {models.get("95c", {}).get("title")!r}')
if models.get('10', {}).get('title') != '10 Printing Calculator (reconstructed)':
    failures.append(f'10: title {models.get("10", {}).get("title")!r}')
if models.get('01', {}).get('default_skin') != 'adaptive' or models.get('35', {}).get('default_skin') != 'adaptive':
    failures.append('the default face of 01 and 35 must be the adaptive face (Gold, black keys; Version 4)')

for failure in failures:
    print('FAIL', failure)
if failures:
    sys.exit(1)
print(f'PASS {len(models)} models: descriptive titles, short variant labels, HP-01/35/41 defaults')
