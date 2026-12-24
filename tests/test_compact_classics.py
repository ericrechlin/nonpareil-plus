#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Classics' landscape Compact view is symmetric about the outermost key columns.

    test_compact_classics.py [build/all-calculators]

Request: on every Classic in landscape Compact, crop symmetric against the outermost key columns
where possible. For the HP-35, 45, 55, 65, 67, 70 and 80 the Compact rectangle starts as far left
of the leftmost key as it ends right of the rightmost one.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build/all-calculators'


def main():
    for model in ('35', '45', '55', '65', '67', '70', '80'):
        path = BUILD / f'{model}-adaptive' / f'{model}-landscape.face'
        if not path.exists():
            print(f'SKIP: {path} is not prepared')
            return 77
        lines = path.read_text(encoding='utf-8').splitlines()
        keys = [line.split() for line in lines if line.startswith('key ')]
        left = min(float(t[2]) for t in keys)
        right = max(float(t[2]) + float(t[4]) for t in keys)
        crop = next(line.split() for line in lines if line.startswith('compact '))
        x, w = float(crop[1]), float(crop[3])
        before, after = left - x, x + w - right
        if abs(before - after) > 1.01:
            print(f'FAIL compact-classics: {model} landscape: {before:.1f} left of the keys, {after:.1f} right of them')
            return 1
    print('PASS the Classics\' landscape Compact views are symmetric about their key columns')
    return 0


sys.exit(main())
