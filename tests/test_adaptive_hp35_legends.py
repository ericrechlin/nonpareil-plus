#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The words on the top four rows of the HP-35 Version 4 all have one size, and fit on their keys;
the x of CLx is as tall as its CL.

    test_adaptive_hp35_legends.py

Reads the portrait and the landscape face, both states of each key (up and pressed). On the real
calculator these words are all the same size. A planted violation must fail: SIN at a larger size, and
the x of CLx at the size of CL.
"""
from pathlib import Path
import re
import sys

WORDS = {12: 'LOG', 13: 'LN', 15: 'CLR', 22: 'ARC', 23: 'SIN', 24: 'COS', 25: 'TAN', 33: 'R', 34: 'STO',
         35: 'RCL', 41: 'ENTER', 42: 'CHS', 43: 'EEX', 44: 'CL'}
WIDEST = 2.103          # the printed width of ARC, the widest word, at size 1
TOP = 60.67             # the width of the flat top of a key
X_AS_TALL = 0.729 / 0.577   # the height of a capital over that of the x, at one size


def faults(name, text):
    out, sizes = [], {}
    for key, word in WORDS.items():
        for state in (0, 1):
            found = [m[1] for m in re.finditer(rf'^when key {key} {state} text \S+ \S+ (\S+) .*"(.*)"$', text, re.M)
                     if m[2].strip() == word]
            if len(found) != 1:
                out.append(f'{name}: key {key} state {state} has {len(found)} legends {word}, not one')
            else:
                sizes.setdefault(float(found[0]), []).append(word)
    for state in (0, 1):
        cl, x = (float(m) for m in re.findall(rf'^when key 44 {state} text \S+ \S+ (\S+) ', text, re.M))
        if abs(x / cl - X_AS_TALL) > 0.01:
            out.append(f'{name}: key 44 state {state}: the x of CLx is {x / cl / X_AS_TALL:.2f} times as tall as CL')
    if len(sizes) != 1:
        out.append(f'{name}: more than one size: {sizes}')
    elif max(sizes) * WIDEST > TOP:
        out.append(f'{name}: at size {max(sizes):g} ARC is wider than its key')
    return out


def main():
    skin = Path(__file__).resolve().parents[1] / 'pacs/adaptive/faces/35-adaptive'
    failures = []
    for name in ('35.face', '35-landscape.face'):
        text = (skin / name).read_text(encoding='utf-8')
        failures += faults(name, text)
        for planted in (re.sub(r'^(when key 23 0 text \S+ \S+) \S+', r'\1 30.45', text, flags=re.M),
                        text.replace(' 35.426077 ', ' 28.039833 ')):
            if planted == text or not faults('planted', planted):
                failures.append(f'{name}: a planted violation was not caught')
    for f in failures:
        print('FAIL', f)
    print(f'{"FAIL" if failures else "PASS"}: one size for the words of the top four rows')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
