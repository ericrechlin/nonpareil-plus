#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-35's π key prints the traced, curved, italic π on every version.

    test_adaptive_hp35_pi.py

Reads the default HP-35 faces (Versions 1 to 4, portrait and landscape) and checks, in each,
both states of key 84 (up and pressed):
  - the π is one path in the key's ink, exactly the outline pinned below (traced from the key photo,
    as the faces have carried it since it was drawn), at its size;
  - it stands where it always has on the key: its first point 28 units right of and 19 below the
    key's corner;
  - no lettered π (a font glyph) is drawn on the key besides it.
The outline is pinned here.
A planted violation must fail: the font's upright π lettered on the key.
"""
from pathlib import Path
import re
import sys

# The traced π, relative to its first point: (command, x, y, ...).
PI = (
    ('M', 0, 0),
    ('C', 2.1, -4.3, 5.9, -4.7, 10.5, -4.7),
    ('L', 24.5, -4.7),
    ('C', 28.6, -4.7, 31.2, -6.1, 32.5, -7.3),
    ('C', 33.8, -8.5, 33.8, -5.8, 32.8, -4.2),
    ('C', 31.4, -1.7, 28, -0.5, 25.1, -0.5),
    ('L', 19.2, 19.1),
    ('C', 18.6, 21.1, 14.3, 21, 14.8, 18.2),
    ('C', 15.7, 14.3, 18.8, 4.3, 20.5, -0.3),
    ('L', 12.5, -0.3),
    ('C', 9.9, 5, 6.9, 14.7, 6, 18.6),
    ('C', 5.3, 21.1, 0.9, 20.7, 1.7, 17.5),
    ('C', 2.7, 13.8, 6.3, 3.7, 8.2, -0.2),
    ('C', 4.5, -0.3, 2.5, 0.6, 1.3, 2),
    ('C', -0.1, 3.6, -1.3, 2.6, 0, 0),
)
OFFSET = (28, 19)       # the first point, from the key's corner
FACES = [f'{stem}{suffix}' for stem in ('35', '35-v3', '35-v2', '35-v1') for suffix in ('.face', '-landscape.face')]
failures = []


def check(cond, msg):
    if not cond:
        failures.append(msg)
    return cond


def parse_path(words):
    """Path words ('M x y C ...') as (command, numbers...) tuples."""
    out, i = [], 0
    while i < len(words):
        cmd = words[i]
        n = {'M': 2, 'L': 2, 'C': 6, 'Q': 4, 'Z': 0}.get(cmd)
        if n is None:
            raise ValueError(f'unexpected path word {cmd!r}')
        out.append((cmd, *map(float, words[i + 1:i + 1 + n])))
        i += 1 + n
    return out


def face_checks(name, text):
    before = len(failures)
    key = re.search(r'^key 84 (\S+) (\S+) ', text, re.M)
    if not check(key, f'{name}: no key 84'):
        return 1
    kx, ky = float(key[1]), float(key[2])
    for state in (0, 1):
        lines = [l for l in text.splitlines() if l.startswith(f'when key 84 {state} ')]
        ink = [l for l in lines if ' digit_ink ' in l]
        check(not any(l.split()[4] == 'text' for l in lines),
              f'{name} state {state}: a lettered π is drawn on the key')
        pis = [l for l in ink if l.split()[4] == 'path']
        if not check(len(pis) == 1, f'{name} state {state}: {len(pis)} ink paths on the key, not one traced π'):
            continue
        words = pis[0].split()[6:]
        if words[0] == 'uniform':        # the stretch anchor that keeps it undistorted
            words = words[3:]
        try:
            path = parse_path(words)
        except ValueError as e:
            check(False, f'{name} state {state}: {e}')
            continue
        if not check(len(path) == len(PI) and all(p[0] == q[0] for p, q in zip(path, PI)),
                     f'{name} state {state}: the π\'s outline is not the traced one ({len(path)} commands)'):
            continue
        x0, y0 = path[0][1], path[0][2]
        check(abs(x0 - kx - OFFSET[0]) < 0.01 and abs(y0 - ky - OFFSET[1]) < 0.01,
              f'{name} state {state}: the π starts at ({x0 - kx:g}, {y0 - ky:g}) from the key\'s corner, '
              f'not {OFFSET}')
        worst = max(abs(v - (x0 if j % 2 == 0 else y0) - w)
                    for p, q in zip(path, PI) for j, (v, w) in enumerate(zip(p[1:], q[1:])))
        check(worst < 0.01, f'{name} state {state}: the π\'s outline differs from the traced one by {worst:g} units')
    return len(failures) - before


def main():
    skin = Path(__file__).resolve().parents[1] / 'pacs/adaptive/faces/35-adaptive'
    texts = {name: (skin / name).read_text(encoding='utf-8') for name in FACES}
    for name, text in texts.items():
        face_checks(name, text)
    real = list(failures)
    # A planted violation: the font's upright π lettered on the key.
    planted = texts['35-v1.face'] + 'when key 84 0 text 642 1318 30 digit_ink center bold "π"\n'
    caught = face_checks('planted', planted)
    failures[:] = real
    if check(caught > 0, 'planted violation not caught: a lettered π on the key'):
        print('planted violation caught: a lettered π on the key')
    for f in failures:
        print('FAIL', f)
    print(f'{"FAIL" if failures else "PASS"}: the traced π on {len(FACES)} HP-35 faces')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
