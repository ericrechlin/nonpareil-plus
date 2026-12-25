#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Trace a printed logo from a scan into a few smooth cubic curves (the Laitram XQ2's "XQ").

    python3 tools/trace_logo.py SCAN X0 Y0 X1 Y1 [--rotate DEG] [--level V] [--tolerance PX]

The box (scan pixels, after the rotation) holds the logo, dark ink on a light ground. The ink is
found where a pixel's brightest channel is below --level (between the ink's and the ground's), on
the scan enlarged 4x with bicubic resampling for a boundary finer than the scan's pixels. Specks of
dust (whiter than the colored ground) take the median of the pixels around them first. Each
outline is followed along its pixel edges, then:

  - smoothed (a Gaussian along the outline, --smooth scan pixels), which takes out the scan's
    grain and the printing's ripples;
  - cut at its corners, where the outline turns by more than 50 degrees within 3 scan pixels;
  - fitted between corners with as few cubic Beziers as keep within --tolerance scan pixels
    of it (Schneider's algorithm, "An Algorithm for Automatically Fitting Digitized Curves",
    Graphics Gems, 1990): a curve is split only where one cannot follow the outline.

Prints JSON: where the logo is (left_px, top_px and height_px, in the rotated scan), and the contours
in logo units, the logo's height 1, x from its left edge and y down from
its top; each contour a start point and its segments, a segment [x, y] (a straight line) or
[c1x, c1y, c2x, c2y, x, y] (a cubic). Holes wind the other way from outlines, so the result fills
with the non-zero rule. tools/overlay_boards/*.json hold the result, so no generator reads a scan.
"""
import argparse
import json
import math
import sys

import numpy as np
from PIL import Image

UP = 4                     # the enlargement the outline is followed at
CORNER_TURN = 50           # degrees
CORNER_SPAN = 3.0          # scan pixels, each side of a point
DUST = 170                 # a pixel whose every channel is brighter: dust (the grounds are colored)


def ink_mask(path, box, rotate, level):
    im = Image.open(path).convert('RGB')
    if rotate:
        im = im.rotate(rotate, resample=Image.BICUBIC, fillcolor=(255, 255, 255))
    rgb = np.asarray(im.crop(box)).astype(float)
    v = rgb.max(2)
    dust = rgb.min(2) > DUST                        # whiter than the ground: dust on the scanner
    h, w = v.shape
    for y, x in zip(*np.nonzero(dust)):             # the median of what is around it, dust left out
        y0, y1, x0, x1 = max(y - 5, 0), min(y + 6, h), max(x - 5, 0), min(x + 6, w)
        around = v[y0:y1, x0:x1][~dust[y0:y1, x0:x1]]
        if around.size:
            v[y, x] = np.median(around)
    small = Image.fromarray(v.astype(np.uint8))
    big = np.asarray(small.resize((w * UP, h * UP), Image.BICUBIC))
    return big < level


def components(mask):
    """8-connected components: a label image and the labels' sizes."""
    lab = np.zeros(mask.shape, np.int32)
    sizes = [0]
    h, w = mask.shape
    for y0, x0 in zip(*np.nonzero(mask)):
        if lab[y0, x0]:
            continue
        n = len(sizes)
        lab[y0, x0] = n
        stack, size = [(y0, x0)], 0
        while stack:
            y, x = stack.pop()
            size += 1
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    yy, xx = y + dy, x + dx
                    if 0 <= yy < h and 0 <= xx < w and mask[yy, xx] and not lab[yy, xx]:
                        lab[yy, xx] = n
                        stack.append((yy, xx))
        sizes.append(size)
    return lab, sizes


def clean(mask):
    """The ink's largest parts, with specks of dust and grain (in the ink or the ground) taken out."""
    lab, sizes = components(mask)
    big = max(sizes)
    keep = [i for i, s in enumerate(sizes) if i and s > big * 0.02]
    ink = np.isin(lab, keep)
    lab, sizes = components(~ink)                  # the ground, and the holes in the ink
    big = max(sizes)
    small = [i for i, s in enumerate(sizes) if i and s < big * 0.02 and s < (UP * 6) ** 2]
    return ink | np.isin(lab, small)


def edge_loops(mask):
    """The ink's outlines along pixel edges, the ink on each edge's right (image y down), so an
    outline runs clockwise on screen and a hole anticlockwise."""
    h, w = mask.shape
    m = np.pad(mask, 1)
    nxt = {}
    for y, x in zip(*np.nonzero(m)):
        if not m[y - 1, x]:
            nxt.setdefault((x, y), []).append((x + 1, y))           # top edge, left to right
        if not m[y, x + 1]:
            nxt.setdefault((x + 1, y), []).append((x + 1, y + 1))   # right edge, down
        if not m[y + 1, x]:
            nxt.setdefault((x + 1, y + 1), []).append((x, y + 1))   # bottom edge, right to left
        if not m[y, x - 1]:
            nxt.setdefault((x, y + 1), []).append((x, y))           # left edge, up
    loops = []
    while nxt:
        start = next(iter(nxt))
        loop, p, prev = [], start, None
        while True:
            outs = nxt[p]
            if len(outs) == 1:
                q = outs[0]
            else:                                   # two ink pixels touch at a corner: turn right
                d = (p[0] - prev[0], p[1] - prev[1])
                right = (-d[1], d[0])
                q = next((o for o in outs if (o[0] - p[0], o[1] - p[1]) == right), outs[0])
            outs.remove(q)
            if not outs:
                del nxt[p]
            loop.append(p)
            prev, p = p, q
            if p == start:                          # a pinch point may close a loop early: its
                break                               # other edges start a loop of their own
        loops.append(np.array(loop, float) - 1)     # the padding
    return loops


def resample(loop, step):
    """Points every step along a closed polyline."""
    pts = np.vstack([loop, loop[:1]])
    seg = np.hypot(*np.diff(pts, axis=0).T)
    s = np.concatenate([[0], np.cumsum(seg)])
    n = max(int(s[-1] / step), 8)
    t = np.linspace(0, s[-1], n, endpoint=False)
    return np.column_stack([np.interp(t, s, pts[:, 0]), np.interp(t, s, pts[:, 1])])


def smooth(pts, sigma):
    n = len(pts)
    r = int(3 * sigma) + 1
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    k /= k.sum()
    out = np.zeros_like(pts)
    for i, w in zip(range(-r, r + 1), k):
        out += w * np.roll(pts, -i, axis=0)
    return out


def corners(pts, span):
    """Indices where the outline turns sharply: the sharpest point of each sharp turn."""
    n = len(pts)
    turn = np.zeros(n)
    for i in range(n):
        a, b, c = pts[i - span], pts[i], pts[(i + span) % n]
        u, v = b - a, c - b
        turn[i] = abs(math.degrees(math.atan2(u[0] * v[1] - u[1] * v[0], u @ v)))
    out = []
    for i in range(n):
        if turn[i] > CORNER_TURN and all(turn[i] >= turn[(i + j) % n] for j in range(-span, span + 1)):
            if not out or i - out[-1] > span:
                out.append(i)
    return out


# Schneider's fit.
def bezier(ctrl, t):
    t = np.asarray(t)[:, None]
    mt = 1 - t
    return mt ** 3 * ctrl[0] + 3 * mt * mt * t * ctrl[1] + 3 * mt * t * t * ctrl[2] + t ** 3 * ctrl[3]


def bezier_d1(ctrl, t):
    t = np.asarray(t)[:, None]
    mt = 1 - t
    return 3 * (mt * mt * (ctrl[1] - ctrl[0]) + 2 * mt * t * (ctrl[2] - ctrl[1]) + t * t * (ctrl[3] - ctrl[2]))


def bezier_d2(ctrl, t):
    t = np.asarray(t)[:, None]
    return 6 * ((1 - t) * (ctrl[2] - 2 * ctrl[1] + ctrl[0]) + t * (ctrl[3] - 2 * ctrl[2] + ctrl[1]))


def chord_params(pts):
    d = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(pts, axis=0).T))])
    return d / d[-1]


def generate(pts, u, t1, t2):
    p0, p3 = pts[0], pts[-1]
    a1, a2 = np.outer(3 * (1 - u) ** 2 * u, t1), np.outer(3 * (1 - u) * u * u, t2)
    c = np.array([[np.sum(a1 * a1), np.sum(a1 * a2)], [np.sum(a1 * a2), np.sum(a2 * a2)]])
    base = np.outer((1 - u) ** 3 + 3 * (1 - u) ** 2 * u, p0) + np.outer(3 * (1 - u) * u * u + u ** 3, p3)
    tmp = pts - base
    x = np.array([np.sum(a1 * tmp), np.sum(a2 * tmp)])
    det = c[0, 0] * c[1, 1] - c[0, 1] * c[1, 0]
    seg = np.hypot(*(p3 - p0))
    if abs(det) > 1e-12:
        al1 = (x[0] * c[1, 1] - x[1] * c[0, 1]) / det
        al2 = (c[0, 0] * x[1] - c[1, 0] * x[0]) / det
    else:
        al1 = al2 = seg / 3
    if al1 < seg * 1e-3 or al2 < seg * 1e-3:
        al1 = al2 = seg / 3
    return np.array([p0, p0 + t1 * al1, p3 + t2 * al2, p3])


def reparam(ctrl, pts, u):
    q, q1, q2 = bezier(ctrl, u), bezier_d1(ctrl, u), bezier_d2(ctrl, u)
    num = np.sum((q - pts) * q1, axis=1)
    den = np.sum(q1 * q1, axis=1) + np.sum((q - pts) * q2, axis=1)
    out = u - np.where(np.abs(den) > 1e-12, num / np.where(den == 0, 1, den), 0)
    return np.clip(out, 0, 1)


def worst(ctrl, pts, u):
    d = np.hypot(*(bezier(ctrl, u) - pts).T)
    i = int(np.argmax(d[1:-1])) + 1 if len(d) > 2 else 0
    return d[i], i


def unit(v):
    n = np.hypot(*v)
    return v / n if n else v


def fit(pts, t1, t2, tol):
    """Cubics through pts from tangent t1 to t2 (t2 points back along the curve)."""
    if len(pts) == 2:
        d = np.hypot(*(pts[1] - pts[0])) / 3
        return [np.array([pts[0], pts[0] + t1 * d, pts[1] + t2 * d, pts[1]])]
    u = chord_params(pts)
    ctrl = generate(pts, u, t1, t2)
    err, split = worst(ctrl, pts, u)
    if err < tol:
        return [ctrl]
    if err < tol * 4:
        for _ in range(20):
            u = reparam(ctrl, pts, u)
            ctrl = generate(pts, u, t1, t2)
            err, split = worst(ctrl, pts, u)
            if err < tol:
                return [ctrl]
    split = min(max(split, 1), len(pts) - 2)
    tc = unit(pts[split - 1] - pts[split + 1])
    return fit(pts[:split + 1], t1, tc, tol) + fit(pts[split:], -tc, t2, tol)


def end_tangent(pts, n=4):
    return unit(pts[min(n, len(pts) - 1)] - pts[0])


def trace_loop(loop, tol, sigma):
    step = 0.5 * UP                               # half a scan pixel
    raw = resample(loop, step)
    pts = smooth(raw, sigma * UP / step)
    span = int(CORNER_SPAN * UP / step)
    cut = corners(pts, span)
    curves = []
    if not cut:                                     # no corner: start at the leftmost point
        i = int(np.argmin(pts[:, 0]))
        pts = np.roll(pts, -i, axis=0)
        closed = np.vstack([pts, pts[:1]])
        t = unit(pts[-1] - pts[1])
        half = len(pts) // 2
        th = unit(closed[half - 1] - closed[half + 1])
        curves += fit(closed[:half + 1], -t, th, tol)
        curves += fit(closed[half:], -th, t, tol)
        return curves
    pts = np.roll(pts, -cut[0], axis=0)
    cut = [c - cut[0] for c in cut] + [len(pts)]
    closed = np.vstack([pts, pts[:1]])
    for a, b in zip(cut, cut[1:]):
        piece = closed[a:b + 1]
        curves += fit(piece, end_tangent(piece), end_tangent(piece[::-1]), tol)
    return curves


def straight(ctrl, tol):
    """A cubic that keeps within tol of its chord, controls between its ends: a line."""
    p0, p3 = ctrl[0], ctrl[3]
    d = p3 - p0
    n = np.hypot(*d)
    if n == 0:
        return True
    for c in ctrl[1:3]:
        t = (c - p0) @ d / (n * n)
        if not -0.05 <= t <= 1.05 or abs((c - p0)[0] * d[1] - (c - p0)[1] * d[0]) / n > tol:
            return False
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('scan')
    ap.add_argument('box', type=int, nargs=4)
    ap.add_argument('--rotate', type=float, default=0)
    ap.add_argument('--level', type=int, default=110)
    ap.add_argument('--tolerance', type=float, default=1.0, help='scan pixels')
    ap.add_argument('--smooth', type=float, default=1.0, help='the smoothing, scan pixels')
    a = ap.parse_args()
    mask = clean(ink_mask(a.scan, a.box, a.rotate, a.level))
    loops = edge_loops(mask)
    traced = [trace_loop(lp, a.tolerance * UP, a.smooth) for lp in loops]
    allp = np.vstack([c.reshape(-1, 2) for curves in traced for c in curves])
    x0, y0 = allp[:, 0].min(), allp[:, 1].min()
    ys = np.vstack([lp for lp in loops])
    top, bottom, left = ys[:, 1].min(), ys[:, 1].max(), ys[:, 0].min()
    height = bottom - top
    out = []
    for curves in traced:
        def p(v):
            return [round((v[0] - left) / height, 4), round((v[1] - top) / height, 4)]
        segs = []
        for c in curves:
            segs.append(p(c[3]) if straight(c, a.tolerance * UP * 0.5) else p(c[1]) + p(c[2]) + p(c[3]))
        out.append({'start': p(curves[0][0]), 'segments': segs})
    n = sum(len(c['segments']) for c in out)
    print(json.dumps({'box': a.box, 'rotate': a.rotate, 'level': a.level, 'tolerance': a.tolerance,
                      'smooth': a.smooth,
                      'left_px': round(a.box[0] + left / UP, 2), 'top_px': round(a.box[1] + top / UP, 2),
                      'height_px': round(height / UP, 2), 'width': round((ys[:, 0].max() - left) / height, 4),
                      'contours': out}, indent=None))
    print(f'{len(out)} contours, {n} segments', file=sys.stderr)


if __name__ == '__main__':
    main()
