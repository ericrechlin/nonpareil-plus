#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Turn the drawn back-label SVGs into filled paths the core can paint.

    python3 tools/back_art.py emit            # writes native/back_art.c
    python3 tools/back_art.py check           # fails if native/back_art.c is stale
    python3 tools/back_art.py preview OUTDIR  # PNG renders (pycairo) for review

The Voyager back labels are SVG drawings: Eric
Rechlin's 10C, 11C, 15C and 16C (third_party/back-labels) and the
12C drawn in the same pattern (native/back_labels/12C Back.svg). The core
paints them on every frontend (native/back_diagram.c), so this tool reduces
each SVG to what a small rasterizer needs: a list of shapes, each one colour,
one fill rule and a path of moves, lines and cubic curves in the SVG's
viewBox units.

Reduction, with every step checked rather than assumed:
  - transforms (matrix, translate, scale) are applied to the coordinates;
  - strokes become filled outlines: the stroke is built in the element's own
    user space (as SVG specifies, so a non-uniform transform shapes it the
    same way), with butt caps, miter joins under the miter limit and bevel
    joins over it, and dashes; any other cap or join is refused;
  - clip paths are dropped only after checking that each one is a rectangle
    holding everything it clips (all of them are the PDF page rectangle the
    drawings were imported with); anything else is refused;
  - the few live <text> elements (Helvetica LT Std Bold in the drawings) are
    set as outlines in TeX Gyre Heros Bold (third_party/tex-gyre-heros), the
    project's Helvetica approximation; empty ones are skipped;
  - fill and stroke opacity must be 1; elements with display:none are
    skipped. Any other element or path command is refused.
Needs lxml and fontTools; preview also needs pycairo.
"""
import hashlib
import math
import re
import sys
from pathlib import Path

from lxml import etree

ROOT = Path(__file__).resolve().parents[1]
NS = '{http://www.w3.org/2000/svg}'
LABELS_DIR = ROOT / 'third_party/back-labels'
OURS = ROOT / 'native/back_labels'
LABELS = [  # model ids (KML) share a label as the core's np_back_diagram_available lists them
    ('10c', LABELS_DIR / '10C Back.svg'),
    ('11c', LABELS_DIR / '11C Back.svg'),
    ('12c', OURS / '12C Back.svg'),
    ('19c', OURS / '19C Back.svg'),   # The Classic labels, drawn from his scans
    ('67', OURS / '67 Back.svg'),     # The HP-67 conversion table, from his scan
    ('35', OURS / '35 Back.svg'),     # The HP-35 instruction card, from his scan
    ('35-early', OURS / '35-early Back.svg'),   # the red-dot HP-35: the same card, 'MODEL 35' on the top
    ('45', OURS / '45 Back.svg'),     # The HP-45 instruction card, from his alternative scan
    ('80', OURS / '80 Back.svg'),     # The HP-80 instruction card, from his alternative scan
    ('70', OURS / '70 Back.svg'),     # The HP-70 information card, from his alternative scan
    ('55', OURS / '55 Back.svg'),     # The HP-55 instruction card, from his alternative scan
    ('65', OURS / '65 Back.svg'),     # 2026-11-17: the HP-65 user aids, from his definitive scan
    ('15c', LABELS_DIR / '15C Back.svg'),
    ('16c', LABELS_DIR / '16C Back.svg'),
]

# ---- the portrait arrangement -----------------
# A Voyager's back label is a wide reference card; in a portrait window it
# letterboxes to a small strip. Each label is a set of grouped regions - its
# tables and boxed notes, found by splitting the ink at whitespace: vertical
# gutters first, then horizontal gaps, recursively. The portrait label is the
# same regions, unresized, stacked in reading order and centred, so a tall
# window fills with the label instead of margins.
PORTRAIT_GAP = 8.0      # viewBox units between stacked regions
SPLIT_X, SPLIT_Y = 2.5, 4.0     # the least whitespace a cut needs (units)


def _gutters(boxes, axis0, axis1):
    """Runs of at least SPLIT_X units with no ink, along x, as [from, to)."""
    step = 0.25
    n = int((axis1 - axis0) / step) + 1
    occ = [False] * (n + 1)
    for x0, _, x1, _ in boxes:
        for i in range(int((x0 - axis0) / step), int((x1 - axis0) / step) + 1):
            if 0 <= i <= n:
                occ[i] = True
    cuts, start = [], None
    for i in range(n + 1):
        free = i < n and not occ[i]
        if free and start is None:
            start = i
        elif not free and start is not None:
            if (i - start) * step >= SPLIT_X:
                cuts.append((axis0 + start * step, axis0 + i * step))
            start = None
    return cuts


def _regions(boxes, x0, y0, x1, y1):
    """Split the shapes' boxes' extent into regions at whitespace, x then y."""
    inside = [b for b in boxes if b[0] < x1 - 1e-9 and b[2] > x0 + 1e-9 and b[1] < y1 - 1e-9 and b[3] > y0 + 1e-9]
    if not inside:
        return []
    cuts = _gutters(inside, x0, x1)
    if cuts:
        out, cur = [], x0
        for g0, g1 in cuts + [(x1, x1)]:
            if g0 - cur > 0.5:
                out += _regions(boxes, cur, y0, g0, y1)
            cur = g1
        return out
    spans = sorted((b[1], b[3]) for b in inside)
    bands = []
    for a0, a1 in spans:
        if bands and a0 <= bands[-1][1] + SPLIT_Y:
            bands[-1][1] = max(bands[-1][1], a1)
        else:
            bands.append([a0, a1])
    if len(bands) > 1:
        out = []
        for a0, a1 in bands:
            out += _regions(boxes, x0, a0, x1, a1)
        return out
    return [(x0, y0, x1, y1)]


def portrait(w):
    """(shapes, width, height): the label's regions stacked for a tall screen.
    Every shape is moved whole (cuts fall on whitespace only), keeping its
    form; regions are unresized, reading order top to bottom."""
    boxes = []
    for i, (_, _, segs) in enumerate(w.shapes):
        pts = seg_points(segs)
        if pts:
            boxes.append((bbox(pts), i))
    leaves = _regions([b for b, _ in boxes], 0.0, 0.0, w.width, w.height)
    groups = []
    for r in leaves:
        inside = [bi for bi in boxes if bi[0][0] < r[2] - 1e-9 and bi[0][2] > r[0] + 1e-9
                  and bi[0][1] < r[3] - 1e-9 and bi[0][3] > r[1] + 1e-9]
        if inside:
            groups.append((min(b[0][0] for b in inside), min(b[0][1] for b in inside),
                           max(b[0][2] for b in inside), max(b[0][3] for b in inside), inside))
    # A cut falls on whitespace, so every shape lies in one region; if not,
    # refuse rather than move a shape twice or drop its ink.
    if sum(len(g[4]) for g in groups) != len(boxes):
        raise Refused(f'{w.width:g}x{w.height:g} label: a shape straddles a region')
    groups.sort(key=lambda g: (round(g[1] / SPLIT_Y), g[0]))       # reading order
    width = max(g[2] - g[0] for g in groups)
    out, cursor = [], 0.0
    for i, (gx0, gy0, gx1, gy1, inside) in enumerate(groups):
        dx = width / 2 - (gx0 + gx1) / 2
        dy = cursor - gy0 + (PORTRAIT_GAP if i else 0.0)
        cursor = gy1 + dy
        for (bx0, by0, bx1, by1), j in inside:
            colour, rule, segs = w.shapes[j]
            out.append((colour, rule,
                        [tuple([s[0]] + [(p[0] + dx, p[1] + dy) for p in s[1:]]) for s in segs]))
    return out, width, cursor

HEROS_BOLD = ROOT / 'third_party/tex-gyre-heros/texgyreheros-bold.otf'
HEROS_REGULAR = ROOT / 'third_party/tex-gyre-heros/texgyreheros-regular.otf'
UNIT = 64  # coordinates are stored in 1/64 viewBox unit
FLAT = 0.01      # stroke flattening tolerance, viewBox units (labels show at ~7 px per unit)
JOIN_GAP = 0.004  # viewBox units


class Refused(Exception):
    pass


# ---- affine transforms (a, b, c, d, e, f) as in SVG matrix() ----------------
ID = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)


def mul(m, n):  # m then n applied to the result: returns m∘n (n first)
    a, b, c, d, e, f = m
    A, B, C, D, E, F = n
    return (a * A + c * B, b * A + d * B, a * C + c * D, b * C + d * D, a * E + c * F + e, b * E + d * F + f)


def apply(m, p):
    a, b, c, d, e, f = m
    return (a * p[0] + c * p[1] + e, b * p[0] + d * p[1] + f)


def parse_transform(s):
    m = ID
    for name, args in re.findall(r'(\w+)\s*\(([^)]*)\)', s or ''):
        v = [float(x) for x in re.split(r'[\s,]+', args.strip()) if x]
        if name == 'matrix' and len(v) == 6:
            t = tuple(v)
        elif name == 'translate':
            t = (1, 0, 0, 1, v[0], v[1] if len(v) > 1 else 0)
        elif name == 'scale':
            t = (v[0], 0, 0, v[1] if len(v) > 1 else v[0], 0, 0)
        elif name == 'rotate' and len(v) == 1:
            r = math.radians(v[0])
            t = (math.cos(r), math.sin(r), -math.sin(r), math.cos(r), 0, 0)
        else:
            raise Refused(f'transform {name}({args})')
        m = mul(m, t)
    return m


# ---- path data -> absolute subpaths: [('M',p),('L',p),('C',c1,c2,p),('Z',)] ---
def parse_path(d):
    tokens = re.findall(r'[A-Za-z]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?', d)
    out, i, cmd = [], 0, None
    cur = start = (0.0, 0.0)

    def num():
        nonlocal i
        v = float(tokens[i])
        i += 1
        return v
    while i < len(tokens):
        if re.fullmatch(r'[A-Za-z]', tokens[i]):
            cmd = tokens[i]
            i += 1
            if cmd in 'Zz':
                out.append(('Z',))
                cur = start
                continue
        elif cmd is None:
            raise Refused('path data without a command')
        rel = cmd.islower()
        C = cmd.upper()
        ox, oy = cur if rel else (0.0, 0.0)
        if C == 'M':
            cur = start = (ox + num(), oy + num())
            out.append(('M', cur))
            cmd = 'l' if rel else 'L'  # further pairs are lines
        elif C == 'L':
            cur = (ox + num(), oy + num())
            out.append(('L', cur))
        elif C == 'H':
            cur = (ox + num(), cur[1])
            out.append(('L', cur))
        elif C == 'V':
            cur = (cur[0], oy + num())
            out.append(('L', cur))
        elif C == 'C':
            c1 = (ox + num(), oy + num())
            c2 = (ox + num(), oy + num())
            cur = (ox + num(), oy + num())
            out.append(('C', c1, c2, cur))
        else:
            raise Refused(f'path command {cmd}')
    return out


def subpaths(segs):
    paths = []
    for s in segs:
        if s[0] == 'M':
            paths.append([s])
        elif s[0] == 'Z':
            if paths:
                paths[-1].append(s)
                paths.append([('M', paths[-1][0][1])])  # a command after Z starts at the subpath's start
        else:
            if not paths:
                raise Refused('path does not start with a move')
            paths[-1].append(s)
    return [p for p in paths if len(p) > 1]


def flatten(sub, tol):
    """One subpath -> (points, closed)."""
    pts = [sub[0][1]]
    closed = False
    for s in sub[1:]:
        if s[0] == 'L':
            pts.append(s[1])
        elif s[0] == 'C':
            p0 = pts[-1]
            c1, c2, p3 = s[1], s[2], s[3]
            dd = max(math.dist(p0, c1), math.dist(c1, c2), math.dist(c2, p3))
            n = max(1, min(256, int(math.ceil(math.sqrt(dd * 3 / max(tol, 1e-9)) / 2))))
            for k in range(1, n + 1):
                t = k / n
                u = 1 - t
                pts.append((u ** 3 * p0[0] + 3 * u * u * t * c1[0] + 3 * u * t * t * c2[0] + t ** 3 * p3[0],
                            u ** 3 * p0[1] + 3 * u * u * t * c1[1] + 3 * u * t * t * c2[1] + t ** 3 * p3[1]))
        elif s[0] == 'Z':
            closed = True
    clean = [pts[0]]
    for p in pts[1:]:
        if math.dist(p, clean[-1]) > 1e-9:
            clean.append(p)
    if closed and len(clean) > 1 and math.dist(clean[0], clean[-1]) < 1e-9:
        clean.pop()
    return clean, closed


# ---- strokes -> filled outlines --------------------------------------------
def dash(points, closed, pattern, offset=0.0):
    if not pattern or sum(pattern) <= 0:
        return [(points, closed)]
    if len(pattern) % 2:
        pattern = pattern * 2
    seq = points + [points[0]] if closed else points
    runs, cur, on = [], [seq[0]], True
    idx, left = 0, pattern[0]
    pos = offset % sum(pattern)
    while pos > 0:  # skip the dash offset
        step = min(pos, left)
        left -= step
        pos -= step
        if left <= 0:
            idx = (idx + 1) % len(pattern)
            left = pattern[idx]
            on = not on
    for a, b in zip(seq, seq[1:]):
        seglen = math.dist(a, b)
        t0 = 0.0
        while seglen - t0 > 1e-12:
            step = min(left, seglen - t0)
            t1 = t0 + step
            p = (a[0] + (b[0] - a[0]) * t1 / seglen, a[1] + (b[1] - a[1]) * t1 / seglen)
            if on:
                cur.append(p)
            left -= step
            t0 = t1
            if left <= 1e-12:
                if on and len(cur) > 1:
                    runs.append((cur, False))
                idx = (idx + 1) % len(pattern)
                left = pattern[idx]
                on = not on
                cur = [p]
    if on and len(cur) > 1:
        runs.append((cur, False))
    return runs


def ccw(poly):
    area = sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1]
               for i in range(len(poly)))
    return poly if area >= 0 else poly[::-1]


def stroke_outline(points, closed, width, join, miterlimit, cap):
    """Polygons whose nonzero union is the stroke (each oriented the same way)."""
    if cap != 'butt' or join != 'miter':
        raise Refused(f'stroke cap {cap} / join {join}')
    h = width / 2
    polys = []
    n = len(points)
    if n < 2:
        return polys
    segs = list(zip(points, points[1:])) + ([(points[-1], points[0])] if closed else [])
    normals = []
    for a, b in segs:
        dx, dy = b[0] - a[0], b[1] - a[1]
        L = math.hypot(dx, dy)
        normals.append((-dy / L * h, dx / L * h))
    for (a, b), (nx, ny) in zip(segs, normals):
        polys.append(ccw([(a[0] + nx, a[1] + ny), (b[0] + nx, b[1] + ny), (b[0] - nx, b[1] - ny), (a[0] - nx, a[1] - ny)]))
    joins = range(len(segs)) if closed else range(1, len(segs))
    for k in joins:
        p = segs[k][0]
        n0, n1 = normals[k - 1], normals[k]
        cross = n0[0] * n1[1] - n0[1] * n1[0]
        if abs(cross) < 1e-12 and n0[0] * n1[0] + n0[1] * n1[1] > 0:
            continue  # straight on
        # A gentle turn (a flattened curve) leaves an outer gap of h*tan(turn/2);
        # under JOIN_GAP it is invisible at any size the labels are shown.
        turn = math.atan2(abs(cross), n0[0] * n1[0] + n0[1] * n1[1])
        if h * math.tan(turn / 2) < JOIN_GAP:
            continue
        # Outer side: the side away from the turn.
        sgn = -1 if cross > 0 else 1
        o0 = (p[0] + sgn * n0[0], p[1] + sgn * n0[1])
        o1 = (p[0] + sgn * n1[0], p[1] + sgn * n1[1])
        polys.append(ccw([p, o0, o1]))  # bevel
        cosang = (n0[0] * n1[0] + n0[1] * n1[1]) / (h * h)
        cosang = max(-1.0, min(1.0, cosang))
        half = math.acos(cosang) / 2  # half the turn angle
        theta = math.pi - 2 * half  # interior angle between the segments
        if theta > 1e-9 and 1 / math.sin(theta / 2) <= miterlimit:
            # Miter tip: intersection of the two offset lines.
            d0 = (segs[k - 1][1][0] - segs[k - 1][0][0], segs[k - 1][1][1] - segs[k - 1][0][1])
            d1 = (segs[k][1][0] - segs[k][0][0], segs[k][1][1] - segs[k][0][1])
            den = d0[0] * d1[1] - d0[1] * d1[0]
            if abs(den) > 1e-12:
                t = ((o1[0] - o0[0]) * d1[1] - (o1[1] - o0[1]) * d1[0]) / den
                tip = (o0[0] + d0[0] * t, o0[1] + d0[1] * t)
                polys.append(ccw([o0, tip, o1, p]))
    return polys


def _unit(dx, dy):
    L = math.hypot(dx, dy)
    return (dx / L, dy / L) if L > 1e-12 else None


def _offset_cubic(p0, c1, c2, p3, h):
    """Tiller-Hanson: offset the control polygon's legs by h, meet them again."""
    pts = [p0, c1, c2, p3]
    legs = []
    for a, b in zip(pts, pts[1:]):
        t = _unit(b[0] - a[0], b[1] - a[1])
        legs.append((a, b, t))
    # Degenerate legs borrow a neighbour's direction.
    for i in range(3):
        if legs[i][2] is None:
            j = next((k for k in (i + 1, i - 1, i + 2, i - 2) if 0 <= k < 3 and legs[k][2] is not None), None)
            legs[i] = (legs[i][0], legs[i][1], legs[j][2] if j is not None else (1.0, 0.0))
    off = [((a[0] - t[1] * h, a[1] + t[0] * h), (b[0] - t[1] * h, b[1] + t[0] * h), t) for a, b, t in legs]

    def meet(l0, l1, fallback):
        (a, _, t0), (b, _, t1) = l0, l1
        den = t0[0] * t1[1] - t0[1] * t1[0]
        if abs(den) < 1e-9:
            return fallback
        u = ((b[0] - a[0]) * t1[1] - (b[1] - a[1]) * t1[0]) / den
        return (a[0] + t0[0] * u, a[1] + t0[1] * u)
    q0 = off[0][0]
    q3 = off[2][1]
    q1 = meet(off[0], off[1], off[0][1])
    q2 = meet(off[1], off[2], off[2][0])
    return q0, q1, q2, q3


def _split(p0, c1, c2, p3):
    m = lambda a, b: ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
    a, b, c = m(p0, c1), m(c1, c2), m(c2, p3)
    d, e = m(a, b), m(b, c)
    f = m(d, e)
    return (p0, a, d, f), (f, e, c, p3)


def _area(segs):
    pts = [p for s in segs for p in s[1:]]
    return sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1] for i in range(len(pts)))


def _reverse(segs):
    """A closed outline (M, then L/C, then Z) traced the other way."""
    nodes = [segs[0][1]]
    pieces = []
    for s in segs[1:]:
        if s[0] == 'Z':
            break
        pieces.append(s)
        nodes.append(s[-1])
    out = [('M', nodes[-1])]
    for i in range(len(pieces) - 1, -1, -1):
        s = pieces[i]
        out.append(('L', nodes[i]) if s[0] == 'L' else ('C', s[2], s[1], nodes[i]))
    return out + [('Z',)]


def stroke_curves(sub, width, join, miterlimit, cap):
    """Outline pieces (path segment lists) whose nonzero union is the stroke of
    one subpath, curves kept as curves: each line or cubic becomes a ribbon
    (its two offsets joined), each corner a bevel and, under the miter limit,
    a miter. Every piece is oriented the same way."""
    if cap != 'butt' or join != 'miter':
        raise Refused(f'stroke cap {cap} / join {join}')
    h = width / 2
    segs, cur, start, closed = [], None, None, False
    for s in sub:
        if s[0] == 'M':
            cur = start = s[1]
        elif s[0] == 'L':
            if math.dist(cur, s[1]) > 1e-9:
                segs.append(('L', cur, s[1]))
            cur = s[1]
        elif s[0] == 'C':
            if max(math.dist(cur, s[1]), math.dist(cur, s[2]), math.dist(cur, s[3])) > 1e-9:
                segs.append(('C', cur, s[1], s[2], s[3]))
            cur = s[3]
        elif s[0] == 'Z':
            closed = True
            if math.dist(cur, start) > 1e-9:
                segs.append(('L', cur, start))
            cur = start
    pieces, tangents = [], []
    for g in segs:
        if g[0] == 'L':
            t = _unit(g[2][0] - g[1][0], g[2][1] - g[1][1])
            n = (-t[1] * h, t[0] * h)
            a, b = g[1], g[2]
            pieces.append([('M', (a[0] + n[0], a[1] + n[1])), ('L', (b[0] + n[0], b[1] + n[1])),
                           ('L', (b[0] - n[0], b[1] - n[1])), ('L', (a[0] - n[0], a[1] - n[1])), ('Z',)])
            tangents.append((t, t))
        else:
            p0, c1, c2, p3 = g[1:]
            t0 = _unit(*[c - d for c, d in zip(next(q for q in (c1, c2, p3) if math.dist(q, p0) > 1e-9), p0)])
            t1 = _unit(*[c - d for c, d in zip(p3, next(q for q in (c2, c1, p0) if math.dist(q, p3) > 1e-9))])
            for part in _split(p0, c1, c2, p3):
                L = _offset_cubic(*part, h)
                R = _offset_cubic(*part, -h)
                pieces.append([('M', L[0]), ('C', L[1], L[2], L[3]), ('L', R[3]), ('C', R[2], R[1], R[0]), ('Z',)])
            tangents.append((t0, t1))
    out = [p if _area(p) >= 0 else _reverse(p) for p in pieces]
    joins = range(len(segs)) if closed else range(1, len(segs))
    for k in joins:
        if k == 0 and not closed:
            continue
        p = segs[k][1]
        d0, d1 = tangents[k - 1][1], tangents[k][0]
        cross = d0[0] * d1[1] - d0[1] * d1[0]
        dot = d0[0] * d1[0] + d0[1] * d1[1]
        turn = math.atan2(abs(cross), dot)
        if turn < 1e-9 or h * math.tan(min(turn, 3.1) / 2) < JOIN_GAP:
            continue
        n0, n1 = (-d0[1] * h, d0[0] * h), (-d1[1] * h, d1[0] * h)
        sgn = -1 if cross > 0 else 1
        o0 = (p[0] + sgn * n0[0], p[1] + sgn * n0[1])
        o1 = (p[0] + sgn * n1[0], p[1] + sgn * n1[1])
        polys = [ccw([p, o0, o1])]
        theta = math.pi - turn
        if theta > 1e-9 and 1 / math.sin(theta / 2) <= miterlimit:
            den = d0[0] * d1[1] - d0[1] * d1[0]
            if abs(den) > 1e-12:
                u = ((o1[0] - o0[0]) * d1[1] - (o1[1] - o0[1]) * d1[0]) / den
                tip = (o0[0] + d0[0] * u, o0[1] + d0[1] * u)
                polys.append(ccw([o0, tip, o1, p]))
        for poly in polys:
            out.append([('M', poly[0])] + [('L', q) for q in poly[1:]] + [('Z',)])
    return out


# ---- text as outlines -------------------------------------------------------
_fonts = {}


def text_outline(s, x, y, size, bold):
    from fontTools.pens.recordingPen import RecordingPen
    from fontTools.ttLib import TTFont
    path = HEROS_BOLD if bold else HEROS_REGULAR
    if path not in _fonts:
        _fonts[path] = TTFont(str(path))
    font = _fonts[path]
    gs = font.getGlyphSet()
    cmap = font.getBestCmap()
    k = size / font['head'].unitsPerEm
    segs, pen_x = [], x
    for ch in s:
        name = cmap.get(ord(ch))
        if name is None:
            raise Refused(f'TeX Gyre Heros has no glyph for {ch!r}')
        rec = RecordingPen()
        gs[name].draw(rec)

        def P(pt):
            return (pen_x + pt[0] * k, y - pt[1] * k)
        last = None
        for op, args in rec.value:
            if op == 'moveTo':
                last = P(args[0])
                segs.append(('M', last))
            elif op == 'lineTo':
                last = P(args[0])
                segs.append(('L', last))
            elif op == 'curveTo':
                for i in range(0, len(args) - 2, 3):  # CFF curves are plain cubics
                    segs.append(('C', P(args[i]), P(args[i + 1]), P(args[i + 2])))
                    last = P(args[i + 2])
                if len(args) % 3:
                    raise Refused('implied curve points')
            elif op == 'qCurveTo':
                raise Refused('quadratic outline')
            elif op in ('closePath', 'endPath'):
                segs.append(('Z',))
        pen_x += gs[name].width * k
    return segs


# ---- the SVG walk -----------------------------------------------------------
INHERIT = ('fill', 'fill-rule', 'stroke', 'stroke-width', 'stroke-linecap', 'stroke-linejoin',
           'stroke-miterlimit', 'stroke-dasharray', 'stroke-dashoffset', 'fill-opacity', 'stroke-opacity',
           'font-size', 'font-weight', 'visibility')
DEFAULTS = {'fill': '#000000', 'fill-rule': 'nonzero', 'stroke': 'none', 'stroke-width': '1',
            'stroke-linecap': 'butt', 'stroke-linejoin': 'miter', 'stroke-miterlimit': '4',
            'stroke-dasharray': 'none', 'stroke-dashoffset': '0', 'fill-opacity': '1', 'stroke-opacity': '1',
            'font-size': '16', 'font-weight': 'normal', 'visibility': 'visible'}


def style_of(e, parent):
    st = dict(parent)
    for k in INHERIT + ('opacity', 'display'):
        if e.get(k) is not None:
            st[k] = e.get(k).strip()
    for kv in (e.get('style') or '').split(';'):
        if ':' in kv:
            k, v = kv.split(':', 1)
            st[k.strip()] = v.strip()
    return st


def colour(v):
    v = v.strip().lower()
    if v in ('none', ''):
        return None
    if v == 'black':
        return 0xff000000
    if re.fullmatch(r'#[0-9a-f]{6}', v):
        return 0xff000000 | int(v[1:], 16)
    if re.fullmatch(r'#[0-9a-f]{3}', v):
        return 0xff000000 | int(''.join(c * 2 for c in v[1:]), 16)
    raise Refused(f'colour {v}')


def bbox(points):
    xs = [p[0] for p in points]
    ys = [p[1] for p in points]
    return min(xs), min(ys), max(xs), max(ys)


def seg_points(segs):
    return [p for s in segs for p in s[1:]]


class Walk:
    def __init__(self, path):
        self.root = etree.parse(str(path)).getroot()
        self.ids = {e.get('id'): e for e in self.root.iter() if isinstance(e.tag, str) and e.get('id')}
        vb = [float(v) for v in re.split(r'[\s,]+', self.root.get('viewBox').strip())]
        if vb[0] or vb[1]:
            raise Refused('viewBox origin')
        self.width, self.height = vb[2], vb[3]
        self.shapes = []      # (colour, rule, segs) in viewBox units; strokes as outlines
        self.cairo_ops = []   # the same drawing with real strokes, for the preview cross-check
        self.clips_checked = 0
        self.texts = []
        self.walk(self.root, ID, dict(DEFAULTS), [])

    def clip_rects(self, ref, ctm):
        """A clip-path reference -> its rectangle in device (viewBox) space."""
        m = re.fullmatch(r'url\(#([^)]+)\)', ref.strip())
        cp = self.ids.get(m.group(1)) if m else None
        if cp is None or cp.tag != NS + 'clipPath' or cp.get('clipPathUnits', 'userSpaceOnUse') != 'userSpaceOnUse':
            raise Refused(f'clip-path {ref}')
        rects = []
        for p in cp.iter(NS + 'path'):
            t = ctm
            chain = []
            q = p
            while q is not cp:
                chain.append(q)
                q = q.getparent()
            for q in reversed(chain):
                t = mul(t, parse_transform(q.get('transform')))
            segs = parse_path(p.get('d'))
            pts = [apply(t, pt) for pt in seg_points(segs)]
            # A rectangle: four corners on two xs and two ys.
            if len({round(x, 6) for x, _ in pts}) > 2 or len({round(y, 6) for _, y in pts}) > 2:
                raise Refused(f'clip path {cp.get("id")} is not an axis-aligned rectangle')
            rects.append(bbox(pts))
        if len(rects) != 1:
            raise Refused(f'clip path {cp.get("id")} has {len(rects)} parts')
        return rects[0]

    def walk(self, e, ctm, st, clips):
        if not isinstance(e.tag, str):
            return
        tag = e.tag.replace(NS, '')
        if tag in ('defs', 'clipPath', 'metadata', 'title', 'desc') or not e.tag.startswith(NS):
            return
        st = style_of(e, st)
        if st.get('display') == 'none':
            return
        for k in ('opacity',):
            if float(st.get(k, '1')) != 1:
                raise Refused(f'{k} {st[k]} on {e.get("id")}')
        ctm = mul(ctm, parse_transform(e.get('transform')))
        if e.get('clip-path'):
            clips = clips + [self.clip_rects(e.get('clip-path'), ctm)]
        if tag in ('svg', 'g'):
            for c in e:
                self.walk(c, ctm, st, clips)
        elif tag == 'path':
            self.draw(e, parse_path(e.get('d', '')), ctm, st, clips)
        elif tag == 'text':
            spans = [t for t in e.iter(NS + 'tspan')] or [e]
            for t in spans:
                s = ''.join(t.itertext()).strip() if t is e else (t.text or '').strip()
                if not s:
                    continue
                tst = style_of(t, st) if t is not e else st
                if 'Helvetica' not in tst.get('font-family', 'Helvetica'):
                    raise Refused(f'font {tst.get("font-family")}')
                size = float(tst['font-size'].replace('px', ''))
                if tst.get('text-anchor', 'start') != 'start':
                    raise Refused('text-anchor')
                x, y = float(t.get('x', e.get('x'))), float(t.get('y', e.get('y')))
                segs = text_outline(s, x, y, size, tst.get('font-weight') in ('bold', '700'))
                self.texts.append((s, x, y, size))
                self.draw(e, segs, ctm, dict(tst, stroke='none'), clips)
        elif tag == 'tspan':
            pass
        else:
            raise Refused(f'element {tag}')

    def draw(self, e, segs, ctm, st, clips):
        if st.get('visibility') == 'hidden':
            return
        fill = colour(st['fill'])
        stroke = colour(st['stroke'])
        for k in ('fill-opacity', 'stroke-opacity'):
            if float(st[k]) != 1:
                raise Refused(f'{k} on {e.get("id")}')
        subs = subpaths(segs)
        if not subs:
            return
        dev_pts = []
        if fill is not None:
            dsegs = [tuple([s[0]] + [apply(ctm, p) for p in s[1:]]) for sub in subs for s in sub]
            # Every subpath of a fill is closed for filling.
            closed = []
            for sub in subs:
                closed += [tuple([s[0]] + [apply(ctm, p) for p in s[1:]]) for s in sub if s[0] != 'Z'] + [('Z',)]
            self.shapes.append((fill, st['fill-rule'], closed))
            dev_pts += seg_points(dsegs)
            self.cairo_ops.append(('fill', fill, st['fill-rule'], closed))
        if stroke is not None:
            width = float(st['stroke-width'].replace('px', ''))
            pattern = [] if st['stroke-dasharray'] in ('none', '') else \
                [float(v) for v in re.split(r'[\s,]+', st['stroke-dasharray'].strip()) if v]
            scale = math.sqrt(abs(ctm[0] * ctm[3] - ctm[1] * ctm[2])) or 1
            pieces = []
            for sub in subs:
                if pattern:  # dashes: along the flattened path
                    pts, closed = flatten(sub, FLAT / scale)
                    for run, rclosed in dash(pts, closed, pattern, float(st['stroke-dashoffset'])):
                        for poly in stroke_outline(run, rclosed, width, st['stroke-linejoin'],
                                                   float(st['stroke-miterlimit']), st['stroke-linecap']):
                            pieces.append([('M', poly[0])] + [('L', q) for q in poly[1:]] + [('Z',)])
                else:
                    pieces += stroke_curves(sub, width, st['stroke-linejoin'], float(st['stroke-miterlimit']),
                                            st['stroke-linecap'])
            out = []
            for piece in pieces:
                out += [tuple([g[0]] + [apply(ctm, q) for q in g[1:]]) for g in piece]
            if out:
                self.shapes.append((stroke, 'nonzero', out))
                dev_pts += seg_points(out)
            self.cairo_ops.append(('stroke', stroke, ctm, subs, width, pattern, st))
        # Clips are dropped only when they hold the whole drawing they clip.
        if dev_pts and clips:
            x0, y0, x1, y1 = bbox(dev_pts)
            for cx0, cy0, cx1, cy1 in clips:
                if x0 < cx0 - 1e-6 or y0 < cy0 - 1e-6 or x1 > cx1 + 1e-6 or y1 > cy1 + 1e-6:
                    raise Refused(f'{e.get("id")} reaches outside its clip path')
                self.clips_checked += 1


# ---- output -----------------------------------------------------------------
def encode(shapes):
    """-> (colours, shape table rows, ops bytes, int16 coordinates)."""
    colours, rows, ops, xy = [], [], [], []
    for col, rule, segs in shapes:
        if col not in colours:
            colours.append(col)
        for s in segs:
            ops.append({'M': 0, 'L': 1, 'C': 2, 'Z': 3}[s[0]])
            for p in s[1:]:
                for v in p:
                    q = round(v * UNIT)
                    if not -32768 <= q <= 32767:
                        raise Refused('coordinate out of range')
                    xy.append(q)
        rows.append((colours.index(col), 1 if rule == 'evenodd' else 0, len(ops), len(xy)))
    return colours, rows, ops, xy


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def emit(write=True):
    parts, table = [], []

    def one(model, shapes, width, height, comment, note):
        """Emit one label's art (shapes) into parts and its table row."""
        colours, rows, ops, xy = encode(shapes)
        name = 'art_' + model.replace('-', '_')
        parts.append(comment + f'{len(shapes)} shapes, {len(ops)} path commands. */\n')
        parts.append(f'static const uint32_t {name}_colours[] = {{{", ".join(f"0x{c:08x}u" for c in colours)}}};\n')
        parts.append(f'static const np_back_art_shape {name}_shapes[] = {{\n' +
                     ',\n'.join('  {%d, %d, %d, %d}' % r for r in rows) + '\n};\n')
        parts.append(f'static const uint8_t {name}_ops[] = {{\n' +
                     ',\n'.join('  ' + ','.join(str(v) for v in ops[i:i + 40]) for i in range(0, len(ops), 40)) + '\n};\n')
        parts.append(f'static const int16_t {name}_xy[] = {{\n' +
                     ',\n'.join('  ' + ','.join(str(v) for v in xy[i:i + 20]) for i in range(0, len(xy), 20)) + '\n};\n\n')
        x0, y0, x1, y1 = bbox([p for _, _, segs in shapes for p in seg_points(segs)])
        # the ink bounds, printed to 3 decimals and kept inside the size as printed (a maximum
        # that rounds up past the 6-figure size would put the art outside its own viewBox)
        x1p = math.floor(min(x1, float(f'{width:g}')) * 1000) / 1000     # floored: a maximum never prints past the size
        y1p = math.floor(min(y1, float(f'{height:g}')) * 1000) / 1000
        x0, y0 = max(0.0, round(x0, 3)), max(0.0, round(y0, 3))   # float dust below 0 prints as -0.000
        table.append(f'  {{"{model}", {width:g}, {height:g}, {x0:.3f}, {y0:.3f}, {x1p:.3f}, {y1p:.3f}, {len(rows)},\n'
                     f'   {name}_colours, {name}_shapes, {name}_ops, {name}_xy}}')
        return len(ops), len(xy), len(colours)

    for model, path in LABELS:
        w = Walk(path)
        rel = path.relative_to(ROOT)
        comment = (f'/* {rel}: sha256 {sha256(path)}\n'
                   f' * {w.clips_checked} clip checks passed; text set as outlines: '
                   f'{", ".join(repr(t[0]) for t in w.texts) or "none"}. Landscape: ')
        ops, xy, colours = one(model, w.shapes, w.width, w.height, comment, None)
        print(f'{model}: {rel} {w.width:g}x{w.height:g}, {len(w.shapes)} shapes, {ops} commands, '
              f'{xy} coordinates, {colours} colours, {w.clips_checked} clip checks')
        # The portrait label: the same art, regions stacked.
        pshapes, pw, ph = portrait(w)
        comment = (f'/* {rel} portrait (the regions of the landscape label stacked for a tall\n'
                   f' * window): ')
        ops, xy, colours = one(model + '-portrait', pshapes, pw, ph, comment, None)
        print(f'{model}-portrait: {pw:.1f}x{ph:.1f}, {len(pshapes)} shapes, {ops} commands, {xy} coordinates')
    out = ('/* Generated by tools/back_art.py; do not edit.\n'
           ' * The drawn Voyager back labels as filled paths (see native/back_art.h).\n'
           ' * Sources and provenance: third_party/back-labels/README.md and\n'
           ' * native/back_labels/README.md. */\n'
           '#include "back_art.h"\n\n' + ''.join(parts) +
           f'const np_back_art np_back_art_labels[] = {{\n' + ',\n'.join(table) + '\n};\n'
           f'const size_t np_back_art_label_count = {len(table)};\n')
    if not write:
        return out
    (ROOT / 'native/back_art.c').write_text(out)


def preview(outdir):
    """Two renders per label: cairo's own strokes (reference) and the filled outlines this tool emits."""
    import cairo
    outdir = Path(outdir)
    outdir.mkdir(parents=True, exist_ok=True)
    k = 8
    for model, path in LABELS:
        w = Walk(path)
        for kind in ('cairo', 'fills'):
            surf = cairo.ImageSurface(cairo.FORMAT_RGB24, int(round(w.width * k)), int(round(w.height * k)))
            cr = cairo.Context(surf)
            cr.set_source_rgb(1, 1, 1)
            cr.paint()
            cr.scale(k, k)

            def trace(segs):
                for s in segs:
                    if s[0] == 'M':
                        cr.move_to(*s[1])
                    elif s[0] == 'L':
                        cr.line_to(*s[1])
                    elif s[0] == 'C':
                        cr.curve_to(*s[1], *s[2], *s[3])
                    else:
                        cr.close_path()

            def rgb(c):
                cr.set_source_rgb(((c >> 16) & 255) / 255, ((c >> 8) & 255) / 255, (c & 255) / 255)
            if kind == 'fills':
                for col, rule, segs in w.shapes:
                    cr.new_path()
                    trace(segs)
                    cr.set_fill_rule(cairo.FILL_RULE_EVEN_ODD if rule == 'evenodd' else cairo.FILL_RULE_WINDING)
                    rgb(col)
                    cr.fill()
            else:
                for op in w.cairo_ops:
                    cr.new_path()
                    if op[0] == 'fill':
                        trace(op[3])
                        cr.set_fill_rule(cairo.FILL_RULE_EVEN_ODD if op[2] == 'evenodd' else cairo.FILL_RULE_WINDING)
                        rgb(op[1])
                        cr.fill()
                    else:
                        _, col, ctm, subs, width, pattern, st = op
                        cr.save()
                        cr.transform(cairo.Matrix(*ctm))
                        for sub in subs:
                            trace(sub)
                        cr.restore()
                        cr.save()
                        cr.transform(cairo.Matrix(*ctm))
                        cr.set_line_width(width)
                        cr.set_miter_limit(float(st['stroke-miterlimit']))
                        cr.set_line_cap(cairo.LINE_CAP_BUTT)
                        cr.set_line_join(cairo.LINE_JOIN_MITER)
                        cr.set_dash(pattern, float(st['stroke-dashoffset']))
                        rgb(col)
                        cr.stroke()
                        cr.restore()
            surf.write_to_png(str(outdir / f'{model}-{kind}.png'))
        print(model, 'texts', w.texts)


if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == 'emit':
        emit()
    elif len(sys.argv) > 1 and sys.argv[1] == 'check':
        if emit(write=False) != (ROOT / 'native/back_art.c').read_text():
            sys.exit('native/back_art.c is not what tools/back_art.py makes from the drawings: run emit')
        print('PASS native/back_art.c matches the back-label drawings')
    elif len(sys.argv) > 2 and sys.argv[1] == 'preview':
        preview(sys.argv[2])
    else:
        sys.exit(__doc__)
