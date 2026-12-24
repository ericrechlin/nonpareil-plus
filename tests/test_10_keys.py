#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check HP-10 arrow and arithmetic legend ink in the actual face renderer."""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / 'pacs/adaptive/faces/10-adaptive'
SCALE = 2


def ink_points(pixels, width, box):
    x, y, w, h = box
    for iy in range(round((y + 8) * SCALE), round((y + h - 8) * SCALE)):
        for ix in range(round((x + 8) * SCALE), round((x + w - 8) * SCALE)):
            offset = (iy * width + ix) * 4
            if min(pixels[offset:offset + 3]) > 180:
                yield ix, iy


def ink_mid(points, axis):
    values = [point[axis] for point in points]
    return (min(values) + max(values) + 1) / (2 * SCALE)


def check_face(tool, face, raw):
    keys = {}
    for line in face.read_text(encoding='utf-8').splitlines():
        if line.startswith('size '):
            width, height = (int(n) * SCALE for n in line.split()[1:3])
        elif line.startswith('key '):
            _, code, *rect = line.split()[:6]
            keys[int(code)] = tuple(map(float, rect))
    subprocess.run([tool, 'paint', face, raw, str(width), str(height)],
                   check=True, capture_output=True)
    pixels = raw.read_bytes()
    arrow = list(ink_points(pixels, width, keys[11]))
    xs, ys = zip(*arrow)
    ratio = (max(xs) - min(xs) + 1) / (max(ys) - min(ys) + 1)
    assert ratio >= 0.78, f'{face}: hollow up-arrow ink width/height = {ratio:.2f}'

    for code in (12, 13):
        points = list(ink_points(pixels, width, keys[code]))
        xs = sorted({x for x, _ in points})
        a, b = max(zip(xs, xs[1:]), key=lambda pair: pair[1] - pair[0])
        assert b > a + 1, f'{face} key {code}: expected a gap between M and sign'
        m = ink_mid([p for p in points if p[0] <= a], 1)
        sign = ink_mid([p for p in points if p[0] >= b], 1)
        assert abs(m - sign) <= 1.3, f'{face} key {code}: sign is {sign - m:+.2f}px from M center'

    for code in (23, 24, 44, 54):
        x, y, w, h = keys[code]
        points = list(ink_points(pixels, width, keys[code]))
        mid = y + h / 2
        if code == 54:
            top = ink_mid([p for p in points if p[1] < mid * SCALE], 1)
            bottom = ink_mid([p for p in points if p[1] >= mid * SCALE], 1)
            actual = (top + bottom) / 2
        else:
            actual = ink_mid(points, 1)
        # The + and = of key 54 stand 2.6 units low in its 190: so drawn in the finished face.
        assert abs(actual - mid) <= (3 if code == 54 else 1.3), f'{face} key {code}: ink is {actual - mid:+.2f}px from center'


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as temp:
        for relative in ('10.face', '10-landscape.face'):
            check_face(sys.argv[1], ROOT / relative, Path(temp) / 'face.bgra')
    print('HP-10 portrait and landscape ink checks passed')
