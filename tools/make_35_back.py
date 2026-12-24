#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the HP-35 back label (HEWLETT-PACKARD HP-35 INSTRUCTIONS) as SVG.

    python3 tools/make_35_back.py     # writes native/back_labels/35 Back.svg and 35-early Back.svg

The Classic back labels in vector form. This is the
later HP-35's instruction card, from the definitive scan (35-back-definitive.jpg,
1396 x 1352 px, light on black). The label is laid out in the scan's own pixels
and scaled to the 150-unit width the other vector labels use, so every position
here is the photograph's. The lettering is TeX Gyre Heros Bold, written as
Helvetica LT Std <text>, as the other drawings. The ink is chosen by the core
(native/back_diagram.c), so the fill here is a placeholder.

The red-dot HP-35 has the same card with "MODEL 35" at the top instead of
"HP-35" (the note 94): 35-early Back.svg.
"""
import sys
from pathlib import Path
from xml.sax.saxutils import escape

from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'native/back_labels/35 Back.svg'
OUT_RED = ROOT / 'native/back_labels/35-early Back.svg'
FONT = TTFont(str(ROOT / 'third_party/tex-gyre-heros/texgyreheros-bold.otf'))
REG = TTFont(str(ROOT / 'third_party/tex-gyre-heros/texgyreheros-regular.otf'))
FACES = {True: (FONT.getGlyphSet(), FONT.getBestCmap()), False: (REG.getGlyphSet(), REG.getBestCmap())}
EM = FONT['head'].unitsPerEm
CAP_RATIO = 729 / EM
INK = '#2c292a'      # placeholder; the core paints the art in silver
S = 150.0 / 1396.0   # scan px -> units
PX = 1396.0
H_PX = 1352.0
LINE = 2.5           # rule weight, scan px (the scan's lines)
out = []


def u(v):
    return v * S


def width(s, cap, bold=True):
    size = u(cap) / CAP_RATIO
    glyphs, cmap = FACES[bold]
    return sum(glyphs[cmap[ord(c)]].width for c in s) * size / EM


def text(s, x, base, cap, anchor='start', bold=True, colour=None):
    """Text at a scan-pixel baseline, its capitals cap scan px high."""
    size = u(cap) / CAP_RATIO
    x = u(x)
    if anchor == 'middle':
        x -= width(s, cap, bold) / 2
    elif anchor == 'end':
        x -= width(s, cap, bold)
    weight = 'bold' if bold else 'normal'
    out.append(f'<text xml:space="preserve" style="font-weight:{weight};font-size:{size:.4f}px;'
               f"font-family:'Helvetica LT Std';-inkscape-font-specification:'Helvetica LT Std {'Bold' if bold else ''}';"
               f'fill:{colour or INK}" x="{x:.4f}" y="{u(base):.4f}">{escape(s)}</text>')


def line(x0, y0, x1, y1, w=LINE):
    out.append(f'<path d="M {u(x0):.4f},{u(y0):.4f} L {u(x1):.4f},{u(y1):.4f}" fill="none" stroke="{INK}" '
               f'stroke-width="{u(w):.4f}" stroke-linecap="butt"/>')


def box(x0, y0, x1, y1, w=LINE):
    out.append(f'<path d="M {u(x0):.4f},{u(y0):.4f} H {u(x1):.4f} V {u(y1):.4f} H {u(x0):.4f} Z" fill="none" '
               f'stroke="{INK}" stroke-width="{u(w):.4f}" stroke-linejoin="miter"/>')


def arrow(pts, w=LINE):
    """A smooth arrow through scan-px points (a Catmull-Rom spline), head at the end."""
    p = [(u(x), u(y)) for x, y in pts]
    ext = [p[0]] + p + [p[-1]]
    d = f'M {p[0][0]:.4f},{p[0][1]:.4f}'
    for i in range(1, len(ext) - 2):
        p0, p1, p2, p3 = ext[i - 1], ext[i], ext[i + 1], ext[i + 2]
        c1 = (p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6)
        c2 = (p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6)
        d += f' C {c1[0]:.4f},{c1[1]:.4f} {c2[0]:.4f},{c2[1]:.4f} {p2[0]:.4f},{p2[1]:.4f}'
    out.append(f'<path d="{d}" fill="none" stroke="{INK}" stroke-width="{u(w):.4f}" stroke-linecap="butt"/>')
    tx, ty = p[-1][0] - p[-2][0], p[-1][1] - p[-2][1]     # the head points along the last segment
    n = (tx * tx + ty * ty) ** 0.5 or 1.0
    tx, ty = tx / n, ty / n
    hl, hw = 1.6, 0.7                       # head length and half width, units
    ex, ey = p[-1]
    bx, by = ex - tx * hl, ey - ty * hl
    a = (bx - ty * hw, by + tx * hw)
    b = (bx + ty * hw, by - tx * hw)
    out.append(f'<path d="M {ex:.4f},{ey:.4f} L {a[0]:.4f},{a[1]:.4f} L {b[0]:.4f},{b[1]:.4f} Z" fill="{INK}"/>')


def key(label, x0, y0, x1, y1, cap=20):
    box(x0, y0, x1, y1)
    text(label, (x0 + x1) / 2, (y0 + y1) / 2 + cap / 2, cap, 'middle')


def build(red_dot=False):
    global out
    out = []
    title = 'HP-35 INSTRUCTIONS' if not red_dot else 'MODEL 35 INSTRUCTIONS'
    # the frame: rounded corners at all four, the top broken for the title
    K = 0.5523           # the cubic's quarter-circle constant
    r = 40.0
    out.append(f'<path d="M {u(240):.4f},{u(30):.4f} H {u(30 + r):.4f} '
               f'C {u(30 + r - K * r):.4f},{u(30):.4f} {u(30):.4f},{u(30 + r - K * r):.4f} {u(30):.4f},{u(30 + r):.4f} '
               f'V {u(1330 - r):.4f} '
               f'C {u(30):.4f},{u(1330 - r + K * r):.4f} {u(30 + r - K * r):.4f},{u(1330):.4f} {u(30 + r):.4f},{u(1330):.4f} '
               f'H {u(190):.4f} M {u(1200):.4f},{u(1330):.4f} H {u(1368 - r):.4f} '
               f'C {u(1368 - r + K * r):.4f},{u(1330):.4f} {u(1368):.4f},{u(1330 - r + K * r):.4f} {u(1368):.4f},{u(1330 - r):.4f} '
               f'V {u(30 + r):.4f} '
               f'C {u(1368):.4f},{u(30 + r - K * r):.4f} {u(1368 - r + K * r):.4f},{u(30):.4f} {u(1368 - r):.4f},{u(30):.4f} '
               f'H {u(1150):.4f}" fill="none" stroke="{INK}" stroke-width="{u(3.0):.4f}"/>')
    title = 'HP-35 INSTRUCTIONS' if not red_dot else 'MODEL 35 INSTRUCTIONS'
    text('HEWLETT-PACKARD ' + title, 700, 42, 25, 'middle')
    # top lines (bold headings, regular text), as printed
    text('LOW BATTERY', 52, 84, 19)
    text('LIGHTS ALL DECIMAL POINTS.', 345, 84, 19, bold=False)
    text('IMPROPER OPERATIONS', 52, 124, 19)
    text('FLASH DISPLAY.', 515, 124, 19, bold=False)
    text('PRESS', 838, 124, 19, bold=False)
    key('CLx', 975, 92, 1065, 128, 19)
    text('.', 1088, 124, 19, bold=False)
    # the keys and their lines
    key('CLx', 50, 163, 140, 198, 19)
    text('CLEARS THE DISPLAY.', 170, 189, 19, bold=False)
    key('CLR', 720, 160, 808, 197, 19)
    text('CLEARS ALL REGISTERS.', 840, 189, 19, bold=False)
    key('CHS', 50, 212, 140, 246, 19)
    for base, s_ in ((237, 'CHANGES SIGN OF DISPLAY. MAY'), (275, 'BE USED AS THE FIRST ENTRY'),
                     (312, 'WHEN ENTERING NEGATIVE'), (351, 'NUMBERS.')):
        text(s_, 170, base, 19, bold=False)
    key('E EX', 720, 212, 808, 246, 19)
    text('CAUSES NEXT ENTRIES TO', 840, 237, 19, bold=False)
    return out


def stack():
    """The register stack and storage boxes, with the paragraph to the right."""
    rows = [('t', 393, 430, 'T'), ('z', 430, 466, 'Z'), ('y', 466, 501, 'Y'), ('x', 501, 538, 'X')]
    box(50, 393, 278, 538)
    for _, y0, y1, _ in rows[1:]:
        line(92, y0, 278, y0)
    line(92, 393, 92, 538)
    for name, y0, y1, reg in rows:
        text(name, 70, (y0 + y1) / 2 + 7, 20, 'middle', bold=False)
        text('- ' + reg, 292, (y0 + y1) / 2 + 8, 22, bold=False)
    text('DISPLAY', 185, 525, 18, 'middle', bold=False)
    box(50, 530, 278, 560)
    line(92, 530, 92, 560)
    text('s', 70, 552, 20, 'middle', bold=False)
    text('STORAGE', 185, 552, 18, 'middle', bold=False)
    text('- S', 292, 555, 22, bold=False)
    text('THE OPERATIONAL STACK CONSISTS OF FOUR REGISTERS (X, Y, Z', 380, 415, 22, bold=False)
    text('AND T). A FIFTH REGISTER (S) IS USED FOR CONSTANT STORAGE.', 380, 455, 22, bold=False)
    text('x, y, z, t AND s ARE THE CONTENTS OF X, Y, Z, T AND S.', 380, 520, 22, bold=False)
    text('THE DISPLAY ALWAYS SHOWS x.', 380, 560, 22, bold=False)


def diag_label(s, x, base, cap=18, bold=False):
    text(s, x, base, cap, bold=bold)


def operations():
    """Row one of the operation diagrams, traced from the scan (scan px)."""
    # ENTER: z to T, y to Z, x to Y, x to X
    key('ENTER↑', 72, 590, 217, 627, 20)
    arrow([(82, 696), (140, 672), (206, 654)])
    arrow([(82, 736), (140, 712), (206, 695)])
    arrow([(82, 777), (140, 753), (206, 735)])
    arrow([(82, 777), (206, 777)])
    for n, y in (('t', 655), ('z', 696), ('y', 737), ('x', 777)):
        diag_label(n, 62, y + 7, 18)
    for n, y in (('T', 655), ('Z', 696), ('Y', 737), ('X', 777)):
        diag_label(n, 230, y + 7, 18)
    # x<->y: t to T, z to Z, y to X (down), x to Y (up)
    box(380, 592, 470, 627)
    arrow([(404, 603), (438, 603)], 2.2)                # the exchange: one arrow each way
    arrow([(438, 616), (404, 616)], 2.2)
    diag_label('x', 388, 620, 15, bold=False)
    diag_label('y', 456, 620, 15, bold=False)
    arrow([(352, 655), (470, 655)])
    arrow([(352, 695), (470, 695)])
    arrow([(352, 737), (410, 757), (470, 777)])
    arrow([(355, 777), (390, 766), (420, 752), (470, 735)])
    for n, y in (('t', 655), ('z', 696), ('y', 737), ('x', 777)):
        diag_label(n, 335, y + 7, 18)
    for n, y in (('T', 655), ('Z', 696), ('Y', 737), ('X', 777)):
        diag_label(n, 507, y + 7, 18)
    # R-down: t to Z, z to Y, y to X, x to T (round the top), with the slashes
    key('R↓', 650, 590, 740, 627, 20)
    arrow([(632, 654), (755, 695)])
    arrow([(632, 696), (755, 735)])
    arrow([(632, 737), (755, 777)])
    arrow([(636, 777), (655, 757), (690, 700), (755, 655)])
    box_line = [((676, 703), (686, 689)), ((660, 738), (670, 722))]
    for (x0, y0), (x1, y1) in box_line:
        line(x0, y0, x1, y1, 2.0)
    for n, y in (('t', 655), ('z', 696), ('y', 737), ('x', 777)):
        diag_label(n, 610, y + 7, 18)
    for n, y in (('T', 655), ('Z', 696), ('Y', 737), ('X', 777)):
        diag_label(n, 777, y + 7, 18)
    # STO: x to X, x to S
    key('STO', 937, 590, 1030, 627, 20)
    arrow([(922, 654), (1045, 654)])
    arrow([(922, 654), (1000, 668), (1045, 694)])
    diag_label('x', 900, 662, 18)
    diag_label('X', 1065, 662, 18)
    diag_label('S', 1065, 703, 18)
    # RCL: s to X (round), s to S
    key('RCL', 1215, 590, 1305, 627, 20)
    arrow([(1192, 694), (1250, 670), (1315, 654)])
    arrow([(1192, 694), (1315, 694)])
    diag_label('s', 1172, 703, 18)
    diag_label('X', 1342, 662, 18)
    diag_label('S', 1342, 703, 18)


def stack_rule():
    """The two lines of the rule, each boxed key at its scan position."""
    text('THE STACK IS AUTOMATICALLY RAISED BY AN ENTRY INTO X OR BY', 52, 830, 19, bold=False)
    key('RCL', 1257, 801, 1347, 835, 19)
    text('UNLESS THE ENTRY OR', 52, 870, 19, bold=False)
    key('RCL', 439, 842, 529, 879, 19)
    text('IMMEDIATELY FOLLOWS', 535, 870, 19, bold=False)
    key('CLx', 915, 842, 1005, 877, 19)
    text(',', 1013, 870, 19, bold=False)
    key('STO', 1027, 842, 1117, 877, 19)
    text('OR', 1135, 870, 19, bold=False)
    key('ENTER↑', 1192, 842, 1335, 877, 19)
    text('.', 1345, 870, 19, bold=False)


def trig_ops():
    """Row two: the + - x / boxes and their composite diagram, and the function row."""
    for label, x0, x1 in (('+', 47, 140), ('−', 166, 259), ('×', 284, 376), ('÷', 404, 496)):
        key(label, x0, 889, x1, 926, 22)
    key('√, ln, sin*, etc.', 555, 889, 797, 926, 18)
    # composite: t to T (straight) and to Z (curved), z to Y, y and x join and go to X
    arrow([(80, 963), (457, 962)])
    arrow([(372, 963), (420, 985), (457, 1004)])
    arrow([(80, 1004), (376, 1004), (420, 1025), (457, 1045)])
    arrow([(80, 1046), (110, 1060), (132, 1066)])
    arrow([(80, 1087), (110, 1073), (132, 1066)])
    line(132, 1066, 156, 1066, LINE)
    arrow([(380, 1067), (420, 1080), (457, 1086)])
    for n, y in (('t', 962), ('z', 1004), ('y', 1044), ('x', 1086)):
        diag_label(n, 62, y + 7, 18)
    for n, y in (('T', 962), ('Z', 1004), ('Y', 1045), ('X', 1086)):
        diag_label(n, 475, y + 7, 18)
    for label, x0, y0 in (('y+x', 165, 1022), ('y−x', 284, 1022), ('y×x', 165, 1069), ('y÷x', 282, 1069)):
        box(x0, y0, x0 + 93, y0 + 39)
        diag_label(label, x0 + 46, y0 + 25, 16, bold=False)
    # the function row: t to T and z to Z (straight, with the dashed trig link), y to Y, x through f(x) to X
    arrow([(587, 962), (757, 962)])
    arrow([(587, 1004), (757, 1004)])
    arrow([(587, 1046), (757, 1045)])
    arrow([(587, 1086), (628, 1086)])
    arrow([(718, 1086), (757, 1086)])
    diag_label('f(x)', 642, 1092, 16, bold=False)
    arrow([(645, 1002), (688, 970)])
    diag_label('*', 642, 986, 16, bold=False)
    for n, y in (('t', 962), ('z', 1004), ('y', 1046), ('x', 1086)):
        diag_label(n, 570, y + 7, 18)
    for n, y in (('T', 962), ('Z', 1004), ('Y', 1045), ('X', 1086)):
        diag_label(n, 777, y + 7, 18)
    text('*FOLLOWING ANY TRIG FUNC-', 862, 932, 19, bold=False)
    text('TION z IS DUPLICATED INTO', 862, 972, 19, bold=False)
    text('REGISTER T.', 862, 1014, 19, bold=False)
    text('ALL ANGLES ARE IN DEGREES.', 862, 1074, 19, bold=False)


def example():
    """The worked example table and its line, as printed."""
    rows = [1125, 1157, 1190, 1225, 1260, 1295]
    xs = [51, 172, 246, 319, 392, 467, 540, 614, 687, 760, 835, 908, 983, 1055, 1130, 1205, 1277, 1350]
    box(51, 1125, 1350, 1295)
    for y in rows[1:-1]:
        if y == 1157:      # the EXAMPLE row's rule runs only through the first 3 and last 5
            line(51, y, 319, y)           # columns; the expression's merged cell (columns 4-12,
            line(983, y, 1350, y)         # x 319-983) carries no rule (189)
        else:
            line(51, y, 1350, y)
    for x in xs[1:-1]:
        for ya, yb in zip(rows[:-1], rows[1:]):
            if ya in (1125, 1157) and 319 <= x < 983:
                continue        # the example's merged cell, columns 4-12 (189)
            line(x, ya, x, yb)
    for label, y in (('T', 1141), ('Z', 1174), ('Y', 1207), ('X', 1242), ('KEY', 1277)):
        text(label, 112 if label != 'KEY' else 92, y + 8, 19, 'middle', bold=False)
    # EXAMPLE: the fraction (2 + 3) x 4/5 over sin 30 deg, x 4^-1.5 = 1, as printed
    text('EXAMPLE:', 340, 1157, 22, bold=False)
    text('(2 + 3) × 4/5', 630, 1152, 20, 'middle', bold=False)
    line(520, 1160, 740, 1160, 2.6)
    text('sin 30°', 640, 1185, 20, 'middle', bold=False)
    text('×', 770, 1157, 22, bold=False)
    text('4', 817, 1160, 22, bold=False)
    text('−1.5', 834, 1149, 12, bold=False)
    text('=', 905, 1157, 22, bold=False)
    text('1', 945, 1160, 22, bold=False)
    vals = {
        'Y': [('246', '2'), ('319', '2'), ('467', '5'), ('614', '20'), ('760', '4'), ('835', '4'),
              ('983', '8'), ('1055', '−1.5'), ('1130', '−1.5'), ('1205', '8')],
        'X': [('172', '2'), ('246', '2'), ('319', '3'), ('392', '5'), ('467', '4'), ('540', '20'), ('614', '5'),
              ('687', '4'), ('760', '30'), ('835', '.5'), ('908', '8'), ('983', '−1.5'), ('1055', '−1.5'),
              ('1130', '4'), ('1205', '.125'), ('1277', '1.')],
        'Z': [('1055', '8'), ('1130', '8')],
        'KEY': [('172', '2'), ('246', '↑'), ('319', '3'), ('392', '+'), ('467', '4'), ('540', '×'), ('614', '5'),
                ('687', '÷'), ('760', '30'), ('835', 'sin'), ('908', '÷'), ('983', '−1.5'), ('1055', '↑'),
                ('1130', '4'), ('1205', 'x'), ('1277', '×')],
    }
    row_y = {'Y': 1207, 'X': 1242, 'Z': 1174, 'KEY': 1277}
    centre = {'172': 209, '246': 283, '319': 356, '392': 430, '467': 504, '540': 577, '614': 651, '687': 724,
              '760': 797, '835': 872, '908': 945, '983': 1019, '1055': 1093, '1130': 1168, '1205': 1240, '1277': 1313}
    for name, cells in vals.items():
        for x0, s_ in cells:
            cx = centre.get(x0, int(x0) + 36)
            text(s_, cx, row_y[name] + 8, 19, 'middle', bold=False)
    text('y', 1252, 1273, 12, bold=False)     # the x^y's superscript y, raised, in its KEY cell


def register_box():
    """The stack and storage boxes, as printed (t z y x DISPLAY; s STORAGE)."""
    box(52, 392, 277, 515)
    box(52, 526, 277, 557)
    for y in (424, 453, 484):
        line(52, y, 277, y)
    line(91.5, 392, 91.5, 515)
    line(91.5, 526, 91.5, 557)
    line(52, 526, 277, 526)
    for n, y in (('t', 412), ('z', 441), ('y', 470), ('x', 500)):
        text(n, 72, y + 7, 18, 'middle', bold=False)
    text('DISPLAY', 185, 507, 17, 'middle', bold=False)
    text('s', 72, 549, 18, 'middle', bold=False)
    text('STORAGE', 185, 549, 17, 'middle', bold=False)
    for n, y in (('T', 407), ('Z', 437), ('Y', 467), ('X', 500), ('S', 542)):
        line(292, y, 306, y, 2.2)
        text(n, 330, y + 8, 20, bold=False)


def text_lines():
    """The running text of the upper and middle sections, each line at its scan baseline."""
    text('THE OPERATIONAL STACK CONSISTS OF FOUR REGISTERS (X, Y, Z', 380, 412, 19, bold=False)
    text('AND T). A FIFTH REGISTER (S) IS USED FOR CONSTANT STORAGE.', 380, 455, 19, bold=False)
    text('x, y, z, t AND s ARE THE CONTENTS OF X, Y, Z, T AND S.', 380, 517, 19, bold=False)
    text('THE DISPLAY ALWAYS SHOWS x.', 380, 555, 19, bold=False)
    # the right column of the upper block: the exponent lines run on under BECOME THE EXPONENT OF x.
    text('CAUSES NEXT ENTRIES TO', 840, 237, 19, bold=False)
    text('BECOME THE EXPONENT OF x.', 840, 275, 19, bold=False)
    text('FOR NEGATIVE EXPONENTS', 840, 312, 19, bold=False)
    x_end = 840 + width('FOR NEGATIVE EXPONENTS ', 19, bold=False) / u(1) * 1.0
    key('CHS', x_end + 4, 296, x_end + 4 + width('CHS', 17, True) / u(1) + 14, 327, 17)
    text('MUST PRECEDE DIGITS.', 840, 351, 19, bold=False)


def footer():
    text('MADE IN U.S.A.', 210, 1334, 22, bold=False)
    text('PATENT PENDING', 540, 1334, 22, bold=False)
    text('3.75 V', 925, 1334, 22, bold=False)
    text('500 MW', 1060, 1334, 22, bold=False)


def build_all(red_dot=False):
    global out
    out = []
    build(red_dot)
    register_box()
    text_lines()
    operations()
    stack_rule()
    trig_ops()
    example()
    footer()
    return out


def write(path, red_dot):
    body = build_all(red_dot)
    height = u(H_PX)
    svg = (
        '<?xml version="1.0" encoding="UTF-8" standalone="no"?>\n'
        f'<svg version="1.1" width="150" height="{height:.1f}" viewBox="0 0 150 {height:.1f}" '
        'xmlns="http://www.w3.org/2000/svg">\n'
        f'<title>HP-{"MODEL 35" if red_dot else "35"} back label</title>\n'
        '<desc>Drawn by tools/make_35_back.py from Eric Rechlin\'s definitive scan of the HP-35 back label '
        '(35-back-definitive.jpg). Text: TeX Gyre Heros Bold standing in for Helvetica.</desc>\n'
        + '\n'.join(body) + '\n</svg>\n')
    path.write_text(svg, encoding='utf-8')
    print(f'wrote {path} (150 x {height:.1f})')


def main():
    write(OUT, red_dot=False)
    write(OUT_RED, red_dot=True)


if __name__ == '__main__':
    main()
