#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Woodstocks share the HP-21's case and keyboard.

    test_woodstock_family.py

Checks that in portrait they have the same case outline and, in both orientations, the same key rectangles; and that the models of the
other families have their family's key rectangles.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import face_compact as fc  # noqa: E402

MODELS = ('21', '22', '25', '25c', '27', '29c')
failures = []


def check(ok, message):
    if not ok:
        failures.append(message)


def lines_of(model, landscape):
    face = ROOT / f'pacs/adaptive/faces/{model}-adaptive/{model}{"-landscape" if landscape else ""}.face'
    return face.read_text(encoding='utf-8').splitlines()


def faces():
    """{(model, landscape): the face's lines}."""
    return {(model, landscape): lines_of(model, landscape) for model in MODELS for landscape in (False, True)}


def keys(lines):
    return [line for line in lines if line.startswith('key ')]


def rectangles(lines):
    """Each key's code and rectangle (its repaint area is the model's own)."""
    return [line.split()[1:6] for line in keys(lines)]


def outline(lines):
    """The case's outline: the path points before the first switch, without ink and texture."""
    body = lines[:next(i for i, line in enumerate(lines) if line.startswith('switch '))]
    return [line[line.index(' M '):] for line in body if line.startswith('path ')]


built = faces()
for model in MODELS:
    for landscape in (False, True):
        check(rectangles(built[model, landscape]) == rectangles(built['21', landscape]),
              f'{model}: the keys differ from the 21\'s ({"landscape" if landscape else "portrait"})')
    check(outline(built[model, False]) == outline(built['21', False]), f'{model}: not the 21\'s case outline')

# Landscape: one dark plate in the badge, and Compact keeps half a key gap beside
# and under the keys, inside the panel (34 from the face's sides).
for model in MODELS:
    lines = built[model, True]
    badge = [line for line in lines if re.match(r'rect \S+ \S+ 1(10|08\.\d+|01\.\d+) ', line)]
    check(len(badge) == 1, f'{model}: {len(badge)} plates in the badge')
    x, y, w, h = map(int, fc.compact(lines, model)[0].split()[1:])
    width = float(next(line.split()[1] for line in lines if line.startswith('size ')))
    boxes = [[float(v) for v in line.split()[2:6]] for line in keys(lines)]
    half = 0.5 * fc.gap(lines)
    check(min(b[0] for b in boxes) - x >= half - 1, f'{model}: narrow left margin')
    check(x + w - max(b[0] + b[2] for b in boxes) >= half - 1, f'{model}: narrow right margin')
    check(y + h - max(b[1] + b[3] for b in boxes) >= half - 1, f'{model}: narrow foot margin')
    check(x >= 44 and x + w <= width - 44, f'{model}: the view reaches the case')

# Portrait Compact stays inside the panel: no case corner, no panel edge, no nameplate.
for model in MODELS:
    x, y, w, h = map(int, fc.compact(built[model, False], model)[0].split()[1:])
    check(x >= 50 and x + w <= 650 - 50 and y >= 30 and y + h <= 1193,
          f'{model}: portrait Compact {x} {y} {w} {h} shows the case')

# The other families: the same keys in the same places, whatever the model prints on them.
FAMILIES = (('45', '55', '70', '80'), ('65', '67'), ('31e', '32e', '33c', '33e', '34c', '37e', '38c', '38e'),
            ('41c', '41cv', '41cx'), ('11c', '15c', '16c'))
for first, *others in FAMILIES:
    for landscape in (False, True):
        if not (ROOT / f'pacs/adaptive/faces/{first}-adaptive/{first}{"-landscape" if landscape else ""}.face').is_file():
            continue                  # a Voyager's default face is the landscape one
        want = sorted(rectangles(lines_of(first, landscape)))
        for model in others:
            check(sorted(rectangles(lines_of(model, landscape))) == want,
                  f'{model}: the keys differ from the {first}\'s ({"landscape" if landscape else "portrait"})')

for failure in failures:
    print('FAIL', failure)
if failures:
    sys.exit(1)
print(f'PASS: {len(MODELS)} Woodstock faces share the case and keyboard')
