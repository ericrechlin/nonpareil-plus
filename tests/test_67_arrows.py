#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The 67's R↑ and R↓ arrows.

    test_67_arrows.py

Request: "The arrows in R↑ and R↓ are actually unique on the 67 and shouldn't be
regular arrows like the other models. Instead they should be shaped like the
funny filled less-than-sign on x-exchange-y. Please update the glyphs on
these two keys (only on the 67)."

The x≷y glyph (U+E102) is the HP_15c_v2.0 'X' cell's contours 0 and 1: a
filled '<' and a filled '>'. This test checks that U+E122 and U+E123 are
those two chevrons rotated a quarter turn to point along the R (contour 1,
the '>', apex up; contour 0, the '<', apex down - each kept to its winding),
that the 67's face and landscape face print them after the R (and the 65's
keep the regular arrows), and that they decode back to ↑ and ↓.
"""
import re
import sys
from pathlib import Path

try:
    from fontTools.pens.boundsPen import BoundsPen
    from fontTools.ttLib import TTFont
except ImportError:
    print('SKIP: fontTools is not installed for', sys.executable)
    sys.exit(77)

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

import keycap_glyphs  # noqa: E402

UP, DOWN = 0xE122, 0xE123


def fail(msg):
    print(f'FAIL 67-arrows: {msg}')
    sys.exit(1)


def rotated(cp):
    """The glyph's contours as add_glyphs rotates and re-centres them."""
    fname, ch, indices = keycap_glyphs.KEYCAP[cp][:3]
    contours = keycap_glyphs._contours(keycap_glyphs._checked(fname), ch, indices)
    contours = [[(op, [(-y, x) for x, y in args]) for op, args in c] for c in contours]
    ys = [y for c in contours for op, args in c for x, y in args]
    dy = 701 - (min(ys) + max(ys)) / 2
    return [[(x, y + dy) for op, args in c for x, y in args] for c in contours]


def apex_at(points):
    """'top' or 'bottom': where the chevron's point sits - the extreme edge
    (the back of the apex, short and level) with the rest of the polygon at
    least 300 units behind it."""
    top, bot = max(q[1] for q in points), min(q[1] for q in points)
    if sum(1 for q in points if q[1] > top - 100) <= 3 and sum(1 for q in points if q[1] > top - 300) <= 3:
        return 'top'
    if sum(1 for q in points if q[1] < bot + 100) <= 3 and sum(1 for q in points if q[1] < bot + 300) <= 3:
        return 'bottom'
    return None


def main():
    if keycap_glyphs.GLYPH_ARROWS != {'↑': chr(UP), '↓': chr(DOWN)}:
        fail(f'GLYPH_ARROWS is {keycap_glyphs.GLYPH_ARROWS}')
    for cp, name, want in ((UP, 'U+E122 (R↑)', 'top'), (DOWN, 'U+E123 (R↓)', 'bottom')):
        src = keycap_glyphs.KEYCAP[cp]
        if src[:3] != ('HP_15c_v2.0.ttf', 'X', [1 if want == 'top' else 0]) or src[4:] != ('rotate90',):
            fail(f'{name} is not the x≷y chevron rotated: {src}')
        if keycap_glyphs.MEANING.get(cp) != ('↑' if want == 'top' else '↓'):
            fail(f'{name} does not decode to its arrow')
        pts = rotated(cp)[0]
        got = apex_at(pts)
        if got != want:
            fail(f'{name}: its apex is at the {got}, not the {want} (the chevron points the wrong way)')
        ys = [y for _, y in pts]
        centre = (min(ys) + max(ys)) / 2
        if abs(centre - 701) > 25:      # the regular arrows' band: E109 spans y -8..1410
            fail(f"{name}: its ink is centred at y={centre:.0f} keycap units, not on the arrows' "
                 f'band (701) - the rotation left it displaced off the R')
    for face in ('pacs/adaptive/faces/67-adaptive/67.face', 'pacs/adaptive/faces/67-adaptive/67-landscape.face'):
        lines = (ROOT / face).read_text(encoding='utf-8').splitlines()
        fronts = [l for l in lines if ' text ' in f' {l}' and ' ink ' in l and re.search(r'"R[\ue122\ue123\ue109\ue10a]', l)]
        if not any('R\ue122' in l for l in fronts) or not any('R\ue123' in l for l in fronts):
            fail(f'{face}: the 67 does not print its chevron arrows on its key fronts')
        for l in fronts:
            if 'R\ue109' in l or 'R\ue10a' in l:
                fail(f'{face}: a key front still prints a regular arrow: {l[:60]!r}')
    for face in ('pacs/adaptive/faces/65-adaptive/65.face',):
        text = (ROOT / face).read_text(encoding='utf-8')
        if 'R\ue122' in text or 'R\ue123' in text:
            fail(f'{face}: the 65 must keep the regular arrows (only the 67 changes)')
        if 'R\ue10a' not in text:
            fail(f'{face}: the 65 no longer prints its regular R↓')
    # As shipped: the arrows' ink sits on the R's band (the review of the
    # first cut found the rotation had lifted them a full legend above it).
    def band(font, cp):
        glyphs = font.getGlyphSet()
        bounds = BoundsPen(glyphs)
        glyphs[font.getBestCmap()[cp]].draw(bounds)
        bottom, top = bounds.bounds[1], bounds.bounds[3]
        return (bottom + top) / 2, top - bottom

    for path in ('pacs/adaptive/faces/67-adaptive/NonpareilHeros-67.ttf',
                 'pacs/adaptive/faces/67-adaptive/NonpareilHeros-Bold-67.ttf'):
        with TTFont(ROOT / path) as font:
            r_centre, r_height = band(font, ord('R'))
            for cp in (UP, DOWN):
                centre, _ = band(font, cp)
                if abs(centre - r_centre) > 0.2 * r_height:
                    fail(f'{path}: U+{cp:04X} is centred {centre - r_centre:+.0f} units off the R '
                         f'(the R spans {r_height:.0f}): the rotation displaced it off the key front')
    print('PASS 67-arrows: the 67\'s R↑ and R↓ are the x≷y chevrons turned to point along the R '
          '(U+E122 apex up, U+E123 apex down), their ink on the R\'s band in the shipped font; '
          'the 65 keeps the regular arrows')


if __name__ == '__main__':
    main()
