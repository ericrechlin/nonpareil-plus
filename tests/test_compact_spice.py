#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Spice Default faces' Compact view ends above the nameplate bar.

    test_compact_spice.py [build/all-calculators]

Request: in portrait and landscape Compact, hide the hint of the bottom nameplate bar. For the
HP-31E to 38C, in both orientations, no rect that lies below the lowest key reaches into the
Compact rectangle.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build/all-calculators'
MODELS = ('31e', '32e', '33e', '33c', '34c', '37e', '38e', '38c')


def main():
    checked = 0
    for model in MODELS:
        for suffix in ('', '-landscape'):
            path = BUILD / f'{model}-adaptive' / f'{model}{suffix}.face'
            if not path.exists():
                print(f'SKIP: {path} is not prepared')
                return 77
            lines = [line.split() for line in path.read_text(encoding='utf-8').splitlines()]
            width = float(next(t for t in lines if t[:1] == ['size'])[1])
            keys = max(float(t[3]) + float(t[5]) for t in lines if t[:1] == ['key'])
            crop = next(t for t in lines if t[:1] == ['compact'])
            end = float(crop[2]) + float(crop[4])
            for t in lines:
                if t[:1] == ['rect'] and float(t[3]) > 0.05 * width and float(t[2]) >= keys and float(t[2]) < end - 0.01:
                    print(f'FAIL compact-spice: {path.parent.name}/{path.name}: a rect at y={t[2]} lies '
                          f'below the keys (to {keys:.1f}) and inside the Compact view (to {end:g})')
                    return 1
            checked += 1
    print(f'PASS no hint of the nameplate bar in the Spice Compact views ({checked} faces)')
    return 0


sys.exit(main())
