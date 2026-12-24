#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Less-or-equal and greater-or-equal as the faces draw them.

    test_le_ge_glyph.py

The 55 first had its own ≤ (the equals bar parallel to
the chevron's lower line); now there is more room between the
< and the = so the glyph reads ≤ and not < at small zoom, and the same style
on every calculator that prints the glyph, ≥ included: the lower bar is
parallel to the stroke above it, never level as the font draws it.

This test measures the glyphs' own geometry (tools/keycap_glyphs.py) and the
shapes as shipped in the HP-55 (≤) and HP-25 (≥) face fonts:
  - U+E116 (≤) and U+E11A (≥) are drawn glyphs, not the font's ≤ (which was
    HP_15c_v2.0's before) - and U+E119, the 55's private
    copy, is retired: no face prints it;
  - each has two contours, a chevron and a bar; the bar's long edges are
    parallel to the chevron's lower stroke (a level bar fails), and the gap
    perpendicular to the stroke is at least 95 keycap units;
  - ≥ is ≤ mirrored: the same shapes, x mirrored about the glyph's middle;
  - encode() maps ≤ and ≥ to the glyphs, so no adaptive face prints a plain
    ≤ or ≤-shaped ≥ in a key legend.
"""
import re
import sys
from pathlib import Path

try:
    from fontTools.pens.recordingPen import RecordingPen
    from fontTools.ttLib import TTFont
except ImportError:
    print('SKIP: fontTools is not installed for', sys.executable)
    sys.exit(77)

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

import keycap_glyphs  # noqa: E402

LE, GE = 0xE116, 0xE11A
KEYCAP_CAP = keycap_glyphs.KEYCAP_CAP
FACE_FONT = ROOT / 'pacs/adaptive/faces/55-adaptive/NonpareilHeros-55.ttf'
FACE_FONT_GE = ROOT / 'pacs/adaptive/faces/25-adaptive/NonpareilHeros-25.ttf'
MIN_GAP = 95           # keycap units, perpendicular; the font and the 55's first one had 45


def fail(msg):
    print(f'FAIL le-ge-glyph: {msg}')
    sys.exit(1)


def polys(contours):
    """Each recorded contour as its (x, y) points, curves sampled."""
    out = []
    for c in contours:
        pts, cur = [], None
        for op, args in c:
            if op == 'moveTo':
                cur = args[0]
                pts.append(cur)
            elif op in ('lineTo', 'qCurveTo', 'curveTo'):
                for a in args:
                    pts.append(a[-1] if isinstance(a[-1], tuple) else a)
                cur = args[-1]
        out.append(pts)
    return out


def lowest_edge(points):
    """The chevron's lower stroke: an edge of the lowest vertex that is not
    the vertical back of the point (mirrored glyphs have that on the left)."""
    i = min(range(len(points)), key=lambda k: points[k][1])
    for j in ((i + 1) % len(points), (i - 1) % len(points)):
        a, b = points[i], points[j]
        if a[0] != b[0]:
            return (a, b) if a[1] > b[1] else (b, a)
    fail('the chevron has no slanted edge at its lowest vertex')


def slope(a, b):
    return (b[1] - a[1]) / (b[0] - a[0])


def check_glyph(name, contours):
    if len(contours) != 2:
        fail(f'{name} has {len(contours)} contours, not a chevron and a bar')
    chevron, bar = polys(contours)
    xs = [p[0] for p in chevron + bar]
    scale = (max(xs) - min(xs)) / 774.0        # the chevron spans 774 keycap units
    ys = [p[1] for p in chevron + bar]
    height = (max(ys) - min(ys)) / scale
    if not 1230 <= height <= 1250:
        fail(f'{name}: the glyph is {height:.0f} keycap units tall; only its shape may change, '
             f'not its size (the font\'s own ≤ spans 1240)')
    a, b = lowest_edge(chevron)
    m = slope(a, b)
    if abs(m) < 0.1:
        fail(f'{name}: the chevron stroke above the bar is level (slope {m:.3f})')
    # The gap: of the bar's two long edges (both parallel to the stroke above,
    # or it is not the drawn glyph), the nearer one's perpendicular distance.
    gaps = []
    for p, q in zip(bar, bar[1:] + bar[:1]):
        if abs(p[0] - q[0]) < 100 * scale:   # a short end edge (near-vertical), not a long one
            continue
        if abs(slope(p, q) - m) > 0.01:
            fail(f'{name}: a bar edge (slope {slope(p, q):.3f}) is not parallel to the stroke '
                 f'above it (slope {m:.3f})')
        mx, my = (p[0] + q[0]) / 2, (p[1] + q[1]) / 2
        gaps.append(abs(my - (a[1] + (mx - a[0]) * m)) / (1 + m * m) ** 0.5 / scale)
    if len(gaps) != 2 or abs(gaps[0] - gaps[1]) < 50:
        fail(f'{name}: the bar is not a long-edge parallelogram (long edges {gaps})')
    gap = min(gaps)
    if gap < MIN_GAP:
        fail(f'{name}: the gap between < and = is {gap:.0f} keycap units, under {MIN_GAP}')
    # The bar as thick as the chevron's strokes: the arm's vertical thickness
    # at the chevron's open end (four vertices; the point's back has two)
    # against the bar's (same slope, so the same cosine to perpendicular).
    ends = [sorted(p[1] for p in chevron if p[0] == v) for v in (min(p[0] for p in chevron),
                                                                 max(p[0] for p in chevron))]
    right = max(ends, key=len)
    arm_v = (right[1] - right[0] + right[-1] - right[-2]) / 2 / scale
    bar_v = abs(gaps[1] - gaps[0]) * (1 + m * m) ** 0.5
    if abs(bar_v - arm_v) > 0.06 * max(bar_v, arm_v):
        fail(f'{name}: the bar is {bar_v:.0f} keycap units thick against the strokes\' {arm_v:.0f}')
    return m, gap


def main():
    for cp, name in ((LE, 'U+E116 (≤)'), (GE, 'U+E11A (≥)')):
        if cp not in keycap_glyphs.DRAWN:
            fail(f'{name} is not a drawn glyph (before, the font\'s own ≤ was used)')
        if keycap_glyphs.MEANING.get(cp) != ('≤' if cp == LE else '≥'):
            fail(f'{name} does not decode to its sign')
    if LE in keycap_glyphs.KEYCAP:
        fail('U+E116 is still the font\'s ≤ (HP_15c_v2.0 contour pair), not the drawn glyph')
    if 0xE119 in keycap_glyphs.DRAWN or 0xE119 in keycap_glyphs.MEANING:
        fail("U+E119, the 55's private ≤, is still defined; it is retired")
    m_le, gap_le = check_glyph('U+E116 (≤)', keycap_glyphs.DRAWN[LE][0])
    m_ge, gap_ge = check_glyph('U+E11A (≥)', keycap_glyphs.DRAWN[GE][0])
    if abs(m_le + m_ge) > 1e-6 or abs(gap_le - gap_ge) > 1e-6:
        fail('≥ is not ≤ mirrored (its stroke slopes or gap differ)')
    if keycap_glyphs.encode('x≤y') != '\uE103\uE116\uE104':
        fail("encode('x≤y') does not use the ≤ glyph")
    if keycap_glyphs.encode('x≥y') != '\uE103\uE11A\uE104':
        fail("encode('x≥y') does not use the ≥ glyph")

    # As shipped: the 25 prints the new ≥ and the 55 the new ≤ (the models with
    # those glyphs), and no face prints the retired U+E119 or a plain sign.
    if '\uE11A' not in (ROOT / 'pacs/adaptive/faces/25-adaptive/25.face').read_text(encoding='utf-8'):
        fail("the 25's face does not print the ≥ glyph (U+E11A)")
    if '\uE116' not in (ROOT / 'pacs/adaptive/faces/55-adaptive/55.face').read_text(encoding='utf-8'):
        fail("the 55's face does not print the ≤ glyph (U+E116)")
    for cp, font in ((LE, FACE_FONT), (GE, FACE_FONT_GE)):
        f = TTFont(font)
        cm = f.getBestCmap()
        if cp not in cm:
            fail(f'{font.name} has no U+{cp:04X}')
        pen = RecordingPen()
        f.getGlyphSet()[cm[cp]].draw(pen)
        got, cur = [], []
        for op, args in pen.value:
            cur.append((op, args))
            if op in ('closePath', 'endPath'):
                got.append(cur)
                cur = []
        check_glyph(f'U+{cp:04X} in {font.name}', got)
    for path in ROOT.glob('pacs/adaptive/faces/**/*.face'):
        text = path.read_text(encoding='utf-8')
        if '\uE119' in text:
            fail(f'{path.relative_to(ROOT)} still prints the retired U+E119')
        for line in text.splitlines():
            if line.startswith('text') and ('≤' in line or '≥' in line):
                fail(f'{path.relative_to(ROOT)} prints a plain sign: {line[:60]!r}')
    print(f'PASS le-ge-glyph: ≤ and ≥ drawn with the bar parallel to the stroke above it '
          f'(slope {m_le:.3f}) and a {gap_le:.0f}-unit gap, ≥ the mirror of ≤; on every face '
          'through encode(), and U+E119 retired')


if __name__ == '__main__':
    main()
