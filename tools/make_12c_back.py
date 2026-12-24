#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Draw the HP-12C back label in the pattern of Eric Rechlin's Voyager drawings.

    python3 tools/make_12c_back.py     # writes native/back_labels/12C Back.svg

Eric Rechlin drew the 10C, 11C, 15C and 16C back labels as SVG
(third_party/back-labels) but had no 12C; this one follows the same
pattern: Helvetica-style bold lettering (TeX Gyre Heros Bold, set as <text>
in the Helvetica LT Std family the other drawings use), ruled tables in
0.7-unit lines, keys as boxed legends, and solid arrows, in dark ink on no
background. Like the drawings it leaves out the battery and safety marks,
the FCC statement and the serial number, which are not reference content.

Content and layout are transcribed from the HP-12C back label photograph
on Wikimedia Commons (Pittigrilli, CC0; address and SHA-256 in
doc/native/back-labels-sources.txt);
table dimensions and typesetting are scaled to the units of the 15C drawing
(the two labels are the same size). The statistics table sits to the right
of the main table in the source landscape drawing. The keystroke sequences were run on the emulated
HP-12C (tests/hp12c_back_label.c) and give the HP-12C Owner's Handbook's
answers where the handbook has the same example.
"""
import math
from pathlib import Path
from xml.sax.saxutils import escape

from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'native/back_labels/12C Back.svg'
FONT = TTFont(str(ROOT / 'third_party/tex-gyre-heros/texgyreheros-bold.otf'))
GLYPHS = FONT.getGlyphSet()
CMAP = FONT.getBestCmap()
EM = FONT['head'].unitsPerEm
INK = '#2c292a'      # the ink
SIZE = 3.22          # em size: cap height 2.35 units, as the photo's lettering
CAP = SIZE * 729 / EM
LINE = 0.7           # table rules, as the others'
KEYLINE = 0.4        # key boxes
PX = 0.279           # photo pixels -> units (the 15C drawing's scale)

out = []


def width(s, size=SIZE):
    return sum(GLYPHS[CMAP[ord(c)]].width for c in s) * size / EM


def text(s, x, y, size=SIZE, anchor='start', transform=None):
    if anchor == 'end':
        x -= width(s, size)
    elif anchor == 'middle':
        x -= width(s, size) / 2
    t = f' transform="{transform}"' if transform else ''
    out.append(f'<text xml:space="preserve" style="font-weight:bold;font-size:{size:.4f}px;'
               f"font-family:'Helvetica LT Std';-inkscape-font-specification:'Helvetica LT Std Bold';"
               f'fill:{INK}" x="{x:.4f}" y="{y:.4f}"{t}>{escape(s)}</text>')


def rule(x0, y0, x1, y1, w=LINE):
    out.append(f'<path d="M {x0:.4f},{y0:.4f} L {x1:.4f},{y1:.4f}" fill="none" stroke="{INK}" '
               f'stroke-width="{w}" stroke-linecap="butt" stroke-linejoin="miter" stroke-miterlimit="4"/>')


def rect(x0, y0, x1, y1, w=LINE):
    out.append(f'<path d="M {x0:.4f},{y0:.4f} H {x1:.4f} V {y1:.4f} H {x0:.4f} Z" fill="none" stroke="{INK}" '
               f'stroke-width="{w}" stroke-linecap="butt" stroke-linejoin="miter" stroke-miterlimit="4"/>')


def arrow(x, y, length=4.2):
    """Solid arrow to the right, centred on the cap height above baseline y."""
    m = y - CAP / 2
    head = 1.7
    rule(x, m, x + length - head + 0.2, m, 0.55)
    out.append(f'<path d="M {x + length:.4f},{m:.4f} L {x + length - head:.4f},{m - 0.85:.4f} '
               f'L {x + length - head:.4f},{m + 0.85:.4f} Z" fill="{INK}"/>')
    return length


# ---- a line of runs ----------------------------------------------------------
# Runs: plain text; ('key', legend) boxed key; ('sub', s) subscript;
# ('arrow',) solid arrow; 'xy' inside a key is the x<>y legend.
GAP = width(' ')


def chevron(x, y0, y1, w, pointing_right):
    """An open chevron > or < from y0 to y1, w wide, in the lettering's stroke."""
    tip, back = (x + w, x) if pointing_right else (x, x + w)
    out.append(f'<path d="M {back:.4f},{y0:.4f} L {tip:.4f},{(y0 + y1) / 2:.4f} L {back:.4f},{y1:.4f}" '
               f'fill="none" stroke="{INK}" stroke-width="0.42" stroke-linecap="butt" '
               f'stroke-linejoin="miter" stroke-miterlimit="4"/>')


def xy_legend(x, y, draw=True):
    """x, then > over <, then y: the x-exchange-y key legend. Returns the width."""
    cw = 1.25
    w = width('x') + 0.25 + cw + 0.25 + width('y')
    if draw:
        text('x', x, y)
        gx = x + width('x') + 0.25
        chevron(gx, y - CAP, y - CAP / 2 - 0.15, cw, True)
        chevron(gx, y - CAP / 2 + 0.15, y, cw, False)
        text('y', gx + cw + 0.25, y)
    return w


def rdown_legend(x, y, draw=True):
    """R and a solid down arrow: the roll-down key legend."""
    aw = 1.7
    w = width('R') + 0.35 + aw
    if draw:
        text('R', x, y)
        cx = x + width('R') + 0.35 + aw / 2
        rule(cx, y - CAP, cx, y - 1.2, 0.5)
        out.append(f'<path d="M {cx - aw / 2:.4f},{y - 1.4:.4f} L {cx + aw / 2:.4f},{y - 1.4:.4f} '
                   f'L {cx:.4f},{y:.4f} Z" fill="{INK}"/>')
    return w


CUSTOM = {'xy': xy_legend, 'R↓': rdown_legend}


def key(legend, x, y, draw=True):
    pad = 0.55
    inner = CUSTOM[legend](x, y, False) if legend in CUSTOM else width(legend)
    w = inner + 2 * pad
    if draw:
        rect(x, y - CAP - 0.75, x + w, y + 0.75, KEYLINE)
        if legend in CUSTOM:
            CUSTOM[legend](x + pad, y)
        else:
            text(legend, x + pad, y)
    return w


def runs(items, x, y):
    for i, r in enumerate(items):
        if i and not (isinstance(r, tuple) and r[0] == 'sub'):  # a subscript follows its letters directly
            x += GAP
        if isinstance(r, str):
            text(r, x, y)
            x += width(r)
        elif r[0] == 'key':
            x += key(r[1], x, y)
        elif r[0] == 'sub':
            s = SIZE * 0.68
            text(r[1], x + 0.15, y + 0.9, s)
            x += width(r[1], s) + 0.15
        elif r[0] == 'arrow':
            x += arrow(x, y)
    return x


def K(s):
    return ('key', s)


A = ('arrow',)


def S(s):
    return ('sub', s)


# ---- the label -------------------------------------------------------------------
# Main table: photo x 460..982, y 133..690 -> units.
X0, X1, Y0 = 80.0, 80.0 + (982 - 460) * PX, 12.0
NAME = X0 + (490 - 460) * PX         # the section-name column
LEFT = X0 + (500 - 460) * PX         # problem text
STEP = X0 + (733 - 460) * PX         # step numbers end here
KEYS = X0 + (743 - 460) * PX         # keystrokes
PITCH, PAD, FIRST = 4.45, 3.9, 5.0

SECTIONS = [
    ('DATE', [
        [(['5/31/81 + 120 = ?*'], '1)', ['5.311981', K('ENTER'), '120']),
         (['(31/5/81 + 120 = ?)†'], '', ['(31.051981', K('ENTER'), '120)']),
         ([], '2)', [K('g'), K('DATE')])],
        [(['6/3/83', A, '10/15/84*'], '1)', ['6.031983', K('ENTER'), '10.151984']),
         (['(3/6/83', A, '15/10/84)†'], '', ['(3.061983', K('ENTER'), '15.101984)']),
         (['= ? ΔDYS'], '2)', [K('g'), K('ΔDYS'), A, 'ΔDYS (365)']),
         ([], '(3)', [K('xy'), A, 'ΔDYS (360)'])]]),
    ('INT', [
        [(['N = 60 DYS'], '1)', ['60', K('n'), '7', K('i'), '450', K('CHS'), K('PV')]),
         (['I = 7%'], '2)', [K('f'), K('INT'), A, 'INT (360)']),
         (['PV = 450'], '(3A)', [K('+'), A, 'PV + INT (360)']),
         ([], '(3B)', [K('R↓'), K('xy'), A, 'INT (365)']),
         ([], '(3C)', [K('R↓'), K('+'), A, 'PV + INT (365)'])]]),
    ('AMORT', [
        [(['N = 30'], '1)', ['30', K('g'), K('12×'), '13.75', K('g'), K('12÷'), '50000', K('PV')]),
         (['I = 13¾ %'], '2)', [K('PMT'), '0', K('n')]),
         (['PV = 50 000'], '3)', ['12', K('f'), K('AMORT'), A, 'PMT', S('INT')]),
         (['# PMT’S = 12'], '4)', [K('xy'), A, 'PMT', S('PV')])]]),
    ('BOND', [
        [(['YTM = 8¼ %'], '1)', ['8.25', K('i'), '6.75', K('PMT')]),
         (['COUPON = 6¾ %'], '2)', ['4.281982', K('ENTER'), '6.041996']),
         (['4/28/82', A, '6/4/96*'], '', ['(28.041982', K('ENTER'), '4.061996)']),
         (['(28/4/82', A, '4/6/96)†'], '3)', [K('f'), K('PRICE')])],
        [(['PRICE = 88½ %'], '1)', ['88.5', K('PV'), '6.75', K('PMT')]),
         (['COUPON = 6¾ %'], '2)', ['4.281982', K('ENTER'), '6.041996']),
         (['4/28/82', A, '6/4/96*'], '', ['(28.041982', K('ENTER'), '4.061996)']),
         (['(28/4/82', A, '4/6/96)†'], '3)', [K('f'), K('YTM')])]]),
    ('DEPR', [
        [(['COST = 10 000'], '1)', ['10000', K('PV'), '500', K('FV'), '5', K('n')]),
         (['SALV = 500'], '(2A)', ['1', K('f'), K('SL'), A, 'DEP', S('1'), '(SL)']),
         (['LIFE = 5 YRS'], '(2B)', ['1', K('f'), K('SOYD'), A, 'DEP', S('1'), '(SOYD)']),
         (['% DB = 125'], '(2C)', ['125', K('i'), '1', K('f'), K('DB'), A, 'DEP', S('1'), '(DB)']),
         (['YR # = 1'], '(3)', [K('xy'), A, 'RDV', S('1')])]]),
]


def main():
    y = Y0
    for name, subs in SECTIONS:
        top = y
        for k, sub in enumerate(subs):
            if k:
                rule(NAME, y, X1, y)
            for i, (left, step, keys) in enumerate(sub):
                base = y + FIRST + i * PITCH
                if left:
                    runs(left, LEFT, base)
                if step:
                    text(step, STEP, base, anchor='end')
                runs(keys, KEYS, base)
            y += len(sub) * PITCH + PAD
        if top > Y0:
            rule(X0, top, X1, top)
        mid = (top + y) / 2
        text(name, -width(name) / 2, CAP / 2, transform=f'translate({(X0 + NAME) / 2 + 0.05:.4f},{mid:.4f}) rotate(-90)')
    rect(X0, Y0, X1, y)
    rule(NAME, Y0, NAME, y)
    bottom = y
    # Footnotes: photo y 705 (baseline about 711).
    fy = bottom + 6.2
    x = runs(['*', K('g'), K('M.DY')], X0 + (478 - 460) * PX, fy)
    runs(['†', K('g'), K('D.MY')], X0 + (590 - 460) * PX, fy)
    # Statistics registers, sized from photo x 228..323, y 367..592.
    # Place them to the right with a gutter. The back-art generator uses
    # that gutter to stack the two tables in reading order for portrait.
    sx0 = X1 + 8
    sx1 = sx0 + (323 - 228) * PX
    sy0, sy1 = Y0, Y0 + (592 - 367) * PX
    head = Y0 + (395 - 367) * PX
    rect(sx0, sy0, sx1, sy1)
    rule(sx0, head, sx1, head)
    text('Σ', (sx0 + sx1) / 2, head - (head - sy0 - CAP) / 2, anchor='middle')
    rows = [(['n'], '1'), (['Σx'], '2'), (['Σx', '²'], '3'), (['Σy'], '4'), (['Σy', '²'], '5'), (['Σxy'], '6')]
    pitch = (sy1 - head) / 6
    for i, (lhs, r) in enumerate(rows):
        base = head + pitch * (i + 0.5) + CAP / 2
        right = sx1 - 1.2
        rx = right - width('R') - width(r, SIZE * 0.68) - 0.15
        text('R', rx, base)
        text(r, rx + width('R') + 0.15, base + 0.9, SIZE * 0.68)
        ax = rx - 0.5 - 4.2
        arrow(ax, base)
        if len(lhs) == 2:   # superscript 2
            text('²', ax - 0.6 - width('²'), base)
            text(lhs[0], ax - 0.6 - width('²') - width(lhs[0]), base)
        else:
            text(lhs[0], ax - 0.6 - width(lhs[0]), base)
    W = math.ceil(sx1 + 10)
    H = math.ceil(fy + 8)
    svg = (f'<?xml version="1.0" encoding="UTF-8" standalone="no"?>\n'
           f'<svg version="1.1" width="{W}" height="{H}" viewBox="0 0 {W} {H}" xmlns="http://www.w3.org/2000/svg">\n'
           f'<title>HP-12C back label</title>\n'
           f'<desc>Drawn by tools/make_12c_back.py in the pattern of Eric Rechlin\'s Voyager back-label '
           f'drawings, from the HP-12C back label photograph by Pittigrilli (CC0, Wikimedia Commons). '
           f'Text: TeX Gyre Heros Bold standing in for Helvetica.</desc>\n'
           + '\n'.join(out) + '\n</svg>\n')
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(svg, encoding='utf-8')
    print(f'{OUT.relative_to(ROOT)}: {W}x{H}, {len(out)} elements')


if __name__ == '__main__':
    main()
