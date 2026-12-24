#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The paper behind the printing faces' window.

    test_paper_window.py NP_FACE_TEST

The box is the roll of unused paper behind a translucent window: painted, it is darker than the white paper the
printer feeds (0xf8f8f8 as the core paints it), so the fed paper shows. On the Topcats the paper's area reaches
from the calculator's top edge to the foot of the box, so printed paper is seen leaving the window.
"""
import re
import subprocess
import sys
import tempfile
from pathlib import Path

FACES = Path(__file__).resolve().parents[1] / 'pacs/adaptive/faces'
FED_PAPER = (0xf8, 0xf8, 0xf8)
failures = []


def check(face, size):
    """The painted colour at the middle of the paper's area, near its foot."""
    area = next(tuple(map(float, line.split()[1:5])) for line in face.read_text(encoding='utf-8').splitlines()
                if line.startswith('paper '))
    x, y, w, h = area
    with tempfile.TemporaryDirectory() as scratch:
        out = Path(scratch) / 'face.bgra'
        subprocess.run([sys.argv[1], 'paint', str(face), str(out), *map(str, size)], check=True, capture_output=True)
        pixels = out.read_bytes()
    # The HP-19C and HP-10 draw the unused paper below the area, between their own marks.
    marked = re.search(r'^# BEGIN printer-paper\nrect (\S+) (\S+) (\S+) (\S+) ', face.read_text(encoding='utf-8'), re.M)
    if marked:
        left, upper, wide, high = map(float, marked.groups())
        at = 4 * (int(upper + 0.2 * high) * size[0] + int(left + 0.6 * wide))
    else:
        at = 4 * (int(y + h - 0.15 * h) * size[0] + int(x + w / 2))
    colour = pixels[at + 2], pixels[at + 1], pixels[at]
    if not 25 <= min(fed - c for fed, c in zip(FED_PAPER, colour)) <= 80:
        failures.append(f'{face.name}: the window is {colour}: not unused paper darker than the fed paper {FED_PAPER}')
    return area


models = ('91', '92', '95c', '97', '19c', '10')
for model in models:
    face = FACES / f'{model}-adaptive' / f'{model}.face'
    size = next(tuple(map(int, line.split()[1:3])) for line in face.read_text(encoding='utf-8').splitlines()
                if line.startswith('size '))
    _, top, _, height = check(face, size)
    if model.startswith('9') and (top > 0.01 * size[1] or height < 0.2 * size[1]):
        failures.append(f'{face.name}: the paper starts at {top:g} and is {height:g} high, not from the calculator\'s top')
for failure in failures:
    print('FAIL', failure)
if not failures:
    print(f'PASS paper window: {len(models)} faces show unused paper darker than the fed paper')
sys.exit(1 if failures else 0)
