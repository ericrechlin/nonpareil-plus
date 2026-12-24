#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The keys stretch with the face.

    test_adaptive_stretch_keys.py NP_FACE_TEST HP41CX_DEFAULT_KML

In every Adaptive face no key keeps a stretch-anchor group,
except a key anchored with other parts (the HP-41's toggles in their wells), and
every legend in a key's artwork keeps its proportions (`uniform`). Resolved by the production
layout (np-face-test keys) at half the design size and stretched to 1.6 and 2.5 times its height
and to twice its width, every key's box maps per axis: its edges stand where the design's do,
times each axis's scale, within a pixel or two of rounding. So a key as tall as two rows (the
Topcats' +, the Voyagers' ENTER) keeps its ends level with the rows beside it. An anchored key
keeps its proportions instead: it scales by the smaller axis scale.
"""
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))

# Faces with a key as tall as two rows, and its code.
TALL = {
    **{f'{m}-adaptive/{m}.face': 36 for m in ('10c', '11c', '12c', '15c', '16c')},
    '10-adaptive/10.face': 54,
    **{f'{m}-adaptive/{m}.face': -55 for m in ('91', '92', '97')}, '95c-adaptive/95c.face': 59,
}
SAMPLES = TALL.keys() | {'21-adaptive/21.face', '35-adaptive/35.face', '67-adaptive/67.face',
                         '41cx-adaptive/41cx.face', '01-adaptive/01.face'}


def keys(tool, face, w, h):
    out = subprocess.run([tool, 'keys', str(face), str(w), str(h)], capture_output=True, text=True, check=True)
    return {int(f[0]): tuple(map(int, f[1:])) for f in (line.split() for line in out.stdout.splitlines())}


def check_hp41(tool, kml, face, scratch, failures):
    w, h = 390, 709
    frame = Path(scratch) / 'rocker.bgra'
    subprocess.run([tool, 'render-one', kml, str(w), str(h), str(frame)], check=True)
    rest = frame.read_bytes()
    subprocess.run([tool, 'render-pressed', kml, str(w), str(h), '1', str(frame)],
                   check=True, capture_output=True)
    pressed = frame.read_bytes()
    x, y, kw, kh = keys(tool, face, w, h)[2]
    user_rows = [slice((row * w + x) * 4, (row * w + x + kw) * 4) for row in range(y, y + kh)]
    if not any(rest[row] != pressed[row] for row in user_rows):
        failures.append('HP-41 ON press leaves the USER half of its rocker stationary')

    landscape = face.with_name('41cx-landscape.face').read_text()
    segments = {bit: list(map(float, points.split())) for bit, points in
                re.findall(r'^segment (\w) (.*)$', landscape, re.M)}
    cell = re.search(r'^digits 12 \S+ \S+ (\S+)', landscape, re.M)
    pitch = float(cell[1])
    if min(segments['p'][1::2]) - max(segments['o'][1::2]) < pitch * 0.009:
        failures.append('HP-41 decimal point touches the comma tail')
    if min(segments['h'][::2]) - max(segments['g'][::2]) < pitch * 0.075:
        failures.append('HP-41 middle segments close the center gap')
    if max(segments['b'][::2]) - min(segments['e'][::2]) < pitch * 0.60:
        failures.append('HP-41 landscape digit ink is too narrow for its pitch')
    rad_scale = re.search(r'^annunciator 3 .* medium yscale (\S+) "RAD"$', landscape, re.M)
    if not rad_scale or float(rad_scale[1]) <= 1:
        failures.append('HP-41 annunciators lost their heavier condensed lettering')


def main():
    tool = sys.argv[1]
    failures, faces, layouts = [], 0, 0
    with TemporaryDirectory() as scratch:
        pac = Path(__file__).resolve().parents[1] / 'pacs/adaptive/faces'
        check_hp41(tool, sys.argv[2], pac / '41cx-adaptive/41cx.face', scratch, failures)
        for face in sorted(pac.glob('*/*.face')):
            name = str(face.relative_to(pac))
            lines = face.read_text(encoding='utf-8').split('\n')
            if 'stretch-controls' not in lines:
                continue
            faces += 1
            grouped, anchored, parts = None, {}, set()
            for line in lines:
                if line.startswith('stretch-anchor '):
                    grouped = None if line.split()[1] == 'none' else tuple(line.split()[1:3])
                elif line.startswith('key ') and grouped:
                    anchored[int(line.split()[1])] = grouped
                elif grouped and not line.startswith(('when key ', '#')) and line.strip():
                    parts.add(grouped)
            # The HP-41's ON/USER and PRGM/ALPHA toggles stay in their wells.
            if re.match(r'41c[vx]?-adaptive/41c[vx]?(?:-blanknut)?\.face$', name) and \
                    not {1, 2, 3, 4} <= anchored.keys():
                failures.append(f'{name}: the toggles 1-4 are not anchored in their wells')
            for code, anchor in anchored.items():
                if anchor not in parts:
                    failures.append(f'{name}: {code} keeps a stretch-anchor group')
            # An anchored key's legends keep their proportions with the key.
            if any(line.startswith('when key ') and ' text ' in line and ' uniform ' not in line.split('"')[0]
                   and int(line.split()[2]) not in anchored for line in lines):
                failures.append(f'{name}: a key legend without uniform')
            if name not in SAMPLES:
                continue
            width, height = map(float, re.search(r'^size (\S+) (\S+)', '\n'.join(lines), re.M).groups())
            bw, bh = round(width / 2), round(height / 2)
            design = keys(tool, face, bw, bh)
            for sw, sh in ((1, 1.6), (1, 2.5), (2, 1)):
                w, h = round(bw * sw), round(bh * sh)
                kx, ky = w / bw, h / bh
                stretched = keys(tool, face, w, h)
                for code, (x, y, kw, kh) in design.items():
                    tx, ty, tw, th = stretched[code]
                    if code in anchored:
                        s = min(kx, ky)
                        if max(abs(tw - kw * s), abs(th - kh * s)) > 2.5:
                            failures.append(f'{name} anchored key {code} at {w}x{h}: {tw}x{th}, expected '
                                            f'{kw * s:.1f}x{kh * s:.1f}')
                        continue
                    if max(abs(tx - x * kx), abs(tx + tw - (x + kw) * kx),
                           abs(ty - y * ky), abs(ty + th - (y + kh) * ky)) > 2.5:
                        failures.append(f'{name} key {code} at {w}x{h}: {tx} {ty} {tw} {th}, expected '
                                        f'{x * kx:.1f} {y * ky:.1f} {kw * kx:.1f} {kh * ky:.1f}')
                code = TALL.get(name)
                if code is not None:
                    _, y, _, kh = design[code]
                    # The keys whose bottoms are level with its own: the offset (as drawn, a unit
                    # or two) scales with the height, as the rows do.
                    bottom = lambda k: k[1] + k[3]
                    level = [c for c, k in design.items() if c != code and abs(bottom(k) - y - kh) <= 2]
                    if not level or any(abs(bottom(stretched[code]) - bottom(stretched[c]) -
                                            (y + kh - bottom(design[c])) * ky) > 2 for c in level):
                        failures.append(f'{name} key {code} at {w}x{h}: its bottom left its row')
                layouts += 1
    for failure in failures[:40]:
        print('FAIL', failure)
    if failures:
        return 1
    print(f'PASS {faces} faces stretch their keys with undistorted legends; {layouts} stretched layouts '
          f'map every key per axis, tall keys level with their rows')
    return 0


if __name__ == '__main__':
    sys.exit(main())
