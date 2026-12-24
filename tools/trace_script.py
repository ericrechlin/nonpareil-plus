#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Trace printed script on an HP press photograph into filled outlines
(0.16: the 19C's, 25C's and 29C's "Continuous Memory"; the request:
"trace it from the photo as a path, don't substitute a font", and "trace the
filled outline ... so the stroke weight comes from the photo").

    python3 -I tools/trace_script.py PHOTO X0 Y0 X1 Y1 PX_PER_MM > tools/data/continuous-memory.json

PHOTO's box (X0, Y0)-(X1, Y1) holds the script alone, light on the dark
faceplate. PX_PER_MM is the photograph's scale there (the case's widest
width in px over its published width in mm). Writes the outlines as closed
loops in millimetres from the script's left edge and its box's middle,
oriented for nonzero filling (outlines one way, holes the other), with the
photograph's SHA-256, the box and the level.

Method:
- the brightness, UP x upsampled (bicubic) and blurred by BLUR px, which
  smooths the JPEG's blocks without moving the edges;
- the outline is where it crosses LEVEL of the way from the faceplate (the
  box's median) to the script (its 99th percentile): marching squares, each
  point interpolated on its cell edge, so the thick downstrokes and the
  hairlines keep the photograph's weight;
- loops under MIN_AREA px dropped (specks); each oriented by its nesting
  and simplified (Douglas-Peucker, EPSILON px).
"""
import hashlib
import json
import sys

import numpy as np
from PIL import Image, ImageFilter

UP = 3                 # upsampling
BLUR = 1.0             # upsampled px
LEVEL = 0.45           # the outline: this far from the faceplate to the script's brightest
MIN_AREA = 12          # upsampled px^2: loops smaller are specks
EPSILON = 0.3          # upsampled px: simplification


def simplify(line, eps):
    """Douglas-Peucker on (y, x) points."""
    if len(line) < 3:
        return line
    (y0, x0), (y1, x1) = line[0], line[-1]
    dx, dy = x1 - x0, y1 - y0
    n = (dx * dx + dy * dy) ** 0.5
    best, at = -1, 0
    for i, (y, x) in enumerate(line[1:-1], 1):
        d = abs(dy * x - dx * y + x1 * y0 - y1 * x0) / n if n else ((x - x0) ** 2 + (y - y0) ** 2) ** 0.5
        if d > best:
            best, at = d, i
    if best <= eps:
        return [line[0], line[-1]]
    return simplify(line[:at + 1], eps)[:-1] + simplify(line[at:], eps)


def contours(a, level):
    """Marching squares: closed loops where the brightness crosses level,
    each point interpolated on its cell edge. The image is padded with the
    background so every loop closes; a saddle cell is split by its centre's
    value."""
    a = np.pad(a, 1, constant_values=a.min())
    h, w = a.shape
    hi = a > level
    point = {}

    def at(edge):
        if edge not in point:
            kind, y, x = edge
            if kind == 'h':                    # (y, x)-(y, x + 1)
                v0, v1 = a[y, x], a[y, x + 1]
                point[edge] = (x + (level - v0) / (v1 - v0), y)
            else:                              # (y, x)-(y + 1, x)
                v0, v1 = a[y, x], a[y + 1, x]
                point[edge] = (x, y + (level - v0) / (v1 - v0))
        return point[edge]
    links = {}

    def link(e0, e1):
        links.setdefault(e0, []).append(e1)
        links.setdefault(e1, []).append(e0)
    ys, xs = np.nonzero(hi[:-1, :-1] | hi[1:, :-1] | hi[:-1, 1:] | hi[1:, 1:])
    for y, x in zip(ys, xs):
        tl, tr, br, bl = hi[y, x], hi[y, x + 1], hi[y + 1, x + 1], hi[y + 1, x]
        if tl == tr == br == bl:
            continue
        top, right, bottom, left = ('h', y, x), ('v', y, x + 1), ('h', y + 1, x), ('v', y, x)
        cross = [e for e, (p, q) in ((top, (tl, tr)), (right, (tr, br)), (bottom, (bl, br)), (left, (tl, bl))) if p != q]
        if len(cross) == 2:
            link(*cross)
        else:                                  # a saddle: two pairs
            centre = (a[y, x] + a[y, x + 1] + a[y + 1, x + 1] + a[y + 1, x]) / 4 > level
            if centre == tl:                   # tl and br joined through the middle
                link(top, right) if not tl else link(top, left)
                link(bottom, left) if not tl else link(bottom, right)
            else:
                link(top, left) if not tl else link(top, right)
                link(bottom, right) if not tl else link(bottom, left)
    loops, seen = [], set()
    for start in links:
        if start in seen:
            continue
        loop, prev, cur = [start], None, start
        seen.add(start)
        while True:
            nxt = [e for e in links[cur] if e != prev and (e not in seen or (e == start and len(loop) > 2))]
            if not nxt:
                break
            prev, cur = cur, nxt[0]
            if cur == start:
                break
            seen.add(cur)
            loop.append(cur)
        loops.append([(px - 1, py - 1) for px, py in (at(e) for e in loop)])
    return loops


def area(loop):
    return sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(loop, loop[1:] + loop[:1])) / 2


def inside(pt, loop):
    x, y = pt
    c = False
    for (x0, y0), (x1, y1) in zip(loop, loop[1:] + loop[:1]):
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            c = not c
    return c


def simplify_closed(loop, eps):
    if len(loop) < 8:
        return loop
    i = max(range(len(loop)), key=lambda k: (loop[k][0] - loop[0][0]) ** 2 + (loop[k][1] - loop[0][1]) ** 2)
    a = simplify([(y, x) for x, y in loop[:i + 1]], eps)
    b = simplify([(y, x) for x, y in loop[i:] + loop[:1]], eps)
    return [(x, y) for y, x in a[:-1] + b[:-1]]


def outlines(a, level):
    """The script's filled outlines: loops oriented by their nesting (an
    outline counter-clockwise on the page, a hole clockwise), so nonzero
    filling is right; loops under MIN_AREA px dropped; each simplified."""
    loops = [l for l in contours(a, level) if abs(area(l)) >= MIN_AREA]
    out = []
    for l in loops:
        depth = sum(inside(l[0], m) for m in loops if m is not l)
        want = 1 if depth % 2 == 0 else -1
        if area(l) * want < 0:
            l = l[::-1]
        out.append(simplify_closed(l, EPSILON))
    return out


# 0.16: "the leading tail on the M is slightly broken in two places
# ... connect them with a thin, smoothed out line (the original source photo
# had some wear on the printing)". The tail is one pen stroke: from its tip
# down and round the curl, along the bottom swash and up into the M. The photo's
# wear leaves the curl's lower end, the swash, and the stroke into the M as
# three pieces. Each gap is bridged by a cubic centreline (mm, in the output's
# frame: from the script's left edge, down from its middle) drawn as a ribbon
# JOIN_WIDTH wide whose ends lie inside the ink they join.
JOIN_WIDTH = 0.11
TAIL_JOINS = [
    [(19.24, 1.36), (19.30, 1.60), (19.65, 1.68), (19.95, 1.62)],   # curl's end -> swash
    [(20.78, 1.17), (20.88, 1.00), (21.00, 0.93), (21.10, 0.90)],   # swash -> stroke into the M
]


def join_ribbon(c, width=JOIN_WIDTH, n=40):
    """The ribbon (a closed loop, counter-clockwise like the outlines) along
    the cubic centreline c."""
    left, right = [], []
    for i in range(n + 1):
        t = i / n
        u = 1 - t
        x = u ** 3 * c[0][0] + 3 * u * u * t * c[1][0] + 3 * u * t * t * c[2][0] + t ** 3 * c[3][0]
        y = u ** 3 * c[0][1] + 3 * u * u * t * c[1][1] + 3 * u * t * t * c[2][1] + t ** 3 * c[3][1]
        dx = 3 * u * u * (c[1][0] - c[0][0]) + 6 * u * t * (c[2][0] - c[1][0]) + 3 * t * t * (c[3][0] - c[2][0])
        dy = 3 * u * u * (c[1][1] - c[0][1]) + 6 * u * t * (c[2][1] - c[1][1]) + 3 * t * t * (c[3][1] - c[2][1])
        norm = (dx * dx + dy * dy) ** 0.5
        nx, ny = -dy / norm * width / 2, dx / norm * width / 2
        left.append([round(x + nx, 3), round(y + ny, 3)])
        right.append([round(x - nx, 3), round(y - ny, 3)])
    loop = left + right[::-1]
    return loop if area([tuple(p) for p in loop]) > 0 else loop[::-1]


def join_tail(data):
    """data with the M's tail joined (idempotent: recorded in 'joins')."""
    if data.get('joins'):
        return data
    data = dict(data)
    data['outlines'] = list(data['outlines']) + [join_ribbon(c) for c in TAIL_JOINS]
    data['joins'] = dict(width_mm=JOIN_WIDTH, centrelines=[[list(p) for p in c] for c in TAIL_JOINS])
    return data


def main():
    if sys.argv[1] == '--join-tail':        # apply to an existing data file (stdout)
        json.dump(join_tail(json.load(open(sys.argv[2]))), sys.stdout, indent=None, separators=(',', ':'))
        print()
        return
    path, box, px_mm = sys.argv[1], tuple(int(v) for v in sys.argv[2:6]), float(sys.argv[6])
    im = Image.open(path).convert('L').crop(box)
    im = im.resize((im.width * UP, im.height * UP), Image.BICUBIC).filter(ImageFilter.GaussianBlur(BLUR))
    a = np.asarray(im, dtype=float)
    level = np.median(a) + LEVEL * (np.percentile(a, 99) - np.median(a))
    loops = outlines(a, level)
    xs = [x for l in loops for x, _ in l]
    ys = [y for l in loops for _, y in l]
    left, mid = min(xs), (min(ys) + max(ys)) / 2
    mm = px_mm * UP
    out = dict(
        source=dict(photo=path.rsplit('/', 1)[-1], sha256=hashlib.sha256(open(path, 'rb').read()).hexdigest(),
                    box=box, px_per_mm=px_mm, upsample=UP, blur=BLUR, level=round(float(level), 1)),
        width_mm=round((max(xs) - left) / mm, 3), height_mm=round((max(ys) - min(ys)) / mm, 3),
        outlines=[[[round((x - left) / mm, 3), round((y - mid) / mm, 3)] for x, y in l] for l in loops],
    )
    json.dump(join_tail(out), sys.stdout, indent=None, separators=(',', ':'))
    print()


if __name__ == '__main__':
    main()
