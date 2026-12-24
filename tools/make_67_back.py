#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the HP-67 back label (Useful Conversion Factors) as SVG.

    python3 tools/make_67_back.py     # writes native/back_labels/67 Back.svg

The Classic back labels in vector form. This is the
HP-67's conversion table, transcribed from the scan (67-back.jpg, 461 x 266
px, light on black). Every line was read on a 2x enlargement and checked by two
independent transcriptions; the daggers and asterisks were confirmed on the
enlargement. The lettering is TeX Gyre Heros Bold, written as Helvetica LT Std
<text> like the other drawings; the ink colour is chosen by the core
(native/back_diagram.c), so the fill here is a placeholder.

Layout: one table. Section names sit in the left column, unit names beside them,
and "=" with the value in the right column, as on the scan.
"""
from pathlib import Path
from xml.sax.saxutils import escape

from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'native/back_labels/67 Back.svg'
FONT = TTFont(str(ROOT / 'third_party/tex-gyre-heros/texgyreheros-bold.otf'))
GLYPHS = FONT.getGlyphSet()
CMAP = FONT.getBestCmap()
EM = FONT['head'].unitsPerEm
INK = '#2c292a'      # placeholder; the core paints the art in silver
SIZE = 2.7           # body lettering
HEAD = 2.7           # section names share the body size, as on the scan
TITLE = 3.4
CAP = SIZE * 729 / EM
ROW = 4.0            # baseline spacing within a section
GAP = 2.2            # space between sections
LINE = 0.55
X_HEAD, X_LABEL = 6.0, 38.0
EQ_GAP = 1.6         # between the widest unit name and "="
W = 150.0            # width in units; height follows the content

out = []


def width(s, size=SIZE):
    return sum(GLYPHS[CMAP[ord(c)]].width for c in s) * size / EM


def text(s, x, y, size=SIZE, anchor='start'):
    if anchor == 'middle':
        x -= width(s, size) / 2
    out.append(f'<text xml:space="preserve" style="font-weight:bold;font-size:{size:.4f}px;'
               f"font-family:'Helvetica LT Std';-inkscape-font-specification:'Helvetica LT Std Bold';"
               f'fill:{INK}" x="{x:.4f}" y="{y:.4f}">{escape(s)}</text>')


def rule(x0, y0, x1, y1, w=LINE):
    out.append(f'<path d="M {x0:.4f},{y0:.4f} L {x1:.4f},{y1:.4f}" fill="none" stroke="{INK}" '
               f'stroke-width="{w}" stroke-linecap="butt" stroke-linejoin="miter" stroke-miterlimit="4"/>')


def frame(x0, y0, x1, y1, w=0.9):
    out.append(f'<path d="M {x0:.4f},{y0:.4f} H {x1:.4f} V {y1:.4f} H {x0:.4f} Z" fill="none" '
               f'stroke="{INK}" stroke-width="{w}" stroke-linecap="butt" stroke-linejoin="miter" '
               f'stroke-miterlimit="4"/>')


SECTIONS = [
    ('TEMPERATURE', [('FAHRENHEIT', '= 1.8 CELSIUS + 32'),
                     ('CELSIUS', '= 5/9 (FAHRENHEIT − 32)'),
                     ('KELVIN', '= CELSIUS + 273.15'),
                     ('RANKINE', '= FAHRENHEIT + 459.67')]),
    ('PRESSURE', [('1 ATMOSPHERE', '= 760 mmHg AT SEA LEVEL'),
                  ('1 ATMOSPHERE', '= 14.7 POUNDS PER SQUARE INCH'),
                  ('1 ATMOSPHERE', '= 101 325 PASCALS')]),
    ('ENERGY', [('1 BRITISH THERMAL UNIT', '= 1 055.055 853 JOULES'),
                ('1 KILOCALORIE (MEAN)', '= 4 190.02 JOULES'),
                ('1 WATT-HOUR', '= 3 600 JOULES*')]),
    ('MASS', [('1 OUNCE (MASS)', '= 28.349 523 12 GRAMS'),
              ('1 POUND (MASS)', '= 0.453 592 37 KILOGRAM*')]),
    ('LENGTH', [('1 INCH', '= 25.4 MILLIMETERS*'),
                ('1 FOOT', '= 0.304 8 METER*'),
                ('1 MILE (STATUTE)†', '= 1.609 344 KILOMETERS*')]),
    ('AREA', [('1 SQUARE FOOT', '= 0.092 903 04 SQUARE METER*'),
              ('1 ACRE', '= 43 560 SQUARE FEET')]),
    ('VOLUME', [('1 GALLON (FLUID)†', '= 3.785 411 784 LITERS*')]),
    ('FORCE', [('1 POUND (FORCE)', '= 4.448 221 615 NEWTONS')]),
]


def build():
    """Draws the label; returns its height in units."""
    global out
    out = []
    title = 'USEFUL CONVERSION FACTORS'
    text(title, W / 2, 9.5, TITLE, 'middle')
    rule(W / 2 - width(title, TITLE) / 2 - 2, 11.5, W / 2 + width(title, TITLE) / 2 + 2, 11.5)
    label_w = max(width(l) for _, rows in SECTIONS for l, _ in rows)
    x_eq = X_LABEL + label_w + EQ_GAP
    y = 19.0
    for heading, rows in SECTIONS:
        first = True
        for label, value in rows:
            if first:
                text(heading, X_HEAD, y)
                first = False
            text(label, X_LABEL, y)
            text(value, x_eq, y)
            y += ROW
        y += GAP
    bottom = y - GAP
    text('† U.S. VALUES CHOSEN   *EXACT VALUES', W / 2, bottom + 4.0, 2.2, 'middle')
    text('MADE IN SINGAPORE', W / 2, bottom + 8.0, 2.2, 'middle')
    height = bottom + 11.0
    frame(2.0, 2.0, W - 2.0, height - 2.0)
    return height


def main():
    height = build()
    svg = (
        '<?xml version="1.0" encoding="UTF-8" standalone="no"?>\n'
        f'<svg version="1.1" width="{W:g}" height="{height:.1f}" viewBox="0 0 {W:g} {height:.1f}" '
        'xmlns="http://www.w3.org/2000/svg">\n'
        '<title>HP-67 back label</title>\n'
        '<desc>Drawn by tools/make_67_back.py from Eric Rechlin\'s scan of the HP-67 back '
        'label (67-back.jpg). Text: TeX Gyre Heros Bold standing in for Helvetica.</desc>\n'
        + '\n'.join(out) + '\n</svg>\n')
    OUT.write_text(svg, encoding='utf-8')
    print(f'wrote {OUT} ({W:g} x {height:.1f})')


if __name__ == '__main__':
    main()
