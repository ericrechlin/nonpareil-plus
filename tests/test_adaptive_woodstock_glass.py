#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Default Woodstock faces show a plain display glass, with no lighter strip above the digits.

    test_adaptive_woodstock_glass.py

The Default faces of the Woodstock series drew a lighter
box across the top of the display glass (rect 37 of the 0.95 HP-25C face). It
matches nothing on the calculators, so it was removed. Every rectangle and path
the display frame draws on the HP-21, 22, 25, 25C, 27 and 29C (early and late
displays, portrait and landscape), and on the 19C and the HP-10 built on its
body, is a layer of the bezel or the glass, so each one covers the display's
middle line. A strip above the digits does not.
"""

from pathlib import Path
import re
import sys

NUMBER = r'-?\d+(?:\.\d+)?'


def glass_layers(lines):
    """(text, top, bottom) of every rect and path between "tag display-frame" and the next tag."""
    layers, inside = [], False
    for line in lines:
        if line.startswith('tag '):
            inside = line == 'tag display-frame'
            continue
        if not inside:
            continue
        if line.startswith('rect '):
            _, y, _, h = map(float, line.split()[1:5])
            layers.append((line, y, y + h))
        elif line.startswith('path '):
            # x y pairs of the path's commands (M, L, Q, C)
            ys = [float(y) for _, y in re.findall(rf'({NUMBER}) ({NUMBER})', line.split(' M ', 1)[1])]
            layers.append((line, min(ys), max(ys)))
    return layers


def check(face, lines):
    failures = []
    display = next((line for line in lines if line.startswith('display ')), None)
    if display is None:
        return [f'{face}: no display']
    _, y, _, h = map(float, display.split()[1:5])
    middle = y + h / 2
    layers = glass_layers(lines)
    if not layers:
        failures.append(f'{face}: no display-frame layers')
    for text, top, bottom in layers:
        if not top <= middle <= bottom:
            failures.append(f'{face}: display-frame layer {top:g}-{bottom:g} misses the display '
                            f'middle {middle:g} (a strip, not glass): {text[:80]}')
    return failures


def main():
    root = Path(__file__).resolve().parents[1] / 'pacs/adaptive/faces'
    failures, faces = [], 0
    for model in ('21', '22', '25', '25c', '27', '29c', '19c', '10'):
        for face in sorted((root / f'{model}-adaptive').glob('*.face')):
            faces += 1
            failures += check(f'{face.parent.name}/{face.name}',
                              face.read_text(encoding='utf-8').splitlines())
    # 6 Woodstocks x early/late x portrait/landscape, the 19C's two, the HP-10's two.
    if faces != 28:
        failures.append(f'{faces} faces checked, expected 28')
    for failure in failures:
        print('FAIL', failure)
    if not failures:
        print(f'PASS {faces} faces: every display-frame layer covers the display middle')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
