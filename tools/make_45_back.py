#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the HP-45 back label (HEWLETT-PACKARD HP-45 INSTRUCTIONS) as SVG.

    python3 tools/make_45_back.py     # writes native/back_labels/45 Back.svg

The Classic back labels in vector form. The text
is transcribed from 45-back-alternative-9.jpg (955 x 980 px, the
legible one of his alternatives); his original 45-back.jpg (493 x 476 px) sets
the layout, and the alternative matches it. Lines are set as runs of text and
inline keys (boxed, or filled for the gold function keys), each line scaled to
the card's width. The operation diagrams are splines through the scan's arrow
points, as tools/make_35_back.py draws them. The ink is the core's (placeholder
fill here).
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import make_35_back as card  # the shared helpers: glyph widths, text, boxes, arrows

OUT = ROOT / 'native/back_labels/45 Back.svg'
PX = 955.0
card.S = 150.0 / PX          # scan px -> units (this card's scan)
CAP = 15.0                   # body capitals, scan px
LEFT, RIGHT = 68.0, 905.0    # the text column
GOLD = 'gold'


def wpx(s, cap, bold=False):
    """A string's width in scan px at capitals cap (card.width gives units)."""
    return card.width(s, cap, bold=bold) / card.S


GOLD_MARK = '#d4af37'        # the core paints shapes with this fill gold (native/back_diagram.c)
DARK_MARK = '#010101'        # ... and this one dark, for the text printed on a gold key
SUB = 0.72                   # subscript and superscript size, of the capitals


BASE = [98, 125, 153, 182, 209, 236, 264, 291, 318, 346, 374, 401, 428, 455, 483, 510, 538, 564, 594, 622]
EXT = [(44, 494), (44, 598), (44, 905), (43, 903), (42, 905), (43, 823), (42, 895), (42, 300), (42, 905),
       (41, 770), (42, 868), (43, 619), (43, 838), (48, 709), (44, 859), (39, 841), (39, 595), (39, 747),
       (39, 875), (42, 472)]   # each line's baseline and ink extent in the rectified scan (px)


def key_box(x0, y0, x1, y1, colour):
    """A key outline: a rectangle drawn as a stroke in the given colour."""
    xa, ya, xb, yb = card.u(x0), card.u(y0), card.u(x1), card.u(y1)
    card.out.append(f'<path d="M {xa:.4f},{ya:.4f} H {xb:.4f} V {yb:.4f} H {xa:.4f} Z" fill="none" '
                    f'stroke="{colour}" stroke-width="{card.u(card.LINE):.4f}" stroke-linejoin="miter"/>')


def place_line(tokens, base, cap=CAP, left=None, right=None):
    """Lay the line out at its natural width from left, then stretch it horizontally to fill
    [left, right] (the scan's type is more condensed than Heros). Tokens:
    ('b', s) bold, ('t', s) plain, ('k', s) a boxed key, ('g', s) a gold key (filled, blank),
    ('y', s) a key outlined and lettered in gold, ('u', s) a subscript, ('p', s) a superscript."""
    PAD, GAP = 10.0, 5.0

    def run_w(kind, s_):
        if kind in 'ky':
            return wpx(s_, cap) + PAD
        if kind == 'g':
            return GOLD_W
        if kind in 'up':
            return wpx(s_, cap * SUB)
        return wpx(s_.lstrip(' ') if False else s_, cap, kind == 'b')
    def gap_after(i):
        # a gap between tokens, but none against a subscript or superscript (they sit tight to their letter)
        if i + 1 >= len(tokens):
            return 0.0
        return 0.0 if tokens[i][0] in 'up' or tokens[i + 1][0] in 'up' else GAP
    width = sum(run_w(k, s_) + gap_after(i) for i, (k, s_) in enumerate(tokens))
    sx = (right - left) / width
    print('ratio', round(sx, 3), file=sys.stderr)
    card.out.append(f'<g transform="translate({card.u(left):.4f},0) scale({sx:.5f},1) translate({-card.u(left):.4f},0)">')
    x = left
    for i, (kind, s_) in enumerate(tokens):
        w = run_w(kind, s_)
        if kind in 'kyg':
            top, bot = base - cap * 1.25, base + cap * 0.32
            if kind == 'g':
                gold_key(x, top, x + w, bot)
            else:
                key_box(x, top, x + w, bot, GOLD_MARK if kind == 'y' else card.INK)
                card.text(s_, x + w / 2, base, cap, 'middle', bold=kind == 'y', colour=GOLD_MARK if kind == 'y' else None)
        elif kind == 'u':
            card.text(s_, x, base + cap * 0.28, cap * SUB, bold=False)
        elif kind == 'p':
            card.text(s_, x, base - cap * 0.42, cap * SUB, bold=False)
        else:
            lead = len(s_) - len(s_.lstrip(' '))             # a leading space advances, it is not drawn
            card.text(s_.strip(' '), x + wpx(' ' * lead, cap, kind == 'b'), base, cap, bold=kind == 'b')
        x += w + gap_after(i)
    card.out.append('</g>')


GOLD_W = 44.0                # a blank gold key, scan px


def lines():
    """The running text, one line per entry: (baseline, tokens), from the alternative
    scan; the subscripts are printed as subscripts (R1 .. R9, r1 .. r9, Rn, rn)."""
    K, G, B, T, U, P, Y = 'k', 'g', 'b', 't', 'u', 'p', 'y'
    return [
        (103, [(B, 'LOW BATTERY:'), (T, ' LIGHTS ALL DECIMAL POINTS.')]),
        (124, [(B, 'BLINKING DISPLAY:'), (T, ' IMPROPER OPERATION, PRESS'), (K, 'CLx'), (T, '.')]),
        (147, [(B, 'GOLD LETTER FUNCTIONS:'), (T, ' PRESS'), (G, ' '), (T, ', THEN KEY ASSOCIATED WITH THE FUNCTION.')]),
        (171, [(B, 'ROUNDING:'), (K, 'FIX'), (K, 'n'), (T, 'OR'), (G, ' '), (Y, 'SCI'), (K, 'n'),
               (T, 'ROUNDS DISPLAY TO n = 0, 1, ..., 9 DECIMAL')]),
        (192, [(T, 'PLACES IN FIXED OR SCIENTIFIC NOTATION. OVERFLOW FORCES SCIENTIFIC NOTATION.')]),
        (213, [(B, 'STACK REGISTERS:'), (T, ' X, Y, Z, AND T CONTAINING x, y, z, AND t. x IS DISPLAYED.')]),
        (234, [(B, 'STORAGE REGISTERS:'), (T, ' R'), (U, '1'), (T, ', R'), (U, '2'), (T, ', ..., R'), (U, '9'),
               (T, ' CONTAINING r'), (U, '1'), (T, ', r'), (U, '2'), (T, ', ..., r'), (U, '9'), (T, '.'),
               (K, 'STO'), (K, 'n'), (T, 'STORES x → R'), (U, 'n'), (T, '.')]),
        (255, [(K, 'RCL'), (K, 'n'), (T, 'RECALLS r'), (U, 'n'), (T, ' → X.')]),
        (288, [(B, 'REGISTER ARITHMETIC:'), (K, 'STO'), (K, '×'), (K, 'n'), (T, 'STORES r'), (U, 'n'),
               (T, ' × x → R'), (U, 'n'), (T, ', x UNCHANGED.'), (K, 'RCL'), (K, '×'), (K, 'n')]),
        (310, [(T, 'RECALLS x × r'), (U, 'n'), (T, ' → X, r'), (U, 'n'), (T, ' UNCHANGED. ALSO WORKS USING'),
               (K, '+'), (K, '−'), (T, 'AND'), (K, '÷'), (T, '.')]),
        (335, [(B, 'CLEARING:'), (K, 'CLx'), (T, 'CLEARS DISPLAY;'), (G, ' '), (Y, 'CLEAR'),
               (T, 'CLEARS STACK AND R'), (U, '5'), (T, ' THROUGH R'), (U, '8'), (T, '.')]),
        (357, [(T, 'TURNING HP-45 OFF, THEN ON, CLEARS ENTIRE MACHINE.')]),
        (390, [(B, 'SUMMING:'), (K, 'Σ+'), (T, 'SIMULTANEOUSLY ACCUMULATES n → R'), (U, '5'), (T, ', Σx'), (P, '2'),
               (T, ' → R'), (U, '6'), (T, ', Σx → R'), (U, '7'), (T, ', AND')]),
        (412, [(T, 'Σy → R'), (U, '8'), (T, '. USE'), (G, ' '), (Y, 'CLEAR'), (T, 'PRIOR TO STARTING ACCUMULATION.')]),
        (445, [(B, 'TRIGONOMETRY:'), (G, ' '), (Y, 'DEG'), (T, ','), (G, ' '), (Y, 'RAD'), (T, ', OR'), (G, ' '),
               (Y, 'GRD'), (T, 'SELECTS MODE. TURNS ON IN')]),
        (467, [(T, 'DECIMAL DEGREES. CONVERSIONS WITH'), (G, ' '), (Y, 'D.MS→'), (T, 'USE FORMAT D.MMSS, e.g.,')]),
        (489, [(T, "33°6'5\" IS 33.0605. TRIG FUNCTIONS (BLACK KEYS) CLEAR R"), (U, '9'), (T, '.')]),
        (519, [(B, 'LAST x:'), (G, ' '), (Y, 'LAST x'), (T, 'RECALLS x LOST IN EVALUATING LAST FUNCTION.')]),
        (545, [(B, 'STACK:'), (T, 'ALL ENTRIES INCLUDING'), (K, 'RCL'), (K, 'n'), (T, 'AND'), (G, ' '),
               (Y, 'LAST x'), (T, 'RAISE STACK EXCEPT')]),
        (570, [(T, 'THOSE FOLLOWING'), (K, 'ENTER↑'), (T, ','), (K, 'CLx'), (T, ', OR'), (K, 'Σ+'), (T, '.')]),
    ]


def gold_key(x0, y0, x1, y1):
    """A gold key: a filled box the size of a key (the shift keys print blank)."""
    xa, ya, xb, yb = card.u(x0), card.u(y0), card.u(x1), card.u(y1)
    card.out.append(f'<path d="M {xa:.4f},{ya:.4f} H {xb:.4f} V {yb:.4f} H {xa:.4f} Z" fill="{GOLD_MARK}"/>')


def D(x, y):
    """The diagram sheet's coordinates (2x the rectified scan, from (30, 625)) to scan px."""
    return 30 + x / 2.0, 625 + y / 2.0


def kbox(x0, y0, x1, y1, label=None, colour=None, bold=False, cap=13):
    """A key outline (sheet coordinates), its label centred; colour None is the card's white."""
    a, b = D(x0, y0), D(x1, y1)
    key_box(a[0], a[1], b[0], b[1], colour or card.INK)
    if label:
        card.text(label, (a[0] + b[0]) / 2, (a[1] + b[1]) / 2 + cap * 0.36, cap, 'middle', bold=bold,
                  colour=colour)


def kgold(x0, y0, x1, y1):
    a, b = D(x0, y0), D(x1, y1)
    gold_key(a[0], a[1], b[0], b[1])


def lbl(s, x, y, cap=13):
    """A register letter or word centred at the sheet point (x, y)."""
    a = D(x, y)
    card.text(s, a[0], a[1] + cap * 0.36, cap, 'middle', bold=False)


def arr(pts):
    card.arrow([D(*p) for p in pts])


def seg(x0, y0, x1, y1):
    a, b = D(x0, y0), D(x1, y1)
    card.line(a[0], a[1], b[0], b[1], card.LINE)


def small_arrow(x0, y0, x1, y1, head=4.0):
    """A short arrow (sheet coordinates) with a small head, for the x<>y key."""
    a, b = D(x0, y0), D(x1, y1)
    dx, dy = b[0] - a[0], b[1] - a[1]
    n = (dx * dx + dy * dy) ** 0.5
    dx, dy = dx / n, dy / n
    card.line(a[0], a[1], b[0] - dx * head, b[1] - dy * head, card.LINE * 0.8)
    bx, by = b[0] - dx * head, b[1] - dy * head
    p = [card.u(v) for v in (b[0], b[1], bx - dy * head * 0.5, by + dx * head * 0.5,
                              bx + dy * head * 0.5, by - dx * head * 0.5)]
    card.out.append(f'<path d="M {p[0]:.4f},{p[1]:.4f} L {p[2]:.4f},{p[3]:.4f} L {p[4]:.4f},{p[5]:.4f} Z" '
                    f'fill="{card.INK}"/>')


def stack(xl, xr, rows, targets='TZYX', left='tzyx'):
    """The register letters down both sides of a diagram."""
    for n, y in zip(left, rows):
        lbl(n, xl, y)
    for n, y in zip(targets, rows):
        lbl(n, xr, y, 12.5)


def diagrams():
    """The ten operation diagrams, read off the rectified scan (sheet coordinates: see D)."""
    # ENTER: t is lost; z, y, x each go up a register; x also stays
    kbox(182, 22, 317, 62, 'ENTER\u2191', cap=10.5)
    stack(175, 330, [95, 142, 188, 235])
    arr([(200, 145), (240, 133), (280, 110), (313, 95)])
    arr([(200, 190), (240, 180), (280, 155), (313, 142)])
    arr([(200, 235), (240, 225), (282, 200), (313, 188)])
    arr([(200, 235), (313, 235)])
    # x<>y
    kbox(540, 25, 612, 63)
    lbl('x', 555, 44)
    lbl('y', 598, 44)
    small_arrow(566, 36, 586, 36)
    small_arrow(586, 52, 566, 52)
    stack(487, 648, [97, 145, 190, 238])
    arr([(520, 97), (632, 97)])
    arr([(520, 145), (632, 145)])
    arr([(520, 195), (565, 205), (600, 230), (632, 238)])
    arr([(520, 238), (565, 228), (600, 200), (632, 190)])
    # R-down
    kbox(855, 25, 927, 62, 'R\u2193', cap=13)
    stack(808, 965, [100, 147, 192, 240])
    arr([(835, 98), (880, 115), (920, 140), (945, 147)])
    arr([(835, 147), (880, 160), (920, 185), (945, 192)])
    arr([(835, 192), (880, 205), (920, 230), (945, 240)])
    arr([(832, 238), (862, 215), (884, 150), (910, 108), (945, 97)])
    # ln, SIN and the gold ->D.MS: x - f(x) -> X
    kbox(1132, -30, 1176, 18, 'ln', cap=12)
    kbox(1190, -30, 1262, 18, 'SIN', cap=12)
    kgold(1068, 25, 1145, 68)
    kbox(1158, 32, 1253, 65, '\u2192D.MS', colour=GOLD_MARK, bold=True, cap=11)
    lbl(', etc.', 1305, 58, 11)
    stack(1125, 1280, [100, 148, 195, 242])
    for y in (100, 148, 195):
        arr([(1150, y), (1262, y)])
    seg(1150, 242, 1190, 242)
    lbl('f(x)', 1215, 242, 12)
    arr([(1238, 242), (1266, 242)])
    # % and the gold delta%: x -> f(x,y) -> X
    kbox(1410, 28, 1452, 68, '%', cap=12)
    kgold(1473, 25, 1548, 68)
    kbox(1553, 28, 1628, 68, '\u0394%', colour=GOLD_MARK, bold=True, cap=12)
    stack(1435, 1605, [100, 148, 195, 242])
    for y in (100, 148, 195):
        arr([(1470, y), (1588, y)])
    seg(1456, 230, 1466, 240)
    small_arrow(1464, 238, 1486, 246)
    lbl('f(x, y)', 1528, 242, 12)
    arr([(1572, 242), (1590, 242)])
    # row two: the four arithmetic keys, then y^x
    for x0, x1, g in ((152, 190, '+'), (213, 252, '\u2212'), (268, 308, '\u00d7'), (327, 367, '\u00f7')):
        kbox(x0, 270, x1, 305, g, cap=12)
    kgold(168, 320, 243, 363)
    kbox(262, 322, 337, 362, colour=GOLD_MARK)
    a = D(290, 345)
    card.text('y', a[0], a[1] + 4.7, 13, 'middle', bold=True, colour=GOLD_MARK)
    a = D(312, 335)
    card.text('x', a[0], a[1], 9, 'middle', bold=False, colour=GOLD_MARK)
    stack(165, 327, [398, 445, 492, 540])
    arr([(195, 397), (312, 397)])
    arr([(195, 398), (245, 408), (285, 430), (313, 445)])
    arr([(200, 445), (245, 455), (285, 480), (313, 492)])
    seg(180, 506, 192, 528)
    small_arrow(190, 526, 212, 540)
    lbl('y', 228, 540, 13)
    a = D(246, 530)
    card.text('x', a[0], a[1], 9, 'middle', bold=False)
    arr([(264, 540), (313, 540)])
    # ->P
    kbox(530, 325, 610, 362, '\u2192P', cap=13)
    stack(487, 646, [400, 447, 493, 541])
    arr([(520, 400), (632, 400)])
    arr([(520, 447), (632, 447)])
    seg(515, 493, 545, 493)
    lbl('\u03b8', 570, 493)
    arr([(595, 493), (632, 493)])
    seg(515, 541, 545, 541)
    lbl('r', 570, 541)
    arr([(595, 541), (632, 541)])
    # ->R
    kgold(805, 322, 880, 363)
    kbox(902, 328, 975, 362, '\u2192R', colour=GOLD_MARK, bold=True, cap=13)
    stack(807, 962, [400, 447, 493, 541], left='tz\u03b8r')
    arr([(830, 400), (945, 400)])
    arr([(830, 447), (945, 447)])
    seg(830, 493, 860, 493)
    lbl('y', 885, 493)
    arr([(910, 493), (945, 493)])
    seg(830, 541, 860, 541)
    lbl('x', 885, 541)
    arr([(910, 541), (945, 541)])
    # x-bar s
    kgold(1120, 322, 1195, 366)
    kbox(1210, 325, 1288, 365, 'x\u0304 s', colour=GOLD_MARK, bold=True, cap=13)
    stack(1120, 1275, [405, 452, 497, 545])
    arr([(1145, 445), (1185, 435), (1225, 412), (1262, 404)])
    arr([(1142, 490), (1185, 480), (1225, 458), (1262, 450)])
    lbl('S', 1188, 497, 13)
    a = D(1203, 505)
    card.text('x', a[0], a[1], 9, 'middle', bold=False)
    arr([(1220, 497), (1262, 497)])
    lbl('x\u0304', 1210, 545, 13)
    arr([(1230, 545), (1262, 545)])
    # RCL sigma+
    kbox(1435, 330, 1507, 366, 'RCL', cap=12)
    kbox(1527, 330, 1603, 366, '\u03a3+', cap=12)
    stack(1435, 1590, [402, 450, 497, 543])
    arr([(1458, 493), (1480, 452), (1522, 417), (1575, 404)])
    arr([(1458, 540), (1485, 500), (1525, 464), (1575, 452)])
    lbl('r', 1510, 497, 13)
    a = D(1524, 505)
    card.text('8', a[0], a[1], 9, 'middle', bold=False)
    arr([(1548, 497), (1578, 497)])
    lbl('r', 1510, 545, 13)
    a = D(1524, 553)
    card.text('7', a[0], a[1], 9, 'middle', bold=False)
    arr([(1548, 545), (1578, 545)])


def build():
    card.out = []
    title = 'HEWLETT-PACKARD HP-45 INSTRUCTIONS'
    card.text(title, 481, 75, 18, 'middle')
    for (base, tokens), b2, (l2, r2) in zip(lines(), BASE, EXT):
        place_line(tokens, b2, left=l2, right=r2)
    diagrams()
    place_line([('t', 'MADE IN U.S.A., PATENT PENDING, 3.75 V 500 mW')], 928, left=222, right=742)
    frame()
    return card.out


def frame():
    """The rounded frame: its top broken by the title, its corners rounded at all four."""
    x0, y0, x1, y1 = 30.0, 58.0, 920.0, 930.0
    r = 38.0
    K = 0.5523
    d = (f'M {card.u(208):.4f},{card.u(y0):.4f} H {card.u(x0 + r):.4f} '
         f'C {card.u(x0 + r - K * r):.4f},{card.u(y0):.4f} {card.u(x0):.4f},{card.u(y0 + r - K * r):.4f} {card.u(x0):.4f},{card.u(y0 + r):.4f} '
         f'V {card.u(y1 - r):.4f} '
         f'C {card.u(x0):.4f},{card.u(y1 - r + K * r):.4f} {card.u(x0 + r - K * r):.4f},{card.u(y1):.4f} {card.u(x0 + r):.4f},{card.u(y1):.4f} '
         f'H {card.u(210):.4f} M {card.u(750):.4f},{card.u(y1):.4f} H {card.u(x1 - r):.4f} '
         f'C {card.u(x1 - r + K * r):.4f},{card.u(y1):.4f} {card.u(x1):.4f},{card.u(y1 - r + K * r):.4f} {card.u(x1):.4f},{card.u(y1 - r):.4f} '
         f'V {card.u(y0 + r):.4f} '
         f'C {card.u(x1):.4f},{card.u(y0 + r - K * r):.4f} {card.u(x1 - r + K * r):.4f},{card.u(y0):.4f} {card.u(x1 - r):.4f},{card.u(y0):.4f} '
         f'H {card.u(757):.4f}')
    card.out.append(f'<path d="{d}" fill="none" stroke="{card.INK}" stroke-width="{card.u(3.0):.4f}"/>')


def write(path):
    body = build()
    height = card.u(PX * 980 / PX)
    svg = (
        '<?xml version="1.0" encoding="UTF-8" standalone="no"?>\n'
        f'<svg version="1.1" width="150" height="{height:.1f}" viewBox="0 0 150 {height:.1f}" '
        'xmlns="http://www.w3.org/2000/svg">\n'
        '<title>HP-45 back label</title>\n'
        '<desc>Drawn by tools/make_45_back.py from Eric Rechlin\'s 45-back-alternative-9.jpg, with his '
        'original 45-back.jpg for the layout. Text: TeX Gyre Heros.</desc>\n'
        + '\n'.join(body) + '\n</svg>\n')
    path.write_text(svg, encoding='utf-8')
    print(f'wrote {path} (150 x {height:.1f})')


if __name__ == '__main__':
    write(OUT)
