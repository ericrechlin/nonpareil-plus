#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A pressed key's front stays darker than its top (the Voyager and HP-41 orange and blue
shift keys, whose fronts turned lighter than their tops when pressed, "ruins the illusion").

    test_key_fronts.py NP_FACE_TEST TREE

Every pivoting key of the faces whose caps have a flat front (TREE is a prepared
build/all-calculators): the Voyagers and the HP-41s (a 25-unit front band), the Classics (a front
facet) and the HP-10 (the body's front bevel). Each is rendered at rest and pressed (np-face-test
render-pressed). The lightness (Rec. 601 luma) of its top and its front is the median of each
region, which legends do not move. Where the front is darker than the top at rest, the pressed
front's is at most DARKER of the pressed top's. The press darkens the top and brightens the front,
and front_amount limits a Voyager or 41 band to FRONT_LIMIT. A front lighter than its top at rest (the HP-41's black keys) is not held to it.

The Spice and Woodstock caps (spice_key) are not checked here: their front is a shaded bevel with a
highlight hoop, not a flat face, and they are right as they are ("the Spice and Woodstock
orange and blue shift keys still look fine"; tan and olive keys look "spectacular"), though by
these regions some of their fronts are lighter than their tops when pressed.

Mutation: the 15C's f and g and the 41C's shift key with their fronts brightened as before (by
PRESSED_FRONT, unlimited) fail.
"""
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

# The Classic keys' bevels (side, top, bottom) and how much a pressed front is brightened.
KEY_BEVEL = (14 / 3, 4, 22 / 3)
PRESSED_FRONT = 1.11
def tone(line, amount, colors=None):
    """Every color of a face line scaled by `amount` (lighter above 1), each channel capped at white.

    colors: {name: '#rrggbb'}, the face's named colors, toned too (rect and path lines only).
    """
    if colors and line.startswith(('rect ', 'path ')):
        line = ' '.join(colors.get(word, word) for word in line.split(' '))
    return re.sub(r'#[0-9a-fA-F]{6}', lambda m: '#' + ''.join(
        f'{min(255, round(int(m[0][i:i + 2], 16) * amount)):02x}' for i in (1, 3, 5)), line)


DARKER = 0.9
tool = tree = None
TAPERED = tuple(f'{m}-adaptive' for m in ('10c', '11c', '12c', '15c', '16c', '41c', '41cv', '41cx')) + \
    tuple(f'{m}-blanknut' for m in ('41c', '41cv', '41cx'))
CLASSICS = ('35-adaptive', '35-v1', '35-v2', '35-v3', '45-adaptive', '55-adaptive', '70-adaptive', '80-adaptive')
FAMILIES = {**{name: 'tapered' for name in TAPERED}, **{name: 'classic' for name in CLASSICS}, '10-adaptive': 'hp10'}
failures = []


def check(ok, message):
    if not ok:
        failures.append(message)
    return ok


def render(kml, size, code=None):
    with tempfile.TemporaryDirectory() as scratch:
        out = Path(scratch) / 'o.bgra'
        command = ([tool, 'render-pressed', str(kml), *map(str, size), str(code), str(out)] if code is not None
                   else [tool, 'render-one', str(kml), *map(str, size), str(out)])
        subprocess.run(command, check=True, capture_output=True)
        rgb = np.frombuffer(out.read_bytes(), np.uint8).reshape(size[1], size[0], 4)[..., 2::-1]
        return rgb.astype(float) @ [0.299, 0.587, 0.114]


def pressing_keys(lines):
    """code -> (x, y, w, h, lift, resting lines, pressed lines) of the keys that pivot up."""
    keys = {}
    for line in lines:
        if line.startswith('key '):
            keys[line.split()[1]] = [line.split(), [], []]
        elif m := re.match(r'when key (-?\d+) ([01]) (.*)', line):
            keys[m[1]][1 + int(m[2])].append(m[3])
    out = {}
    for code, (key, up, down) in keys.items():
        after = key[key.index('travel') + 1:] if 'travel' in key else []
        if not up or up == down or not up[0].startswith('rect ') or not after:
            continue
        dx, dy = (float(after[0]), float(after[1])) if len(after) > 1 and re.fullmatch(r'-?[\d.]+', after[1]) \
            else (0.0, float(after[0]))
        if dx or dy >= 0:
            continue
        out[int(code)] = (*map(float, up[0].split()[1:5]), -dy, up, down)
    return out


def regions(family, x, y, w, h, up):
    """The top's region and the front's regions (beside its legends), at rest."""
    if family == 'tapered':
        if not (len(up) > 4 and up[4].startswith('rect ') and abs(float(up[4].split()[4]) - 25) < 1e-4):
            return None   # ON: no front
        return ((y + 9, y + h - 28, x + 6, x + w - 6),
                [(y + h - 20, y + h - 6, x + 3.5, x + 7.5), (y + h - 20, y + h - 6, x + w - 7.5, x + w - 3.5)])
    if family == 'classic':
        side, rear, front = KEY_BEVEL
        return ((y + rear + 3, y + h - front - 3, x + side + 3, x + w - side - 3),
                [(y + h - 4.5, y + h - 2.5, x + 7.5, x + w - 7.5)])
    return (y + 7, y + h - 7, x + 7, x + w - 7), [(y + h - 3.5, y + h - 1.5, x + 8, x + w - 8)]


def lightness(a, region, raised=0):
    top, bottom, left, right = (round(v) for v in region)
    return a[top - raised:bottom - raised, left:right].ravel()


def face_fronts(face, family, codes=None, report=None):
    """Check every pivoting key (or `codes`) of a face; return the pressed front/top ratios."""
    lines = face.read_text(encoding='utf-8').splitlines()
    kml = face.with_suffix('.kml')
    kml = kml if kml.exists() else next(face.parent.glob('*.kml'))
    size = tuple(round(float(v)) for v in next(l.split()[1:3] for l in lines if l.startswith('size ')))
    rest = render(kml, size)
    ratios = {}
    for code, (x, y, w, h, lift, up, down) in sorted(pressing_keys(lines).items()):
        if codes is not None and code not in codes:
            continue
        found = regions(family, x, y, w, h, up)
        if not found:
            continue
        top, fronts = found
        pressed = render(kml, size, code)
        top_rest, top_down = np.median(lightness(rest, top)), np.median(lightness(pressed, top, round(lift)))
        front_rest = np.median(np.concatenate([lightness(rest, r) for r in fronts]))
        front_down = np.median(np.concatenate([lightness(pressed, r) for r in fronts]))
        ratios[code] = (front_rest / top_rest, front_down / top_down)
        if front_rest < top_rest:
            check(front_down <= DARKER * top_down,
                  f'{face.parent.name}/{face.name} key {code}: pressed front {front_down:.0f}, top {top_down:.0f} '
                  f'({front_down / top_down:.2f}; at rest {front_rest:.0f} and {top_rest:.0f})')
    return ratios


def run(face_tool, face_tree, only=None):
    """Check the pivoting keys of the faces named by `only` (face folder names; every one without it)
    and the planted mutants; the failures are left in `failures` and returned with the report lines."""
    global tool, tree
    tool, tree = face_tool, Path(face_tree)
    del failures[:]
    FAMILIES_RUN = {name: family for name, family in FAMILIES.items() if only is None or name in only}
    checked = darker = 0
    worst = (0, '')
    for name, family in sorted(FAMILIES_RUN.items()):
        folder = tree / name
        if not check(folder.is_dir(), f'{name}: no such face folder'):
            continue
        for face in sorted(folder.glob('*.face')):
            ratios = face_fronts(face, family)
            check(len(ratios) >= 20, f'{name}/{face.name}: {len(ratios)} keys with a front')
            checked += len(ratios)
            for code, (rest, pressed) in ratios.items():
                if rest < 1:
                    darker += 1
                    worst = max(worst, (pressed, f'{name}/{face.name} key {code}'))
    print(f'{checked} pressed keys; {darker} with a front darker than the top at rest, the lightest of '
          f'those pressed {worst[0]:.2f} of its top ({worst[1]})')

    # Mutation: the shift keys' fronts brightened by PRESSED_FRONT, as before front_amount.
    for name, stem, codes in (('15c-adaptive', '15c', (42, 43)), ('41c-adaptive', '41c', (31,))):
        with tempfile.TemporaryDirectory() as scratch:
            copy = Path(scratch) / name
            shutil.copytree(tree / name, copy)
            face = copy / f'{stem}.face'
            lines = face.read_text(encoding='utf-8').splitlines()
            named = dict(re.findall(r'(?m)^color (\S+) (#[0-9a-fA-F]{6})$', '\n'.join(lines)))
            keys = pressing_keys(lines)
            for code in codes:
                up, down = keys[code][5:]
                band = up[4].split()
                band[4] = f'{float(band[4]) + keys[code][4]:.6f}'
                lines[lines.index(f'when key {code} 1 {down[4]}')] = \
                    f'when key {code} 1 {tone(" ".join(band), PRESSED_FRONT, named)}'
            face.write_text('\n'.join(lines) + '\n', encoding='utf-8')
            kept = len(failures)
            face_fronts(face, 'tapered', codes)
            caught = len(failures) - kept
            del failures[kept:]
            check(caught == len(codes), f'{stem} mutation (fronts brightened unlimited) caught on {caught} of {len(codes)} keys')
            print(f'mutation caught: {stem.upper()} keys {", ".join(map(str, codes))} brightened unlimited: '
                  f'{caught} of {len(codes)}')

    for failure in failures:
        print('FAIL', failure)
    print(f'{"FAIL" if failures else "PASS"} pressed fronts stay darker than their tops'
          + (f': {len(failures)} failures' if failures else ''))
    return failures


if __name__ == '__main__':
    only = set(sys.argv[3].split(',')) if len(sys.argv) > 3 else None
    sys.exit(1 if run(sys.argv[1], sys.argv[2], only) else 0)
