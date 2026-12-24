#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Host renderer for the card label band (review images, not acceptance).

Lays out a card's heading and A-E labels with the REAL portable fitter
(native/card_text.c, compiled to a shared library and called via ctypes)
using the web frontend's parameters (web/app.js drawCardBand): cell boxes
as returned by card_band_geometry, heading desired = title_h-1 (min 6),
labels desired = round(1.2*title_h), minimum 6 px, 8 lines, centered.
Measurement and drawing use Liberation Sans (metric-compatible with the
web's Arial) through Pillow. Geometry is the recorded real web geometry
of each skin (doc/native/evidence/release-0.12/web/card-band/results.json);
75% applies the Win32 MulDiv mapping to a 3/4-size content rect.

Usage: tools/render_card_band.py --card-text native/card_text.c
         --geometry 97-stock-100 --cards CL01 BD19A --output band.png [--zoom 4]
"""
import argparse
import ctypes
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
FONT = '/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf'
# [skin w,h], band, title, labels A-E (skin coordinates, zoom 1). These are the
# 0.13 skins this evidence renderer was written for; the 0.14 HP-65 and HP-67
# faces have different bands (doc/native/card-presentation.md).
GEOMETRY = {
    '65-stock': ((320, 680), (10, 124, 300, 57), (12, 125, 296, 12),
                 [(12, 138, 57, 42), (72, 138, 57, 42), (132, 138, 57, 42), (192, 138, 57, 42), (252, 138, 57, 42)]),
    '65-rotated': ((1316, 752), (38, 162, 600, 114), (40, 163, 596, 24),
                   [(40, 188, 118, 87), (160, 188, 118, 87), (280, 188, 118, 87), (400, 188, 118, 87), (521, 188, 116, 87)]),
    '67-stock': ((290, 629), (10, 124, 270, 44), (12, 125, 266, 12),
                 [(12, 138, 51, 29), (66, 138, 51, 29), (120, 138, 51, 29), (174, 138, 51, 29), (228, 138, 51, 29)]),
    '67-rotated': ((1198, 709), (38, 155, 540, 88), (40, 156, 536, 24),
                   [(40, 181, 106, 61), (148, 181, 106, 61), (256, 181, 106, 61), (364, 181, 106, 61), (473, 181, 104, 61)]),
    '97-stock': ((588, 354), (10, 132, 195, 33), (12, 133, 191, 12),
                 [(11, 146, 35, 18), (49, 146, 37, 18), (88, 146, 37, 18), (127, 146, 37, 18), (166, 146, 37, 18)]),
    '97-rotated': ((690, 1403), (38, 301, 390, 66), (40, 302, 386, 24),
                   [(39, 327, 72, 39), (115, 327, 76, 39), (193, 327, 76, 39), (271, 327, 76, 39), (349, 327, 76, 39)]),
}
MANIFESTS = {'CL01': 'pacs/cards-hp67-97-clinical/manifest.xml',
             'BD19A': 'pacs/cards-hp67-97-business/manifest.xml',
             'STD08A': 'pacs/cards-hp65-standard/manifest.xml'}


def muldiv(v, num, den):
    """Win32 MulDiv: round half away from zero."""
    q, r = divmod(v * num, den)
    return q + (1 if 2 * r >= den else 0)


def geometry(name):
    model, skin, percent = name.split('-')
    (w, h), band, title, labels = GEOMETRY[model + '-' + skin]
    if percent == '100':
        return band, title, labels
    cw, ch = w * 3 // 4, h * 3 // 4

    def scale(r):
        x, y, rw, rh = r
        x0, y0 = muldiv(x, cw, w), muldiv(y, ch, h)
        return (x0, y0, muldiv(x + rw, cw, w) - x0, muldiv(y + rh, ch, h) - y0)
    return scale(band), scale(title), [scale(r) for r in labels]


def card(card_id):
    root = ET.parse(ROOT / MANIFESTS[card_id]).getroot()
    for c in root.iter('card'):
        if c.findtext('id') == card_id:
            labels = {l.get('key'): (l.text or '') for l in c.iter('label')}
            return c.findtext('title'), [labels.get(k, '') for k in 'ABCDE']
    raise KeyError(card_id)


class Box(ctypes.Structure):
    _fields_ = [('x', ctypes.c_double), ('y', ctypes.c_double), ('w', ctypes.c_double), ('h', ctypes.c_double)]


class Metrics(ctypes.Structure):
    _fields_ = [(n, ctypes.c_double) for n in ('advance', 'ink_left', 'ink_right', 'ascent', 'descent', 'line_height')]


class Run(ctypes.Structure):
    _fields_ = [('text', ctypes.c_char * 256), ('x', ctypes.c_double), ('baseline', ctypes.c_double),
                ('ink', Box), ('box', Box), ('gold', ctypes.c_bool)]


class Layout(ctypes.Structure):
    _fields_ = [('font_px', ctypes.c_int), ('count', ctypes.c_uint), ('ellipsized', ctypes.c_bool),
                ('runs', Run * 8)]


class Heading(ctypes.Structure):
    _fields_ = [('font_px', ctypes.c_int), ('name', Layout), ('id', Layout)]


MEASURE = ctypes.CFUNCTYPE(ctypes.c_bool, ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int, ctypes.POINTER(Metrics))
_fonts = {}


def font(px):
    if px not in _fonts:
        _fonts[px] = ImageFont.truetype(FONT, px)
    return _fonts[px]


@MEASURE
def measure(_ctx, text, px, out):
    s = text.decode('utf-8')
    f = font(px)
    ascent, descent = f.getmetrics()
    if s:
        l, t, r, b = f.getbbox(s, anchor='ls')
    else:
        l = t = r = b = 0
    out[0] = Metrics(f.getlength(s), l, r, max(0, -t), max(0, b), max(ascent + descent, max(0, -t) + max(0, b)))
    return True


def load(card_text):
    tmp = Path(tempfile.mkdtemp(prefix='np-card-text-'))
    lib = tmp / 'card_text.so'
    subprocess.run(['cc', '-O2', '-shared', '-fPIC', '-I', str(ROOT / 'native'), str(card_text), '-lm', '-o', str(lib)], check=True)
    so = ctypes.CDLL(str(lib))
    so.np_card_text_fit.restype = ctypes.c_bool
    so.np_card_text_fit.argtypes = [ctypes.c_char_p, Box, ctypes.c_int, ctypes.c_int, ctypes.c_uint, ctypes.c_int,
                                    MEASURE, ctypes.c_void_p, ctypes.POINTER(Layout)]
    so.np_card_text_fit_shifted.restype = ctypes.c_bool
    so.np_card_text_fit_shifted.argtypes = so.np_card_text_fit.argtypes
    so.np_card_text_heading.restype = ctypes.c_bool
    so.np_card_text_heading.argtypes = [ctypes.c_char_p, ctypes.c_char_p, Box, ctypes.c_int, ctypes.c_int,
                                        MEASURE, ctypes.c_void_p, ctypes.POINTER(Heading)]
    return so


def band_layouts(so, geo, title, labels, card_id):
    band, tbox, cells = geo
    th = tbox[3]
    layouts = []
    h = Heading()
    ok = so.np_card_text_heading(title.encode(), f'[{card_id}]'.encode(), Box(*tbox),
                                 max(6, min(128, th - 1)), 6, measure, None, ctypes.byref(h))
    if not ok:
        raise RuntimeError('heading failed')
    layouts += [h.name, h.id]
    for cell, label in zip(cells, labels):
        lay = Layout()
        if not so.np_card_text_fit_shifted(label.encode(), Box(*cell), max(6, min(128, round(th * 1.2))), 6, 8, 1,
                                   measure, None, ctypes.byref(lay)):
            raise RuntimeError(f'fit failed: {label!r}')
        layouts.append(lay)
    return layouts


def render(so, geo_name, cards, zoom):
    geo = geometry(geo_name)
    band = geo[0]
    pad, caption = 6, 14
    rows = []
    for card_id in cards:
        title, labels = card(card_id)
        img = Image.new('RGB', (band[2], band[3]), 'black')
        d = ImageDraw.Draw(img)
        lines = []
        for lay in band_layouts(so, geo, title, labels, card_id):
            for i in range(lay.count):
                run = lay.runs[i]
                text = run.text.decode('utf-8')
                # A shifted function is gold; the unshifted is white.
                fill = '#d0bf1b' if run.gold else 'white'
                d.text((run.x - band[0], run.baseline - band[1]), text, font=font(lay.font_px), fill=fill, anchor='ls')
                lines.append((lay.font_px, text))
        rows.append((card_id, img.resize((band[2] * zoom, band[3] * zoom), Image.NEAREST), lines))
    width = max(r[1].width for r in rows) + 2 * pad
    height = sum(r[1].height + caption + pad for r in rows) + pad
    out = Image.new('RGB', (width, height), (230, 230, 230))
    d = ImageDraw.Draw(out)
    y = pad
    for card_id, img, _ in rows:
        d.text((pad, y), f'{geo_name}  {card_id}', font=ImageFont.truetype(FONT, 11), fill='black')
        y += caption
        out.paste(img, (pad, y))
        y += img.height + pad
    return out, rows


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--card-text', type=Path, default=ROOT / 'native/card_text.c')
    ap.add_argument('--geometry', required=True, choices=[f'{g}-{p}' for g in GEOMETRY for p in ('100', '75')])
    ap.add_argument('--cards', nargs='+', default=['CL01', 'BD19A'])
    ap.add_argument('--output', type=Path, required=True)
    ap.add_argument('--zoom', type=int, default=4)
    a = ap.parse_args()
    so = load(a.card_text)
    image, rows = render(so, a.geometry, a.cards, a.zoom)
    image.save(a.output)
    for card_id, _, lines in rows:
        print(card_id, ' | '.join(f'{px}px:{t!r}' for px, t in lines))


if __name__ == '__main__':
    main()
