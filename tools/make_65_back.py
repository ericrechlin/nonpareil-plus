#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the HP-65 back label (HEWLETT-PACKARD HP-65 USER AIDS) as SVG.

    python3 tools/make_65_back.py     # writes native/back_labels/65 Back.svg

From his definitive scan (65-back-definitive.jpg,
1455 x 857 px, light on black; the scan is square to the frame, so its pixels
are used as they are, at 10 px to a unit). Each text line is a run of bold
labels, plain text and inline keys, laid out at its natural width and then
stretched horizontally to the line's measured extent in the scan (the
scan's type is more condensed than Heros). The keys keep their colours: the
blue g and the gold f are filled with dark lettering, the keys they
introduce (DEG, PREFIX, R->P ...) are outlined and lettered in that colour,
the rest are white. The core paints shapes filled #d4af37 gold, #3aa6d9 blue
and #010101 dark (native/back_diagram.c); the ink is the core's.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import make_35_back as card  # the shared helpers: glyph widths, text, boxes

OUT = ROOT / 'native/back_labels/65 Back.svg'
card.S = 145.5 / 1455.0
card.LINE = 3.2
W_PX, H_PX = 1455.0, 857.0
CAP = 23.0
GOLD_MARK, BLUE_MARK, DARK_MARK = '#d4af37', '#3aa6d9', '#010101'
SUB = 0.7
PAD, GAP = 18.0, 7.0
KEY_W = 38.0               # a filled f or g key
SLOT_W, SLOT_H = 132.0, 36.0
FRAC_W = 33.0             # the 1/x fraction glyph: a raised 1, a slash, a lowered x


def wpx(s, cap, bold=False):
    return card.width(s, cap, bold=bold) / card.S


def rect(x0, y0, x1, y1, attrs):
    xa, ya, xb, yb = card.u(x0), card.u(y0), card.u(x1), card.u(y1)
    card.out.append(f'<path d="M {xa:.4f},{ya:.4f} H {xb:.4f} V {yb:.4f} H {xa:.4f} Z" {attrs}/>')


def outline(x0, y0, x1, y1, colour, w=None):
    rect(x0, y0, x1, y1, f'fill="none" stroke="{colour}" stroke-width="{card.u(w or card.LINE):.4f}" '
                        f'stroke-linejoin="miter"')


def filled(x0, y0, x1, y1, colour):
    rect(x0, y0, x1, y1, f'fill="{colour}"')


# a token is (kind, text): b bold, t plain, k white key, f gold filled key (dark f, or 'f-1'),
# g blue filled key (dark g), y gold-outlined key, z blue-outlined key, u subscript, p superscript,
# s the card-slot picture
def run_w(kind, s, cap):
    if kind == 'b':
        return wpx(s, cap, True)
    if kind == 't':
        return wpx(s, cap)
    if kind in 'kyz':
        if s == 'y^x':
            return wpx('y', cap, True) + wpx('x', cap * 0.6, True) + PAD
        return wpx(s, cap, True) + PAD
    if kind in 'fg':
        return KEY_W + (12 if s == 'f-1' else 0)
    if kind in 'up':
        return wpx(s, cap * SUB, kind == 'u' and False)
    if kind == 's':
        return SLOT_W
    if kind == 'q':
        return FRAC_W
    raise ValueError(kind)


def place_line(tokens, base, left, right, cap=CAP):
    def gap_after(i):
        if i + 1 >= len(tokens):
            return 0.0
        a, b = tokens[i][0], tokens[i + 1][0]
        if a in 'upq' or b in 'upq':
            return 0.0
        if a in 'bt' and b in 'bt':
            return 0.0                      # runs of text carry their own spaces
        return GAP
    width = sum(run_w(k, s, cap) + gap_after(i) for i, (k, s) in enumerate(tokens))
    sx = (right - left) / width
    print('ratio', round(sx, 3), file=sys.stderr)
    card.out.append(f'<g transform="translate({card.u(left):.4f},0) scale({sx:.5f},1) translate({-card.u(left):.4f},0)">')
    x = left
    top, bot = base - cap * 1.25, base + cap * 0.32
    for i, (kind, s) in enumerate(tokens):
        w = run_w(kind, s, cap)
        if kind in 'bt':
            lead = len(s) - len(s.lstrip(' '))
            card.text(s.strip(' '), x + wpx(' ' * lead, cap, kind == 'b'), base, cap, bold=kind == 'b')
        elif kind in 'kyz':
            col = {'k': None, 'y': GOLD_MARK, 'z': BLUE_MARK}[kind]
            outline(x, top, x + w, bot, col or card.INK)
            if s == 'y^x':
                yw = wpx('y', cap, True)
                x0 = x + w / 2 - (yw + wpx('x', cap * 0.6, True)) / 2
                card.text('y', x0, base, cap, bold=True, colour=col)
                card.text('x', x0 + yw, base - cap * 0.5, cap * 0.6, bold=True, colour=col)
            else:
                card.text(s, x + w / 2, base, cap, 'middle', bold=True, colour=col)
        elif kind in 'fg':
            filled(x, top - 2, x + w, bot + 2, GOLD_MARK if kind == 'f' else BLUE_MARK)
            if s == 'f-1':
                card.text('f', x + 14, base, cap, 'middle', bold=False, colour=DARK_MARK)
                card.text('−1', x + 30, base - cap * 0.5, cap * 0.5, 'middle', bold=True, colour=DARK_MARK)
            else:
                card.text(s, x + w / 2, base, cap, 'middle', bold=False, colour=DARK_MARK)
        elif kind == 'u':
            card.text(s, x, base + cap * 0.22, cap * SUB, bold=True)
        elif kind == 'p':
            card.text(s, x, base - cap * 0.42, cap * SUB, bold=False)
        elif kind == 'q':
            card.text('1', x, base - cap * 0.42, cap * 0.72, bold=True)
            card.line(x + 9, base + 3, x + 20, base - cap * 1.0, 3.0)
            card.text('x', x + 19, base + cap * 0.02, cap * 0.85, bold=True)
        elif kind == 's':
            outline(x, base - 26, x + SLOT_W, base + 10, card.INK)
            kx = x + SLOT_W - 73.0     # the slider pushed over to RUN, flush against the slot's
            outline(kx, base - 20, kx + 73, base + 4, card.INK, 2.4)   # right end (190)
            for j in range(1, 24):
                xx = kx + j * 73 / 24
                card.line(xx, base - 17, xx, base + 1, 1.4)
        x += w + gap_after(i)
    card.out.append('</g>')


B, T, K, F, G, Y, Z, U, P, S, Q = 'b', 't', 'k', 'f', 'g', 'y', 'z', 'u', 'p', 's', 'q'
# (baseline, left, right, tokens), measured on the scan
LINES = [
    (95, 55, 1413, [(B, 'POWER ON:'), (T, ' CLEARS REGISTERS, FLAGS; SETS DEGREES; RESETS TOP KEYS TO'), (Q, ''), (T, ',ETC.')]),
    (135, 54, 1222, [(B, 'LOAD PROGRAM FROM CARD:'), (T, ' SET SWITCH TO RUN (W/PRGM'), (S, ''), (T, 'RUN).')]),
    (174, 54, 1384, [(B, 'ALL DECIMAL POINTS LIT:'), (T, ' LOW BATTERY.'), (B, ' FLASHING 0:'),
                     (T, ' IMPROPER OPERATION;'), (K, 'CLx'), (T, '.')]),
    (214, 54, 1328, [(B, 'ROUND DISPLAY TO n =0,1,...,9 DECIMAL PLACES:'), (T, ' SCIENTIFIC'), (K, 'DSP'), (K, 'n'),
                     (T, 'OR FIXED')]),
    (254, 54, 1238, [(T, 'NOTATION'), (K, 'DSP'), (K, '•'), (K, 'n'),
                     (T, '. DISPLAY OVERFLOW FORCES SCIENTIFIC NOTATION.')]),
    (293, 54, 951, [(B, 'BLUE FUNCTION:'), (G, 'g'), (T, 'FOLLOWED BY BLUE LABELLED KEY.')]),
    (334, 53, 1340, [(B, 'GOLD FUNCTION OR ITS INVERSE:'), (F, 'f'), (T, 'OR'), (F, 'f-1'),
                     (T, 'FOLLOWED BY GOLD LABELLED KEY.')]),
    (373, 53, 1119, [(B, 'CLEAR PREFIX:'), (F, 'f'), (Y, 'PREFIX'), (B, '. OVERRIDE PREFIX:'),
                     (T, ' PRESS NEW PREFIX.')]),
    (413, 54, 1012, [(B, 'MINUTES AND SECONDS:'), (T, ' 2 DIGITS EACH, e.g., 3°6\'5" IS 3.0605.')]),
    (453, 53, 1413, [(B, 'REGISTER R'), (U, '9'), (B, ' CHANGED:'), (F, 'f'), (Y, 'R→P'), (T, ','), (F, 'f-1'),
                     (Y, 'R→P'), (T, ',TRIG FUNCTIONS, AND COMPARISON TESTS.')]),
    (493, 53, 800, [(B, 'STOP PROGRAM:'), (K, 'R/S'), (B, '. CONTINUE AGAIN:'), (K, 'R/S'), (B, ' .')]),
    (539, 53, 1276, [(B, 'SET ANGLE MODE:'), (G, 'g'), (Z, 'DEG'), (T, ','), (G, 'g'), (Z, 'RAD'), (T, ', OR'),
                     (G, 'g'), (Z, 'GRD'), (T, '. STAYS SET UNTIL CHANGED.')]),
    (583, 53, 1313, [(B, 'STACK:'), (T, ' ALL ENTRIES INCLUDING'), (K, 'RCL'), (K, 'n'), (T, 'AND'), (G, 'g'),
                     (Z, 'LST x'), (T, 'RAISE STACK EXCEPT')]),
    (622, 53, 677, [(T, 'THOSE FOLLOWING'), (K, 'ENTER↑'), (T, 'OR'), (K, 'CLx'), (T, '.')]),
    (676, 53, 635, [(B, 'COORDINATE CONVERSION:'), (F, 'f'), (Y, 'R→P'), (T, ':')]),
    (731, 54, 662, [(B, 'EXAMPLE:'), (T, ' (3 × 4 + 5! × tan 7°)/9'), (P, '3'), (T, ' = 0.04.')]),
    (786, 222, 1307, [(K, '3'), (K, 'ENTER↑'), (K, '4'), (K, '×'), (K, '5'), (G, 'g'), (Z, 'n!'), (K, '7'),
                      (F, 'f'), (Y, 'TAN'), (K, '×'), (K, '+'), (K, '9'), (K, 'ENTER↑'), (K, '3'), (G, 'g'),
                      (Z, 'y^x'), (K, '÷')]),
]


def conversions():
    """The two coordinate-conversion diagrams: y -> theta -> Y over x -> r -> X, and the inverse."""
    def row(xl, xm, xr, a, b, c, base):
        card.text(a, xl, base, CAP, 'middle', bold=True)
        card.text(b, xm, base, CAP, 'middle', bold=True)
        card.text(c, xr, base, CAP, 'middle', bold=True)
        y = base - CAP * 0.42
        card.line(xl + 16, y, xm - 18, y, card.LINE)
        card.line(xm + 18, y, xr - 28, y, card.LINE)
        head(xr - 14, y)

    def head(x, y):
        a, b = card.u(x), card.u(y)
        h, w = card.u(20), card.u(8)
        card.out.append(f'<path d="M {a:.4f},{b:.4f} L {a - h:.4f},{b - w:.4f} L {a - h:.4f},{b + w:.4f} Z" fill="{card.INK}"/>')
    row(674, 771, 878, 'y', 'θ', 'Y', 662)
    row(671, 771, 881, 'x', 'r', 'X', 696)
    row(1097, 1205, 1305, 'θ', 'y', 'Y', 662)
    row(1097, 1205, 1308, 'r', 'x', 'X', 696)


def frame():
    x0, y0, x1, y1, r = 33.5, 37.5, 1434.0, 828.5, 40.0
    K = 0.5523
    u = card.u
    d = (f'M {u(391):.4f},{u(y0):.4f} H {u(x0 + r):.4f} '
         f'C {u(x0 + r - K * r):.4f},{u(y0):.4f} {u(x0):.4f},{u(y0 + r - K * r):.4f} {u(x0):.4f},{u(y0 + r):.4f} '
         f'V {u(y1 - r):.4f} '
         f'C {u(x0):.4f},{u(y1 - r + K * r):.4f} {u(x0 + r - K * r):.4f},{u(y1):.4f} {u(x0 + r):.4f},{u(y1):.4f} '
         f'H {u(318):.4f} M {u(1143):.4f},{u(y1):.4f} H {u(x1 - r):.4f} '
         f'C {u(x1 - r + K * r):.4f},{u(y1):.4f} {u(x1):.4f},{u(y1 - r + K * r):.4f} {u(x1):.4f},{u(y1 - r):.4f} '
         f'V {u(y0 + r):.4f} '
         f'C {u(x1):.4f},{u(y0 + r - K * r):.4f} {u(x1 - r + K * r):.4f},{u(y0):.4f} {u(x1 - r):.4f},{u(y0):.4f} '
         f'H {u(1072):.4f}')
    card.out.append(f'<path d="{d}" fill="none" stroke="{card.INK}" stroke-width="{u(5.0):.4f}"/>')


def build():
    card.out = []
    place_line([(B, 'HEWLETT-PACKARD HP-65 USER AIDS')], 49, 403, 1063, cap=26.0)
    for base, left, right, tokens in LINES:
        place_line(tokens, base, left, right)
    conversions()
    # the second conversion's key sits before its diagram, on the coordinate line
    place_line([(F, 'f-1'), (Y, 'R→P'), (T, ':')], 676, 925, 1066)
    place_line([(T, 'MADE IN U.S.A., PATENT PENDING, 3.75V 500mW')], 838, 329, 1134, cap=25.0)
    frame()
    return card.out


def main():
    body = build()
    height = card.u(H_PX)
    svg = (
        '<?xml version="1.0" encoding="UTF-8" standalone="no"?>\n'
        f'<svg version="1.1" width="145.5" height="{height:.1f}" viewBox="0 0 145.5 {height:.1f}" '
        'xmlns="http://www.w3.org/2000/svg">\n'
        '<title>HP-65 back label</title>\n'
        '<desc>Drawn by tools/make_65_back.py from Eric Rechlin\'s definitive scan of the HP-65 '
        'back label (65-back-definitive.jpg). Text: TeX Gyre Heros standing in for Helvetica.</desc>\n'
        + '\n'.join(body) + '\n</svg>\n')
    OUT.write_text(svg, encoding='utf-8')
    print(f'wrote {OUT} (145.5 x {height:.1f})')


if __name__ == '__main__':
    main()
