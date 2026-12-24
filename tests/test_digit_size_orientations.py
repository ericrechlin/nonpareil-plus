#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A calculator's digits are as large in landscape as in portrait.

    test_digit_size_orientations.py [build/all-calculators]

Request: on the Classics the digits were unusually small in landscape. The display is the same
physical size in both orientations, so its digits must be the same size relative to it. For every
adaptive skin that names a landscape and an upright face this compares the height of the digits'
ink (the segments a to g) with the height of the display glass:

  - the two ratios agree to 10% (the Voyagers, HP-41 and HP-19C draw their landscape display
    to a different size, so only the proportion can be asked of them), and
  - where the two displays are the same size to a pixel (the Classics), so are the digits,
    to 2%.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build/all-calculators'
RATIO_TOLERANCE, SAME_TOLERANCE = 0.10, 0.02
failures = 0


def check(name, ok, detail=''):
    global failures
    print(('PASS ' if ok else 'FAIL ') + name + ('' if ok or not detail else f': {detail}'))
    failures += not ok


def measure(path):
    """(display w, h, ink height, ink width, canvas w, h) of a face file, or None without digits."""
    display = size = None
    ys, xs = [], []
    for line in path.read_text(encoding='utf-8').splitlines():
        words = line.split()
        if not words:
            continue
        if words[0] == 'size':
            size = tuple(map(float, words[1:3]))
        elif words[0] == 'display' and display is None:
            display = tuple(map(float, words[1:5]))
        elif words[0] == 'segment' and len(words) > 2 and words[1] in 'abcdefg':
            coordinates = list(map(float, words[2:]))
            xs += coordinates[0::2]
            ys += coordinates[1::2]
    if display is None or not ys:
        return None
    return display[2], display[3], max(ys) - min(ys), max(xs) - min(xs), *size


pairs = 0
for kml in sorted(BUILD.glob('*/*.kml')):
    names = re.findall(r'^\s*face\s+"([^"]+)"', kml.read_text(encoding='utf-8'), re.M)
    if len(names) != 2 or not all((kml.parent / n).is_file() for n in names):
        continue
    faces = [measure(kml.parent / n) for n in names]
    if None in faces:
        continue
    upright, landscape = sorted(faces, key=lambda m: m[4] / m[5])
    label = f'{kml.parent.name}/{kml.name}'
    pairs += 1
    r_up, r_land = upright[2] / upright[1], landscape[2] / landscape[1]
    check(f'{label}: digit height / display height {r_up:.3f} upright, {r_land:.3f} landscape',
          abs(r_land / r_up - 1) <= RATIO_TOLERANCE, f'{r_land / r_up:.3f} of the upright proportion')
    if abs(upright[0] - landscape[0]) <= 1 and abs(upright[1] - landscape[1]) <= 1:
        check(f'{label}: same display, same digits ({upright[2]:.1f} x {upright[3]:.1f} '
              f'and {landscape[2]:.1f} x {landscape[3]:.1f})',
              abs(landscape[2] / upright[2] - 1) <= SAME_TOLERANCE and
              abs(landscape[3] / upright[3] - 1) <= SAME_TOLERANCE)
check(f'{pairs} skins with a landscape and an upright face', pairs >= 30, f'only {pairs}')
sys.exit(1 if failures else 0)
