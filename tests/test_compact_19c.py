#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-19C Default face in portrait Compact: room under the keys, no part of the Continuous Memory script.

    test_compact_19c.py [build/all-calculators]

Request: give a little more space below the bottom row of keys, and hide the "Continuous Memory"
emblem then so it does not show only partially. The portrait face's emblem is a Compact group
that Compact hides, and its view ends at least 12 px under the lowest key.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build/all-calculators'


def main():
    path = BUILD / '19c-adaptive' / '19c.face'
    if not path.exists():
        print(f'SKIP: {path} is not prepared')
        return 77
    lines = [line.split() for line in path.read_text(encoding='utf-8').splitlines() if line.strip()]
    foot = max(float(t[3]) + float(t[5]) for t in lines if t[0] == 'key')
    crop = [float(v) for v in next(t for t in lines if t[0] == 'compact')[1:]]
    hidden = [t[1] for t in lines if t[0] == 'compact-hide']
    if hidden != ['hide-memory']:
        print(f'FAIL compact-19c: Compact hides {hidden}, not the Continuous Memory group')
        return 1
    group, script = 'none', 0
    for t in lines:
        if t[0] == 'compact-group':
            group = t[1]
        elif t[0] == 'path' and t[1] == '#d4d7c2':      # the script's ink
            script += group == 'hide-memory'
            if group != 'hide-memory':
                print('FAIL compact-19c: a piece of the script is drawn outside the hidden group')
                return 1
    if not script:
        print('FAIL compact-19c: the hidden group holds no script')
        return 1
    room = crop[1] + crop[3] - foot
    if room < 12:
        print(f'FAIL compact-19c: the view ends only {room:.1f} px under the keys')
        return 1
    print(f'PASS the 19C portrait Compact view has {room:.0f} px under the keys and no Continuous Memory script')
    return 0


sys.exit(main())
