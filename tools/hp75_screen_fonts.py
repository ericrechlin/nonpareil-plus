#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-75C Large Screen's fonts, from their upstream files.

The font choices Emu71+'s Large Screen offers,
plus the HP-75's own LCD font scaled up, with every special character
shown. This writes:

- native/hp75_screen_font_data.c: subsets of the three scalable fonts, as
  bytes, to the characters the screen and the HP-75's line can show (no
  hinting, no layout tables: native/hp75_screen_fonts.c draws single
  cells). Cascadia Code's license reserves its name, so that subset is
  "Nonpareil Terminal Code". Their notices: third_party/hp75-screen-fonts.
- src/ilvideo/terminus_font.h: Terminus Font's 8x16 characters 32-126 and
  the HP-75's characters 0-31, for the bitmap "Terminal 8x16" choice
  (Roman-8 160-255 are roman8_glyphs.h's, from the same Terminus file).
- src/ilvideo/char_unicode.h: the Unicode code points of Roman-8 160-255 and
  of the HP-75's characters 0-31, for the scalable fonts.
- src/ilvideo/spleen_extra.h: Spleen 8x16's glyphs for Roman-8 160-255 and
  the HP-75's characters 0-31, for the bitmap "Spleen 8x16" choice beside
  termfont.h; the characters Spleen lacks fall back to Terminus's.

Upstream files, all in one directory (SHA-256 checked):
  Inconsolata-Regular.ttf     Inconsolata 3.000 (cyrealtype/Inconsolata, fonts/ttf/)
  JetBrainsMono-Regular.ttf   JetBrains Mono 2.304, fonts/ttf/
  CascadiaCode-Regular.ttf    Cascadia Code 2407.24, ttf/static/
  ter-u16n.bdf                Terminus Font 4.49 (as src/ilvideo/roman8_glyphs.h)
  spleen-8x16.bdf             Spleen 2.3.0 (as src/ilvideo/termfont.h)

    python3 tools/hp75_screen_fonts.py /path/to/upstream
"""
import argparse
import hashlib
import re
import tempfile
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parents[1]
OUT_DATA = ROOT / 'native' / 'hp75_screen_font_data.c'
OUT_HEADERS = ROOT / 'src' / 'ilvideo'

SHA256 = {
    'Inconsolata-Regular.ttf': '127875d255d4c5973ca57267a43bb9d1c04397e6c7d236984a595b6cdcb12b7c',
    'JetBrainsMono-Regular.ttf': 'a0bf60ef0f83c5ed4d7a75d45838548b1f6873372dfac88f71804491898d138f',
    'CascadiaCode-Regular.ttf': 'c33ef522cdfeff99907fb54f3e97152bb18bfb9b56ec2fef4d4ceec51c8974a4',
    'ter-u16n.bdf': '5197662b22bf9f3e68d4af9f969a7fefa3edae40dd82ae969a147381130fb4ae',
    'spleen-8x16.bdf': 'f74bbf03d508791629f3b0ba37926851a7c5cd78f4fc069e7a270447d82c48dd',
}


def roman8():
    """Roman-8 code -> Unicode, as roman8_glyphs.h maps them (ILVideo80 1.31)."""
    text = (OUT_HEADERS / 'roman8_glyphs.h').read_text(encoding='utf-8')
    return {int(code): int(cp, 16) for code, cp in re.findall(r'/\* (\d+) U\+([0-9A-F]{4})', text)}


# The HP-75's own characters 0-31 that Unicode has (src/hp75/hp75_lcd_font.c;
# 8 and 10 are the ROM's ~ and its CHR$(127), doc/native/hp75.md),
# the insert cursor's arrow, mu both ways, and the macron that makes x-bar.
HP75 = {0: 0x0394, 1: 0x00B0, 3: 0x2190, 8: 0x007E, 10: 0x22A2, 4: 0x03B1, 5: 0x03B2, 6: 0x0393, 9: 0x03C3,
        11: 0x03BB, 12: 0x00B5, 14: 0x03C4, 15: 0x03A6, 16: 0x03B8, 17: 0x03A9, 18: 0x03B4,
        19: 0x03B5, 20: 0x03C0, 21: 0x00C4, 22: 0x00E4, 23: 0x00D6, 24: 0x00F6, 25: 0x00DC,
        26: 0x00FC, 28: 0x03A3, 29: 0x2260, 30: 0x00A3, 31: 0x2592}
EXTRA = {0x2190, 0x03BC, 0x00AF}

# source, the C array's name, a new family name (a Reserved Font Name), the notice
SCALABLE = (
    ('Inconsolata-Regular.ttf', 'np_hp75_font_inconsolata', None,
     'Inconsolata 3.000, Copyright 2006 The Inconsolata Project Authors\n'
     ' *   (LICENSES/Inconsolata-OFL-1.1.txt)'),
    ('JetBrainsMono-Regular.ttf', 'np_hp75_font_jetbrains', None,
     'JetBrains Mono 2.304, Copyright 2020 The JetBrains Mono Project Authors\n'
     ' *   (LICENSES/JetBrainsMono-OFL-1.1.txt)'),
    ('CascadiaCode-Regular.ttf', 'np_hp75_font_code', 'Nonpareil Terminal Code',
     'Nonpareil Terminal Code: Cascadia Code 2407.24, Copyright (c) 2019 - Present,\n'
     ' *   Microsoft Corporation, with Reserved Font Name Cascadia Code\n'
     ' *   (LICENSES/CascadiaCode-OFL-1.1.txt)'),
)


def characters():
    return set(range(0x20, 0x7F)) | set(roman8().values()) | set(HP75.values()) | EXTRA


def subset_font(source, output, family):
    wanted = characters()
    with TTFont(source, recalcTimestamp=False) as font:
        have = wanted & font.getBestCmap().keys()
        options = subset.Options()
        options.drop_tables += ['GDEF', 'GPOS', 'GSUB', 'fpgm', 'prep', 'cvt ', 'hdmx', 'LTSH', 'VDMX']
        options.hinting = False
        options.name_IDs = [0, 1, 2, 3, 4, 5, 6, 8, 9, 11, 12, 13, 14]
        options.name_legacy = True
        options.name_languages = ['*']
        subsetter = subset.Subsetter(options=options)
        subsetter.populate(unicodes=have)
        subsetter.subset(font)
        if family:
            # The Microsoft license reserves "Cascadia Code": the modified font
            # gets its own family and PostScript names.
            postscript = family.replace(' ', '') + '-Regular'
            values = {1: family, 3: f'{postscript}; {font["head"].fontRevision:.3f}',
                      4: f'{family} Regular', 6: postscript, 16: family}
            for record in font['name'].names:
                if record.nameID in values:
                    record.string = values[record.nameID]
        font.save(output)
    return sorted(wanted - have)


def bdf(path):
    glyphs = {}
    encoding = rows = None
    for line in path.read_text(encoding='ascii').splitlines():
        words = line.split()
        if not words:
            continue
        if words[0] == 'ENCODING':
            encoding = int(words[1])
        elif words[0] == 'BITMAP':
            rows = []
        elif words[0] == 'ENDCHAR':
            if encoding is not None and rows is not None:
                assert len(rows) == 16, (path.name, encoding, len(rows))
                glyphs[encoding] = rows
            encoding = rows = None
        elif rows is not None and len(words) == 1:
            rows.append(int(words[0], 16) & 0xff)
    return glyphs


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('upstream', type=Path)
    args = parser.parse_args()
    for name, digest in SHA256.items():
        data = (args.upstream / name).read_bytes()
        got = hashlib.sha256(data).hexdigest()
        if got != digest:
            raise SystemExit(f'{name}: SHA-256 {got}, expected {digest}')
        print(f'{name}: {got}')
    parts = ['/* SPDX-License-Identifier: OFL-1.1 */',
             '/* Generated by tools/hp75_screen_fonts.py; do not edit.',
             ' * The HP-75C Large Screen\'s scalable fonts (native/hp75_screen_fonts.c),',
             ' * subsets under the SIL Open Font License 1.1, each a Modified Version:']
    parts += [f' * - {notice}' for *_, notice in SCALABLE]
    parts += [' * Provenance: third_party/hp75-screen-fonts/README.md. */', '#include <stddef.h>', '']
    with tempfile.TemporaryDirectory() as work:
        for source, name, family, _ in SCALABLE:
            out = Path(work) / (name + '.ttf')
            missing = subset_font(args.upstream / source, out, family)
            print(f'{name}: lacks {", ".join(f"U+{c:04X}" for c in missing) or "nothing"}')
            data = out.read_bytes()
            parts.append(f'/* sha256 {hashlib.sha256(data).hexdigest()} */')
            parts.append(f'const unsigned char {name}[] = {{')
            for i in range(0, len(data), 16):
                parts.append('  ' + ','.join(str(b) for b in data[i:i + 16]) + ',')
            parts.append('};')
            parts.append(f'const size_t {name}_size = {len(data)};')
            parts.append('')
    OUT_DATA.write_text('\n'.join(parts), encoding='utf-8')

    terminus = bdf(args.upstream / 'ter-u16n.bdf')
    spleen = bdf(args.upstream / 'spleen-8x16.bdf')
    for font in (terminus, spleen):
        if 0x78 in font and 0xAF in font:   # x-bar: x under a macron
            font['xbar'] = [a | b for a, b in zip(font[0x78], font[0xAF])]
    codes = {**HP75, 2: 'xbar'}

    def hp75_rows(font):
        rows, labels, have = [], [], 0
        for code in range(32):
            key = codes.get(code)
            if key in font:
                rows.append(font[key])
                have |= 1 << code
                labels.append(f'{code} ' + ('x-bar' if key == 'xbar' else f'U+{key:04X}'))
            else:
                rows.append([0] * 16)
                labels.append(f'{code} ' + (f'U+{key:04X} missing' if isinstance(key, int) else 'none'))
        return rows, labels, have

    rows, labels, have = hp75_rows(terminus)
    write(OUT_HEADERS / 'terminus_font.h',
          'OFL-1.1 (Terminus Font 4.49, Dimitar Toshkov Zhekov; LICENSES/Terminus-OFL-1.1.txt)',
          ['/* The Large Screen\'s "Terminal 8x16" font: Terminus 4.49\'s ter-u16n.bdf',
           f' * (SHA-256 {SHA256["ter-u16n.bdf"]}),',
           ' * written by tools/hp75_screen_fonts.py: the characters 32-126, and the',
           ' * HP-75\'s own characters 0-31 that Unicode has (x-bar is x under the',
           ' * macron), as bits of TERMINUS_HP75_HAVE; its Roman-8 160-255 are',
           ' * roman8_glyphs.h\'s. A subset in another format, so a Modified Version',
           ' * under the SIL Open Font License; it is not named "Terminus Font".',
           ' * Rows top first, the leftmost pixel in the high bit. Needs termfont.h. */',
           f'#define TERMINUS_HP75_HAVE 0x{have:08X}u'],
          [('terminusGlyphs', [terminus[c] for c in range(32, 127)], [str(c) for c in range(32, 127)]),
           ('terminusHp75', rows, labels)])

    table = roman8()
    r8rows, r8labels, missing = [], [], []
    for code in range(160, 256):
        cp = table.get(code)
        if cp in spleen:
            r8rows.append(spleen[cp])
            r8labels.append(f'{code} U+{cp:04X}')
        else:
            r8rows.append([0] * 16)
            r8labels.append(f'{code} ' + (f'U+{cp:04X} missing' if cp else 'not used'))
            if cp:
                missing.append(code)
    rows, labels, have = hp75_rows(spleen)
    write(OUT_HEADERS / 'spleen_extra.h',
          'BSD-2-Clause (Spleen 8x16, Frederic Cambus; LICENSES/Spleen-BSD-2-Clause.txt)',
          ['/* More of Spleen 2.3.0\'s spleen-8x16.bdf',
           f' * (SHA-256 {SHA256["spleen-8x16.bdf"]}),',
           ' * Copyright (c) 2018-2026, Frederic Cambus, for the Large Screen\'s',
           ' * "Spleen 8x16" font beside termfont.h\'s, written by',
           ' * tools/hp75_screen_fonts.py: the Roman-8 characters 160-255 at the code',
           ' * points roman8_glyphs.h maps (those Spleen lacks are ROMAN8_SPLEEN_MISSING,',
           ' * drawn from roman8_glyphs.h), and the HP-75\'s own characters 0-31 that',
           ' * Unicode has (x-bar is x under the macron), as bits of SPLEEN_HP75_HAVE.',
           ' * Rows top first, the leftmost pixel in the high bit. Needs termfont.h. */',
           '#define ROMAN8_SPLEEN_MISSING(c) (' + (' || '.join(f'(c) == {c}' for c in missing) or '0') + ')',
           f'#define SPLEEN_HP75_HAVE 0x{have:08X}u'],
          [('spleenRoman8', r8rows, r8labels), ('spleenHp75', rows, labels)])
    print('Spleen lacks Roman-8', missing)

    r8 = ',\n  '.join(', '.join(f'0x{table.get(c, 0):04X}' for c in range(row, row + 8))
                       for row in range(160, 256, 8))
    line = ', '.join(f'0x{HP75.get(c, 0):04X}' for c in range(32))
    (OUT_HEADERS / 'char_unicode.h').write_text(f"""/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Generated by tools/hp75_screen_fonts.py; do not edit.
 * The Unicode code points the Large Screen's scalable fonts draw for:
 * - roman8Unicode: the HP Roman-8 characters 160-255, as roman8_glyphs.h
 *   maps them (ILVideo80 1.31); 0 where Roman-8 has none;
 * - hp75Unicode: the HP-75's own characters 0-31 (src/hp75/hp75_lcd_font.c)
 *   that Unicode has; 0 for the rest (x-bar is composed, the others are the
 *   LCD's own dots). */
static const uint16_t roman8Unicode[96] = {{
  {r8}}};
static const uint16_t hp75Unicode[32] = {{
  {line}}};
""", encoding='utf-8')


def write(path, license_line, comment, tables):
    lines = [f'/* SPDX-License-Identifier: {license_line} */', *comment]
    for name, rows_list, labels in tables:
        lines.append(f'static const unsigned char {name}[{len(rows_list)}][TERMFONT_HEIGHT] = {{')
        for rows, label in zip(rows_list, labels):
            lines.append('  {' + ','.join(f'0x{r:02X}' for r in rows) + f'}}, /* {label} */')
        lines.append('};')
    path.write_text('\n'.join(lines) + '\n', encoding='utf-8')

if __name__ == '__main__':
    main()
