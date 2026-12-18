# DejaVu Sans Condensed and DejaVu Sans Mono

DejaVu Sans Mono is the fixed-width font of the program editor on Windows,
Android and the web (`DejaVuSansMono.ttf`, unchanged, SHA-256
`c805f9436dbc268644c1d9584f01a601a653e028e08fd74b9b949f6cf8304d88`, from the
same `fonts-dejavu-core` 2.37-8 package). It has every symbol a listing uses:
÷ × − ≠ ↔ ⬇ ⬆ ⇄ √ Σ π → ← ≤ ≥ Δ ∫.


Until November 2026 the faces' text was DejaVu Sans Condensed. It is now TeX
Gyre Heros ([`../tex-gyre-heros`](../tex-gyre-heros/README.md)), as the reviewer
asked. DejaVu supplies symbols in the face subsets (U+21E7 ⇧, U+21C4 ⇄
and U+25B8 ▸, `tools/face_fonts.py`) and fallback glyphs for the vector
card renderer (`tools/subset_card_fonts.py`).

- Source files: Debian/Ubuntu package `fonts-dejavu-core` 2.37-8 (upstream
  DejaVu 2.37, https://dejavu-fonts.github.io/)
  - `DejaVuSansCondensed.ttf` SHA-256 `8b4d7f13947aa922594024f078cc9e89e8aa1ae6172150cbfe83f234be4f8985`
  - `DejaVuSansCondensed-Bold.ttf` SHA-256 `8d9984f4eaae48bb3677966491b55538738283c1de177d60df1681a1b7844ffc`
- Licence: Bitstream Vera licence, with DejaVu changes in the public domain.
  The full text is in `LICENSE` here and in `LICENSES/DejaVu-Bitstream-Vera.txt`,
  which is packaged with the calculators. It is compatible with GPL-2.0
  distribution.

## Keycap symbols and the HP roundel

Since 0.15 the face subsets (TeX Gyre Heros since November 2026) also carry Eric Rechlin's keycap symbols and the
HP logo roundel at private-use code points, added by `tools/keycap_glyphs.py`
when `tools/subset_face_fonts.py` makes the subset, and only those a face
prints. The sources are in [`third_party/fonts`](../fonts/README.md),
checked against its `SHA256SUMS` on every run. Each symbol is the listed
contours of one of the keycap glyphs (each glyph there is a whole boxed
key; the key frame is left out), scaled from his cap height (1400 units) to
the text font's (Heros: 729 of 1000) and given 70-unit side bearings. Outlines are unchanged
otherwise; the roundel's cubic curves are converted to TrueType quadratics.
The faces' text is TeX Gyre Heros; legends are written as they read and mapped to
these code points by `keycap_glyphs.encode()`, and the tests read them back
with `keycap_glyphs.decode()`.

| Code point | Source font | Source character | Contours | Reads as |
| --- | --- | --- | --- | --- |
| U+E100 | HP16C.ttf | `<` (U+003C) | [2] | < |
| U+E101 | HP16C.ttf | `>` (U+003E) | [0] | > |
| U+E102 | HP_15c_v2.0.ttf | `X` (U+0058) | [0, 1] | ≷ |
| U+E103 | HP_15c_v2.0.ttf | `!` (U+0021) | [0] | x |
| U+E104 | HP_15c_v2.0.ttf | `Y` (U+0059) | [0] | y |
| U+E105 | HP16C.ttf | `q` (U+0071) | [0, 1] | √x |
| U+E106 | HP_15c_v2.0.ttf | `∑` (U+2211) | [0] | Σ |
| U+E107 | HP_15c_v2.0.ttf | `∕` (U+2215) | [1] | / |
| U+E108 | HP_15c_v2.0.ttf | `:` (U+003A) | [2] | → |
| U+E109 | HP_15c_v2.0.ttf | `(` (U+0028) | [0] | ↑ |
| U+E10A | HP_15c_v2.0.ttf | `)` (U+0029) | [0] | ↓ |
| U+E10B | HP_15c_v2.0.ttf | `−` (U+2212) | [0] | ← |
| U+E10C | HP16C.ttf | `I` (U+0049) | [0] | I |
| U+E10D | HP_15c_v2.0.ttf | `’` (U+2019) | [0, 1] | x̄ |
| U+E10E | HP_15c_v2.0.ttf | `j` (U+006A) | [5, 0] | ŷ |
| U+E10F | HP_15c_v2.0.ttf | `f` (U+0066) | [0, 1, 2] | ∫ʸₓ |
| U+E111 | HP_15c_v2.0.ttf | `:` (U+003A) | [2] | ← (mirrored) |
| U+E110 | HP_15c_v2.0.ttf | `!` (x) with the circumflex of `j` (ŷ) centred over it | 0; 0 | x̂ |
| U+E000 | `third_party/emblems/hp-emblem-card.svg` | the HP logo: the emblem's h and p and its two stroked fields (as filled outlines) in one ink, only in the vector cards' font (`tools/subset_card_fonts.py`); the faces draw their HP logos from the emblems directly | all | hp |
