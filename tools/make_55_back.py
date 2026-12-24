#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the HP-55 back label (HEWLETT-PACKARD HP-55 INSTRUCTIONS) as SVG.

    python3 tools/make_55_back.py     # writes native/back_labels/55 Back.svg

Text and drawing are read from his
55-back-alternative.jpg (653 x 616 px, the legible one of his alternatives; his
original 55-back.jpg sets the layout and agrees), perspective-rectified so the
frame is square (corners found by eye, see RECT below) and enlarged 2x: all the
coordinates here are that sheet's pixels (1306 x 1232). Two columns under the
mode headings RUN, PRGM and TIMER. A line is a run of bold labels, plain text,
inline keys (outlined) and the gold f and blue g shift keys (filled, dark
lettering) at its natural width, then stretched horizontally to the extent the
scan shows. The ink is the core's; #d4af37 gold, #3aa6d9 blue and #010101 dark
are its markers (native/back_diagram.c).

RECT: src (TL, TR, BR, BL) in the photo = (37,25) (621,24) (631,592) (11,591),
mapped to (28,26) (626,26) (626,592) (28,592), then x2.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import make_35_back as card  # the shared helpers: glyph widths, text, boxes

OUT = ROOT / 'native/back_labels/55 Back.svg'
W_PX, H_PX = 1306.0, 1232.0
card.S = 150.0 / W_PX
card.LINE = 3.0
CAP, KCAP = 20.0, 15.5
GOLD_MARK, BLUE_MARK, DARK_MARK = '#d4af37', '#3aa6d9', '#010101'
SUB = 0.62
PAD, GAP = 14.0, 6.0
KEY_W = 34.0


def wpx(s, cap, bold=False):
    return card.width(s, cap, bold=bold) / card.S


def rect(x0, y0, x1, y1, attrs):
    xa, ya, xb, yb = card.u(x0), card.u(y0), card.u(x1), card.u(y1)
    card.out.append(f'<path d="M {xa:.4f},{ya:.4f} H {xb:.4f} V {yb:.4f} H {xa:.4f} Z" {attrs}/>')


def outline(x0, y0, x1, y1, colour=None, w=None):
    rect(x0, y0, x1, y1, f'fill="none" stroke="{colour or card.INK}" stroke-width="{card.u(w or card.LINE):.4f}" '
                         'stroke-linejoin="miter"')


def filled(x0, y0, x1, y1, colour):
    rect(x0, y0, x1, y1, f'fill="{colour}"')


def head(x, y, d=1, size=17.0, half=7.0, colour=None):
    """A filled arrow head with its tip at (x, y), pointing right (d=1) or left (d=-1)."""
    a, b = card.u(x), card.u(y)
    h, w = card.u(size) * d, card.u(half)
    card.out.append(f'<path d="M {a:.4f},{b:.4f} L {a - h:.4f},{b - w:.4f} L {a - h:.4f},{b + w:.4f} Z" '
                    f'fill="{colour or card.INK}"/>')


def arrow_line(x0, y0, x1, y1=None):
    """A horizontal rule from x0 to x1 with its head at x1."""
    y1 = y0 if y1 is None else y1
    card.line(x0, y0, x1 - 14, y1, card.LINE * 0.9)
    head(x1, y1)


def bracket_label(s, x, base, colour, cap=KCAP * 0.85):
    """A small label over a bracket (the printed legend above a key's own function)."""
    w = wpx(s, cap, True)
    card.text(s, x + 4, base - 13, cap, bold=True, colour=colour)
    y = base - 6
    card.line(x, y, x + w + 8, y, 2.2)
    card.line(x, y, x, y + 6, 2.2)
    card.line(x + w + 8, y, x + w + 8, y + 6, 2.2)


# tokens: b bold, t plain, k key, f gold key, g blue key, a gold-lettered bracket label, c blue-lettered one,
# u subscript, p superscript
def run_w(kind, s, cap):
    if kind == 'b':
        return wpx(s, cap, True)
    if kind == 't':
        return wpx(s, cap)
    if kind == 'k':
        return wpx(s, KCAP, True) + PAD
    if kind in 'fg':
        return KEY_W
    if kind in 'ac':
        return wpx(s, KCAP * 0.85, True) + 8
    if kind in 'up':
        return wpx(s, cap * SUB, True)
    raise ValueError(kind)


def place_line(tokens, base, left, right, cap=CAP):
    def gap_after(i):
        if i + 1 >= len(tokens):
            return 0.0
        a, b = tokens[i][0], tokens[i + 1][0]
        if a in 'up' or b in 'up':
            return 0.0
        if a in 'bt' and b in 'bt':
            return 0.0
        return GAP
    width = sum(run_w(k, s, cap) + gap_after(i) for i, (k, s) in enumerate(tokens))
    sx = (right - left) / width
    print('ratio', round(sx, 3), file=sys.stderr)
    card.out.append(f'<g transform="translate({card.u(left):.4f},0) scale({sx:.5f},1) translate({-card.u(left):.4f},0)">')
    x = left
    top, bot = base - 23, base + 7
    for i, (kind, s) in enumerate(tokens):
        w = run_w(kind, s, cap)
        if kind in 'bt':
            lead = len(s) - len(s.lstrip(' '))
            card.text(s.strip(' '), x + wpx(' ' * lead, cap, kind == 'b'), base, cap, bold=kind == 'b')
        elif kind == 'k':
            outline(x, top, x + w, bot)
            card.text(s, x + w / 2, base - 1, KCAP, 'middle', bold=True)
        elif kind in 'fg':
            filled(x, top - 1, x + w, bot + 1, GOLD_MARK if kind == 'f' else BLUE_MARK)
            card.text(s, x + w / 2, base, cap * 0.95, 'middle', bold=False, colour=DARK_MARK)
        elif kind in 'ac':
            bracket_label(s, x, base, GOLD_MARK if kind == 'a' else BLUE_MARK)
        elif kind == 'u':
            card.text(s, x, base + cap * 0.2, cap * SUB, bold=True)
        elif kind == 'p':
            card.text(s, x, base - cap * 0.42, cap * SUB, bold=False)
        x += w + gap_after(i)
    card.out.append('</g>')


B, T, K, F, G, A, C, U, P = 'b', 't', 'k', 'f', 'g', 'a', 'c', 'u', 'p'
DASH = ' – '
R0, R9 = [(T, 'R'), (U, '•0')], [(T, 'R'), (U, '•9')]


def reg(n, dot=False):
    return [(T, 'R'), (U, ('•' if dot else '') + str(n))]


# (baseline, left, right, tokens): the left column
LEFT_LINES = [
    (155, 70, 566, [(K, 'STO'), (K, 'n'), (T, 'STORES x VALUE IN ')] + reg(0) + [(T, DASH)] + reg(9) + [(T, '.')]),
    (188, 70, 603, [(K, 'RCL'), (K, 'n'), (T, 'RECALLS VALUE FROM ')] + reg(0) + [(T, DASH)] + reg(9) + [(T, '.')]),
    (224, 70, 627, [(F, 'f'), (A, 'CLR'), (T, 'CLEARS ')] + reg(0) + [(T, DASH)] + reg(9) + [(T, ' AND THE STACK.')]),
    (403, 70, 553, [(T, 'PRESS'), (G, 'g'), (C, 'CLR'), (T, 'BEFORE USING'), (K, 'Σ+'), (T, '.')]),
    (435, 70, 530, [(K, 'Σ+'), (T, 'SUMS BOTH X AND Y VALUES:')]),
    (541, 70, 628, [(K, 'RCL'), (K, 'Σ+'), (T, 'RECALLS r')] + [(U, '•1')] + [(T, ' AND r')] + [(U, '•3')]
     + [(T, ' TO X AND Y.')]),
    (573, 84, 593, [(T, 'PREVIOUS X AND Y VALUES ARE LOST.')]),
    (643, 72, 569, [(T, 'A FLASHING DISPLAY INDICATES AN')]),
    (678, 88, 628, [(T, 'IMPROPER OPERATION. PRESS ANY KEY.')]),
    (714, 70, 622, [(T, 'ALL DECIMAL POINTS LIT INDICATES LOW')]),
    (748, 84, 528, [(T, 'BATTERY. SWITCH TO AC POWER.')]),
    (828, 70, 589, [(K, 'BST'), (T, 'MOVES POINTER BACK ONE STEP.')]),
    (864, 70, 650, [(K, 'SST'), (T, 'MOVES POINTER FORWARD ONE STEP.')]),
    (903, 70, 590, [(F, 'f'), (A, 'X≤Y'), (T, '[LINE NUMBER] PROGRAMS A')]),
    (937, 84, 578, [(T, 'BRANCH IF X≤Y TO LINE SPECIFIED.')]),
    (1045, 70, 575, [(K, 'R/S'), (T, 'STARTS AND STOPS THE TIMER.')]),
    (1082, 70, 410, [(K, 'CLX'), (T, 'CLEARS THE TIMER.')]),
    (1124, 70, 597, [(K, '0'), (T, 'THRU'), (K, '9'), (T, 'STORES TIMES IN ')] + reg(0) + [(T, DASH)] + reg(9)),
    (1155, 86, 445, [(T, 'WHEN TIMER IS RUNNING.')]),
]
RIGHT_LINES = [
    (155, 664, 1216, [(K, 'STO'), (K, '•'), (K, 'n'), (T, 'STORES X VALUE IN ')] + reg(0, True) + [(T, DASH)]
     + reg(9, True) + [(T, '.')]),
    (188, 664, 1222, [(K, 'RCL'), (K, '•'), (K, 'n'), (T, 'RECALLS VALUE FROM ')] + reg(0, True) + [(T, DASH)]
     + reg(9, True) + [(T, '.')]),
    (222, 664, 1222, [(G, 'g'), (C, 'CLR'), (T, 'CLEARS ')] + reg(0, True) + [(T, DASH)] + reg(9, True)
     + [(T, ' AND THE STACK.')]),
    (354, 664, 1208, [(F, 'f'), (A, 'L.R.'), (T, 'CALCULATES THE COEFFICIENTS')]),
    (388, 680, 880, [(T, 'OF y = A + Bx.')]),
    (422, 664, 1205, [(T, 'GIVEN X,'), (K, 'ŷ'), (T, 'CALCULATES ŷ = A + Bx')]),
    (460, 683, 1138, [(T, 'BASED ON THE DATA IN ')] + reg(0, True) + [(T, DASH)] + reg(5, True) + [(T, '.')]),
    (600, 664, 1238, [(K, 'R/S'), (T, 'STARTS/STOPS PROGRAM EXECUTION.')]),
    (635, 664, 1195, [(K, 'SST'), (T, 'EXECUTES A PROGRAM ONE STEP')]),
    (670, 686, 822, [(T, 'AT A TIME.')]),
    (706, 664, 1200, [(K, 'BST'), (T, 'CLEARS PREFIX KEYS AND MOVES')]),
    (743, 686, 1150, [(T, 'POINTER TO THE TOP OF MEMORY.')]),
    (822, 668, 997, [(K, 'R/S'), (T, 'PROGRAMS A HALT.')]),
    (862, 668, 1140, [(K, 'GTO'), (T, '[LINE NUMBER] PROGRAMS A')]),
    (895, 686, 1070, [(T, 'BRANCH TO LINE SPECIFIED.')]),
    (935, 668, 1184, [(G, 'g'), (C, 'X=Y'), (T, '[LINE NUMBER] PROGRAMS A')]),
    (967, 688, 1170, [(T, 'BRANCH IF X=Y TO LINE SPECIFIED.')]),
    (1047, 668, 1243, [(K, 'EEX'), (T, 'SWITCHES THE HUNDREDTHS DIGITS')]),
    (1082, 690, 868, [(T, 'OFF AND ON.')]),
    (1122, 668, 1162, [(K, '0'), (T, 'THRU'), (K, '9'), (T, 'RECALLS TIMES FROM')]),
    (1156, 696, 1153, reg(0) + [(T, DASH)] + reg(9) + [(T, ' WHEN TIMER IS STOPPED.')]),
]


def txt(s, x, base, cap=CAP, bold=False, anchor='start', colour=None):
    card.text(s, x, base, cap, anchor, bold=bold, colour=colour)


def stats_table():
    """The statistics lines: n -> R.0 and so on, three columns of arrows."""
    rows = [(474, [('n', 77, 214, 'R', '•0'), ('Σx²', 282, 407, 'R', '•2'),
                   ('Σy²', 482, 611, 'R', '•4')]),
            (509, [('Σx', 75, 214, 'R', '•1'), ('Σy', 282, 407, 'R', '•3'),
                   ('Σxy', 482, 626, 'R', '•5')])]
    for base, cells in rows:
        for lab, x0, x1, r, sub in cells:
            txt(lab, x0, base)
            xa = x0 + wpx(lab, CAP) + 8
            xb = x1 - wpx(r, CAP) - wpx(sub, CAP * SUB, True) - 4
            arrow_line(xa, base - 8, xb)
            txt(r, xb + 2, base)
            card.text(sub, xb + 2 + wpx(r, CAP), base + CAP * 0.2, CAP * SUB, bold=True)
    txt('Σx', 190, 611)
    arrow_line(236, 603, 290)
    txt('X', 296, 611)
    txt('Σy', 360, 611)
    arrow_line(404, 603, 440)
    txt('Y', 448, 611)


def sto_matrix():
    """STO { - + x / } n STORES r_n { - + x / } x IN R0 - R9."""
    outline(70, 284, 123, 316)
    card.text('STO', 96.5, 306, KCAP, 'middle', bold=True)

    def brace(x, y0, y1, d):
        xm = (y0 + y1) / 2
        r = 12
        a = card.u
        # a curly brace as two cubic halves
        px = x
        qx = x + d * 10
        card.out.append(
            f'<path d="M {a(qx):.4f},{a(y0):.4f} C {a(px):.4f},{a(y0):.4f} {a(qx):.4f},{a(xm - 6):.4f} {a(px):.4f},{a(xm):.4f} '
            f'C {a(qx):.4f},{a(xm + 6):.4f} {a(px):.4f},{a(y1):.4f} {a(qx):.4f},{a(y1):.4f}" fill="none" '
            f'stroke="{card.INK}" stroke-width="{a(3.0):.4f}"/>')
    brace(132, 238, 362, 1)
    for sym, y0, y1 in (('−', 244, 272), ('+', 276, 304), ('×', 309, 337), ('÷', 341, 362)):
        outline(160, y0, 190, y1, None, 2.6)
        card.text(sym, 175, (y0 + y1) / 2 + 6, 15, 'middle', bold=True)
    brace(206, 238, 362, -1)
    outline(222, 284, 252, 316)
    card.text('n', 237, 306, KCAP, 'middle', bold=True)
    place_line([(T, 'STORES r'), (U, 'n')], 305, 262, 398)
    brace(408, 238, 362, 1)
    for sym, y in (('\u2212', 258), ('+', 290), ('\u00d7', 322), ('\u00f7', 352)):
        card.text(sym, 440, y + 7, 17, 'middle', bold=True)
    brace(466, 238, 362, -1)
    place_line([(T, 'x IN ')] + reg(0) + [(T, DASH)] + reg(9) + [(T, '.')], 305, 478, 628)


def percent_block():
    """[%] : BASE -> Y -> Y and PERCENT -> X, xy/100 -> X, -> LAST X."""
    outline(664, 252, 712, 282)
    card.text('%', 688, 274, KCAP, 'middle', bold=True)
    txt(':', 722, 272, CAP)
    txt('BASE', 745, 255, CAP)
    arrow_line(823, 246, 915)
    txt('Y', 918, 255)
    arrow_line(944, 246, 1195)
    txt('Y', 1198, 255)
    txt('PERCENT', 745, 292)
    arrow_line(860, 285, 915)
    txt('X', 918, 292)
    # X curves down to LAST X; xy/100 -> X
    card.out.append(f'<path d="M {card.u(944):.4f},{card.u(284):.4f} C {card.u(985):.4f},{card.u(282):.4f} {card.u(1015):.4f},{card.u(318):.4f} {card.u(1060):.4f},{card.u(318):.4f}" '
                    f'fill="none" stroke="{card.INK}" stroke-width="{card.u(card.LINE * 0.9):.4f}"/>')
    arrow_line(1060, 318, 1108)
    txt('LAST X', 1114, 325, CAP)
    txt('xy', 1043, 276, 17)
    card.line(1030, 285, 1085, 285, 2.6)
    txt('100', 1037, 307, 17)
    arrow_line(1095, 288, 1195)
    txt('X', 1198, 298)


def rp_diagrams():
    """The two small R<-P and R->P ladders under 'OF y = A + Bx'."""
    def ladder(x0, key, kcol, lab, boxes_l, boxes_r, labels):
        filled(x0, 476, x0 + 34, 506, GOLD_MARK if key == 'f' else BLUE_MARK)
        card.text(key, x0 + 17, 500, 19, 'middle', bold=False, colour=DARK_MARK)
        bracket_label(lab, x0 + 44, 506, kcol)
        for r, (y, a, b) in enumerate(((512, boxes_l[0], boxes_r[0]), (544, boxes_l[1], boxes_r[1]))):
            card.text(labels[r], x0 - 4, y + 22, CAP * 0.9, 'middle', bold=False)
            outline(x0 + 14, y, x0 + 44, y + 28, None, 2.4)
            card.text(a, x0 + 29, y + 21, 15, 'middle', bold=True)
            outline(x0 + 128, y, x0 + 158, y + 28, None, 2.4)
            card.text(b, x0 + 143, y + 21, 15, 'middle', bold=True)
        card.line(x0 + 44, 526, x0 + 56, 526, 2.4)
        card.line(x0 + 44, 558, x0 + 56, 558, 2.4)
        card.line(x0 + 56, 526, x0 + 56, 558, 2.4)
        arrow_line(x0 + 56, 542, x0 + 128)
    ladder(796, 'f', GOLD_MARK, 'R←P', ('θ', 'r'), ('y', 'x'), ('Y', 'X'))
    ladder(980, 'g', BLUE_MARK, 'R→P', ('y', 'x'), ('θ', 'r'), ('Y', 'X'))


def headings_and_rules():
    card.text('RUN MODE', 640, 114, CAP, 'middle', bold=True)
    card.text('PRGM MODE', 652, 788, CAP, 'middle', bold=True)
    card.text('TIMER MODE', 655, 1012, CAP, 'middle', bold=True)
    card.line(75, 757, 1228, 757, 3.0)
    card.line(75, 985, 1230, 985, 3.0)
    card.line(650, 122, 650, 748, 3.0)
    card.line(652, 796, 652, 976, 3.0)
    card.line(658, 1018, 658, 1166, 3.0)


def frame():
    x0, y0, x1, y1, r = 54.5, 55.0, 1250.0, 1185.0, 65.0
    K = 0.5523
    u = card.u
    d = (f'M {u(305):.4f},{u(y0):.4f} H {u(x0 + r):.4f} '
         f'C {u(x0 + r - K * r):.4f},{u(y0):.4f} {u(x0):.4f},{u(y0 + r - K * r):.4f} {u(x0):.4f},{u(y0 + r):.4f} '
         f'V {u(y1 - r):.4f} '
         f'C {u(x0):.4f},{u(y1 - r + K * r):.4f} {u(x0 + r - K * r):.4f},{u(y1):.4f} {u(x0 + r):.4f},{u(y1):.4f} '
         f'H {u(450):.4f} M {u(870):.4f},{u(y1):.4f} H {u(x1 - r):.4f} '
         f'C {u(x1 - r + K * r):.4f},{u(y1):.4f} {u(x1):.4f},{u(y1 - r + K * r):.4f} {u(x1):.4f},{u(y1 - r):.4f} '
         f'V {u(y0 + r):.4f} '
         f'C {u(x1):.4f},{u(y0 + r - K * r):.4f} {u(x1 - r + K * r):.4f},{u(y0):.4f} {u(x1 - r):.4f},{u(y0):.4f} '
         f'H {u(968):.4f}')
    card.out.append(f'<path d="{d}" fill="none" stroke="{card.INK}" stroke-width="{u(6.0):.4f}"/>')


def build():
    card.out = []
    place_line([(B, 'HEWLETT-PACKARD HP-55 INSTRUCTIONS')], 75, 325, 955, cap=24.0)
    for base, left, right, tokens in LEFT_LINES + RIGHT_LINES:
        place_line(tokens, base, left, right)
    stats_table()
    sto_matrix()
    percent_block()
    # 'OF y = A + Bx.   A -> X    B -> Y'
    txt('A', 915, 388); arrow_line(940, 380, 975); txt('X', 982, 388)
    txt('B', 1095, 388); arrow_line(1120, 380, 1155); txt('Y', 1160, 388)
    rp_diagrams()
    headings_and_rules()
    place_line([(T, 'MADE IN U.S.A., 3.75V 500mW')], 1187, 462, 860)
    frame()
    return card.out


def main():
    body = build()
    height = card.u(H_PX)
    svg = (
        '<?xml version="1.0" encoding="UTF-8" standalone="no"?>\n'
        f'<svg version="1.1" width="150" height="{height:.1f}" viewBox="0 0 150 {height:.1f}" '
        'xmlns="http://www.w3.org/2000/svg">\n'
        '<title>HP-55 back label</title>\n'
        '<desc>Drawn by tools/make_55_back.py from Eric Rechlin\'s 55-back-alternative.jpg, with his '
        'original 55-back.jpg for the layout. Text: TeX Gyre Heros.</desc>\n'
        + '\n'.join(body) + '\n</svg>\n')
    OUT.write_text(svg, encoding='utf-8')
    print(f'wrote {OUT} (150 x {height:.1f})')


if __name__ == '__main__':
    main()
