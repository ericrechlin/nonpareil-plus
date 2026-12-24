# TeX Gyre Heros (face text)

Every face's text (key legends, labels, headings, annunciators, wordmark) is
TeX Gyre Heros, a Helvetica-like family, as the reviewer asked. Symbols stay Eric
Rechlin's keycap glyphs ([`../fonts`](../fonts/README.md)).

## Source

- TeX Gyre Heros **2.004** (30 X 2009), by Bogusław Jackowski and Janusz M.
  Nowacki (GUST e-foundry), from CTAN's `fonts/tex-gyre` package:
  `https://mirrors.ctan.org/fonts/tex-gyre.zip`, fetched 2026-11-15 from the
  CTAN mirror `https://ftp.gwdg.de/pub/ctan/fonts/tex-gyre.zip`
  (21 661 540 bytes, SHA-256
  `1773c470f9e388e087b68e3426e115af2cd236845a7e05ceb25b2a503409a7a3`).
- Files kept here, unchanged, from that zip (SHA-256 in `SHA256SUMS`, checked
  by `tools/face_fonts.py` on every run):
  - `tex-gyre/opentype/texgyreheros-regular.otf`
    `6ae1a09d5a940367b7aaaa91ee8bd8a2c333bfe193e7096e23f931357d62081f`
  - `tex-gyre/opentype/texgyreheros-bold.otf`
    `b170162835f4efc288886dd4231406dc47e19b614cf4416836635599d44a7d60`
  - `tex-gyre/doc/GUST-FONT-LICENSE.txt`, `README-TeX-Gyre-Heros.txt`,
    `MANIFEST-TeX-Gyre-Heros.txt` (the font's manifest, as the licence
    recommends)

## Licence

GUST Font License, an instance of the LaTeX Project Public License 1.3c:
[`LICENSES/GUST-FONT-LICENSE.txt`](../../LICENSES/GUST-FONT-LICENSE.txt) and
[`LICENSES/LPPL-1.3c.txt`](../../LICENSES/LPPL-1.3c.txt) (from CTAN
`macros/latex/base/lppl.txt`, SHA-256
`ca3227f672053cb608959d7e1d476c7a13efea11be3f6e53758a68b650c918e8`), both
packaged with the calculators. The licence requests, without requiring it,
that modified fonts and their files be renamed; the subsets are therefore
named "Nonpareil Heros" (`NonpareilHeros-<model>.ttf`,
`NonpareilHeros-Bold-<model>.ttf` and, on the Voyagers and the HP-65 and HP-67,
`NonpareilHeros-Medium-<model>.ttf`), say in their description record what they
are made from, and keep the original copyright and licence records.

## What the subsets are

`tools/subset_back_fonts.py` embeds Regular and Bold subsets in
`native/back_fonts.c` for the HP-41 rear labels. The bold subset includes
the append sign (⊢) from the keycap artwork.

`tools/subset_face_fonts.py` makes such subsets, written beside the faces it is given, from
`tools/face_fonts.py`:

1. The CFF outlines are converted to TrueType quadratics (fontTools cu2qu,
   at most 1 unit of 1000 off), so the keycap symbols can be added as
   TrueType outlines and every frontend reads one kind of font.
2. Five characters the faces print that Heros lacks are added:
   - U+02E3 ˣ, U+02B8 ʸ, U+207B ⁻: Heros's own x, y and minus sign at 0.56,
     the tops at 0.867 of the cap height, 0.75 of the base glyph's advance
     (the proportions of DejaVu Sans Condensed's modifier letters).
   - U+21E7 ⇧ (HP-10), U+21C4 ⇄ (HP-35): DejaVu Sans Condensed (same
     weight; [`../dejavu`](../dejavu/README.md), checked by SHA-256), scaled
     from its cap height (1493 of 2048) to Heros's (729 of 1000).
3. Subset to the characters the face (or both faces of a model) prints, plus
   H, space, < and >; no layout features or hinting.
4. The reviewer's keycap symbols and the HP roundel are added at private-use code
   points (`tools/keycap_glyphs.py`), scaled to Heros's cap height.
5. Renamed as above; the font's own modification date is kept, so the bytes
   are reproducible with the same fontTools (4.46.0 made the committed ones).

The Voyager faces also have a medium weight (the reviewer asked for the shift
legends "bolder than the blue shift is now but thinner than the orange").
Heros has none, so `tools/face_fonts.py` makes one from Regular by synthetic
emboldening, as FreeType's `FT_Outline_EmboldenXY` does: every outline point
moves outward along its corner's mitre by half the strength, then the glyph is
scaled back to its own height and baseline, its left side bearing kept and
its advance grown by the strength. The strength is half the difference
between Bold's and Regular's stems (the I: 150 and 93 units), so Medium's I is
122 units wide. The reviewer's keycap symbols, drawn at a regular weight, are
emboldened the same way: by that half in the medium subset and, for the
Voyagers (`--bold-symbols`), by the whole difference in the bold one, so that
they match the bold letters of the primary legends. The HP roundel never is.

The HP-65's and HP-67's Default faces set the primary legends of their top four
rows in the same medium weight, halfway between Bold and Regular
(`NonpareilHeros-Medium-65.ttf` and `-67.ttf`, beside each face).

Heros's cap height is 0.729 em, the same as DejaVu's, so legend sizes are
unchanged; at equal size its capitals are about as wide as DejaVu Sans
Condensed's (MATRIX 34.5 against 35.3 units of cap height 6.56 px).

| Subset | Characters | SHA-256 |
| --- | --- | --- |
| `pacs/adaptive/faces/15c-adaptive/NonpareilHeros-15c.ttf` | 98 | `1904e67236632a6921f63bb98f3adae7388be75e1711d8513c9754077fcb4920` |
| `pacs/adaptive/faces/15c-adaptive/NonpareilHeros-Bold-15c.ttf` | 98 | `11afa7cf7ee63731bfbde30ac425a65c2fb3a3e243097bed59dc74a431b4f09e` |
| `pacs/adaptive/faces/15c-adaptive/NonpareilHeros-Medium-15c.ttf` | 98 | `aae7eac1e9d9b2600d4f42e9141756c13a3e9c58e33ebb1b2c8ba79b8d0ea2ca` |
