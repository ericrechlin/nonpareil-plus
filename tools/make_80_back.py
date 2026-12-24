#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the HP-80 back label (HEWLETT-PACKARD HP-80 INSTRUCTIONS) as SVG.

    python3 tools/make_80_back.py     # writes native/back_labels/80 Back.svg

Read from his 80-back-alternative-6.jpg (1284 x 1262
px, the legible one of his alternatives; his original 80-back.jpg sets the
layout and agrees), perspective-rectified (photo corners (73,68) (1242,104)
(1239,1240) (33,1220) -> (70,70) (1240,70) (1240,1225) (70,1225); the top-right
and bottom-right corners were nudged 10 px until the section rules came out
level): every coordinate here is that sheet's pixel (1284 x 1262). Lines are
runs of bold labels, plain text and inline keys (outlined; the gold shift key
filled gold and blank, as printed) and the AC/DC switch pictures, laid out at
their natural width and stretched horizontally to each line's measured extent.
The ink is the core's; #d4af37 gold is its marker (native/back_diagram.c).
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import make_35_back as card  # the shared helpers: glyph widths, text, boxes

OUT = ROOT / 'native/back_labels/80 Back.svg'
W_PX, H_PX = 1284.0, 1262.0
card.S = 150.0 / W_PX
card.LINE = 2.4
CAP, KCAP = 18.5, 14.0
GOLD_MARK = '#d4af37'
PAD, GAP = 12.0, 5.0
GOLD_W, SW_W = 60.0, 62.0
UP = '↑'


def wpx(s, cap, bold=False):
    return card.width(s, cap, bold=bold) / card.S


def rect(x0, y0, x1, y1, attrs):
    xa, ya, xb, yb = card.u(x0), card.u(y0), card.u(x1), card.u(y1)
    card.out.append(f'<path d="M {xa:.4f},{ya:.4f} H {xb:.4f} V {yb:.4f} H {xa:.4f} Z" {attrs}/>')


def outline(x0, y0, x1, y1, w=None):
    rect(x0, y0, x1, y1, f'fill="none" stroke="{card.INK}" stroke-width="{card.u(w or card.LINE):.4f}" '
                         'stroke-linejoin="miter"')


# tokens: b bold, t plain, k key, g gold key (blank), w switch picture
def run_w(kind, s, cap):
    if kind == 'b':
        return wpx(s, cap, True)
    if kind == 't':
        return wpx(s, cap)
    if kind == 'k':
        if s == 'y^x':
            return wpx('y', KCAP, True) + wpx('x', KCAP * 0.6, True) + PAD
        return wpx(s, KCAP, True) + PAD
    if kind == 'g':
        return GOLD_W
    if kind == 'w':
        return SW_W
    raise ValueError(kind)


def place_line(tokens, base, left, right, cap=CAP):
    if len(tokens) == 1 and tokens[0][0] == 'k' and tokens[0][1] != 'y^x':
        # a lone key is drawn at its measured size; only the box follows the scan, not the lettering
        outline(left, base - 22, right, base + 5)
        kc = KCAP * 1.45 if len(tokens[0][1]) == 1 else KCAP
        card.text(tokens[0][1], (left + right) / 2, base - 1 + (0 if kc == KCAP else 1), kc, 'middle', bold=True)
        return
    def gap_after(i):
        if i + 1 >= len(tokens):
            return 0.0
        a, b = tokens[i][0], tokens[i + 1][0]
        return 0.0 if a in 'bt' and b in 'bt' else GAP
    width = sum(run_w(k, s, cap) + gap_after(i) for i, (k, s) in enumerate(tokens))
    sx = (right - left) / width
    print('ratio', round(sx, 3), file=sys.stderr)
    card.out.append(f'<g transform="translate({card.u(left):.4f},0) scale({sx:.5f},1) translate({-card.u(left):.4f},0)">')
    x = left
    for i, (kind, s) in enumerate(tokens):
        w = run_w(kind, s, cap)
        if kind in 'bt':
            lead = len(s) - len(s.lstrip(' '))
            card.text(s.strip(' '), x + wpx(' ' * lead, cap, kind == 'b'), base, cap, bold=kind == 'b')
        elif kind == 'k':
            outline(x, base - 22, x + w, base + 5)
            if s == 'y^x':
                x0 = x + PAD / 2
                card.text('y', x0, base - 1, KCAP, bold=True)
                card.text('x', x0 + wpx('y', KCAP, True), base - 8, KCAP * 0.6, bold=True)
            else:
                card.text(s, x + w / 2, base - 1, KCAP, 'middle', bold=True)
        elif kind == 'g':
            rect(x, base - 21, x + w, base + 4, f'fill="{GOLD_MARK}"')
        elif kind == 'w':
            outline(x, base - 20, x + w, base + 4)
            kx = x + 8 if s != 'on' else x + 22     # OFF: the slider left; ON (s 'on'): right (192)
            outline(kx, base - 15, kx + w - 30, base - 1, 1.6)
            for j in range(1, 14):
                xx = kx + j * (w - 30) / 14
                card.line(xx, base - 12, xx, base - 4, 1.0)
        x += w + gap_after(i)
    card.out.append('</g>')


B, T, K, G, W = 'b', 't', 'k', 'g', 'w'
# (baseline, [(left, right, tokens), ...]): each segment stretched to its own measured extent
UPK = 'SAVE' + UP
LINES = [
    (129, [(111, 561, [(B, 'AC OPERATION:'), (T, ' WITH SWITCH '), (B, 'OFF')]),
           (571, 631, [(W, 'off')]),
           (644, 1050, [(T, 'PLUG INTO AC OUTLET, SWITCH')]),
           (1060, 1120, [(W, 'on')]),
           (1130, 1170, [(B, 'ON')])]),
    (164, [(113, 428, [(B, 'DC OPERATION:'), (T, ' SWITCH')]),
           (436, 501, [(W, 'on')]),
           (508, 545, [(B, 'ON')]),
           (577, 1175, [(B, 'LOW BATTERY:'), (T, ' LIGHTS ALL DECIMAL POINTS')])]),
    (214, [(109, 226, [(B, 'DISPLAY:')]),
           (236, 296, [(G, '')]),
           (304, 365, [(K, '6')]),
           (375, 1119, [(T, 'DISPLAYS ANSWERS ROUNDED TO 6 DIGITS AFTER THE')])]),
    (254, [(109, 1180, [(T, 'DECIMAL. SIMILARLY, ANSWERS MAY BE DISPLAYED ROUNDED TO 0,1,2,3,4  OR 5')])]),
    (288, [(109, 673, [(T, 'DECIMAL DIGITS. THE HP-80 TURNS ON IN')]),
           (683, 743, [(G, '')]),
           (752, 812, [(K, '2')]),
           (826, 908, [(T, 'MODE.')]),
           (928, 987, [(G, '')]),
           (994, 1057, [(K, '7')]),
           (1062, 1126, [(K, '8')]),
           (1136, 1176, [(T, 'OR')])]),
    (325, [(108, 172, [(K, '9')]),
           (179, 780, [(T, 'DISPLAY ANSWERS IN SCIENTIFIC NOTATION.')]),
           (800, 1186, [(B, 'BLURRED FLASHING DISPLAY:')])]),
    (364, [(107, 769, [(T, 'INDICATES THE HP-80 IS CALCULATING. EXAMPLE:')]),
           (784, 845, [(K, '7')]),
           (855, 993, [(K, 'SAVE↑')]),
           (1003, 1062, [(K, '2')]),
           (1072, 1131, [(K, 'y^x')])]),
    (401, [(109, 353, [(B, 'BLINKING DISPLAY:')]),
           (378, 838, [(T, 'INDICATES USER ERROR. EXAMPLE:')]),
           (850, 913, [(K, '7')]),
           (924, 1062, [(K, 'SAVE↑')]),
           (1070, 1131, [(K, '0')]),
           (1141, 1176, [(K, '÷')])]),
    (449, [(111, 1210, [(B, 'CLEARING AND STORING:'), (T, ' SWITCHING POWER OFF CLEARS ENTIRE CALCULATOR.')])]),
    (484, [(108, 168, [(K, 'CLx')]),
           (182, 598, [(T, 'CLEARS THE DISPLAY TO ZERO.')])]),
    (522, [(108, 169, [(G, '')]),
           (178, 235, [(K, 'CLx')]),
           (243, 1169, [(T, 'CLEARS THE CALCULATOR EXCEPT FOR CONSTANT STORAGE AND IS')])]),
    (563, [(109, 1189, [(T, 'USED PRIOR TO CALCULATING TREND LINES, MEAN AND STANDARD DEVIATIONS,')])]),
    (600, [(112, 893, [(T, 'AND PERFORMING DISCOUNTED CASH FLOW ANALYSES.')])]),
    (636, [(111, 167, [(K, 'STO')]),
           (182, 1209, [(T, 'STORES COPY OF NUMBER DISPLAYED INTO CONSTANT STORAGE LOCATION')])]),
    (672, [(111, 1026, [(T, 'AND AUTOMATICALLY REPLACES ANY PREVIOUSLY STORED NUMBER.')])]),
    (712, [(115, 169, [(K, 'RCL')]),
           (177, 1206, [(T, 'RECALLS COPY OF NUMBER STORED IN THE CONSTANT STORAGE LOCATION')])]),
    (749, [(113, 976, [(T, 'TO THE DISPLAY AND '), (B, 'SAVES'), (T, ' THE PREVIOUS NUMBER DISPLAYED.')])]),
    (787, [(110, 250, [(K, 'SAVE↑')]),
           (262, 1019, [(T, 'STORES COPY OF NUMBER DISPLAYED INTO Y LOCATION.')])]),
    (837, [(107, 457, [(B, 'ARITHMETIC OPERATIONS:')]),
           (472, 1172, [(T, 'ADDING, SUBTRACTING, MULTIPLYING, DIVIDING, AND')])]),
    (876, [(107, 879, [(T, 'CHANGING THE SIGN OF NUMBERS ARE ACCOMPLISHED')]),
           (885, 1165, [(B, 'POST OPERATIVELY')]),
           (1165, 1216, [(T, '. THAT')])]),
    (911, [(108, 612, [(T, 'IS, SPECIFICATION OF AN OPERATION')]),
           (620, 743, [(B, 'FOLLOWS')]),
           (760, 1146, [(T, 'NUMBER ENTRY. EXAMPLES:')])]),
    (948, [(108, 172, [(K, '3')]),
           (182, 240, [(K, 'CHS')]),
           (250, 422, [(T, 'DISPLAYS −3')])]),
    (984, [(107, 174, [(K, '9')]),
           (182, 321, [(K, 'SAVE↑')]),
           (330, 393, [(K, '8')]),
           (403, 432, [(K, '+')]),
           (448, 1019, [(T, 'ADDS 8 TO 9 AND DISPLAYS THE ANSWER.')])]),
    (1022, [(109, 176, [(K, '9')]),
           (184, 323, [(K, 'SAVE↑')]),
           (331, 395, [(K, '8')]),
           (404, 433, [(K, '+')]),
           (443, 505, [(K, '7')]),
           (514, 543, [(K, '+')]),
           (554, 615, [(K, '6')]),
           (623, 652, [(K, '−')]),
           (665, 1077, [(T, 'PERFORMS 9 + 8 + 7 − 6 AND')])]),
    (1061, [(107, 1211, [(T, 'DISPLAYS THE ANSWER OF EACH INTERMEDIATE OPERATION AND FINAL ANSWER.')])]),
    (1108, [(109, 386, [(B, 'CALENDAR ENTRIES:')]),
           (396, 1149, [(T, 'MUST BE MADE IN FOLLOWING MANNER: MONTH, DECIMAL')])]),
    (1146, [(108, 1145, [(T, 'POINT, TWO NUMERAL DAY AND FOUR NUMERAL YEAR. EXAMPLE: MARCH 4, 1980')])]),
    (1181, [(106, 272, [(T, 'IS ENTERED:')]),
           (289, 348, [(K, '3')]),
           (360, 420, [(K, '·')]),
           (431, 490, [(K, '0')]),
           (509, 566, [(K, '4')]),
           (581, 640, [(K, '1')]),
           (650, 712, [(K, '9')]),
           (721, 783, [(K, '8')]),
           (797, 857, [(K, '0')])]),
]
RULES = [178, 416, 803, 1074]


def frame():
    x0, y0, x1, y1, r = 66.5, 64.0, 1242.5, 1222.5, 55.0
    K = 0.5523
    u = card.u
    d = (f'M {u(258):.4f},{u(y0):.4f} H {u(x0 + r):.4f} '
         f'C {u(x0 + r - K * r):.4f},{u(y0):.4f} {u(x0):.4f},{u(y0 + r - K * r):.4f} {u(x0):.4f},{u(y0 + r):.4f} '
         f'V {u(y1 - r):.4f} '
         f'C {u(x0):.4f},{u(y1 - r + K * r):.4f} {u(x0 + r - K * r):.4f},{u(y1):.4f} {u(x0 + r):.4f},{u(y1):.4f} '
         f'H {u(298):.4f} M {u(1012):.4f},{u(y1):.4f} H {u(x1 - r):.4f} '
         f'C {u(x1 - r + K * r):.4f},{u(y1):.4f} {u(x1):.4f},{u(y1 - r + K * r):.4f} {u(x1):.4f},{u(y1 - r):.4f} '
         f'V {u(y0 + r):.4f} '
         f'C {u(x1):.4f},{u(y0 + r - K * r):.4f} {u(x1 - r + K * r):.4f},{u(y0):.4f} {u(x1 - r):.4f},{u(y0):.4f} '
         f'H {u(1050):.4f}')
    card.out.append(f'<path d="{d}" fill="none" stroke="{card.INK}" stroke-width="{u(6.0):.4f}"/>')


def build():
    card.out = []
    place_line([(B, 'HEWLETT•PACKARD HP-80 INSTRUCTIONS')], 85, 285.5, 1037, cap=22.0)
    for base, segments in LINES:
        for left, right, tokens in segments:
            place_line(tokens, base, left, right)
    for y in RULES:
        card.line(91, y, 1221, y, 2.4)
    place_line([(T, 'MADE IN U.S.A., PATENT PENDING, 3.75V 500 mW')], 1228, 335, 976)
    frame()
    return card.out


def main():
    body = build()
    height = card.u(H_PX)
    svg = (
        '<?xml version="1.0" encoding="UTF-8" standalone="no"?>\n'
        f'<svg version="1.1" width="150" height="{height:.1f}" viewBox="0 0 150 {height:.1f}" '
        'xmlns="http://www.w3.org/2000/svg">\n'
        '<title>HP-80 back label</title>\n'
        '<desc>Drawn by tools/make_80_back.py from Eric Rechlin\'s 80-back-alternative-6.jpg, with his '
        'original 80-back.jpg for the layout. Text: TeX Gyre Heros.</desc>\n'
        + '\n'.join(body) + '\n</svg>\n')
    OUT.write_text(svg, encoding='utf-8')
    print(f'wrote {OUT} (150 x {height:.1f})')


if __name__ == '__main__':
    main()
