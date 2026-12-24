#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Card labels printed as diagrams, drawn instead of traced.

A block's `diagram: NAME` line makes tools/card_vector.py measure write the
side's `graphic: title white PATH` from the drawing named here instead of
tracing the scan. The drawing is measured on a scan, not traced: the scan
gives the shape's corners, its stroke and where each letter stands, and the
drawing is made of straight strokes and the card's own font (TeX Gyre Heros
Bold, as native/card_fonts.c), at a size chosen for the card.

    python3 tools/card_diagrams.py NAME OUT.svg   # preview one drawing

Needs fontTools.
"""
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FONT = ROOT / 'third_party/tex-gyre-heros/texgyreheros-bold.otf'
UNIT = 10000                 # card units: 1/10000 of the card's width (card_vector.py UNIT)

# SD-07A, Triangle Solutions: the triangle printed in the title area, measured
# on 600 dpi scan of the card (320 x 129 px, sha256 6f473615...;
# not committed). Scan pixels; the card is 71 mm, so 600 dpi is
# 10000 / (71 / 25.4 * 600) = 5.962 card units a pixel.
SD07 = {
    'px': 10000 / (71 / 25.4 * 600),
    # The stroke's centre line, corners A3 (left), A1 (top), A2 (right), fitted to
    # the edges of the ink and of the hole; the stroke is 6.0 px on every side, and
    # the printed sharp corner at A3 ends where the ink ends, at x = 76.
    'corners': ((88.12, 79.79), (219.96, 39.52), (260.06, 80.60)),
    'stroke': 6.0,
    'tip_x': 76.0,
    # Each label, by the corner or side it names: its glyphs' ink boxes (x0, y0, x1, y1).
    # The digits are printed nearly as tall as the letters, dropped half a capital.
    'labels': (
        ('A1', ('corner', 1), (('A', (212, 18, 224, 33)), ('1', (228, 24, 233, 39))))
        , ('A2', ('corner', 2), (('A', (270, 73, 283, 89)), ('2', (287, 81, 297, 97))))
        , ('A3', ('corner', 0), (('A', (39, 73, 52, 88)), ('3', (56, 81, 67, 97))))
        , ('S1', ('side', 0, 1), (('S', (135, 30, 148, 47)), ('1', (152, 38, 157, 52))))
        , ('S2', ('side', 1, 2), (('S', (244, 40, 256, 57)), ('2', (259, 48, 270, 64))))
        , ('S3', ('side', 2, 0), (('S', (175, 85, 187, 102)), ('3', (190, 92, 200, 109))))),
}

# On the card ("close to double its current height and still fit"):
# the triangle twice its printed size; the letters, their distances from it and the
# stroke 1.5 times theirs, so the drawing (937 units tall) fits between the top edge
# and the label row, ending above the band the scan check reads as that row (0.70 of
# the card's height). Centred across where the card prints it; `centre` is in the
# template's coordinates, which the card draws 65 units higher (card_vector.c lift).
DIAGRAMS = {
    'sd07-triangle': dict(SD07, shape=2.0, letters=1.5, centre=(3530, 659)),
}


def _glyphs():
    from fontTools.ttLib import TTFont
    font = TTFont(FONT)
    return font.getGlyphSet(), font.getBestCmap()


class _Flatten:
    """A fontTools pen collecting a glyph's contours as polylines (font units)."""
    def __init__(self, step):
        self.step, self.contours, self.cur = step, [], []

    def moveTo(self, p):
        self.cur = [p]

    def lineTo(self, p):
        self.cur.append(p)

    def curveTo(self, *pts):
        p0 = self.cur[-1]
        for i in range(0, len(pts) - 2, 3):
            p1, p2, p3 = pts[i:i + 3]
            n = max(4, math.ceil(math.dist(p0, p3) / self.step))
            for k in range(1, n + 1):
                t = k / n; u = 1 - t
                self.cur.append((u**3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t**3 * p3[0],
                                 u**3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t**3 * p3[1]))
            p0 = p3

    def qCurveTo(self, *pts):
        raise ValueError('the card font is CFF (cubic)')

    def closePath(self):
        if len(self.cur) > 2:
            self.contours.append(self.cur)
        self.cur = []

    endPath = closePath

    def addComponent(self, name, transform):
        raise ValueError('composite glyph')


def _offset(a, b, d):
    """The line a-b moved d to its left (y down), as (point, direction)."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = math.hypot(dx, dy)
    return (a[0] + dy / n * d, a[1] - dx / n * d), (dx / n, dy / n)


def _meet(l1, l2):
    (p, d), (q, e) = l1, l2
    det = d[0] * -e[1] - d[1] * -e[0]
    t = ((q[0] - p[0]) * -e[1] - (q[1] - p[1]) * -e[0]) / det
    return p[0] + t * d[0], p[1] + t * d[1]


def _triangle(corners, w, tip_x):
    """Outer and inner outlines of a stroke of width w on the triangle's centre line;
    the outer corner at corners[0] is cut off at x = tip_x."""
    c = list(corners)
    area = sum(c[i][0] * c[(i + 1) % 3][1] - c[(i + 1) % 3][0] * c[i][1] for i in range(3))
    s = 1 if area > 0 else -1          # outward is to the left of each side when s = -1
    out = [_offset(c[i], c[(i + 1) % 3], -s * w / 2) for i in range(3)]
    inn = [_offset(c[i], c[(i + 1) % 3], s * w / 2) for i in range(3)]
    outer = [_meet(out[(i - 1) % 3], out[i]) for i in range(3)]
    inner = [_meet(inn[(i - 1) % 3], inn[i]) for i in range(3)]
    if tip_x is not None and outer[0][0] < tip_x:
        # the sharp point at corners[0] ends where the printed ink ends
        def at_x(a, b):
            t = (tip_x - a[0]) / (b[0] - a[0])
            return tip_x, a[1] + t * (b[1] - a[1])
        outer = [at_x(outer[0], outer[2]), at_x(outer[0], outer[1])] + outer[1:]
    return [outer, inner]


def drawing(name):
    """The drawing's contours in card units, before placing: ([polyline, ...], bbox)."""
    d = DIAGRAMS[name]
    px, ks, kl = d['px'], d['shape'], d['letters']
    S = px * ks                                   # card units a scan pixel, for the shape
    corners = [(x * S, y * S) for x, y in d['corners']]
    contours = _triangle(corners, d['stroke'] * px * kl, d['tip_x'] * S)
    glyphs, cmap = _glyphs()
    # One type size for every glyph: the scan's ink heights against Heros's, by their median.
    pens = {}
    for _, _, items in d['labels']:
        for ch, _ in items:
            if ch not in pens:
                pen = _Flatten(1e9)
                glyphs[cmap[ord(ch)]].draw(pen)
                ys = [p[1] for cnt in pen.contours for p in cnt]
                pens[ch] = max(ys) - min(ys)
    ratios = sorted((box[3] - box[1]) / pens[ch] for _, _, items in d['labels'] for ch, box in items)
    em = ratios[len(ratios) // 2] * px * kl       # card units per font unit
    sc = d['corners']
    for _, (kind, *idx), items in d['labels']:
        anchor = sc[idx[0]] if kind == 'corner' else ((sc[idx[0]][0] + sc[idx[1]][0]) / 2, (sc[idx[0]][1] + sc[idx[1]][1]) / 2)
        x0 = min(b[0] for _, b in items); x1 = max(b[2] for _, b in items)
        y0 = min(b[1] for _, b in items); y1 = max(b[3] for _, b in items)
        gc = ((x0 + x1) / 2, (y0 + y1) / 2)
        # the label keeps its printed distance from what it names, at the letters' scale
        at = (anchor[0] * S + (gc[0] - anchor[0]) * px * kl, anchor[1] * S + (gc[1] - anchor[1]) * px * kl)
        for ch, box in items:
            centre = (at[0] + ((box[0] + box[2]) / 2 - gc[0]) * px * kl,
                      at[1] + ((box[1] + box[3]) / 2 - gc[1]) * px * kl)
            pen = _Flatten(6 / em)                # curve segments about 6 card units long
            glyphs[cmap[ord(ch)]].draw(pen)
            xs = [p[0] for cnt in pen.contours for p in cnt]; ys = [p[1] for cnt in pen.contours for p in cnt]
            mx, my = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
            for cnt in pen.contours:
                contours.append([(centre[0] + (x - mx) * em, centre[1] - (y - my) * em) for x, y in cnt])
    xs = [p[0] for c in contours for p in c]; ys = [p[1] for c in contours for p in c]
    return contours, (min(xs), min(ys), max(xs), max(ys))


def path(name):
    """The `graphic:` path (card units, template coordinates), centred at the diagram's centre."""
    contours, (x0, y0, x1, y1) = drawing(name)
    cx, cy = DIAGRAMS[name]['centre']
    dx, dy = cx - (x0 + x1) / 2, cy - (y0 + y1) / 2
    out = []
    for c in contours:
        pts = []
        for x, y in c:
            p = (round(x + dx), round(y + dy))
            if not pts or p != pts[-1]:
                pts.append(p)
        if len(pts) > 1 and pts[0] == pts[-1]:
            pts.pop()
        out.append('M %d %d L ' % pts[0] + ' '.join('%d %d' % p for p in pts[1:]) + ' Z')
    return ' '.join(out)


def main(argv):
    if len(argv) != 2 or argv[0] not in DIAGRAMS:
        sys.exit(__doc__ + '\nDiagrams: ' + ', '.join(DIAGRAMS))
    p = path(argv[0])
    Path(argv[1]).write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {UNIT} {UNIT * 1000 // 6450}">'
                             f'<rect width="100%" height="100%"/><path fill="#fff" fill-rule="evenodd" d="{p}"/></svg>\n')


if __name__ == '__main__':
    main(sys.argv[1:])
