#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write the HP-01's single-story a: a subset of Jost (SIL Open Font License 1.1).

    python3 tools/subset_jost.py [--check]

The HP-01 prints its a shift legend as a single-story a (Eric Rechlin's
photographs; he asked for Jost's form). TeX Gyre Heros has only the
two-story a, so the Adaptive HP-01 face sets that one legend in Jost
(third_party/jost, checked against its SHA256SUMS): its variable font
instanced at WEIGHT, the weight whose stems, at the face's size for the a,
match the medium legends' (tools/face_fonts.py: Heros Regular emboldened
halfway to Bold), with U+0061 mapped to Jost's own alternate a.alt (the
glyph its ss01 feature substitutes). Outlines are Jost's unchanged.

The subset keeps H (the face rasterizer's cap-height reference, native/
face_raster.c), the space and the a, and no layout features or hinting. It is
renamed "Nonpareil Jost" and keeps Jost's copyright and licence records. The
OFL requires a font made from Jost to stay under the OFL as a whole, so the a
is its own font file, never merged into the Nonpareil Heros subsets (GUST Font
License); the faceplate pac carries LICENSES/OFL-1.1.txt beside it. With
--check the committed file must equal a fresh build byte for byte.
"""
import argparse
import hashlib
import io
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
JOST = ROOT / 'third_party/jost'
SOURCE = 'Jost[wght].ttf'
OUT = ROOT / 'pacs/adaptive/faces/01-adaptive/NonpareilJost-01.ttf'
FAMILY = 'Nonpareil Jost'
# Heros Medium's l is 112 units wide at Heros's x-height (524); the face sets the a so that Jost's
# x-height (460) is Heros's, so Jost's stems must be 112 * 460 / 524 = 98.3 units: wght 465 (Jost's l:
# 94.4 at 450, 108.8 at 500).
WEIGHT = 465
ALTERNATE = 'a.alt'
CHARACTERS = ' Ha'
DESCRIPTION = ('Subset of Jost 3.710 (SIL Open Font License 1.1) by Owen Earl (indestructible type*), the '
               'variable font instanced at weight 465, the single-story a (a.alt) at U+0061, renamed; made '
               'by Nonpareil tools/subset_jost.py.')


def source():
    """Jost's variable font, as its SHA256SUMS records it."""
    from fontTools.ttLib import TTFont
    sums = {line.split()[1].lstrip('*'): line.split()[0]
            for line in (JOST / 'SHA256SUMS').read_text().splitlines() if line.strip()}
    data = (JOST / SOURCE).read_bytes()
    if hashlib.sha256(data).hexdigest() != sums[SOURCE]:
        raise SystemExit(f'{JOST / SOURCE}: not the file recorded in SHA256SUMS')
    return TTFont(io.BytesIO(data))


def instance():
    """Jost at WEIGHT, a static font, with the single-story a at U+0061."""
    from fontTools.varLib import instancer
    font = instancer.instantiateVariableFont(source(), {'wght': WEIGHT})
    for table in font['cmap'].tables:
        if table.isUnicode() and ord('a') in table.cmap:
            table.cmap[ord('a')] = ALTERNATE
    return font


def build():
    """The subset's bytes."""
    from fontTools import subset
    font = instance()
    options = subset.Options()
    options.layout_features = []      # no shaping: stb_truetype does none
    options.hinting = False           # stb_truetype ignores hinting
    options.name_IDs = ['*']          # keep copyright, licence and names
    options.notdef_outline = True
    options.glyph_names = False
    options.drop_tables += ['STAT', 'GDEF', 'GSUB', 'GPOS', 'DSIG']
    sub = subset.Subsetter(options)
    sub.populate(unicodes=sorted(map(ord, CHARACTERS)))
    sub.subset(font)
    name = font['name']
    for rec in list(name.names):
        if rec.nameID in (16, 17, 18, 21, 22, 25) or rec.nameID > 255:
            name.removeNames(nameID=rec.nameID)
    for nid, value in ((1, FAMILY), (2, 'Regular'), (3, f'{FAMILY} Regular subset'), (4, FAMILY),
                       (6, FAMILY.replace(' ', '') + '-Regular'), (10, DESCRIPTION)):
        name.setName(value, nid, 3, 1, 0x409)
        if name.getName(nid, 1, 0, 0):
            name.setName(value, nid, 1, 0, 0)
    font.recalcTimestamp = False      # keep Jost's date: reproducible bytes
    buf = io.BytesIO()
    font.save(buf)
    return buf.getvalue()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--check', action='store_true', help='compare with the committed subset')
    args = parser.parse_args()
    data = build()
    if args.check:
        if OUT.read_bytes() != data:
            print(f'FAIL {OUT.relative_to(ROOT)} differs from a fresh build (run tools/subset_jost.py)')
            return 1
        print(f'PASS {OUT.relative_to(ROOT)} equals a fresh build')
        return 0
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(data)
    print(f'{OUT}: {len(data)} bytes, sha256 {hashlib.sha256(data).hexdigest()}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
