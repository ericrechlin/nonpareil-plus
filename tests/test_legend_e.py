#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The e of every eˣ legend is the e from the eˣ keycap (2026-11-19).

    test_legend_e.py

the eˣ keycap is U+0027 (APOSTROPHE) of HP_15c_v2.0.ttf: key outline
(contours 3, 4), e (0 and its eye 1) and a superscript x (2). The e of every
eˣ legend is contours 0 and 1 of that cell, nothing else. An earlier change had taken the
'e' cell (the DSE key: a D); the interim fix used Heros's e.

This test fails unless U+E117 as shipped in a face's font (pacs/adaptive/faces/15c-adaptive) has exactly the outline of
the U+0027 cell's contours 0 and 1 (its points, scaled and translated only),
and not the DSE cell's, the Heros e or the x. Mapping a different cell or
contour set to U+E117 fails here.

The 55 alone prints a regular Heros e instead (HP
did not use the custom shape on that model): the 55's faces (portrait and landscape) print no
U+E117 at all - every e of eˣ on them is the plain e, a Heros letter.
"""
import sys

import numpy as np
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

import keycap_glyphs  # noqa: E402
from fontTools.ttLib import TTFont  # noqa: E402

EXPECTED_E = chr(0xE117)   # keycap_glyphs.KEYCAP_E
FONT = ROOT / 'third_party/fonts/HP_15c_v2.0.ttf'
FACE_FONT = ROOT / 'pacs/adaptive/faces/15c-adaptive/NonpareilHeros-15c.ttf'


def fail(msg):
    print(f'FAIL legend-e: {msg}')
    sys.exit(1)


def main():
    if keycap_glyphs.KEYCAP_E != EXPECTED_E or keycap_glyphs.KEYCAP[0xE117][1:3] != ("'", [0, 1]):
        fail('KEYCAP_E is not U+E117 = contours 0, 1 of the U+0027 cell')
    src = TTFont(FONT)

    def raster(contours):
        """Even-odd raster of contours (lists of (x, y) polygons), normalised to the
        bounding box's height: a shape comparison independent of scale and curve type."""
        from PIL import Image, ImageChops, ImageDraw
        xs = [x for c in contours for x, _ in c]
        ys = [y for c in contours for _, y in c]
        k = 160 / (max(ys) - min(ys))
        im = Image.new('1', (int((max(xs) - min(xs)) * k) + 2, 162), 0)
        for c in contours:
            layer = Image.new('1', im.size, 0)
            ImageDraw.Draw(layer).polygon([((x - min(xs)) * k, (max(ys) - y) * k) for x, y in c], fill=1)
            im = ImageChops.logical_xor(im, layer)
        return im

    def flat(rec):
        """Polygons from recorded contours, curves sampled."""
        polys = []
        for c in rec:
            pts, cur = [], None
            for op, args in c:
                if op == 'moveTo':
                    cur = args[0]
                    pts.append(cur)
                elif op == 'lineTo':
                    cur = args[0]
                    pts.append(cur)
                elif op == 'qCurveTo':
                    offs = list(args[:-1])
                    end = args[-1]
                    if end is None:
                        raise SystemExit('closed-off-curve contour: unsupported')
                    seq = []
                    for i, o in enumerate(offs):
                        seq.append((o, end if i == len(offs) - 1 else ((o[0] + offs[i + 1][0]) / 2, (o[1] + offs[i + 1][1]) / 2)))
                    for o, e in seq:
                        for t in range(1, 9):
                            t /= 8
                            pts.append(((1 - t) ** 2 * cur[0] + 2 * t * (1 - t) * o[0] + t * t * e[0],
                                        (1 - t) ** 2 * cur[1] + 2 * t * (1 - t) * o[1] + t * t * e[1]))
                        cur = e
                elif op == 'curveTo':
                    a1, a2, e = args
                    for t in range(1, 9):
                        t /= 8
                        pts.append(tuple((1 - t) ** 3 * cur[i] + 3 * t * (1 - t) ** 2 * a1[i] + 3 * t * t * (1 - t) * a2[i] + t ** 3 * e[i]
                                         for i in (0, 1)))
                    cur = e
            polys.append(pts)
        return polys

    def iou(a, b):
        from PIL import ImageChops
        a, b = raster(a), raster(b)
        w = max(a.width, b.width)
        from PIL import Image
        pa, pb = Image.new('1', (w, 162), 0), Image.new('1', (w, 162), 0)
        pa.paste(a, (0, 0))
        pb.paste(b, (0, 0))
        inter = int(np.asarray(ImageChops.logical_and(pa, pb)).sum())
        union = int(np.asarray(ImageChops.logical_or(pa, pb)).sum())
        return inter / union

    f = TTFont(FACE_FONT)
    from fontTools.pens.recordingPen import RecordingPen
    pen = RecordingPen()
    gs = f.getGlyphSet()
    gs[f.getBestCmap()[0xE117]].draw(pen)
    got, cur = [], []
    for op, args in pen.value:
        cur.append((op, args))
        if op in ('closePath', 'endPath'):
            got.append(cur)
            cur = []
    if len(got) != 2:
        fail(f'U+E117 has {len(got)} contours, not the e and its eye (2)')
    cands = {'the e (U+0027 contours 0, 1)': ("'", [0, 1]), 'the x (U+0027 contour 2)': ("'", [2]),
             'e and x (U+0027 contours 0, 1, 2)': ("'", [0, 1, 2]), "the 'e' cell (the DSE key)": ('e', [0, 1])}
    score = {n: iou(flat(keycap_glyphs._contours(src, cell, idx)), flat(got)) for n, (cell, idx) in cands.items()}
    best = max(score, key=score.get)
    if best != 'the e (U+0027 contours 0, 1)' or score[best] < 0.97:
        fail(f'U+E117 in the shipped font is not the e of the U+0027 cell (overlap with: {score})')
    print(f'PASS legend-e: the e of eˣ is U+E117, the e of the U+0027 keycap cell (outline overlap '
          f'{score[best]:.4f}); not the DSE cell, the x or the Heros e '
          f'(next best {max(v for n, v in score.items() if n != best):.2f})')

    # The 55's e is Heros's own, not the keycap glyph.
    for face in (ROOT / 'pacs/adaptive/faces/55-adaptive/55.face', ROOT / 'pacs/adaptive/faces/55-adaptive/55-landscape.face'):
        text = face.read_text(encoding='utf-8')
        if '\ue117' in text:
            fail(f'{face.name}: the 55 still prints the keycap e (U+E117)')
        if not any(l.startswith('text') and l.endswith('"e"') for l in text.splitlines()):
            fail(f'{face.name}: the 55 prints no plain e piece for its eˣ')
    print('PASS legend-e: the 55 prints a regular Heros e in eˣ')


if __name__ == '__main__':
    main()
