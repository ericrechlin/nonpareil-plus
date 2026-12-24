#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""In every Adaptive face, the parentheses of (i) stand on the i's baseline.

    test_adaptive_parentheses.py

The Heros parentheses reach below the baseline. Every "(i)" legend is drawn as its pieces: each
parenthesis, scaled vertically, has its foot on the i's foot and its head level with the top of the
i's dot, and keeps its pen position; the i and any glyphs before it keep theirs. No face keeps an
unsplit "(i)".
"""

from pathlib import Path
import re
import sys

try:
    from fontTools.ttLib import TTFont
except ImportError:
    print('SKIP: fontTools is not installed for', sys.executable)
    sys.exit(77)

FACES = Path(__file__).resolve().parents[1] / 'pacs/adaptive/faces'

# The models whose faces carry (i): x⇄(i), STO (i) and RCL (i) of the Voyagers, the 34C, the 67 and the 97.
MODELS = {'11c', '15c', '16c', '34c', '67', '97'}
EPSILON = 1e-4
TEXT = re.compile(r'^(?P<when>when key -?\d+ [01] )?text (?P<x>\S+) (?P<y>\S+) (?P<size>\S+) '
                  r'(?P<ink>\S+) (?P<align>left|center|right)(?P<options>(?: [^" ]+)*) '
                  r'"(?P<word>[^"]*)"$')
FONT = re.compile(r'^font (\S+) "([^"]+)"$', re.M)


class FaceFonts:
    """The advances and ink of the face's own fonts, in ems, and each font's cap height (the H's
    top, as native/face_raster.c centers text on it)."""

    def __init__(self, face):
        self.advance, self.bounds, self.cap = {}, {}, {}
        for role, name in FONT.findall(face.read_text(encoding='utf-8')):
            with TTFont(face.parent / name) as font:
                cmap, units = font.getBestCmap(), font['head'].unitsPerEm
                glyf = font['glyf']
                self.advance[role] = {cp: font['hmtx'][glyph][0] / units for cp, glyph in cmap.items()}
                self.bounds[role] = {cp: tuple(v / units for v in (glyf[glyph].xMin, glyf[glyph].yMin,
                                                                    glyf[glyph].xMax, glyf[glyph].yMax))
                                     for cp, glyph in cmap.items() if glyf[glyph].numberOfContours}
                self.cap[role] = glyf[cmap[ord('H')]].yMax / units

    def width(self, role, text):
        return sum(self.advance[role][ord(char)] for char in text)


def parse_options(options):
    """The weight, the vertical scale and the uniform anchor of a text command."""
    fields = options.split()
    role = fields.pop(0) if fields and fields[0] in ('bold', 'medium') else 'regular'
    yscale = 1.0
    if fields[:1] == ['yscale']:
        yscale = float(fields[1])
        fields = fields[2:]
    anchor = tuple(map(float, fields[1:3])) if fields[:1] == ['uniform'] else None
    return role, yscale, anchor


def main():
    failures, legends, models = [], 0, set()
    for face in sorted(FACES.glob('*/*.face')):
        text = face.read_text(encoding='utf-8')
        if '"(i)"' in text or re.search(r'"[^"\n]*\(i\)[^"\n]*"', text):
            failures.append(f'{face.name}: an unsplit (i) legend')
        fonts = None
        pieces = []
        for line in text.splitlines():
            m = TEXT.match(line)
            if m and m['word'] in ('(', 'i', ')'):
                fonts = fonts or FaceFonts(face)
                role, yscale, anchor = parse_options(m['options'])
                role = role if role in fonts.advance else 'regular'
                x, y, size = (float(m[k]) for k in ('x', 'y', 'size'))
                baseline = y + fonts.cap[role] * size * yscale / 2
                _, low, _, high = fonts.bounds[role][ord(m['word'])]
                pieces.append((m['word'], m['when'] or '', anchor,
                               baseline - high * size * yscale, baseline - low * size * yscale))
        # Each legend is three consecutive pieces: (, i and ), sharing one key condition and anchor.
        for i in range(len(pieces) - 2):
            trio = pieces[i:i + 3]
            if [p[0] for p in trio] != ['(', 'i', ')'] or len({(p[1], p[2]) for p in trio}) != 1:
                continue
            (_, _, _, top1, foot1), (_, _, _, dot, foot), (_, _, _, top2, foot2) = trio
            legends += 1
            models.add(face.parent.name.removesuffix('-adaptive'))
            for name, top, bottom in (('(', top1, foot1), (')', top2, foot2)):
                if abs(bottom - foot) > EPSILON or abs(top - dot) > EPSILON:
                    failures.append(f'{face.name}: {name} spans {top:.4f}-{bottom:.4f}, '
                                    f'the i {dot:.4f}-{foot:.4f}')
    if models != MODELS:
        failures.append(f'(i) legends found on {sorted(models)}, expected {sorted(MODELS)}')
    for failure in failures:
        print('FAIL', failure)
    if failures:
        return 1
    print(f'PASS {legends} (i) legends on {len(models)} models ({", ".join(sorted(models))}): '
          'each parenthesis stands on the i\'s baseline and reaches the top of its dot')
    return 0


if __name__ == '__main__':
    sys.exit(main())
