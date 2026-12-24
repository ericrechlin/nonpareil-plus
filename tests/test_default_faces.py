#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The committed default faces are the prepared ones, the ones the packages take, byte for byte.

    test_default_faces.py PREPARED

PREPARED is a prepared tree (build/all-calculators). Checks:
1. pacs/adaptive/faces holds a <model>-adaptive/ folder for each of the 37 calculators of its manifest.xml, and
   every file in it is a KML of the manifest or a face or font that one of its KMLs names: none missing, none extra.
2. Every model opens on that face: its <model>-adaptive/ folder and each variant's <model>-<variant>/ folder in
   PREPARED hold the committed KML and every face and font it names, byte for byte, and no other face. The one
   change allowed is the label "Default" that staging gives a KML without one. models.json lists the variants in
   the manifest's order, and variants.txt gives Windows the same order (the HP-01's Gold, bronze keys; Silver,
   black keys; Silver, bronze keys).
3. No default face shows "Adaptive", the faces' internal name (their comments may use the word).
"""

from pathlib import Path
import json
import re
import sys
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

from verify_android_assets import skin_files  # noqa: E402

FACES = ROOT / 'pacs/adaptive/faces'
failures = []


def check(condition, message):
    if not condition:
        failures.append(message)


def committed_faces():
    """{model: (folder, [variant ids in menu order])}, from the committed manifest."""
    manifest = ET.parse(FACES / 'manifest.xml').getroot()
    return {face.get('model'): (FACES / f"{face.get('model')}-adaptive", [v.get('id') for v in face.findall('variant')])
            for face in manifest.findall('face')}


def main():
    prepared = Path(sys.argv[1])
    if not (prepared / 'models.json').is_file():
        print(f'SKIP: no prepared tree at {prepared}')
        return 77
    catalog = {m['id']: m for m in json.loads((prepared / 'models.json').read_text())['models']}
    faces = committed_faces()
    check(len(faces) == 37, f'{len(faces)} default faces, expected 37')   # 36 calculators and the HP-75C
    check({p.name for p in FACES.iterdir()} == {'manifest.xml', *(f'{m}-adaptive' for m in faces)},
          'pacs/adaptive/faces: not one folder for each model of the manifest')
    checked = 0
    for model, (source, variants) in sorted(faces.items()):
        used = set()
        entry = catalog.get(model)
        check(entry is not None, f'{model}: not in models.json')
        if entry is None:
            continue
        check(entry.get('default_skin') == 'adaptive', f'{model}: opens on {entry.get("default_skin")!r}')
        listed = [v['variant'] for v in entry.get('appearance_variants', [])]
        check(listed == variants, f'{model}: models.json lists {listed}, the manifest gives {variants}')
        for stem, folder in [(model, 'adaptive')] + [(f'{model}-{v}', v) for v in variants]:
            committed = (source / f'{stem}.kml').read_text(encoding='utf-8')
            staged = (prepared / f'{model}-{folder}' / f'{model}.kml').read_text(encoding='utf-8')
            if not re.search(r'^\s*label\s+"', committed, re.M):
                committed = re.sub(r'^(\s*title\s+"[^"\n]*")', r'\1\n\tlabel "Default"', committed, count=1, flags=re.M)
            check(staged == committed, f'{model}-{folder}: the KML is not the committed one')

            def read(name, base=source):
                path = base / name
                return path.read_text(encoding='utf-8') if path.is_file() else None
            names = {Path(name).name for name in skin_files(committed, read)}
            used |= {f'{stem}.kml', *names}
            held = {p.name for p in (prepared / f'{model}-{folder}').iterdir() if p.suffix in ('.face', '.ttf')}
            check(held <= names, f'{model}-{folder}: {sorted(held - names)} prepared, not named by the KML')
            for name in sorted(names):
                a, b = source / name, prepared / f'{model}-{folder}' / name
                check(a.is_file() and b.is_file() and a.read_bytes() == b.read_bytes(), f'{model}-{folder}/{name}: not the committed file')
                checked += 1
            for path in (prepared / f'{model}-{folder}').iterdir():
                if path.suffix in ('.kml', '.face', '.md', '.txt'):
                    shown = [line for line in path.read_bytes().splitlines() if not line.lstrip().startswith(b'#')]
                    check(not any(b'Adaptive' in line for line in shown), f'{path}: shows "Adaptive"')
        there = {p.name for p in source.iterdir()}
        check(there == used, f'{source.name}: missing {sorted(used - there)}, extra {sorted(there - used)}')
    order = dict(line.split(' ', 1) for line in (prepared / 'variants.txt').read_text().splitlines())
    check(order.get('01', '').split() == ['gold', 'silverblack', 'silver'], f'variants.txt: 01 {order.get("01")!r}')
    for model, (_, variants) in faces.items():
        if variants:
            check(order.get(model, '').split() == variants, f'variants.txt: {model} {order.get(model)!r}')

    for message in failures:
        print('FAIL', message)
    if failures:
        return 1
    print(f'PASS {len(faces)} default faces built in unchanged ({checked} faces and fonts), in their variant '
          f'order; none shows "Adaptive"')
    return 0


if __name__ == '__main__':
    sys.exit(main())
