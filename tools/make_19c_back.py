#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the HP-19C back label (Useful Conversion Factors) as SVG.

    python3 tools/make_19c_back.py     # writes native/back_labels/19C Back.svg

The Classic back labels, in vector form, like the
Voyagers'. This one is the HP-19C's conversion table, transcribed from a
scan (<local copy>, 19-back.jpg; the
label is printed light on black). The lettering is TeX Gyre Heros Bold, written
as Helvetica LT Std <text> like the other drawings; the ink colour is chosen by
the core (native/back_diagram.c), so the fill here is a placeholder.

Layout: two columns of sections, headings in capitals with a rule under each,
rows of "1 UNIT = VALUE UNIT", and the footnote under the table. Positions are
measured from the scan and scaled to the Voyager drawings' units.
"""
from pathlib import Path
from xml.sax.saxutils import escape

from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'native/back_labels/19C Back.svg'
FONT = TTFont(str(ROOT / 'third_party/tex-gyre-heros/texgyreheros-bold.otf'))
GLYPHS = FONT.getGlyphSet()
CMAP = FONT.getBestCmap()
EM = FONT['head'].unitsPerEm
INK = '#2c292a'      # placeholder; the core paints the art in silver
SIZE = 2.9           # em size of the body lettering
HEAD = 3.3           # section headings
CAP = SIZE * 729 / EM
ROW = 4.1            # baseline spacing within a section
GAP = 2.0            # space between sections
LINE = 0.55          # rules
COL_L, COL_R = 8.0, 112.0
VALUE_GAP = 1.2      # between the widest label of a column and the value column
W, H = 214.0, 128.0  # width is fixed; H is set by build()

out = []


def width(s, size=SIZE):
    return sum(GLYPHS[CMAP[ord(c)]].width for c in s) * size / EM


def text(s, x, y, size=SIZE, anchor='start'):
    if anchor == 'middle':
        x -= width(s, size) / 2
    elif anchor == 'end':
        x -= width(s, size)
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


# Each column: (heading, [(label, value), ...]). A row's value is aligned to the
# column's value edge, so the "=" column reads straight down.
LEFT = [
    ('LENGTH', [('1 INCH', '=25.4 mm*'),
                ('1 FOOT', '=0.3048 m*'),
                ('1 MILE (STATUTE)†', '=1.609344 km*'),
                ('1 MILE (NAUTICAL)', '=1.852 km*')]),
    ('AREA', [('1 SQUARE INCH', '=6.4516 cm²*'),
              ('1 SQUARE FOOT', '=0.09290304 m²*'),
              ('1 ACRE', '=43560 ft²*'),
              ('1 SQUARE MILE', '=640 ACRES')]),
    ('VOLUME', [('1 OUNCE (FLUID)†', '=29.57352956 cc'),
                ('1 GALLON (FLUID)†', '=3.785411784 LITERS*')]),
    ('MASS', [('1 OUNCE (MASS)', '=28.34952312 g'),
              ('1 POUND (MASS)', '=0.45359237 kg*'),
              ('1 TON (SHORT)', '=0.90718474 METRIC TON*')]),
]
RIGHT = [
    ('ENERGY', [('1 BTU', '=1055.055853 JOULES'),
                ('1 KILOCAL (MEAN)', '=4190.02 JOULES'),
                ('1 WATT-HOUR', '=3600 JOULES*')]),
    ('FORCE', [('1 POUND (FORCE)', '=4.448221615 NEWTONS')]),
    ('POWER', [('1 HP (ELECTRIC)', '=746 WATTS*')]),
    ('PRESSURE', [('1 ATMOSPHERE', '=760 mmHg (SEA LEVEL)'),
                  ('1 ATMOSPHERE', '=14.7 psi'),
                  ('1 ATMOSPHERE', '=101325 PASCALS')]),
    ('TEMPERATURE', [('FAHRENHEIT', '=1.8 (CELSIUS) +32'),
                     ('CELSIUS', '=5/9 (FAHRENHEIT −32)'),
                     ('KELVIN', '=CELSIUS +273.15'),
                     ('RANKINE', '=FAHRENHEIT +459.67')]),
]


def column(x, y, sections):
    """Draws one column from its first heading baseline y; returns the bottom y."""
    label_w = max(width(l) for _, rows in sections for l, _ in rows)
    value_x = x + label_w + VALUE_GAP
    for heading, rows in sections:
        text(heading, x, y, HEAD)
        rule(x, y + 1.4, x + max(width(heading, HEAD), 40.0), y + 1.4)
        y += ROW + 0.6
        for label, value in rows:
            text(label, x, y)
            text(value, value_x, y)
            y += ROW
        y += GAP  # the space after a section's rows
    return y


def build():
    """Draws the label; sets H to the content's height."""
    global H
    out.clear()
    title = 'USEFUL CONVERSION FACTORS'
    text(title, W / 2, 11.0, 3.6, 'middle')
    rule(W / 2 - width(title, 3.6) / 2 - 2, 13.0, W / 2 + width(title, 3.6) / 2 + 2, 13.0)
    bottom = max(column(COL_L, 22.0, LEFT), column(COL_R, 22.0, RIGHT))
    footnote = '\u2020 U.S. VALUES CHOSEN   *EXACT VALUES'
    text(footnote, W / 2, bottom + 1.0, 2.4, 'middle')
    H = bottom + 6.0
    frame(2.0, 2.0, W - 2.0, H - 2.0)


def main():
    build()
    svg = (
        '<?xml version="1.0" encoding="UTF-8" standalone="no"?>\n'
        f'<svg version="1.1" width="{W:g}" height="{H:g}" viewBox="0 0 {W:g} {H:g}" '
        'xmlns="http://www.w3.org/2000/svg">\n'
        '<title>HP-19C back label</title>\n'
        '<desc>Drawn by tools/make_19c_back.py from Eric Rechlin\'s scan of the HP-19C back '
        'label (19-back.jpg). Text: TeX Gyre Heros Bold standing in for Helvetica.</desc>\n'
        + '\n'.join(out) + '\n</svg>\n')
    OUT.write_text(svg, encoding='utf-8')
    print(f'wrote {OUT}')


if __name__ == '__main__':
    main()
