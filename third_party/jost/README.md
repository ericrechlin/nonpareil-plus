# Jost (the HP-01's single-story a)

The HP-01 prints its a shift legend as a single-story a. TeX Gyre Heros
([`../tex-gyre-heros`](../tex-gyre-heros/README.md)), the faces' text font,
has only the two-story form, so the default HP-01 face sets that one legend
in Jost: Jost's alternate a (`a.alt`, the glyph its
`ss01` feature substitutes).

## Source

- Jost **3.710**, by Owen Earl (indestructible type*),
  https://github.com/indestructible-type/Jost (Google Fonts build of
  `googlefonts/Jost` commit `35f141c970538f1ed0f235789c19156b3ce2a762`).
- Files kept here, unchanged, from `google/fonts`, directory `ofl/jost`
  (fetched 2026-12-08; the font was last changed there in commit
  `91b26e2e0231f5aa85f5470a7b23d6d732ab15fc` and `OFL.txt` in
  `392d8403c9bcff1bdb011c16a24b0d5436eb35d0`), SHA-256 in `SHA256SUMS`,
  checked by `tools/subset_jost.py` on every run:
  - `Jost[wght].ttf` (the upright variable font, weights 100 to 900)
    `6343b70971000b04c5d401c96ae08ce371086135e999d5e1e1413039c0213076`
  - `OFL.txt` `1af3438a4d5f0ed2bdbc5751a5a67ebf6d537334161184b7fbb68503ef0ea0c5`

## License

SIL Open Font License 1.1 (`OFL.txt` here; `LICENSES/OFL-1.1.txt`, packaged
with Nonpareil+). Jost declares no Reserved Font Name. The
OFL requires a font made from Jost to be distributed under the OFL as a whole,
so the a is its own font file and is never merged into the Nonpareil Heros
subsets (GUST Font License).

## What the subset is

`tools/subset_jost.py` writes the HP-01's `NonpareilJost-01.ttf` (`pacs/adaptive/faces/01-adaptive/`):

1. The variable font instanced at weight 465 (fontTools `varLib.instancer`):
   the face sets the a so that Jost's x-height (460 of 1000) matches Heros's
   (524), and at that size Jost's stems at 465 match the medium Heros legends'
   (Heros Regular emboldened halfway to Bold: the l 112 units wide).
2. U+0061 mapped to `a.alt`, the single-story a; outlines unchanged.
3. Subset to the space, H (the face rasterizer's cap-height reference) and a;
   no layout features or hinting.
4. Renamed "Nonpareil Jost", with Jost's copyright and license records kept;
   Jost's modification date is kept, so the bytes are reproducible with the
   same fontTools (4.46.0 made the committed file).

The face names it as its regular font; no other legend of the face is set in
the regular weight. The `face-rule-hp01-jost` test checks the subset against
this source and the faces' use of it.
