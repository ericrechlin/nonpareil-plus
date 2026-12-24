#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-65/67/97 cards' HP logo is the card emblem
(Hp-emblem-card.svg, the two fields outlined, in place of the Spice
emblem's filled ones).

    test_card_logo.py NP_CARD_VECTOR_RENDER

1. The cards' font (native/card_fonts.c, TeX Gyre Heros Bold with U+E000) draws
   U+E000 as third_party/emblems/hp-emblem-card.svg: the two, filled (the
   SVG's stroked fields drawn here as thick lines, independently of
   tools/hp_logo.py's outlines) and scaled to the same box, overlap by at least
   97 % (intersection over union).
2. Drawn on an HP-65 card and on an HP-67/97 card, the badge is that logo
   turned a quarter turn counter-clockwise, as the cards print it: the card's
   ink in the badge corner, against the emblem so turned, at least 85 %.

Mutations, each of which must fail: a disc (a roundel) for the glyph; the
emblem mirrored; the Spice emblem (the earlier logo); the logo
turned clockwise; a frame round a disc (the badge before the emblem).
"""
import io
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from xml.etree import ElementTree

import numpy as np
from PIL import Image, ImageDraw
from fontTools.pens.basePen import BasePen
from fontTools.svgLib.path import parse_path
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[1]
SVG = ROOT / 'third_party/emblems/hp-emblem-card.svg'
SPICE = ROOT / 'third_party/emblems/hp-emblem-spice.svg'
failures = []


class Flatten(BasePen):
    """Contours as polygons, curves cut into 24 straight pieces."""

    def __init__(self, transform=None):
        super().__init__(None)
        self.polys, self.t = [], transform or (lambda x, y: (x, y))

    def _moveTo(self, p):
        self.polys.append([self.t(*p)])

    def _lineTo(self, p):
        self.polys[-1].append(self.t(*p))

    def _curveToOne(self, a, b, c):
        p0 = self._getCurrentPoint()
        for i in range(1, 25):
            u = i / 24
            v = 1 - u
            self.polys[-1].append(self.t(v ** 3 * p0[0] + 3 * v * v * u * a[0] + 3 * v * u * u * b[0] + u ** 3 * c[0],
                                         v ** 3 * p0[1] + 3 * v * v * u * a[1] + 3 * v * u * u * b[1] + u ** 3 * c[1]))

    def _qCurveToOne(self, a, b):
        p0 = self._getCurrentPoint()
        for i in range(1, 25):
            u = i / 24
            v = 1 - u
            self.polys[-1].append(self.t(v * v * p0[0] + 2 * v * u * a[0] + u * u * b[0],
                                         v * v * p0[1] + 2 * v * u * a[1] + u * u * b[1]))


def _area(p):
    return sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(p, p[1:] + p[:1])) / 2


def raster(polys, size, box=None):
    """The polygons filled by nonzero winding (each simple polygon adds its own
    sign over its inside), their joint box (or box) scaled to size (w, h). The
    glyph's stroke is many overlapping pieces wound alike; the p's counter is
    wound against its outline."""
    xs = [x for p in polys for x, _ in p]
    ys = [y for p in polys for _, y in p]
    x0, y0, x1, y1 = box or (min(xs), min(ys), max(xs), max(ys))
    w, h = size
    winding = np.zeros((h, w), int)
    for p in polys:
        # The stroked glyph has hundreds of small polygons. Keep PIL's
        # integer pixel coordinates and accumulate only their own bounds.
        points = [(int(x), int(y)) for x, y in scaled(p, (x0, y0, x1, y1), size)]
        xx, yy = zip(*points)
        left, top, right, bottom = min(xx), min(yy), max(xx) + 1, max(yy) + 1
        im = Image.new('1', (right - left, bottom - top), 0)
        ImageDraw.Draw(im).polygon([(x - left, y - top) for x, y in points], fill=1)
        winding[top:bottom, left:right] += np.asarray(im) * (1 if _area(p) > 0 else -1)
    return winding != 0


def reduced(raster4):
    """A raster drawn at four times the size, reduced (the covered quarter-pixels
    counted)."""
    h, w = raster4.shape
    im = Image.fromarray(raster4.astype(np.uint8) * 255)
    return np.asarray(im.resize((w // 4, h // 4), Image.BOX)) >= 128


def scaled(p, box, size):
    x0, y0, x1, y1 = box
    return [((x - x0) / (x1 - x0) * (size[0] - 1), (y - y0) / (y1 - y0) * (size[1] - 1)) for x, y in p]


def iou(a, b):
    return (a & b).sum() / max(1, (a | b).sum())


def emblem_parts(svg):
    """The SVG's paths with their group transforms, y down: (polygons, stroke
    width) for each path, the width None for a filled one."""
    parts = []

    def read(el, m, k):
        if t := el.get('transform'):
            a, b, c, d, e, f = map(float, t.removeprefix('matrix(').removesuffix(')').split(','))
            m0 = m
            m = lambda x, y, m0=m0: m0(a * x + c * y + e, b * x + d * y + f)  # noqa: E731
            k *= abs(a * d - b * c) ** 0.5
        if el.tag.endswith('}path'):
            pen = Flatten(m)
            parse_path(el.attrib['d'], pen)
            style = dict(v.split(':', 1) for v in (el.get('style') or '').split(';') if ':' in v)
            width = float(style['stroke-width']) * k if style.get('fill') == 'none' else None
            parts.append(([p for p in pen.polys if len(p) > 2], width))
        for child in el:
            read(child, m, k)
    read(ElementTree.parse(svg).getroot(), lambda x, y: (x, y), 1.0)
    return parts


def emblem_raster(svg, size):
    """The emblem as drawn, four times over then reduced: filled paths, and
    stroked ones as closed thick lines (PIL rounds their corners where the SVG
    mitres them), inside the box of the ink."""
    parts = emblem_parts(svg)
    pad = max((w or 0) for _, w in parts) / 2
    xs = [x for ps, _ in parts for p in ps for x, _ in p]
    ys = [y for ps, _ in parts for p in ps for _, y in p]
    box = (min(xs) - pad, min(ys) - pad, max(xs) + pad, max(ys) + pad)
    big = (size[0] * 4, size[1] * 4)
    out = np.zeros((big[1], big[0]), bool)
    for polys, width in parts:
        if width is None:
            out |= raster(polys, big, box)
            continue
        im = Image.new('1', big, 0)
        line = round(width / (box[2] - box[0]) * (big[0] - 1))
        for p in polys:
            q = scaled(p, box, big)
            ImageDraw.Draw(im).line(q + q[:1], fill=1, width=line, joint='curve')
        out |= np.array(im)
    rows, cols = np.nonzero(out)
    crop = Image.fromarray(out[rows.min():rows.max() + 1, cols.min():cols.max() + 1].astype(np.uint8) * 255)
    return reduced(np.asarray(crop.resize(big, Image.NEAREST)) >= 128)


def card_font():
    src = (ROOT / 'native/card_fonts.c').read_text()
    body = re.search(r'np_card_font_heros\[\] = \{(.*?)\};', src, re.S).group(1)
    return TTFont(io.BytesIO(bytes(int(v) for v in body.replace('\n', '').split(',') if v.strip())))


def check(ok, what):
    if not ok:
        failures.append(what)
    return ok


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    render = sys.argv[1]
    parts = emblem_parts(SVG)
    xs = [x for ps, _ in parts for p in ps for x, _ in p]
    ys = [y for ps, _ in parts for p in ps for _, y in p]
    pad = max((w or 0) for _, w in parts)
    aspect = (max(xs) - min(xs) + pad) / (max(ys) - min(ys) + pad)
    size = (round(300 * aspect), 300)
    want = emblem_raster(SVG, size)

    # 1. The font's U+E000.
    font = card_font()
    name = font.getBestCmap().get(0xE000)
    if check(name is not None, 'the cards\' font has no U+E000'):
        pen = Flatten(lambda x, y: (x, -y))       # y up -> y down
        font.getGlyphSet()[name].draw(pen)
        got = reduced(raster(pen.polys, (size[0] * 4, size[1] * 4)))
        score = iou(got, want)
        check(score >= 0.97, f'U+E000 is not the card emblem ({score:.3f})')
        print(f'  U+E000 against hp-emblem-card.svg: {score:.3f}')
        disc = [[(np.cos(t), np.sin(t)) for t in np.linspace(0, 2 * np.pi, 96, endpoint=False)]]
        for what, m in (('a disc for the glyph', raster(disc, size)), ('the emblem mirrored', want[:, ::-1]),
                        ('the Spice emblem (earlier)', emblem_raster(SPICE, size))):
            s = iou(m, want)
            check(s < 0.97, f'mutation "{what}" not caught ({s:.3f})')
            print(f'  mutation "{what}": {"caught" if s < 0.97 else "NOT caught"} ({s:.3f})')

    # 2. The badge on an HP-65 card and an HP-67/97 card, the page magenta.
    sides = (('cards-hp65-stress.cards', 'SA1-21A4', 'HP-65 left', Image.Transpose.ROTATE_270),
             ('cards-hp65-ee1.cards', 'EE101A', 'HP-65 right', Image.Transpose.ROTATE_90),
             ('cards-hp67-97-ee1.cards', 'EE1-02A', 'HP-67/97', Image.Transpose.ROTATE_90))
    with tempfile.TemporaryDirectory() as tmp:
        # A long label on A used to reach the left badge.
        path = Path(tmp) / 'clearance.cards'
        path.write_text('[badge]\ntitle: BADGE\n[with-label]\ntitle: BADGE\n'
                        'f: SCALE (AUTO REVIEW 1)||||\n', encoding='utf-8')
        samples = []
        for side in ('badge', 'with-label'):
            out = Path(tmp) / f'{side}.png'
            subprocess.run([render, str(path), side, '1300', str(out)], check=True)
            with Image.open(out) as im:
                samples.append(np.asarray(im).copy())
        check(np.array_equal(samples[0][:, :82], samples[1][:, :82]),
              'HP-67/97 A label overlaps the badge')
        check(np.any(samples[0] != samples[1]), 'HP-67/97 A label was omitted')
        for cards, side, model, rotation in sides:
            out = Path(tmp) / 'card.png'
            subprocess.run([render, str(ROOT / 'pacs/card-vector' / cards), side, '2000', str(out), 'ff00ff'], check=True)
            px = np.asarray(Image.open(out).convert('RGB')).astype(int)
            H, W = px.shape[:2]
            page = (abs(px - [255, 0, 255]).sum(2) < 60)
            near = page.copy()                  # and the card's anti-aliased edge
            for d in range(1, 5):
                near[d:] |= page[:-d]; near[:-d] |= page[d:]; near[:, d:] |= page[:, :-d]; near[:, :-d] |= page[:, d:]
            # The stock is the commonest colour in 5 bits per channel.
            # Count the 32^3 bins directly, with the same RGB tie order.
            rgb = px[~page] // 8
            bins = (rgb[:, 0] * 32 + rgb[:, 1]) * 32 + rgb[:, 2]
            mode = np.bincount(bins).argmax()
            stock = np.array([mode // 1024, mode // 32 % 32, mode % 32]) * 8 + 4
            ink = (abs(px - stock).sum(2) > 150) & (px[:, :, 1] > 128) & ~near
            # A right-edge short name can have more ink than the badge.
            x0, x1 = (int(0.90 * W), W) if model == 'HP-65 right' else (0, int(0.07 * W))
            y0 = int((0.38 if model == "HP-67/97" else 0.45) * H)
            win = ink[y0:int(0.97 * H), x0:x1]
            rows, cols = np.nonzero(win)
            if not check(len(rows) >= 200, f'{model}: no badge'):
                continue
            best = win[rows.min():rows.max() + 1, cols.min():cols.max() + 1]
            h, w = best.shape
            if model == 'HP-67/97':
                check(0.043 < w / W < 0.047 and 0.49 < h / H < 0.52,
                      'HP-67/97 badge dimensions differ from the physical card')
                check(0.013 < (x0 + cols.min()) / W < 0.017 and
                      0.40 < (y0 + rows.min()) / H < 0.42,
                      'HP-67/97 badge position differs from the physical card')
            turned = np.asarray(Image.fromarray(want).transpose(rotation).resize((w, h), Image.NEAREST))
            score = iou(best, turned)
            check(score >= 0.85, f'{model} {side}: the badge is not the card emblem with its baseline at the expected edge ({score:.3f})')
            print(f'  {model} {side}: badge {w} x {h} px against the turned emblem: {score:.3f}')
            reversed_badge = turned[::-1, ::-1]
            frame = np.zeros((h, w), bool)
            t = max(2, w // 14)
            frame[:t] = frame[-t:] = True
            frame[:, :t] = frame[:, -t:] = True
            yy, xx = np.mgrid[:h, :w]
            frame |= (yy - h / 2) ** 2 + (xx - w / 2) ** 2 < (0.42 * w) ** 2
            if model == 'HP-65 right':
                check(x0 + cols.min() > 0.945 * W, 'HP-65 right badge is too far inboard')
            for what, m in (('the logo reversed', reversed_badge), ('a frame round a disc', frame)):
                s = iou(best, m)
                check(s < 0.85, f'{model}: mutation "{what}" not caught ({s:.3f})')
                print(f'  {model} mutation "{what}": {"caught" if s < 0.85 else "NOT caught"} ({s:.3f})')
    for f in failures:
        print('FAIL', f)
    if not failures:
        print('PASS card logo: the cards print the card emblem')
    sys.exit(1 if failures else 0)


if __name__ == '__main__':
    main()
