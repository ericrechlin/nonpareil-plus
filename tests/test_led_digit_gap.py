#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""No LED point or comma stands on the next digit.

The point (segment h) and the Spice comma's tail (segment i) of each digit
sit to its right, in the gap to the next digit. Every LED face's digit
polygons are read from the face file the generators wrote, and each point or
comma polygon is checked against the segments a..g of the digit after it
(shifted by the cell pitch). The segments are convex, so two of them overlap
exactly when no separating axis exists (separating-axis test; touching is
not overlapping).

    python3 tests/test_led_digit_gap.py [--root DIR]

Second, the digits' bodies: the gap between one digit's segments and the next's is at least
one stroke wide (the stroke is the width of the e segment, the left-hand stroke), so the digits
never touch (neighbouring digits must not touch).

Exit 0 when no face has an overlap and every gap is at least a stroke, 1 otherwise.
"""
import argparse
import glob
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EPS = 1e-6


def faces(root):
    """(name, digit cell pitch, count, {letter: polygon}) per digit cell, for each LED face."""
    for path in sorted(glob.glob(str(root / 'nui' / '**' / '*.face'), recursive=True)):
        if '/nui/01/' in path.replace('\\', '/'):
            continue            # the HP-01's own geometry (its colon dots, the 01's point)
        text = Path(path).read_text(encoding='utf-8', errors='replace')
        count = cw = None
        segs = {}
        for line in text.splitlines():
            t = line.split()
            if not t:
                continue
            if t[0] == 'digits':
                count, cw = int(t[1]), float(t[4])
            elif t[0] == 'segment' and len(t[1]) == 1:
                v = [float(x) for x in t[2:]]
                segs[t[1]] = list(zip(v[0::2], v[1::2]))
        if count and count > 1 and ('h' in segs or 'i' in segs):
            yield path, cw, count, segs


def hull_axes(poly):
    """The edge normals of a convex polygon."""
    axes = []
    n = len(poly)
    for i in range(n):
        (x0, y0), (x1, y1) = poly[i], poly[(i + 1) % n]
        axes.append((-(y1 - y0), x1 - x0))
    return axes


def project(poly, axis):
    ax, ay = axis
    vals = [x * ax + y * ay for x, y in poly]
    return min(vals), max(vals)


def overlap(a, b):
    """True when convex polygons a and b share an interior (no separating axis)."""
    for axis in hull_axes(a) + hull_axes(b):
        if axis == (0, 0):
            continue
        a0, a1 = project(a, axis)
        b0, b1 = project(b, axis)
        if a1 <= b0 + EPS or b1 <= a0 + EPS:
            return False
    return True


def gap_check(root):
    """(face, digit, gap, stroke) for each pair of digits whose gap is under a stroke."""
    bad = []
    checked = 0
    for path, cw, count, segs in faces(root):
        if 'e' not in segs:
            continue
        xs = [x for x, _ in segs['e']]
        stroke = max(xs) - min(xs)
        body = {k: segs[k] for k in 'abcdefg' if k in segs}
        for i in range(count - 1):
            right = max(x for p in body.values() for x, _ in p)
            left = min(x for p in body.values() for x, _ in p) + cw
            gap = left - right
            checked += 1
            if gap < stroke - EPS:
                bad.append((str(Path(path).relative_to(root)), i, round(gap, 2), round(stroke, 2)))
    return bad, checked


def check(root):
    bad = []
    checked = 0
    for path, cw, count, segs in faces(root):
        for i in range(count - 1):
            marks = [(k, segs[k]) for k in ('h', 'i') if k in segs]
            nxt = [(k, [(x + cw, y) for x, y in segs[k]]) for k in 'abcdefg' if k in segs]
            for mk, mp in marks:
                for nk, np_ in nxt:
                    checked += 1
                    if overlap(mp, np_):
                        bad.append((str(Path(path).relative_to(root)), i, mk, nk))
    return bad, checked


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', type=Path, default=ROOT)
    a = ap.parse_args()
    bad, checked = check(a.root)
    print(f'LED digit gap: {checked} point/comma against next-digit pairs checked, {len(bad)} overlaps')
    for path, i, mk, nk in bad[:40]:
        print(f'  OVERLAP {path}: digit {i} segment {mk} on digit {i + 1} segment {nk}')
    gaps, gchecked = gap_check(a.root)
    print(f'LED digit body gap: {gchecked} digit pairs, {len(gaps)} under one stroke')
    for path, i, gap, stroke in gaps[:40]:
        print(f'  TOUCHING {path}: digit {i} gap {gap} < stroke {stroke}')
    return 1 if (bad or gaps) else 0


if __name__ == '__main__':
    sys.exit(main())
