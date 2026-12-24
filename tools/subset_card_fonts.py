#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Fonts for the vector HP-67/97 cards (native/card_vector.c).

    python3 tools/subset_card_fonts.py

The cards are lettered in TeX Gyre Heros Bold (as the faces),
with the HP logo (U+E000, the hp-emblem-card.svg, tools/keycap_glyphs.py) for
the card's logo badge. Characters Heros lacks (the cards' hollow double arrow, the
ellipsis, primes) come from DejaVu Sans Condensed Bold, the faces' pinned fallback
(tools/face_fonts.py DEJAVU). Both are subset to the characters of
pacs/card-vector/*.cards, plus ASCII. TeX Gyre Termes Bold Italic supplies the
HP-65 variables. TeX Gyre Heros Regular supplies the lighter EE Pac 2 Greek
letters. The subsets are embedded in native/card_fonts.c.
Needs fontTools.
"""
import hashlib
import re
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import face_fonts  # noqa: E402
import keycap_glyphs  # noqa: E402

OUT = ROOT / 'native/card_fonts.c'
TERMES = ROOT / 'third_party/tex-gyre-termes/texgyretermes-bolditalic.otf'
TERMES_SHA256 = '1bf6af99cb0e26c12951317032d79b96ae009551e59ccf02a5b24f325ecfec87'


# A fixed repertoire beyond the transcriptions, so transcribing more sides needs
# no new fonts: Latin-1, Greek, punctuation, super/subscripts, letterlike symbols,
# arrows, mathematical operators, technical and geometric shapes, dingbat arrows.
REPERTOIRE = [(0x20, 0x7e), (0xa0, 0xff), (0x391, 0x3c9), (0x3d1, 0x3d6), (0x2010, 0x2044),
              (0x2070, 0x209c), (0x2100, 0x214f), (0x2190, 0x21ff), (0x2200, 0x22ff),
              (0x2300, 0x23ff), (0x25a0, 0x25ff), (0x2794, 0x27bf)]


def characters():
    chars = {chr(c) for a, b in REPERTOIRE for c in range(a, b + 1)}
    return (chars | characters_used()) - {'⬆'}  # The wide up arrow is drawn as a shape.


def characters_used():
    chars = set()
    for f in sorted((ROOT / 'pacs/card-vector').glob('*.cards')):
        for line in f.read_text(encoding='utf-8').splitlines():
            m = re.match(r'(?:(?:id|title|f|n|edge):\s?|legend: (?:graphic )?\w+ \d+ \d+ \d+ )(.*)$', line)
            if m:
                chars |= set(re.sub(r'\\(bar|vec|hat|box)|\\\\', '', m.group(1)))
    return chars


def subsetted(font, codepoints):
    options = subset.Options()
    options.layout_features = []
    options.hinting = False
    options.name_IDs = ['*']
    options.notdef_outline = True
    options.glyph_names = False
    s = subset.Subsetter(options)
    s.populate(unicodes=sorted(codepoints))
    s.subset(font)
    font.recalcTimestamp = False
    return font


def blob(font):
    import io
    b = io.BytesIO()
    font.save(b)
    return b.getvalue()


def variables_font():
    if hashlib.sha256(TERMES.read_bytes()).hexdigest() != TERMES_SHA256:
        sys.exit(f'{TERMES}: not the pinned TeX Gyre Termes Bold Italic')
    font = subsetted(TTFont(TERMES), map(ord, 'EHxyz'))  # H establishes cap height.
    family = 'Nonpareil Card Variables'
    full = family + ' Bold Italic'
    postscript = 'NonpareilCardVariables-BoldItalic'
    names = font['name']
    for nid in (16, 17, 18, 21, 22):
        names.removeNames(nameID=nid)
    for nid, value in ((1, family), (2, 'Bold Italic'), (3, full + ' subset'), (4, full),
                       (6, postscript), (10, 'Subset of TeX Gyre Termes Bold Italic under the GUST Font License.')):
        for rec in names.names:
            if rec.nameID == nid:
                rec.string = value
    cff = font['CFF '].cff
    cff.fontNames[0] = postscript
    cff[0].FamilyName = family
    cff[0].FullName = full
    return font


def greek_font():
    from fontTools.pens.transformPen import TransformPen
    from fontTools.pens.ttGlyphPen import TTGlyphPen

    font = face_fonts.heros_truetype(False)
    rho = font.getBestCmap()[ord('ρ')]
    glyphs = font.getGlyphSet()
    pen = TTGlyphPen(glyphs)
    # The card's rho leans right while the other Greek letters are upright.
    glyphs[rho].draw(TransformPen(pen, (1, 0, 0.15, 1, 0, 0)))
    glyph = font['glyf'][rho] = pen.glyph()
    glyph.recalcBounds(font['glyf'])
    font['hmtx'][rho] = font['hmtx'][rho][0], glyph.xMin
    font = subsetted(font, map(ord, 'HΓαεθρσφϕ'))
    names = font['name']
    for nid in (16, 17, 18, 21, 22):
        names.removeNames(nameID=nid)
    for nid, value in ((1, 'Nonpareil Card Greek'), (2, 'Regular'), (3, 'Nonpareil Card Greek subset'),
                       (4, 'Nonpareil Card Greek'), (6, 'NonpareilCardGreek'),
                       (10, 'Modified subset of TeX Gyre Heros Regular under the GUST Font License.')):
        for rec in names.names:
            if rec.nameID == nid:
                rec.string = value
    return font


def main():
    chars = characters()
    heros = face_fonts.truetype(True)
    cmap = heros.getBestCmap()
    # The cards' slanted inequality signs match the proportions of the DejaVu glyphs.
    own = {ord(c) for c in chars if ord(c) in cmap and c not in '⩽⩾' and not 0xE000 <= ord(c) <= 0xF8FF}
    rest = {ord(c) for c in chars} - own
    heros = subsetted(heros, own)
    # The HP logo and HP's printed marks for ≷, → and ↑.
    keycap_glyphs.add_glyphs(heros, [keycap_glyphs.HP_LOGO, 0xE102, 0xE108, 0xE109], face_fonts.cap_units(True))
    path, digest = face_fonts.DEJAVU[True]
    data = Path(path).read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        sys.exit(f'{path}: not the pinned DejaVu Sans Condensed Bold')
    dejavu = TTFont(path)
    dcmap = dejavu.getBestCmap()
    used = {ord(c) for c in characters_used()}
    rest = {c for c in rest if c in dcmap or c in used}
    missing = sorted(c for c in rest if c not in dcmap)
    if missing:
        sys.exit('no glyph for ' + ' '.join(f'U+{c:04X}' for c in missing))
    dejavu = subsetted(dejavu, rest)
    out = ['/* Generated by tools/subset_card_fonts.py; do not edit.',
           ' * The vector HP-67/97 cards (native/card_vector.c): TeX Gyre Heros Bold',
           ' * (GUST Font License: third_party/tex-gyre-heros) with Eric Rechlin\'s HP logo',
           ' * (third_party/emblems/hp-emblem-card.svg) at U+E000 (tools/keycap_glyphs.py),',
           ' * and DejaVu Sans Condensed Bold (Bitstream',
           ' * Vera licence with DejaVu changes in the public domain: third_party/dejavu)',
           ' * for the characters Heros lacks. TeX Gyre Termes Bold Italic supplies',
           ' * E, x, y and z (GUST Font License: third_party/tex-gyre-termes).',
           ' * TeX Gyre Heros Regular supplies the lighter EE Pac 2 Greek letters. */',
           '#include <stddef.h>', '']
    for name, font in (('np_card_font_heros', heros), ('np_card_font_dejavu', dejavu),
                       ('np_card_font_variables', variables_font()), ('np_card_font_greek', greek_font())):
        b = blob(font)
        out.append(f'/* sha256 {hashlib.sha256(b).hexdigest()} */')
        out.append(f'const unsigned char {name}[] = {{')
        for i in range(0, len(b), 24):
            out.append('  ' + ','.join(str(x) for x in b[i:i + 24]) + ',')
        out += ['};', f'const size_t {name}_size = {len(b)};', '']
    OUT.write_text('\n'.join(out), encoding='utf-8')
    print(f'{OUT.relative_to(ROOT)}: Heros {len(own)} characters + HP logo and arrows, DejaVu {len(rest)}')


if __name__ == '__main__':
    main()
