# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-65's and HP-67's faces show the other Classics' digits.

The 65 and 67
draw the 45's (and 80's) LED row, the same cell and segment outlines, in both
orientations, centred in their own display window.
"""
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
failures = []


def check(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + (f': {detail}' if detail and not ok else ''))
    if not ok:
        failures.append(name)


def face(model, suffix=''):
    return (ROOT / f'pacs/adaptive/faces/{model}-adaptive/{model}{suffix}.face').read_text(encoding='utf-8').splitlines()


def row(lines):
    lines = list(lines)
    display = next(tuple(map(float, l.split()[1:5])) for l in lines if l.startswith('display '))
    digits = next(tuple(map(float, l.split()[1:6])) for l in lines if l.startswith('digits '))
    return display, digits, [l for l in lines if l.startswith(('segment ', 'hole '))]


def check_topcat(lines):
    polygons = {}
    for line in lines:
        _, name, *coords = line.split()
        xy = list(map(float, coords))
        polygons[name] = list(zip(xy[::2], xy[1::2]))
    assert set(polygons) == set('abcdefgh')
    a, b, c, d, e, f, g, point = (polygons[name] for name in 'abcdefgh')
    assert all(len(poly) == 4 for poly in polygons.values())
    top, bottom = a[0][1], d[2][1]
    height = bottom - top
    for upper, lower in ((b, c), (f, e)):
        assert upper[0][1] == top and lower[2][1] == bottom
        assert upper[2][1] < lower[1][1]
        for stroke in (upper, lower):
            lean = (stroke[0][0] - stroke[3][0]) / (stroke[3][1] - stroke[0][1])
            assert 0.084 < lean < 0.089
    for bar, left, right in ((a, f, b), (g, f, b), (d, e, c)):
        y = bar[0][1]
        left_inside = left[1][0] - (y - left[1][1]) * lean
        right_inside = right[0][0] - (y - right[0][1]) * lean
        assert left_inside < bar[0][0] < bar[1][0] < right_inside
    dx, dy = point[2][0] - point[0][0], point[2][1] - point[0][1]
    assert point[0][0] == point[3][0] and point[0][1] == point[1][1]
    assert math.isclose(dx, dy, abs_tol=0.00001) and 0.113 < dx / height < 0.119
    assert 0.77 < (point[0][1] + dy / 2 - top) / height < 0.78
    mid_y = point[0][1] + dy / 2
    midpoint = (e[0][0] + c[1][0]) / 2 - (mid_y - e[0][1]) * lean
    assert math.isclose(point[0][0] + dx / 2, midpoint, abs_tol=0.00001)
    assert g[2][1] < point[0][1]
    return height


for tag, suffix in (('portrait', ''), ('landscape', '-landscape')):
    _, want_digits, want = row(face('45', suffix))
    for model in ('65', '67'):
        display, digits, got = row(face(model, suffix))
        check(f'{model}-{tag}-cell', digits[0] == want_digits[0] and digits[3:] == want_digits[3:], (digits, want_digits))
        check(f'{model}-{tag}-outlines', got == want)
        left = digits[1] - display[0]
        right = display[0] + display[2] - (digits[1] + digits[0] * digits[3])
        top = digits[2] - display[1]
        bottom = display[1] + display[3] - (digits[2] + digits[4])
        check(f'{model}-{tag}-centred', min(left, right, top, bottom) >= 0
              and abs(left - right) <= 1 and abs(top - bottom) <= 1, (left, right, top, bottom))

for model in ('91', '92', '95c', '97'):
    _, digits, segments = row(face(model))
    height = check_topcat(segments)
    check(f'{model}-ink-height', 0 < height <= digits[4], (height, digits))

sys.exit(1 if failures else 0)
