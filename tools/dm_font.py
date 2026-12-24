#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The "DM Style" Voyager dot-matrix font, read from Eric Rechlin's images.

    dm_font.py            write native/dm_font.h, native/dm_font.c and the goldens tests/dm-style/*.txt
    dm_font.py --check    fail if the committed table, goldens or images differ
    dm_font.py --list     print every glyph and character of the table

Numbers: the four 84-pixel-wide 1-bit images (tests
/dm-style/SOURCES.md) specify the 84x16 dot matrix: each 8-px line is a
sign cell (6 px), ten 6x8 digit cells and nine 2-px punctuation slots.  Every
glyph is read from its image.  A glyph is a 6x9 cell (row 0 at the top, bit 0
the leftmost column).  Digits use rows 0-6.

  * digits, minus, period, comma: dotmatrix-voyager.png ("so you can see what
    the font should look like").  His second comma is one pixel left of his
    first; that is the comma ("shift each of its two
    pixels one pixel to the left").
  * running.png, prerror.png and bases.png: their letters, checked pixel for
    pixel, serve to reconstruct his sheets.  The display no longer draws them:
    now every letter is his pixel font's (below).

Letters and symbols: the pixelfont.png, 78x64: a 6x8
font shown as 8 rows of 13 characters, each a 5x7 glyph in a 6x8 cell (column 5
blank between glyphs but for the superscript minus, whose third pixel is there;
row 7 for descenders).  A glyph can also begin in the blank column after the glyph
before it, as his ellipsis does: three dots two columns apart, the first in the
sixth column of the subscript j (PIXEL_FONT_BEFORE below).  The display draws such
a pixel one column left of the glyph's cell, bit 6 of its rows, as it does the
comma's lower pixel.  "Here is a reference image of what all
characters can be."  Every letter and symbol the dot matrix draws comes from it
(PIXEL_FONT below: each cell with the character it is).  Its digits (row 5,
cells 1-10) are not used: the numbers keep the images' digits, with
only the comma corrected.  His comment names the special characters of the last two
rows; the rest is read from the pixels.  The third cell of row 6 is the radical, followed by ≤ and ≥.
The ordinary horizontal arrows are in row 6; row 8 has the 16C window chevrons.
"""
import argparse
import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / 'tests' / 'dm-style'
HEADER = ROOT / 'native' / 'dm_font.h'
TABLE = ROOT / 'native' / 'dm_font.c'

NUMBER, RUNNING, PRERROR, BASES, PIXEL = ('dotmatrix-voyager.png', 'running.png', 'prerror.png',
                                          'bases.png', 'pixelfont.png')
SHA256 = {
    NUMBER: 'e4acbd61b7986d641a7d8695009b08cc608c2d76838173d6a986e6c6c63d4b2a',
    RUNNING: 'd5cb687556fcf3bc63e8c8629842e3dd0e0a31249d119f842f7a1b0002e7c302',
    PRERROR: '42153960e999c8ee6abe75c6b9bacd8542472a203ee8ee0da0f2a4c354349bbc',
    BASES: '0ad81bb6a016a58c2daa72ddbb2e44b888b28d0585b3794ca7d644aa1e64802a',
    PIXEL: '757ee6ab178d262384012306e0ce8f98a924bcfd736ab1bd3188ea0c471440f9',
}
SIZE = {NUMBER: (84, 16), RUNNING: (84, 16), PRERROR: (84, 16), BASES: (84, 32), PIXEL: (78, 64)}
LINE, ROWS, MESSAGE_ROW = 8, 9, 4   # a message starts on display row 4
CELL_X = [0] + [6 + 8 * (k - 1) for k in range(1, 11)]   # first column of cell k

# pixelfont.png cell by cell in reading order: the character each of the 104 cells is.
# None: a cell nothing draws (see the module docstring).
PIXEL_FONT = [
    'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M',
    'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z',
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
    'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    None, None, None, None, None, None, None, None, None, None,   # its digits: the images' stay
    '-', '+', '#',
    None, '/', '√', '≤', '≥', '<', '>', '=', '≠', '→', '←', '↓', '↑',
    '!', '%', '(', ')', 'Σ', 'π', 'Δ', '′', '?', '÷', '×', '∫', 'xy',
    'x̄', 'x̂', 'ŷ', '↕', '²', 'ˣ', '⁻', '¹', '◀', '▶', '₀', 'ⱼ', '…',
]
assert len(PIXEL_FONT) == 8 * 13 and PIXEL_FONT.count(None) == 11

# Pixels in the blank sixth column of a cell.  A sheet cannot say which glyph such a pixel
# is, so each is listed here.  PIXEL_FONT_SIXTH: the glyph has it in its own sixth column
# (the superscript minus).  PIXEL_FONT_BEFORE: it is the first pixel of the glyph in the next
# cell, and the display draws it one column left of that cell, bit 6 of its rows, as the
# comma's lower pixel: the ellipsis is three dots two columns apart, and as drawn the
# first is in the column after the subscript j.  A pixel of a blank column that neither list
# gives a glyph fails (pixel_font).
PIXEL_FONT_SIXTH = {'⁻'}
PIXEL_FONT_BEFORE = {'…'}

# The characters the dot matrix draws besides letters and digits: the C enum name, the
# code points that select the glyph, and the pixelfont.png cell it is (False: the images' period and comma).  native/dm_display.c puts a hat or a
# bar (U+0302, U+0304) over the x or y before it, and draws the superscript y of the 15C
# legend "∫ʸₓ" as the x-over-y cell.
CHARACTERS = [
    ('PERIOD', [0x2e], False), ('COMMA', [0x2c], False),
    ('MINUS', [0x2d, 0x2212], '-'),
    ('PLUS', [0x2b], '+'), ('HASH', [0x23], '#'), ('SLASH', [0x2f], '/'),
    ('LESS', [0x3c], '<'), ('GREATER', [0x3e], '>'), ('EQUAL', [0x3d], '='),
    ('NOT_EQUAL', [0x2260], '≠'), ('GREATER_EQUAL', [0x2265], '≥'),
    ('LESS_EQUAL', [0x2264], '≤'), ('DOWN', [0x2193], '↓'), ('UP', [0x2191], '↑'),
    ('EXCLAIM', [0x21], '!'), ('PERCENT', [0x25], '%'), ('RIGHT_PAREN', [0x29], ')'),
    ('LEFT_PAREN', [0x28], '('),
    ('SIGMA', [0x3a3], 'Σ'), ('PI', [0x3c0], 'π'), ('DELTA', [0x394], 'Δ'),
    ('PRIME', [0x2032, 0x27], '′'), ('QUERY', [0x3f], '?'),
    ('DIVIDE', [0xf7], '÷'), ('MULTIPLY', [0xd7], '×'), ('INTEGRAL', [0x222b], '∫'),
    ('X_OVER_Y', [0x2b8, 0xe000], 'xy'),   # ʸ: the second character of the integration key
    ('X_BAR', [0x304], 'x̄'),               # the combining macron over an x
    ('X_HAT', [0x302], 'x̂'),               # the combining circumflex over an x (over a y: Y_HAT)
    ('Y_HAT', [0x177], 'ŷ'),
    ('EXCHANGE', [0x2195], '↕'), ('SUPER_2', [0xb2], '²'), ('SUPER_X', [0x2e3], 'ˣ'),
    ('SUPER_MINUS', [0x207b], '⁻'), ('SUPER_1', [0xb9], '¹'),
    ('LEFT', [0x2190], '←'), ('RIGHT', [0x2192], '→'), ('SUB_0', [0x2080], '₀'),
    ('SUB_J', [0x2c7c], 'ⱼ'), ('ELLIPSIS', [0x2026], '…'), ('SQRT', [0x221a], '√'),
    ('WINDOW_LEFT', [0x25c0], '◀'), ('WINDOW_RIGHT', [0x25b6], '▶'),
]


class Fail(SystemExit):
    pass


class Image:
    """One of the images.  ink[y][x] is True where he drew a pixel (black)."""

    def __init__(self, name):
        from PIL import Image as PILImage
        self.name = name
        im = PILImage.open(FIXTURES / name)
        if im.mode == 'P':
            if tuple(im.getpalette()[:6]) != (0, 0, 0, 255, 255, 255):
                raise Fail(f'{name}: not a black-and-white palette image')
        elif im.mode not in ('RGB', 'L', '1'):
            raise Fail(f'{name}: mode {im.mode}, expected a black-and-white image')
        self.width, self.height = im.size
        if (self.width, self.height) != SIZE[name]:
            raise Fail(f'{name}: {self.width}x{self.height}, expected {SIZE[name][0]}x{SIZE[name][1]}')
        rgb = im.convert('RGB')
        pixels = [[rgb.getpixel((x, y)) for x in range(self.width)] for y in range(self.height)]
        if any(p not in ((0, 0, 0), (255, 255, 255)) for row in pixels for p in row):
            raise Fail(f'{name}: a pixel that is neither black nor white')
        self.ink = [[p == (0, 0, 0) for p in row] for row in pixels]

    def mask(self, y, x, w):
        """Bits of w pixels from (x, y): bit 0 is the left one.  A row below the image is blank."""
        if y >= self.height:
            return 0
        return sum(1 << i for i in range(w) if self.ink[y][x + i])

    def cell(self, y, k, rows=LINE):
        """Cell k (0 = the sign, 1-10 = digits) from row y: `rows` rows, 6 px wide."""
        return [self.mask(y + r, CELL_X[k], 6) for r in range(rows)]

    def slot(self, y, k):
        """The 2-px punctuation slot after digit k, from row y: its 8 rows."""
        return [self.mask(y + r, CELL_X[k] + 6, 2) for r in range(LINE)]

    def text(self):
        return '\n'.join(''.join('#' if v else '.' for v in row) for row in self.ink) + '\n'


def check_pixels(image, placements):
    """Reconstruct the entire picture from glyph shapes and cell positions."""
    rows = [0] * image.height
    for x, y, glyph in placements:
        for dy, mask in enumerate(glyph):
            if mask:
                rows[y + dy] |= mask << x
    for y, row in enumerate(rows):
        difference = row ^ image.mask(y, 0, image.width)
        if difference:
            x = (difference & -difference).bit_length() - 1
            raise Fail(f'{image.name}: extracted glyphs differ at pixel ({x}, {y})')
    print(f'{image.name}: all {image.width * image.height} source pixels match')


def check_reference_sheets(g, images):
    def digits(text, y, x_offset=0, shapes=g):
        return [(CELL_X[k] + x_offset, y, shapes[letter])
                for k, letter in enumerate(text) if letter != ' ']

    # His commas as he drew them: the one after 123 one pixel right of the one after 456
    # (extract).  The table keeps the second.
    commas = [(CELL_X[3] + 7, 6, [0x01]), (CELL_X[3] + 6, 7, [0x01]),
              (CELL_X[6] + 6, 6, [0x01]), (CELL_X[6] + 5, 7, [0x01])]
    check_pixels(images[NUMBER], digits('-1234567890', 0) + digits(' 9876543-21', 8) + commas + [
        (CELL_X[9] + 6, 0, g['.']),
        (CELL_X[1] + 6, 8, g['.']),
    ])
    check_pixels(images[RUNNING], digits(' Running', MESSAGE_ROW))
    check_pixels(images[PRERROR], digits(' Pr Error', MESSAGE_ROW))

    bases = images[BASES]
    hex_shapes = g.copy()
    for digit, cell in (('0', 5), ('8', 7), ('6', 8)):
        hex_shapes[digit] = shifted(bases.cell(0, cell), -1)
        if hex_shapes[digit] + [0] == g[digit]:
            raise Fail(f'{BASES}: expected an alternate hex {digit}')
    check_pixels(bases, digits('   FE0C86 h', 0, 1, hex_shapes)
                 + digits(' 00100110 b', 8, 1)
                 + digits('  1234567 o', 16, 1)
                 + digits(' 98765432 d', 24, 1))


def shifted(rows, by):
    """A glyph moved `by` columns (negative: left).  A pixel that would leave the cell fails."""
    out = []
    for r in rows:
        if by < 0:
            if r & ((1 << -by) - 1):
                raise Fail('a pixel of the glyph would be lost in the shift')
            r >>= -by
        else:
            if r >> (6 - by):
                raise Fail('a pixel of the glyph would leave the cell')
            r = (r << by) & 0x3f
        out.append(r)
    return out


def extract():
    """(glyphs, sources, errata, images): the images' glyphs by character, where each came
    from, the pixels where an image disagrees with itself, and the images."""
    images = {n: Image(n) for n in SHA256 if n != PIXEL}
    number, running, prerror, bases = (images[n] for n in (NUMBER, RUNNING, PRERROR, BASES))
    g, src = {}, {}

    def take(name, image, rows, what):
        g[name], src[name] = rows, f'{image.name} {what}'

    # "-123,456,789.0" (row 0) over "9.876543 -21" (row 8)
    top = {k: number.cell(0, k) for k in range(11)}
    bottom = {k: number.cell(LINE, k) for k in range(11)}
    for k in range(11):              # the ninth row of a cell: blank in an 8-px line
        top[k], bottom[k] = top[k] + [0], bottom[k] + [0]
    take('-', number, top[0], 'the sign cell, first line')
    take('.', number, number.slot(0, 9) + [0], 'the slot after 789, first line')
    drawn = number.slot(0, 3)        # the comma after 123, as drawn: slot columns 1 and 0
    # His comma after 456 is the same one pixel left, over digit 6's blank sixth column:
    # the comma of the table.  Bit 6 of its last row is the pixel
    # one column left of the cell.
    comma = [r >> 1 for r in drawn]
    if number.slot(0, 6) != comma or top[6][7] != 0x20 or not drawn[7] & 1:
        raise Fail('the comma after 456 is not the comma after 123, one pixel left')
    take(',', number, comma[:7] + [0x40, 0], 'the comma after 456: the one after 123 one pixel left')
    for d in range(1, 10):
        take(str(d), number, top[d], f'digit cell, first line')
    take('0', number, top[10], 'digit cell 10, first line')
    g['6'][7] = 0
    if number.slot(LINE, 1) != g['.'][:LINE]:
        raise Fail('the two periods differ')
    if bottom[8] != g['-']:
        raise Fail('the exponent minus differs from the sign minus')
    errata = [f'{NUMBER}: the comma after 456 (x 51-52) is one pixel left of the comma after 123 '
              '(x 28-29); the table keeps the one after 456 and digit 6 '
              'without the comma\'s pixel in its sixth column']

    # "Running" (as drawn), from row 4
    word = {k: running.cell(MESSAGE_ROW, k, ROWS) for k in range(1, 8)}
    for name, k in (('R', 1), ('u', 2), ('n', 3), ('i', 5), ('g', 7)):
        take(name, running, word[k], f'cell {k}, rows 4-12')
    if word[4] != g['n'] or word[6] != g['n']:
        raise Fail('the n\'s of running.png differ')
    for k in range(1, 8):
        if running.mask(MESSAGE_ROW + 8, CELL_X[k], 6):
            raise Fail(f'{RUNNING}: ink below row 12 in cell {k}')

    # "Pr Error", from row 4
    err = {k: prerror.cell(MESSAGE_ROW, k, ROWS) for k in range(1, 10)}
    for name, k in (('P', 1), ('r', 2), ('E', 4), ('o', 7)):
        take(name, prerror, err[k], f'cell {k}, rows 4-12')
    if err[5] != g['r'] or err[6] != g['r'] or err[8] != g['r']:
        raise Fail('the r\'s of prerror.png differ')
    if any(err[3]) or prerror.mask(MESSAGE_ROW + 8, CELL_X[1], 6):
        raise Fail(f'{PRERROR}: unexpected ink')

    # The base markers (cell 10 of each line) and the hex letters of "FE0C86"
    for name, line, k in (('h', 0, 10), ('b', 1, 10), ('d', 3, 10), ('F', 0, 3), ('C', 0, 6)):
        take(name, bases, shifted(bases.cell(line * LINE, k), -1) + [0],
             f'cell {k}, line {line + 1}, one column left')
    for name, line, k, same in (('E', 0, 4, 'Error'), ('o', 2, 10, 'Error')):
        if shifted(bases.cell(line * LINE, k), -1) + [0] != g[name]:
            raise Fail(f'the {name} of bases.png is not the {name} of {same}')
    check_reference_sheets(g, images)
    return g, src, errata, images


def pixel_font():
    """({character: 9 row masks} of the cells of pixelfont.png, the image).  A glyph is the
    five columns of its cell, its sixth only if it is in PIXEL_FONT_SIXTH, and the column
    before its cell (bit 6) if it is in PIXEL_FONT_BEFORE."""
    image = Image(PIXEL)
    out = {}
    for index, char in enumerate(PIXEL_FONT):
        row, column = divmod(index, 13)
        if char is None:
            continue                   # nothing is drawn from this cell
        own, before = char in PIXEL_FONT_SIXTH, char in PIXEL_FONT_BEFORE
        rows = [image.mask(row * 8 + r, column * 6, 5 + own) for r in range(8)]
        if before:
            if column == 0:
                raise Fail(f'{PIXEL}: {char!r} is listed with a pixel in the column before the first cell')
            rows = [r | image.mask(row * 8 + i, column * 6 - 1, 1) << 6 for i, r in enumerate(rows)]
        rows = rows + [0]               # the ninth row of a glyph is blank
        lit = any(image.ink[row * 8 + r][column * 6 + 5] for r in range(8))   # its sixth column
        after = index + 1 < len(PIXEL_FONT) and PIXEL_FONT[index + 1] in PIXEL_FONT_BEFORE
        where = f'{PIXEL}: cell {row + 1}.{column + 1} ({char!r})'
        if lit and not (own or after):
            raise Fail(f'{where}: a pixel in its blank sixth column that no glyph is listed for '
                       '(PIXEL_FONT_SIXTH, PIXEL_FONT_BEFORE)')
        if not lit and (own or after):
            raise Fail(f'{where}: a glyph is listed with a pixel in its blank sixth column, and there is none')
        if own and after:
            raise Fail(f'{where}: its sixth column is listed for two glyphs')
        if before and not any(r & 0x40 for r in rows):
            raise Fail(f'{where}: listed with a pixel in the column before its cell, and there is none')
        if not any(rows):
            raise Fail(f'{where} is blank')
        out[char] = rows
    return out, image


def display_font(g, cells):
    """The glyphs the table holds, by C enum name: (rows, where each came from)."""
    out = {str(d): (g[str(d)], f'{NUMBER} digit cell, first line') for d in range(10)}
    out['MINUS'] = (g['-'], f'{NUMBER} the sign cell, first line')
    out['PERIOD'] = (g['.'], f'{NUMBER} the slot after 789, first line')
    out['COMMA'] = (g[','], f'{NUMBER} the comma after 456: the one after 123 one pixel left')

    def at(char):
        row, column = divmod(PIXEL_FONT.index(char), 13)
        return f'{PIXEL} cell {row + 1}.{column + 1}'
    for c in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ':
        out[c] = (cells[c], at(c))
    for c in 'abcdefghijklmnopqrstuvwxyz':
        out['LOWER_' + c.upper()] = (cells[c], at(c))
    for name, _, cell in CHARACTERS:
        if cell is False:
            continue                   # the period and the comma: the images', above
        rows, source = cells[cell], at(cell)
        if cell == '…':
            # The source dots move from columns -1, 1, 3 to 0, 2, 4.
            inside = shifted([r & 0x3f for r in rows], 1)
            rows = [mask | (r >> 6) for mask, r in zip(inside, rows)]
            source += ', one column right'
        out[name] = (rows, source)
    return out

def header(font):
    return '\n'.join([
        "/* Generated by tools/dm_font.py from Eric Rechlin's DM Style images; do not edit. */",
        '#ifndef NP_DM_FONT_H', '#define NP_DM_FONT_H',
        '/* The glyphs of the "DM Style" Voyager dot matrix, each in a 6x9 cell.  The digits are',
        ' * the digits of the numeric display; every other character is his pixel font. */',
        '#include <stddef.h>', '#include <stdint.h>', '#define NP_DM_GLYPH_ROWS 9', 'enum {'] +
        [f'  NP_DM_{name},' for name in font] +
        ['  NP_DM_GLYPHS', '};',
        '/* Row masks of each glyph, top row first, bit 0 the leftmost column of its cell.  Bit 6 of',
        ' * a row is the column one left of its cell: the comma\'s lower pixel.',
        ' * NP_DM_BLANK and NP_DM_SEGMENTS are dm_display.h\'s. */',
         'extern const uint8_t np_dm_glyph[NP_DM_GLYPHS][NP_DM_GLYPH_ROWS];',
         '',
         '/* The code points that select a glyph, sorted by code point. */',
         'typedef struct { uint32_t codepoint; uint16_t glyph; } np_dm_character;',
         'extern const np_dm_character np_dm_characters[];',
         'extern const size_t np_dm_character_count;',
         '#endif', ''])


def table(font):
    lines = (["/* Generated by tools/dm_font.py from Eric Rechlin's DM Style images; do not edit. */",
              '#include "dm_font.h"', '',
              'const uint8_t np_dm_glyph[NP_DM_GLYPHS][NP_DM_GLYPH_ROWS] = {'] +
             [f'  /* {name}: {entry[1]} */\n  {{ ' + ', '.join(f'0x{v:02x}' for v in entry[0]) + ' },'
              for name, entry in font.items()] +
             ['};', ''])
    characters = []
    for codepoint in range(ord('0'), ord('z') + 1):
        if chr(codepoint).isalpha() or chr(codepoint).isdigit():
            name = ('LOWER_' + chr(codepoint).upper()) if chr(codepoint).islower() else chr(codepoint)
            characters.append((codepoint, name, chr(codepoint)))
    for name, codepoints, _ in CHARACTERS:
        characters += [(codepoint, name, chr(codepoint)) for codepoint in codepoints]
    characters.sort()
    for before, after in zip(characters, characters[1:]):
        if before[0] == after[0]:
            raise Fail(f'two glyphs for U+{before[0]:04X}')
    lines += (['/* Sorted by code point, one entry a character. */',
               'const np_dm_character np_dm_characters[] = {'] +
              [f'  {{0x{cp:04x}, NP_DM_{name}}},   /* {char} */' for cp, name, char in characters] +
              ['};', f'const size_t np_dm_character_count = {len(characters)};', ''])
    return '\n'.join(lines), characters


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--check', action='store_true', help='compare the committed files with the images')
    parser.add_argument('--list', action='store_true', help='print every glyph and character of the table')
    args = parser.parse_args()
    g, src, errata, images = extract()
    cells, pixel = pixel_font()
    errata.append(f'{PIXEL}: the ellipsis (cell 8.13) begins one column before its cell, in the blank '
                  'sixth column of the subscript j (8.12); the display moves all three dots right')
    font = display_font(g, cells)
    images[PIXEL] = pixel
    for e in errata:
        print(f'note: {e}')
    body, characters = table(font)
    want = {HEADER: header(font), TABLE: body}
    for name, image in images.items():
        want[FIXTURES / (name[:-4] + '.txt')] = image.text()
    if args.list:
        for name, (rows, source) in font.items():
            print(f'{name:16} {source}')
            for r in range(8):
                print(' ' * 17 + ''.join('#' if rows[r] >> c & 1 else '.' for c in range(7)))
        for cp, name, char in characters:
            print(f'U+{cp:04X} {char!r} NP_DM_{name}')
    if args.check:
        bad = 0
        for path, content in want.items():
            if not path.is_file() or path.read_text() != content:
                print(f'FAIL {path.relative_to(ROOT)} differs from the images; run tools/dm_font.py')
                bad += 1
        for name, digest in SHA256.items():
            got = hashlib.sha256((FIXTURES / name).read_bytes()).hexdigest()
            if got != digest:
                print(f'FAIL {name}: sha256 {got}, want {digest}')
                bad += 1
        print('dm-font-table: PASS' if not bad else f'dm-font-table: {bad} failure(s)')
        return 1 if bad else 0
    for path, content in want.items():
        path.write_text(content)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except Fail as e:
        sys.exit(f'dm_font.py: {e}')
