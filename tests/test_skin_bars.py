#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A skin whose digits are bars (Nonpareil 0.78's "line" and "rect") shows them at the size it
gives, not stretched over the cell: neighboring digits stay apart, also magnified.
test_skin_bars.py PROGRAM BASE_KML"""
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image

CELL, PITCH, FIRST = (14, 11), 14, (22, 20)
BARS = {'a': (0, 0, 6, 1), 'b': (5, 0, 1, 6), 'c': (5, 5, 1, 6), 'd': (0, 10, 6, 1),
        'e': (0, 5, 1, 6), 'f': (0, 0, 1, 6), 'g': (0, 5, 6, 1), 'h': (2, 8, 2, 2), 'i': (2, 10, 1, 3)}
GLYPHS = {'1': 'bc', '5': 'acdfg', '7': 'abc', '8': 'abcdefg', '.': 'h', ',': 'hi', ' ': ''}
DARK, LIT = (35, 17, 17), (255, 17, 17)


def skin(folder):
    Image.new('RGB', (240, 80), (90, 90, 90)).save(folder / 'face.png')
    lines = ['global title "bars" hardware "Classic" model "35" image "face.png" end',
             'display offset 12 10 size 216 40', *(f'color {i} {r} {g} {b}' for i, (r, g, b) in
                                                    enumerate((DARK, DARK, LIT))),
             f'digits 15 size {CELL[0]} {CELL[1]} offset {FIRST[0] - 12} {FIRST[1] - 10} end']
    lines += [f"character '{c}' segment {' '.join(repr(s) for s in bars)} end" for c, bars in GLYPHS.items()]
    lines += [f"segment '{s}' {'rect' if s in 'hi' else 'line'} offset {x} {y} size {w} {h} end"
              for s, (x, y, w, h) in BARS.items()]
    path = folder / 'bars.kml'
    path.write_text('\n'.join(lines + ['end', '']))
    return path


def show(program, base, path, text, magnify, folder):
    out = folder / 'out.ppm'
    subprocess.run([program, base, path, text, str(magnify), out], check=True)
    return Image.open(out).convert('RGB').copy()


def lit(picture, x, y):
    return picture.getpixel((x, y))[0] > 60 and picture.getpixel((x, y))[1] < 60


def main():
    program, base = sys.argv[1:]
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        path = skin(folder)
        for text in ('1,578.', '888888888888888'):
            picture = show(program, base, path, text, 0, folder)
            want = {(FIRST[0] + n * PITCH + x + i, FIRST[1] + y + j)
                    for n, c in enumerate(text) for s in GLYPHS[c]
                    for x, y, w, h in [BARS[s]] for i in range(w) for j in range(h)}
            for y in range(10, 50):
                for x in range(12, 228):
                    assert picture.getpixel((x, y)) == (LIT if (x, y) in want else DARK), \
                        (text, x, y, picture.getpixel((x, y)))
        picture = show(program, base, path, '888888888888888', 1, folder)
        ink = [any(lit(picture, x, y) for y in range(10, 50)) for x in range(12, 228)]
        runs = ''.join('#' if on else ' ' for on in ink).split()
        assert len(runs) == 15, ('magnified digits run together', runs)
        assert min(map(len, runs)) > 6, ('not magnified', runs)
    print('PASS bars at their own size')


if __name__ == '__main__':
    main()
