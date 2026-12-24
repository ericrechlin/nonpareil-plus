#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-65 and HP-67 Default faces, the HP-55's and HP-10's landscape: Compact mode hides the chrome ring.


    test_compact_chrome_ring.py [build/all-calculators]

Request: hide the partial chrome ring around the screen of the 65 and 67 in Compact, in both
orientations, the chrome on the left of the 55's keyboard in landscape Compact, and the curved ring
at the top edge of the HP-10's landscape view.

The faces' chrome planes (the light rim and its two inner lines, and the same on the front
lip) form one Compact group, "hide-chrome", that the face hides in Compact; no chrome ink is
drawn outside it, and the dark deck inside the ring is not in it.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build/all-calculators'
CHROME = ('#e0dfd9', '#a5a39f', '#eae9e2', '#b9b9b3', '#93928c', '#c9c9c3')
DECK = '#332f30'


def fail(msg):
    print(f'FAIL compact-chrome-ring: {msg}')
    sys.exit(1)


def main():
    checked = 0
    for model, names in (('65', ('', '-landscape')), ('67', ('', '-landscape')), ('55', ('-landscape',)),
                         ('10', ('-landscape',))):
        for name in (f'{model}{suffix}.face' for suffix in names):
            path = BUILD / f'{model}-adaptive' / name
            if not path.exists():
                print(f'SKIP: {path} is not prepared')
                sys.exit(77)
            group, inside, outside, deck = 'none', 0, 0, False
            hidden = []
            for line in path.read_text(encoding='utf-8').splitlines():
                words = line.split()
                if not words:
                    continue
                if words[0] == 'compact-group':
                    group = words[1]
                elif words[0] == 'compact-hide':
                    hidden.append(words[1])
                elif words[0] == 'path' and words[1] in CHROME:
                    if group == 'hide-chrome':
                        inside += 1
                    else:
                        outside += 1
                elif words[0] == 'path' and words[1] == DECK and group == 'hide-chrome':
                    deck = True
            if outside:
                fail(f'{path.name}: {outside} chrome planes are drawn outside the hide-chrome group')
            if not inside:
                fail(f'{path.name}: no chrome planes in the hide-chrome group')
            if deck:
                fail(f'{path.name}: the deck is in the hidden group')
            if hidden != ['hide-chrome']:
                fail(f'{path.name}: Compact hides {hidden}, not the chrome group')
            checked += 1
    print(f'PASS Compact hides the chrome ring ({checked} faces)')


main()
