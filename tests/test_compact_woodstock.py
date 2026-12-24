#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Woodstock Adaptive faces' landscape Compact view leaves out the case's curved edge.

    test_compact_woodstock.py [build/all-calculators]

For the HP-21, 22, 25, 25C, 27 and 29C the Compact rectangle stays inside the keyboard panel, whose
sides are 34 px in from the face's and whose lower corners are rounded: at least 44 px from either
side, and above the panel's foot, 71 px above the face's.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build/all-calculators'


def main():
    for model in ('21', '22', '25', '25c', '27', '29c'):
        path = BUILD / f'{model}-adaptive' / f'{model}-landscape.face'
        if not path.exists():
            print(f'SKIP: {path} is not prepared')
            return 77
        lines = [line.split() for line in path.read_text(encoding='utf-8').splitlines()]
        keys = [t for t in lines if t[:1] == ['key']]
        width, height = map(float, next(t for t in lines if t[:1] == ['size'])[1:3])
        x, y, w, h = (float(v) for v in next(t for t in lines if t[:1] == ['compact'])[1:])
        if x < 44 or x + w > width - 44 or y + h > height - 71:
            print(f'FAIL compact-woodstock: {model} landscape: the view {x:g}..{x + w:g}, down to {y + h:g}, '
                  f'reaches the case of the {width:g}x{height:g} face')
            return 1
    print('PASS the Woodstock landscape Compact views stay inside the keyboard panel')
    return 0


sys.exit(main())
