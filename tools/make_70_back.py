#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the HP-70 back label (HEWLETT-PACKARD HP-70 INFORMATION) as SVG.

    python3 tools/make_70_back.py     # writes native/back_labels/70 Back.svg

Read from his 70-back-alternative-6.jpg (892 x 832 px,
the legible one of his alternatives; his original 70-back.jpg sets the layout and
agrees), perspective-rectified (photo corners (46.5,37) (841,28) (862,800)
(36.5,805) -> (40,34) (850,34) (850,805) (40,805)) and enlarged 2x: every
coordinate here is that sheet's pixel (1784 x 1664). Under the title: the
operational stack (register legend and four operation diagrams), the arithmetic
example table, memory (defaults, the five STO/recall diagrams, financial and
clearing registers) and display (formats, messages). The ink is the core's.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import make_35_back as card  # the shared helpers: glyph widths, text, boxes

OUT = ROOT / 'native/back_labels/70 Back.svg'
W_PX, H_PX = 1784.0, 1664.0
card.S = 150.0 / W_PX
card.LINE = 3.4
CAP = 29.0
SUB = 0.62
LW = 3.4


_text = card.text


def _text_up(s, x, base, cap, *a, **k):
    """card.text with the baselines read 0.24 cap high (the sheet's letters sit above where they were first placed)."""
    _text(s, x, base - 0.24 * cap, cap, *a, **k)


card.text = _text_up


def wpx(s, cap, bold=False):
    return card.width(s, cap, bold=bold) / card.S


def txt(s, x, base, cap=CAP, bold=False, anchor='start'):
    card.text(s, x, base, cap, anchor, bold=bold)


def fit(s, left, right, base, cap=CAP, bold=False):
    """Text stretched horizontally to span [left, right]."""
    sx = (right - left) / wpx(s, cap, bold)
    card.out.append(f'<g transform="translate({card.u(left):.4f},0) scale({sx:.5f},1) translate({-card.u(left):.4f},0)">')
    card.text(s, left, base, cap, bold=bold)
    card.out.append('</g>')


def rect(x0, y0, x1, y1, attrs):
    xa, ya, xb, yb = card.u(x0), card.u(y0), card.u(x1), card.u(y1)
    card.out.append(f'<path d="M {xa:.4f},{ya:.4f} H {xb:.4f} V {yb:.4f} H {xa:.4f} Z" {attrs}/>')


def outline(x0, y0, x1, y1, w=None):
    rect(x0, y0, x1, y1, f'fill="none" stroke="{card.INK}" stroke-width="{card.u(w or LW):.4f}" stroke-linejoin="miter"')


def key(label, x0, y0, x1, y1, cap=23.0, bold=True):
    outline(x0, y0, x1, y1)
    card.text(label, (x0 + x1) / 2, (y0 + y1) / 2 + cap * 0.74, cap, 'middle', bold=bold)


def ln(x0, y0, x1, y1, w=LW):
    card.line(x0, y0, x1, y1, w)


def head(x, y, size=22.0, half=9.0):
    a, b = card.u(x), card.u(y)
    h, w = card.u(size), card.u(half)
    card.out.append(f'<path d="M {a:.4f},{b:.4f} L {a - h:.4f},{b - w:.4f} L {a - h:.4f},{b + w:.4f} Z" fill="{card.INK}"/>')


def arr(*pts):
    """A smooth arrow through the points, its head at the last one."""
    card.arrow(list(pts), LW)


def hline_head(x0, y0, x1, y1=None):
    y1 = y0 if y1 is None else y1
    ln(x0, y0, x1 - 18, y1)
    head(x1, y1)


def section(title, x0, x1, base, y_rule, left=115, right=1665, gap=22):
    ln(left, y_rule, x0 - gap, y_rule)
    ln(x1 + gap, y_rule, right, y_rule)
    fit(title, x0, x1, base, CAP, True)


def stack_letters(xl, xr, rows, left='tzyx', right='TZYX'):
    for n, y in zip(left, rows):
        txt(n, xl, y + 10, 27, anchor='middle')
    for n, y in zip(right, rows):
        txt(n, xr, y + 10, 27, True, 'middle')


def top():
    fit('REGISTERS', 179, 388, 163, CAP, True)
    fit('OPERATIONS', 879, 1116, 172, CAP, True)
    # the register legend
    fit('REGISTER', 214, 364, 212, 25)
    ln(212, 213, 200, 213, 2.6); ln(200, 213, 200, 250, 2.6); head(200, 262, 14, 6)
    fit('CONTENTS', 264, 433, 255, 25)
    ln(263, 250, 240, 250, 2.6); ln(240, 250, 240, 262, 2.6); head(240, 270, 12, 5)
    outline(175, 265, 265, 440, 3.0)
    ln(220, 265, 220, 440, 3.0)
    for y in (305, 345, 400):
        ln(175, y, 265, y, 3.0)
    for (a, b), y in zip((('T', 't'), ('Z', 'z'), ('Y', 'y'), ('X', 'x')), (303, 343, 390, 438)):
        txt(a, 198, y, 24, True, 'middle')
        txt(b, 243, y, 24, True, 'middle')
    fit('TOP', 281, 341, 298, 27)
    fit('DISPLAY', 275, 401, 430, 27)
    # ENTER
    key('ENTER↑', 483, 183, 628, 228, 22)
    stack_letters(528, 660, [295, 330, 372, 410])
    fit('LOST', 650, 735, 252, 27)
    arr((555, 292), (600, 285), (630, 262), (648, 247))
    arr((555, 332), (600, 325), (630, 305), (648, 291))
    arr((555, 375), (600, 368), (630, 345), (648, 331))
    arr((555, 410), (600, 400), (632, 380), (648, 372))
    hline_head(555, 410, 648)
    # x<>y
    key('x:y', 818, 185, 898, 228, 22)
    stack_letters(800, 935, [268, 305, 350, 392])
    hline_head(822, 268, 915)
    hline_head(822, 305, 915)
    arr((822, 350), (860, 358), (890, 382), (915, 392))
    arr((822, 392), (860, 384), (890, 360), (915, 350))
    # R down
    key('R↓', 1058, 185, 1140, 228, 22)
    stack_letters(1040, 1175, [268, 305, 350, 392])
    arr((1065, 268), (1105, 280), (1135, 298), (1160, 305))
    arr((1065, 305), (1105, 318), (1135, 340), (1160, 350))
    arr((1065, 350), (1105, 362), (1135, 382), (1160, 392))
    arr((1058, 392), (1090, 380), (1110, 310), (1130, 280), (1160, 268))
    # + - x /
    for s, x0, x1 in (('+', 1313, 1360), ('−', 1375, 1420), ('×', 1435, 1480), ('÷', 1497, 1545)):
        key(s, x0, 187, x1, 232, 26)
    stack_letters(1308, 1585, [268, 310, 352, 393])
    hline_head(1330, 268, 1565)
    arr((1420, 268), (1480, 276), (1530, 298), (1565, 318))
    arr((1330, 306), (1450, 306), (1520, 328), (1565, 355))
    outline(1345, 372, 1520, 436, 3.0)
    ln(1432, 372, 1432, 436, 3.0)
    ln(1345, 404, 1520, 404, 3.0)
    for s, cx, y in (('y+x', 1390, 406.5), ('y−x', 1476, 406.5), ('y·x', 1390, 438.5), ('y÷x', 1476, 438.5)):
        txt(s, cx, y, 25, True, 'middle')
    ln(1318, 368, 1340, 395, 2.6); ln(1318, 392, 1340, 395, 2.6)
    hline_head(1522, 395, 1566)


def example():
    section('ARITHMETIC EXAMPLE', 639, 1060, 470, 458)
    x0, x1 = 355, 1430
    cols = [x0 + (x1 - x0) * i / 14 for i in range(15)]
    # the box with its top broken over the merged cell the formula sits in: a line
    # below the formula, none above it (191)
    ln(275, 487, cols[3], 487, 4.0); ln(cols[10], 487, 1430, 487, 4.0)
    ln(275, 487, 275, 665, 4.0); ln(1430, 487, 1430, 665, 4.0); ln(275, 665, 1430, 665, 4.0)
    ln(355, 487, 355, 665, 3.0)
    for xc in cols[1:-1]:
        if cols[3] < xc < cols[10]:        # the formula's merged cell: its columns begin below it
            ln(xc, 525, xc, 665, 2.6)
        else:
            ln(xc, 487, xc, 665, 2.6)
    for y in (525, 575, 620):
        ln(275, y, 1430, y, 2.6)           # the rule under the formula seals the row
    for l, y in (('T', 522), ('Z', 566), ('Y', 613.5), ('X', 658.5)):
        txt(l, 316, y + 4, 27, True, 'middle')
    centres = [(cols[i] + cols[i + 1]) / 2 for i in range(14)]
    z = {6: '5', 7: '5', 11: '50', 12: '50'}
    y = {1: '2', 2: '2', 4: '5', 5: '4', 6: '4', 7: '5', 9: '50', 10: '5', 11: '5', 12: '50'}
    z = {5: '5', 6: '5', 10: '50', 11: '50'}
    y = {1: '2', 2: '2', 4: '5', 5: '4', 6: '4', 7: '5', 9: '50', 10: '5', 11: '5', 12: '50'}
    x = ['2', '2', '3', '5', '4', '4', '6', '10', '50', '5', '5', '3', '125', '0.40']
    for i, c in enumerate(centres):
        if i in z:
            txt(z[i], c, 570, 27, anchor='middle')
        if i in y:
            txt(y[i], c, 617.5, 27, anchor='middle')
        txt(x[i], c, 662.5, 27, anchor='middle')
    txt('(2+3)×(4+6)÷5³=0.40', 848, 518, 29, anchor='middle')
    txt('KEYS', 275, 708, 27)
    for lab, c in zip(['2', '↑', '3', '+', '4', '↑', '6', '+', '×', '5', '↑', '3', 'yˣ', '÷'], centres):
        if lab == 'y\u02e3':
            key('y', c - 28, 680, c + 28, 722, 24)
            card.text('x', c + 12, 709, 15, 'middle', bold=True)
            continue
        key(lab, c - 24, 680, c + 24, 722, 24)


def memory():
    section('MEMORY', 756, 922, 772, 758)
    fit('REGISTERS', 182, 394, 818, CAP, True)
    fit('OPERATIONS', 860, 1095, 822, CAP, True)
    for a, b, y in (('K', '12.', 840), ('M', '0.', 900)):
        outline(132, y, 283, y + 45, 3.0)
        ln(218, y, 218, y + 45, 3.0)
        txt(a, 175, y + 42.5, 27, True, 'middle')
        txt(b, 250, y + 42.5, 27, True, 'middle')
        fit('DEFAULT.', 297, 460, y + 35, 28)
    key('STO', 525, 835, 600, 880, 22); key('M', 612, 835, 695, 880, 24)
    key('STO', 748, 835, 825, 880, 22); key('K', 838, 835, 920, 880, 24)
    key('M', 1028, 835, 1110, 880, 24); key('K', 1255, 835, 1337, 880, 24); key('M↑', 1487, 835, 1570, 880, 22)
    for xs, lab in ((545, 'X'), (765, 'K')):
        txt('x', xs, 915, 27, anchor='middle')
        arr((565, 905), (610, 906), (645, 906), (662, 906)) if xs == 545 else arr((785, 905), (830, 906), (865, 906), (882, 906))
        arr((565, 910), (600, 925), (630, 945), (662, 947)) if xs == 545 else arr((785, 910), (820, 925), (850, 945), (882, 947))
    for x, y, c in ((683, 905, 'X'), (683, 945, 'M'), (903, 905, 'X'), (903, 945, 'K'), (1130, 905, 'X'), (1130, 945, 'M'),
                    (1352, 905, 'X'), (1352, 945, 'K'), (1628, 905, 'X'), (1628, 945, 'M')):
        txt(c, x, y + 12, 27, True, 'middle')
    for xl, lab, xa, xend, c in ((985, 'm', 1015, 1112, 'M'), (1213, 'k', 1245, 1337, 'K'), (1445, 'm+x', 1512, 1608, 'M')):
        txt(lab, xl, 955, 27, anchor='middle')
        hline_head(xa, 945, xend)
        arr((xa + 15, 942), (xa + 50, 925), (xend - 25, 912), (xend, 906))
    # financial registers
    fit('FINANCIAL FUNCTION REGISTERS', 132, 751, 1008, CAP, True)
    ln(840, 975, 840, 1250, 3.0)
    for lab, text, y, ex in (('n', 'NUMBER OF PERIODS.', 1020, 672), ('i', 'PERIODIC INTEREST RATE.', 1073, 745),
                             ('PMT', 'PAYMENT AMOUNT.', 1127, 620), ('PV', 'PRESENT VALUE – PRINCIPAL.', 1180, 804),
                             ('FV', 'FUTURE VALUE.', 1235, 551)):
        outline(133, y, 255, y + 45, 3.0)
        ln(213, y, 213, y + 45, 3.0)
        card.text(lab, 173, y + 38.8, 22, 'middle', bold=True)
        fit(text, 275, ex, y + 38, 28)
    fit('CLEARING OPERATIONS', 920, 1360, 1008, CAP, True)
    key('CLX', 918, 1020, 995, 1065, 22); fit('CLEARS DISPLAY (X-REGISTER).', 1010, 1575, 1058, 28)
    key('CLR', 918, 1073, 995, 1118, 22); fit('CLEARS ALL REGISTERS INCLUDING', 1010, 1655, 1108, 28)
    fit('STACK – EXCEPT K AND M.', 1010, 1482, 1155, 28)


def display():
    section('DISPLAY', 770, 925, 1320, 1308)
    ln(770, 1330, 770, 1574, 3.0)
    fit('FORMATS', 341, 520, 1370, CAP, True)
    fit('MESSAGES', 1129, 1335, 1370, CAP, True)
    key('DSP', 120, 1390, 200, 1435, 22); card.text('n', 230, 1425, 27, 'middle', bold=True)
    fit('SELECTS FIXED DECIMAL', 282, 736, 1420, 28)
    fit('DISPLAY (n = 0-9).', 282, 591, 1468, 28)
    key('DSP', 120, 1487, 200, 1532, 22); outline(213, 1487, 258, 1532); card.text('•', 235, 1527, 24, 'middle', bold=True)
    fit('SELECTS SCIENTIFIC', 282, 656, 1518, 28)
    fit('NOTATION.', 282, 475, 1566, 28)
    txt('±', 795, 1418, 28, True)
    outline(828, 1380, 1132, 1425, 3.0)
    txt('9.999999999   99', 835, 1422.5, 27)
    fit(': OVERFLOW.', 1145, 1370, 1418, 28)
    outline(796, 1437, 885, 1480, 3.0); txt('0.00', 840, 1477, 25, anchor='middle')
    fit('(APPROXIMATED) : UNDERFLOW.', 895, 1451, 1467, 28)
    outline(796, 1487, 885, 1530, 3.0); txt('0.00', 840, 1527, 25, anchor='middle')
    fit('(FLASHING):LOGICAL ERROR,', 895, 1410, 1517, 28)
    key('CLX', 1425, 1487, 1502, 1530, 22); fit('CLEARS.', 1520, 1672, 1517, 28)
    fit('ALL DECIMAL POINTS LIT : LOW BATTERY.', 814, 1550, 1565, 28)
    fit('MADE IN U.S.A., 3.75V 500mW', 582, 1100, 1625, 29)


def frame():
    x0, y0, x1, y1, r = 78.5, 69.5, 1700.0, 1610.0, 70.0
    K = 0.5523
    u = card.u
    d = (f'M {u(405):.4f},{u(y0):.4f} H {u(x0 + r):.4f} '
         f'C {u(x0 + r - K * r):.4f},{u(y0):.4f} {u(x0):.4f},{u(y0 + r - K * r):.4f} {u(x0):.4f},{u(y0 + r):.4f} '
         f'V {u(y1 - r):.4f} '
         f'C {u(x0):.4f},{u(y1 - r + K * r):.4f} {u(x0 + r - K * r):.4f},{u(y1):.4f} {u(x0 + r):.4f},{u(y1):.4f} '
         f'H {u(545):.4f} M {u(1140):.4f},{u(y1):.4f} H {u(x1 - r):.4f} '
         f'C {u(x1 - r + K * r):.4f},{u(y1):.4f} {u(x1):.4f},{u(y1 - r + K * r):.4f} {u(x1):.4f},{u(y1 - r):.4f} '
         f'V {u(y0 + r):.4f} '
         f'C {u(x1):.4f},{u(y0 + r - K * r):.4f} {u(x1 - r + K * r):.4f},{u(y0):.4f} {u(x1 - r):.4f},{u(y0):.4f} '
         f'H {u(1285):.4f}')
    card.out.append(f'<path d="{d}" fill="none" stroke="{card.INK}" stroke-width="{u(7.0):.4f}"/>')


def build():
    card.out = []
    fit('HEWLETT-PACKARD HP-70 INFORMATION', 422, 1275, 86, 34, True)
    section('OPERATIONAL STACK', 650, 1045, 135, 123)
    top()
    example()
    memory()
    display()
    frame()
    return card.out


def main():
    body = build()
    height = card.u(H_PX)
    svg = (
        '<?xml version="1.0" encoding="UTF-8" standalone="no"?>\n'
        f'<svg version="1.1" width="150" height="{height:.1f}" viewBox="0 0 150 {height:.1f}" '
        'xmlns="http://www.w3.org/2000/svg">\n'
        '<title>HP-70 back label</title>\n'
        '<desc>Drawn by tools/make_70_back.py from Eric Rechlin\'s 70-back-alternative-6.jpg, with his '
        'original 70-back.jpg for the layout. Text: TeX Gyre Heros.</desc>\n'
        + '\n'.join(body) + '\n</svg>\n')
    OUT.write_text(svg, encoding='utf-8')
    print(f'wrote {OUT} (150 x {height:.1f})')


if __name__ == '__main__':
    main()
