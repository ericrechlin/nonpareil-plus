# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-01's LED digit, colon and point: the geometry of the stock skin's
segment chart (tools/make_hp01_skin.py); the Default face has the same.

Measured on the photograph of a lit HP-01 (MoHPC,
https://i.redd.it/07dcd628m9sa1.jpg, SHA-256
9d50af361f0148969f2694343cd21991acd9f9530fcda7154b4f4a7d4e3323ad, reference
only, not in the repository; "03:00:25", three zeros measured at half
intensity), in digit heights:
- the digit 0.61 wide (outside the strokes), slanted 0.15 (its top that much
  right of its bottom), from one cell to the next 1.40;
- strokes thin and even: the verticals 0.075 across, the bars 0.08 high,
  meeting in sharp corners (mitred here, a hairline apart: native/face.c
  gives a pixel two segments share to the lower one, so they must not
  overlap);
- the colon two round dots 0.19 across, centred 0.21 and 0.78 down (the
  photograph's 0.20, lowered to clear the top bar); the core lights the lower
  dot (o, bit 14) for a point and both for a colon (the HP-01
  Owner's Guide p. 12, "6:30 00.").
tests/test_face_rules_fonts.py hp01-display measures both skins against these.
"""
import math

WIDTH, SLANT, PITCH = 0.61, 0.15, 1.40
STROKE, BAR = 0.075, 0.08
GAP = 0.006
DOT, DOT_UPPER, DOT_LOWER = 0.19, 0.21, 0.78


def _inset(poly, d):
    """Every edge of a convex polygon moved inward by d."""
    n = len(poly)
    area = sum(poly[i][0] * poly[(i + 1) % n][1] - poly[(i + 1) % n][0] * poly[i][1] for i in range(n))
    sgn = 1 if area > 0 else -1
    lines = []
    for i in range(n):
        (x0, y0), (x1, y1) = poly[i], poly[(i + 1) % n]
        ex, ey = x1 - x0, y1 - y0
        L = math.hypot(ex, ey)
        lines.append((x0 - ey / L * sgn * d, y0 + ex / L * sgn * d, ex, ey))
    out = []
    for i in range(n):
        ax, ay, adx, ady = lines[i - 1]
        bx, by, bdx, bdy = lines[i]
        t = ((bx - ax) * bdy - (by - ay) * bdx) / (adx * bdy - ady * bdx)
        out.append((ax + adx * t, ay + ady * t))
    return out


def segments():
    """Segment letter -> polygon in digit units: x from the digit's bottom-left
    corner, y down from its top, the digit 1 high and WIDTH + SLANT wide."""
    W, T, B, m = WIDTH, STROKE, BAR, 0.5
    raw = {
        'a': [(0, 0), (W, 0), (W - T, B), (T, B)],
        'b': [(W, 0), (W, m), (W - T, m), (W - T, B)],
        'c': [(W, m), (W, 1), (W - T, 1 - B), (W - T, m)],
        'd': [(T, 1 - B), (W - T, 1 - B), (W, 1), (0, 1)],
        'e': [(0, m), (T, m), (T, 1 - B), (0, 1)],
        'f': [(0, 0), (T, B), (T, m), (0, m)],
        'g': [(T, m - B / 2), (W - T, m - B / 2), (W - T, m + B / 2), (T, m + B / 2)],
    }
    out = {k: [(x + SLANT * (1 - y), y) for x, y in _inset(p, GAP / 2)] for k, p in raw.items()}
    for k, cy in (('o', DOT_LOWER), ('q', DOT_UPPER)):
        r, cx = DOT / 2, W / 2 + SLANT * (1 - cy)
        out[k] = [(cx + r * math.cos(i * math.pi / 6), cy + r * math.sin(i * math.pi / 6)) for i in range(12)]
    return out


def placed(height, cell_w, cell_h):
    """The segments in a cell cell_w x cell_h (any unit), the digit height
    high, centred in the cell."""
    left = (cell_w - (WIDTH + SLANT) * height) / 2
    top = (cell_h - height) / 2
    return {k: [(left + x * height, top + y * height) for x, y in p] for k, p in segments().items()}
