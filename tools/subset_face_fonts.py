#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Subset the face text fonts to the glyphs an adaptive face uses.

    python3 tools/subset_face_fonts.py [--bold-symbols] pacs/adaptive/faces/15c-adaptive/15c.face [more.face ...]

Reads every "text" and "annunciator" string of the faces, those of a key's or switch's states too (and of any HP-41 keyboard overlay, .nov, named
after them: the overlay's legends are drawn in the face's fonts) (several faces may
share one pair of fonts: a landscape and a portrait face), adds 'H' (the
rasterizer's cap-height reference), space, and '>' '<' (the rasterizer
composes U+2277 from them) and the characters the font files have already, and writes the subset fonts named by the faces'
"font" statements beside the first (regular, bold and, if named, medium:
and book: Heros Regular emboldened, tools/face_fonts.py). With --bold-symbols the
keycap symbols in the bold font are emboldened to match its letters; in the medium and book fonts they always are. The fonts are TeX Gyre Heros 2.004 as
TrueType with five added characters (tools/face_fonts.py; sources checked by
SHA-256, third_party/tex-gyre-heros/README.md), plus Eric Rechlin's keycap
symbols at private-use code points (tools/keycap_glyphs.py). The subsets are
renamed "Nonpareil Heros", as the GUST Font License asks of modified fonts;
the copyright and licence records are kept. Needs fontTools.
"""
import hashlib
from io import BytesIO
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from fontTools import subset  # noqa: E402
from fontTools.ttLib import TTFont  # noqa: E402

import face_fonts  # noqa: E402

DESCRIPTION = ('Subset of TeX Gyre Heros 2.004 (GUST Font License, an instance of the LPPL 1.3c) '
               'by Bogusław Jackowski and Janusz M. Nowacki, renamed, with added glyphs; made by '
               'Nonpareil tools/subset_face_fonts.py. Keycap symbols from Eric Rechlin\'s fonts.')


def rename(font, bold, family=face_fonts.FAMILY, description=DESCRIPTION):
    style = {True: 'Bold', False: 'Regular', 'medium': 'Medium', 'book': 'Book'}[bold]
    name = font['name']
    for rec in list(name.names):
        if rec.nameID in (16, 17, 18, 21, 22):      # typographic and WWS names
            name.removeNames(nameID=rec.nameID)
    for nid, value in ((1, family), (2, style), (3, f'{family} {style} subset'),
                       (4, family + ('' if style == 'Regular' else ' ' + style)),
                       (6, family.replace(' ', '') + '-' + style), (10, description)):
        name.setName(value, nid, 3, 1, 0x409)
        if name.getName(nid, 1, 0, 0):
            name.setName(value, nid, 1, 0, 0)


def main():
    args = sys.argv[1:]
    bold_symbols = '--bold-symbols' in args
    args = [a for a in args if a != '--bold-symbols']
    if not args:
        sys.exit(__doc__)
    faces = [Path(p) for p in args]     # the faces first; keyboard overlays (.nov) add their legends' glyphs
    chars = {'H', ' ', '>', '<'}
    fonts = {}
    for face in faces:
        for line in face.read_text(encoding='utf-8').splitlines():
            if not line.startswith('#') and re.search(r'(?:^|\s)(?:text|annunciator)\s[^"]*"', line):
                chars |= set(re.findall(r'"([^"]*)"', line)[-1])
            m = re.match(r'font (regular|bold|medium|book) "([^"]+)"', line)
            if m:
                out = faces[0].parent / m.group(2)
                if fonts.setdefault(m.group(1), out) != out:
                    sys.exit(f'{face}: the faces name different {m.group(1)} fonts')
    for weight, out in fonts.items():
        # A font never loses a character: what the file has now stays.
        wanted = chars | (set(map(chr, TTFont(out).getBestCmap())) if out.is_file() else set())
        bold = {'bold': True, 'regular': False, 'medium': 'medium', 'book': 'book'}[weight]
        font = face_fonts.weighted(bold)
        cmap = font.getBestCmap()
        # Heros's characters and face_fonts' additions. Heros has private-use
        # glyphs of its own (one at U+E000, the roundel's code point): from that
        # range only face_fonts' additions count; the rest are keycap glyphs.
        own = {c for c in wanted if ord(c) in cmap and
               (not 0xE000 <= ord(c) <= 0xF8FF or ord(c) in face_fonts.ADDED)}
        missing = sorted(c for c in wanted - own if not 0xE000 <= ord(c) <= 0xF8FF)
        if missing:
            sys.exit(f'{out.name}: no glyph for ' + ' '.join(f'U+{ord(c):04X}' for c in missing))
        options = subset.Options()
        options.layout_features = []      # no shaping: stb_truetype does none
        options.hinting = False           # stb_truetype ignores hinting
        options.name_IDs = ['*']          # keep copyright, licence and names
        options.notdef_outline = True
        options.glyph_names = False
        sub = subset.Subsetter(options)
        sub.populate(unicodes=sorted(ord(c) for c in own))
        sub.subset(font)
        # Private-use characters are Eric Rechlin's keycap symbols and the HP
        # roundel (tools/keycap_glyphs.py), added at the cap height.
        keycaps = sorted(ord(c) for c in wanted - own if 0xE000 <= ord(c) <= 0xF8FF)
        if keycaps:
            import keycap_glyphs
            keycap_glyphs.add_glyphs(font, keycaps, face_fonts.cap_units(bold))
            extra = face_fonts.strength(bold)[1] if bold_symbols or bold in ('medium', 'book') else 0
            if extra:   # not the HP roundel: a logo, not lettering
                face_fonts.embolden(font, extra, ['uni%04X' % cp for cp in keycaps
                                                  if cp not in keycap_glyphs.LOGOS and
                                                  not (bold is True and cp in keycap_glyphs.LIGHT_IN_BOLD)])
        rename(font, bold)
        # Reproducible bytes: keep the source's modification time.
        font.recalcTimestamp = False
        data = BytesIO()
        font.save(data)
        contents = data.getvalue()
        old = out.read_bytes() if out.is_file() else None
        if old != contents:
            if out.is_symlink():
                out.unlink()
            elif old is not None:
                for alias in out.parent.glob('*.ttf'):
                    if alias.is_symlink() and alias.resolve() == out.resolve():
                        alias.unlink()
                        alias.write_bytes(old)
            out.write_bytes(contents)
        print(f'{out}: {len(wanted)} characters, {out.stat().st_size} bytes, '
              f'sha256 {hashlib.sha256(out.read_bytes()).hexdigest()}')


if __name__ == '__main__':
    main()
