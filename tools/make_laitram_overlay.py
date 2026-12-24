#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write the Laitram XQ2 keyboard overlay (nui/overlays/41/3rd-party/laitram-xq2.nov).

    python3 tools/make_laitram_overlay.py           write it
    python3 tools/make_laitram_overlay.py --check   fail when the file is stale

The XQ2 covers the whole HP-41 keyboard with a pad of sixteen buttons, each pressing one key of
the 41 through a bump on its back: an overlay with a board ("board W H", "button CODE board X Y W
H", doc/native/overlay-format.md). tools/overlay_boards/laitram-xq2.json holds its transcription:
the geometry measured on a 600 dpi scan of the overlay (board units, half a scan pixel), the
buttons' keys (read from the back and checked against the module), every word, read by eye, and the
XQ logo's outline, traced from the scan by tools/trace_logo.py. This script draws it: the words in
the keyboard font (measured with tools/face_fonts.py, the fonts the faces and overlays are set in),
at the scan's sizes, condensed ("xscale") where the font is wider than the overlay's condensed face
and a word would overrun its cell; the logo, at each of its sizes, from the one outline; the symbols
the font lacks as paths. The plate is the face's own area inside the keyboard ring ("plate"), which
the board fills.

In the source's panel words a trailing "*" marks a cell printed on its column's colour (OWNER'S),
"!" a word printed in red (ENTER↑) and "^" one in bold; {quote}, {wedge}, {angle}, {down} and
{dot} are a double quote, the ALPHA "∧", the angle sign, a down arrow and a dot, drawn; {xq} is
the logo. "√x" is the keycap square root of x (tools/keycap_glyphs.py), as on the faces.
"""
import argparse
import json
import math
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import face_fonts                # noqa: E402  (the keyboard fonts' measures)
import keycap_glyphs             # noqa: E402

SOURCE = ROOT / 'tools/overlay_boards/laitram-xq2.json'
OUT = ROOT / 'nui/overlays/41/3rd-party/laitram-xq2.nov'
CAP = 0.729                      # the keyboard font's cap height, per em (doc/native/overlay-format.md)

PANEL_CAP = 12.25                # a listing word's capitals, board units, as the scan has them
PANEL_SIZE = round(PANEL_CAP / CAP, 2)
MARK_W = 15                      # a listing row's coloured marker cell
PAD = 3                          # space before a word
SQRT_X = keycap_glyphs.WHOLE['√x']


def size_for(cap):
    return round(cap / CAP, 2)


def condense(width, room):
    """The xscale that brings a text width wide into room: 1 when it fits (a word too wide
    for its cell keeps its size and is made narrower, never smaller)."""
    return 1 if width <= room else math.floor(room / width * 1000) / 1000


class Board:
    def __init__(self, src):
        self.src = src
        self.lines = []

    @staticmethod
    def x(v):
        return round(v, 2)

    y = x

    @staticmethod
    def width(text, size, bold=False):
        return face_fonts.advance(text, size, bold)

    def condense(self, text, size, room, bold=False):
        """The xscale at which text, at size, is at most room wide: 1, or narrower (its height kept)."""
        return condense(self.width(text, size, bold), room)

    def emit(self, line):
        self.lines.append(line)

    def text(self, x, y, size, colour, align, text, bold=False, xscale=1):
        assert '"' not in text, text
        weight = ' bold' if bold else ''
        squeeze = f' xscale {xscale}' if xscale != 1 else ''
        self.emit(f'text board {self.x(x)} {self.y(y)} {size} {colour} {align}{weight}{squeeze} "{text}"')

    def rect(self, x0, y0, x1, y1, fill=None, stroke=None, width=1.5, radius=0):
        parts = [f'rect board {self.x(x0)} {self.y(y0)} {round(x1 - x0, 2)} {round(y1 - y0, 2)}']
        if radius:
            parts.append(f'radius {radius}')
        if fill:
            parts.append(f'fill {fill}')
        if stroke:
            parts.append(f'stroke {stroke} {width}')
        self.emit(' '.join(parts))

    def line(self, x0, y0, x1, y1, width, colour):
        self.emit(f'line board {self.x(x0)} {self.y(y0)} board {self.x(x1)} {self.y(y1)} {width} {colour}')

    def commands(self, colour, cmds):
        """A filled path: cmds are ('M', p), ('L', p), ('C', c1, c2, p) and ('Z',)."""
        line, head = [], ['path', colour]
        for cmd in cmds:          # a line holds at most 64 tokens: continue with path+
            toks = [cmd[0]]
            for px, py in cmd[1:]:
                toks += ['board', str(self.x(px)), str(self.y(py))]
            if len(head) + len(line) + len(toks) > 64:
                self.emit(' '.join(head + line))
                line, head = [], ['path+']
            line += toks
        self.emit(' '.join(head + line))

    def path(self, colour, contours):
        """Filled polygons, each a list of (x, y)."""
        cmds = []
        for c in contours:
            cmds += [('M' if i == 0 else 'L', p) for i, p in enumerate(c)] + [('Z',)]
        self.commands(colour, cmds)

    def logo(self, x, y, height, colour):
        """The XQ logo, its top left corner at (x, y): the traced outline, scaled."""
        def at(p):
            return (x + p[0] * height, y + p[1] * height)
        cmds = []
        for c in self.src['logo']['contours']:
            cmds.append(('M', at(c['start'])))
            for s in c['segments']:
                cmds.append(('L', at(s)) if len(s) == 2 else ('C', at(s[0:2]), at(s[2:4]), at(s[4:6])))
            cmds.append(('Z',))
        self.commands(colour, cmds)

    def logo_width(self, height):
        return self.src['logo']['width'] * height

    def digit(self, ch, cx, top, bottom, colour, bold=True):
        """A digit whose ink fills top to bottom, centred on cx."""
        x0, y0, x1, y1 = face_fonts.ink(ch, bold)
        size = round((bottom - top) / (y1 - y0), 2)
        base = bottom + y0 * size
        left = cx - (x0 + x1) / 2 * size
        self.text(left, base - CAP * size / 2, size, colour, 'left', ch, bold)


def bar(cx, cy, length, thick, angle, n=6):
    """A bar with round ends (the big operator symbols), angle in degrees."""
    a = math.radians(angle)
    dx, dy = math.cos(a), math.sin(a)
    h, r = (length - thick) / 2 if n > 1 else length / 2, thick / 2     # round ends add their radius
    pts = []
    for end in (1, -1):                          # each end a half circle (n = 1: a square end)
        ex, ey = cx + dx * h * end, cy + dy * h * end
        for i in range(n + 1):
            t = a - math.pi / 2 + math.pi * i / n + (0 if end == 1 else math.pi)
            pts.append((ex + r * math.cos(t), ey + r * math.sin(t)))
    return pts


def triangle(cx, cy, w, h, point='up'):
    if point == 'up':
        return [(cx, cy - h / 2), (cx + w / 2, cy + h / 2), (cx - w / 2, cy + h / 2)]
    return [(cx - w / 2, cy), (cx + w / 2, cy - h / 2), (cx + w / 2, cy + h / 2)]      # 'left'


def disc(cx, cy, r, n=16):
    return [(cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


def segments(text):
    """A word as plain runs and drawn symbols: "{name}" and "/" (the keyboard font has no slash);
    "√x" becomes the keycap glyph."""
    out = []
    for part in re.split(r'(\{[a-z]+\}|/)', text):
        if part:
            out.append(('symbol', 'slash' if part == '/' else part[1:-1]) if part == '/' or part.startswith('{')
                       else ('text', part.replace('√x', SQRT_X)))
    return out


def symbol_width(name, size):
    cap = CAP * size
    return {'down': cap * 0.6, 'dot': cap * 1.1, 'slash': cap * 0.55}[name]


def word_width(b, text, size, bold=False):
    return sum(b.width(v, size, bold) if k == 'text' else symbol_width(v, size) for k, v in segments(text))


def symbol_word(b, x, y, size, colour, text, bold=False, align='left', xs=1):
    """A word with any drawn symbols, at (x, y) by align, its width xs of its natural width (the
    symbols condensed with its letters); returns that width."""
    total = word_width(b, text, size, bold) * xs
    if align == 'center':
        x -= total / 2
    cap = CAP * size
    for kind, v in segments(text):
        if kind == 'text':
            b.text(x, y, size, colour, 'left', v, bold, xs)
            x += b.width(v, size, bold) * xs
            continue
        w = symbol_width(v, size) * xs
        stroke = size * (0.12 if bold else 0.085)
        if v == 'down':                  # R↓: a down arrow, drawn as the font draws ↑
            ax, half = x + w / 2, cap * 0.25 * xs
            b.line(ax, y - cap / 2, ax, y + cap * 0.1, size * 0.09 * xs, colour)
            b.path(colour, [[(ax - half, y + cap * 0.08), (ax + half, y + cap * 0.08), (ax, y + cap / 2)]])
        elif v == 'dot':                 # NULL's green dot
            b.path('green', [[(x + w / 2 + (px - x - w / 2) * xs, py)
                              for px, py in disc(x + w / 2, y, cap * 0.45)]])
        elif v == 'slash':
            b.line(x + w * 0.2, y + cap / 2, x + w * 0.8, y - cap / 2, stroke * xs, colour)
        else:
            raise SystemExit(f'unknown symbol {{{v}}}')
        x += w
    return total


def cell_symbol(b, cx, cy, size, colour, name):
    """{quote}, {wedge} and {angle}: the big symbols of the 1-2-3 buttons, centred on (cx, cy)."""
    cap = CAP * size
    if name == 'quote':
        for dx in (-cap * 0.18, cap * 0.18):
            b.line(cx + dx + cap * 0.06, cy - cap / 2, cx + dx - cap * 0.04, cy - cap * 0.1, size * 0.09, colour)
    elif name == 'wedge':
        b.line(cx - cap * 0.3, cy + cap / 2, cx, cy - cap / 2, size * 0.08, colour)
        b.line(cx, cy - cap / 2, cx + cap * 0.3, cy + cap / 2, size * 0.08, colour)
    elif name == 'angle':
        b.line(cx - cap * 0.45, cy + cap / 2, cx + cap * 0.45, cy + cap / 2, size * 0.08, colour)
        b.line(cx - cap * 0.45, cy + cap / 2, cx + cap * 0.35, cy - cap / 2, size * 0.08, colour)
        b.line(cx + cap * 0.05, cy + cap / 2, cx - cap * 0.05, cy + cap * 0.05, size * 0.07, colour)
    else:
        raise SystemExit(f'unknown symbol {{{name}}}')


OPS = {'-': '−', '+': '+', 'x': '×', '*': '×', '/': '/'}
DIV = 40.5                       # an op or SHIFT button's number column
MID = 0.69                       # where its label row starts, down the button


def number_letter(b, x0, y0, spec):
    b.text(x0 + 20.25, y0 + 24.25, size_for(20.5), 'ink', 'center', spec['number'], bold=True)
    b.text(x0 + 21, y0 + 51.8, size_for(22), 'ink', 'center', spec['letter'], bold=True)


def label(b, cx, y0, x0, x1, spec):
    size = size_for(spec['label_cap'])
    xs = b.condense(spec['label'], size, x1 - x0 - 12, spec['label_bold'])
    b.text(cx, y0 + 74, size, 'ink', 'center', spec['label'], spec['label_bold'], xs)


def op_button(b, x0, y0, x1, y1, spec):
    b.rect(x0, y0, x1, y1, fill='yellow', stroke='ink', width=2, radius=9)
    div = x0 + DIV
    mid = y0 + (y1 - y0) * MID
    b.line(div, y0 + 1, div, y1 - 1, 2, 'ink')
    b.line(div, mid, x1 - 1, mid, 2, 'ink')
    number_letter(b, x0, y0, spec)
    cx, cy = x0 + 106.5, y0 + 30
    room = cy - y0 - 4          # the symbol stays inside its button: a held button's art moves within its box
    shapes = []
    for length, thick, angle in spec['bars']:
        a = math.radians(angle)
        half = (length * abs(math.sin(a)) + thick * abs(math.cos(a))) / 2
        if half > room:
            length = max((2 * room - thick * abs(math.cos(a))) / abs(math.sin(a)), thick)
        shapes.append(bar(cx, cy, length, thick, angle))
    b.path('#2e3328', shapes)
    label(b, (div + x1) / 2, y0, div, x1, spec)


def grid_button(b, x0, y0, x1, y1, spec):
    colour = spec['colour']
    b.rect(x0, y0, x1, y1, fill=colour, stroke='ink', width=2, radius=9)
    b.digit(spec['digit'], (x0 + x1) / 2, y0 + 2.5, y1 - 3.5, 'white')
    cw, ch = (x1 - x0) / 3, (y1 - y0) / 3
    for i in (1, 2):
        b.line(x0 + cw * i, y0 + 1, x0 + cw * i, y1 - 1, 1.2, 'ink')
        b.line(x0 + 1, y0 + ch * i, x1 - 1, y0 + ch * i, 1.2, 'ink')
    for i, (mark, word) in enumerate(spec['cells']):
        cx0, cy = x0 + cw * (i % 3), y0 + ch * (i // 3) + ch / 2 + 2
        if spec['kind'] == 'grid':               # "1 SVAS": a digit and a function, one size
            size = size_for(13)
            xs = b.condense(f'{mark} {word}', size, cw - 9)
            b.text(cx0 + 6.5, cy, size, 'ink', 'left', f'{mark} {word}', xscale=xs)
            continue
        big = size_for(17.5)
        if mark in OPS:                          # "+A": an operator as big as the letter, bold
            mark = OPS[mark]
            msize, mbold, my = big, True, cy
        else:                                    # "7 B": a small digit on the letter's baseline
            msize, mbold, my = size_for(12), False, cy + (17.5 - 12) / 2
        mw = b.width(mark, msize, mbold)
        gap = 3
        room = cw - 8 - mw - gap                 # the pair, mark and letter, centred in its cell
        xs = 1
        if word.startswith('{'):
            wsize, ww = 24, CAP * 24 * 0.9
        else:                                    # a letter at the big size, a word (CLFL) at 12, as printed
            wsize = big if len(word) <= 2 else size_for(12)
            xs = b.condense(word, wsize, room)
            ww = b.width(word, wsize) * xs
        if len(word) == 1 and not word.isalpha() or word.startswith('{'):
            mx = cx0 + 8.5                       # "1 ?": the digit at the left, the symbol about
            start = max(cx0 + 30 - ww / 2, mx + mw + gap)        # a third of the way in
        else:                                    # "7 B", "+A", "9 CLFL": the pair centred in its cell
            mx = cx0 + (cw - (mw + gap + ww)) / 2
            start = mx + mw + gap
        b.text(mx, my, msize, 'ink', 'left', mark, mbold)
        if word.startswith('{'):
            cell_symbol(b, start + ww / 2, cy, wsize, 'ink', word.strip('{}'))
        else:                                    # a letter or symbol; CLFL, GETP: words in its place
            b.text(start, cy, wsize, 'ink', 'left', word, xscale=xs)


def shift_button(b, x0, y0, x1, y1, spec):
    b.rect(x0, y0, x1, y1, fill=spec['colour'], stroke='ink', width=2, radius=9)
    div = x0 + DIV
    mid = y0 + (y1 - y0) * MID
    b.line(div, y0 + 1, div, y1 - 1, 2, 'ink')
    b.line(div, mid, x1 - 1, mid, 2, 'ink')
    number_letter(b, x0, y0, spec)
    b.path('ink', [triangle(x0 + 98.75, y0 + 31.7, 42, 48.5), disc(x0 + 129, y0 + 29.7, 5)])
    label(b, (div + x1) / 2, y0, div, x1, spec)


def space_button(b, x0, y0, x1, y1, spec):
    b.rect(x0, y0, x1, y1, fill=spec['colour'], stroke='ink', width=2, radius=9)
    mid = y0 + (y1 - y0) * MID
    b.digit(spec['digit'], (x0 + x1) / 2, y0 + 2.2, mid + 8.5, 'white')
    b.line(x0 + 1, mid, x1 - 1, mid, 2, 'ink')
    label(b, (x0 + x1) / 2, y0, x0, x1, spec)


def xq_button(b, x0, y0, x1, y1):
    b.rect(x0, y0, x1, y1, fill='cyan', stroke='ink', width=2, radius=11)
    strip = x1 - 28.75
    b.rect(strip, y0 + 1, x1 - 1, y1 - 1, fill='red', radius=9)
    b.rect(strip, y0 + 1, strip + 12, y1 - 1, fill='red')
    b.line(strip, y0 + 1, strip, y1 - 1, 1.5, 'ink')
    lx, ly, lh = b.src['logo']['large']
    b.logo(lx, ly, lh, 'ink')
    for i, ch in enumerate('STOP'):
        b.text(x1 - 18.5, y0 + 13.5 + i * 16.3, size_for(15), 'ink', 'center', ch)


def op_mark(b, cx, cy, mark):
    """A listing's operator marker, bold strokes with round ends as the scan's (the font's are thin)."""
    bars = {'−': [(10, 0)], '+': [(10.5, 0), (10.5, 90)], '×': [(12.8, 45), (12.8, -45)], '/': [(12.1, -45)]}[mark]
    b.path('ink', [bar(cx, cy, length, 2, angle) for length, angle in bars])


TINY = 12.4                     # the logo in a listing's XQ cell, board units high


def xq_cell(b, cx0, top, bottom, logo_top=5.8):
    """A listing's XQ cell: cyan, the logo in black, logo_top below the row's top."""
    b.rect(cx0, top + 0.75, cx0 + MARK_W + 9.75, bottom - 0.75, fill='cyan')
    b.logo(cx0 + 2.25, top + logo_top, TINY, 'ink')


def panel(b, x0, y0, x1, y1, rows, xq=False, first=None):
    """A listing: eight rows (seven for XQ's) of two cells, each a coloured marker and a word."""
    b.rect(x0, y0, x1, y1, fill='white', stroke='ink', width=2)
    n = 7 if xq else 8
    first = first or (y1 - y0) / n
    pitch = (y1 - y0 - first) / (n - 1)
    tops = [y0] + [y0 + first + pitch * i for i in range(n - 1)]
    half = x0 + HALF
    left_marks = ['−', '+', '×', '/', '8', '5', '2', '0']
    right_marks = ['7', '4', '1', '▲', '9', '6', '3', 'XQ']
    for r in range(n):
        top = tops[r]
        bottom = tops[r + 1] if r + 1 < n else y1
        cy = (top + bottom) / 2
        if r:
            b.line(x0 + 1, top, x1 - 1, top, 1, 'ink')
        for side in (0, 1):
            cx0 = x0 + 1 if side == 0 else half
            cx1 = half if side == 0 else x1 - 1
            mark = (left_marks if side == 0 else right_marks)[r]
            colour = ('yellow' if r < 4 else 'grey') if side == 0 else ('green' if r < 4 else 'cyan')
            words = rows[r]
            word = words[side] if side < len(words) else None
            if side == 1 and r == n - 1 and not xq:
                word = '{xq}'
            highlight = word is not None and word.endswith('*')
            if word == '{xq}':                     # the logo, ◄ and two colons (four dots)
                xq_cell(b, cx0, top, bottom)
                b.path('ink', [triangle(cx0 + 38, top + 11.45, 11, 8.5, 'left')] +
                       [disc(cx0 + dx, top + dy, 1.25, 8) for dx in (52.3, 63.9) for dy in (8.6, 13.9)])
                continue
            b.rect(cx0, top + 0.75, (cx1 if highlight else cx0 + MARK_W), bottom - 0.75, fill=colour)
            if mark == '▲':
                b.path('ink', [triangle(cx0 + MARK_W / 2, cy, 10, 11)])
            elif mark in '−+×/':
                op_mark(b, cx0 + 9, cy + 2.3, mark)
            else:
                symbol_word(b, cx0 + MARK_W / 2, cy, 15 if mark in '−+×/' else PANEL_SIZE, 'ink', mark,
                            mark in '−+×/', 'center')
            if word is None:
                continue
            bold, red = word.endswith('^'), word.endswith('!')
            word = word.rstrip('*^!')
            colour = 'red' if red else 'ink'
            room = cx1 - cx0 - MARK_W - PAD - 2
            if xq and side == 0 and r < 4:           # XQ's own legend: −, +, ×, / in the middle
                op_mark(b, (cx0 + MARK_W + cx1) / 2, cy + 2.3, OPS.get(word, word))
                continue
            xs = condense(word_width(b, word, PANEL_SIZE, bold), room)
            symbol_word(b, cx0 + MARK_W + PAD, cy, PANEL_SIZE, colour, word, bold, xs=xs)


HALF = 88                        # where a listing's right column starts, from its left edge


def header(b):
    b.emit('# The name at the plate\'s top.')
    size = size_for(22)
    b.text(35.5, 31.5, size, 'blue', 'left', 'LAITRAM', True, b.condense('LAITRAM', size, 132.5, True))
    b.logo(173, 13.5, 33, 'red')
    b.text(220, 30.25, size_for(21.5), 'blue', 'left', '2', bold=True)
    b.text(240, 13.5, size_for(4.5), 'ink', 'left', 'T.M.')


def strip(b, x0, x1, sy0, sy1):
    b.rect(x0, sy0, x1, sy1, fill='white', stroke='ink', width=2)
    cy = (sy0 + sy1) / 2
    b.rect(x0 + 1, sy0 + 1, x0 + MARK_W, sy1 - 1, fill='grey')
    b.text(x0 + 1 + MARK_W / 2, cy, PANEL_SIZE, 'ink', 'center', '0')
    b.text(x0 + MARK_W + PAD, cy, PANEL_SIZE, 'ink', 'left', 'RUN', bold=True)
    xq_cell(b, x0 + HALF, sy0 + 0.25, sy1 - 0.25, 4.25)
    ay = sy0 + 10.1                              # a small arrow and a long one
    b.path('ink', [triangle(x0 + 122.75, ay, 6.5, 8.5, 'left'), bar(x0 + 127.5, ay, 5.5, 5, 0, 1),
                   triangle(x0 + 142, ay, 8, 8.5, 'left'), bar(x0 + 153.5, ay, 16, 5.5, 0, 1)])


def build(src):
    b = Board(src)
    c = src['colours']
    lines = ['# Generated by tools/make_laitram_overlay.py from tools/overlay_boards/laitram-xq2.json: do not edit.',
             f'# Drawn from {src["art"]} (the file "{src["image"]}", sha256 {src["sha256"]});',
             f'# the module is {src["origin"]}.']
    lines += ['# ' + n for n in src['notes']]
    lines += ['overlay 1', f'name "{src["name"]}"', f'description "{src["description"]}"', 'family 41',
              f'source "{src["art"]}; the module: {src["origin"].replace(chr(34), "")}"']
    lines += [f'color {k} {v}' for k, v in c.items()]
    lines.append('plate plate')                    # the plate: all the face's area inside the ring
    w, h = src['board']
    lines.append(f'board {w} {h}')
    header(b)
    cols, rows = src['columns'], src['rows']
    buttons = []                                   # (spec, box), drawn after the panels
    for r, row in enumerate(src['pad']):
        for col, spec in enumerate(row):
            x0, x1 = cols[col]
            if spec['kind'] == 'xq':
                y0, y1 = src['xq']['button']
            else:
                y0, y1 = rows[r]['button']
            buttons.append((spec, (x0, y0, x1, y1)))
            if r == 3 and col == 3:
                ly0, ly1 = src['xq']['legend']
                b.emit('# XQ\'s legend')
                panel(b, x0, ly0, x1, ly1, src['panels'][3][3], xq=True, first=src['xq']['legend_first'])
                strip(b, x0, x1, *src['xq']['strip'])
            else:
                py0, py1 = rows[r]['panel']
                b.emit(f'# The listing under the button of key {spec["code"]}')
                panel(b, x0, py0, x1, py1, src['panels'][r][col])
    for spec, (x0, y0, x1, y1) in buttons:
        host = f' key "{spec["host"]}"' if spec.get('host') else ''
        radius = 11 if spec['kind'] == 'xq' else 9
        b.emit(f'button {spec["code"]} board {b.x(x0)} {b.y(y0)} {round(x1 - x0, 2)} {round(y1 - y0, 2)} '
               f'radius {radius}{host}')
        kind = spec['kind']
        if kind == 'op':
            op_button(b, x0, y0, x1, y1, spec)
        elif kind in ('grid', 'letters'):
            grid_button(b, x0, y0, x1, y1, spec)
        elif kind == 'shift':
            shift_button(b, x0, y0, x1, y1, spec)
        elif kind == 'space':
            space_button(b, x0, y0, x1, y1, spec)
        else:
            xq_button(b, x0, y0, x1, y1)
    return '\n'.join(lines + b.lines) + '\n'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    text = build(json.loads(SOURCE.read_text(encoding='utf-8')))
    if a.check:
        if not OUT.is_file() or OUT.read_text(encoding='utf-8') != text:
            sys.exit(f'{OUT.relative_to(ROOT)} is stale: run tools/make_laitram_overlay.py')
        print('laitram-xq2.nov is current')
        return
    OUT.write_text(text, encoding='utf-8')
    print('wrote', OUT.relative_to(ROOT))


if __name__ == '__main__':
    main()
