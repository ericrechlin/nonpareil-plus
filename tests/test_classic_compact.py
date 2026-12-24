#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compact views of the Classic faces.

    test_classic_compact.py

Checks their Compact views: the HP-65 and HP-67 in
landscape cover the rounded top corners of the case.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import face_compact as fc  # noqa: E402

failures = []


def check(ok, message):
    if not ok:
        failures.append(message)


def lines_of(model, landscape):
    face = ROOT / f'pacs/adaptive/faces/{model}-adaptive/{model}{"-landscape" if landscape else ""}.face'
    return face.read_text(encoding='utf-8').splitlines()


def faces():
    """{(model, landscape): the face's lines}."""
    return {(model, landscape): lines_of(model, landscape) for model in ('65', '67') for landscape in (False, True)}


def view(lines, model):
    return [int(v) for v in fc.compact(lines, model)[0].split()[1:]]


built = faces()
# The squared surface over the corners moves from above the face to the top of the view.
for model in ('65', '67'):
    lines = built[model, True]
    x, y, w, h = view(lines, model)
    moves = [line.split() for line in lines if line.startswith('compact-move deck-top ')]
    check(len(moves) == 1, f'{model}: nothing covers the top corners')
    if moves:
        at = lines.index('compact-group deck-top')
        rx, ry, rw, rh = map(float, lines[at + 1].split()[1:5])
        ry += float(moves[0][3])
        check(rx <= x and rx + rw >= x + w - 20 and ry <= y and ry + rh >= y + 26 and ry + rh <= 66,
              f'{model}: the cover {rx} {ry} {rw} {rh} misses the top corners of {x} {y} {w} {h}')

# The whole card window is in the view, both ways up: the apps size the card from it.
for (model, landscape), lines in built.items():
    x, y, w, h = view(lines, model)
    wx, wy, ww, wh = map(float, next(line for line in lines if line.endswith(' fill window')).split()[1:5])
    check(x <= wx and x + w >= wx + ww and y <= wy and y + h >= wy + wh,
          f'{model} {"landscape" if landscape else "portrait"}: the card window reaches out of the view')

# HP-55 landscape: equal margins, inside the dark curves of the case's edges, and
# the switch labels still in the view.
lines = lines_of('55', True)
x, y, w, h = view(lines, '55')
check(x >= 88 and x + w <= 1349, f'55: the view {x}..{x + w} shows the case\'s edges')
boxes = [[float(v) for v in line.split()[3:7]] for line in lines if line.startswith('switchlabel ')]
check(boxes and all(bx >= x and bx + bw <= x + w for bx, by, bw, bh in boxes), '55: a switch label outside the view')

for failure in failures:
    print('FAIL', failure)
if failures:
    sys.exit(1)
print('PASS: the Classic Compact views')
