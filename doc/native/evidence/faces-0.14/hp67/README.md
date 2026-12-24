# HP-67 faceplate

The HP-67 now looks like the real calculator. It has a black faceplate inside
a bright trim, olive-grey keys with white legends, light-grey digit keys, a
gold f, a blue g and a black h.

- The **h function** of each key is printed on its sloped front.
- The **gold (f) and blue (g) functions** are printed below each key, gold on
  the left and blue on the right.
- The **card window** above A–E shows the power-on functions 1/x, √x, yˣ, R↓
  and x≷y.
- The **W/PRGM–RUN switch** slides. The OFF/ON switch is printed in ON.

It is built like the HP-10 and HP-65 (see [../README.md](../README.md)): a
scalable face (`nui/classic/67/face/67.face`) baked into the default skin by the
native rasterizer. It is generated art, not a photograph, and it replaces the
0.13 skin's upstream bitmap.

| | |
|---|---|
| before/after | figure vs face |

The production renderer computes 2 ENTER 3 + = 5.00 on both layouts.

## Sources

| What | Source | File (SHA-256) |
|---|---|---|
| Keyboard, legends, proportions | *HP-67 Owner's Handbook and Programming Guide*, 00067-90011 Rev. E (10/78), "The HP-67", PDF page 13 | `hp67-oh-en.pdf`, literature.hpcalc.org/community (`d0811b7af706d2335598c8e858560172a97e0789cb340de013087ddb3451cc0f`) |
| Colours | The same handbook's cover photograph | as above |
| Dimensions: 152.4 × 81 × 18–34 mm | *HP Personal Calculator Digest*, Volume 2 (1977), "HP-67 Specifications", page 23 | `hpdigest-vol2.pdf`, literature.hpcalc.org/community (`69ea026adc4ffa883d30e96895ee8b8dd77e6b74e8f74e6a8b137b8b3033375f`) |

The case in the figure is 662 × 1245 pixels, a ratio of 0.532 against HP's
0.531, so the figure is to scale. At 40 px/cm the face is 324 × 609. The
A–E keys are 33 px wide on a 48 px pitch, the digit keys 40 px wide on a 69 px
pitch, and the keys 26 px tall.

## Legends

A separate reader transcribed every legend from the figure and the photograph
alone, without looking at any skin (`tests/hp67-keyboard-legends.tsv`). The
face matches that file string for string.

I resolved two of the transcriber's readings on zoomed crops; the file records
both:

- **Under 4, 5 and 6:** the photograph and the figure both print a gold SIN,
  COS or TAN followed by a blue superscript ⁻¹ (the g function). The
  transcriber had read a single gold "SIN⁻¹".
- **Spelling, as on the HP-65:** CLx and LST x use the italic lower-case x,
  "ENTER ↑" is spaced, the exchange glyph (stacked arrowheads) is written ≷,
  and ¹/x has the raised 1.

The two-colour exchange legends under 1, 2 and 3 (R⇄P, D⇄R, H⇄H.MS) are drawn
as the figure shows them: a gold word and a lower ← in gold, then an upper → and
a word in blue.

## Card band

Every frontend derives the card band from the A–E keys (`np_card_geometry_make`,
unit 54, keys 37/54 of the pitch). The face's bank is 33 px on a 48 px pitch, so
the contract also holds at the 2× landscape scale. `np-card-art-sheet` gives:
- stock: band 39,147,240,39 (the 0.13 skin's was 10,124,270,44);
- landscape: band 96,206,480,78.

The band lies inside the card window (outline: band
green, title blue, cells magenta).

Contrast: the photograph's key fronts are too dark under the black h legends.
The front strip is drawn lighter so that black on it reaches 5.8:1. Every
legend pair passes 4.5:1 (`model-face-67`).
