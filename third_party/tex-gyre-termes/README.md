# TeX Gyre Termes Bold Italic

The unmodified OpenType source comes from the [TeX Gyre distribution on CTAN](https://ctan.org/pkg/tex-gyre).
See the upstream README for credits and the [GUST Font License](../../LICENSES/GUST-FONT-LICENSE.txt) for distribution terms.

`tools/subset_card_fonts.py` verifies the source hash and embeds a renamed,
five-character subset in `native/card_fonts.c`. Its E, x, y and z match the bold
italic variables on HP-65 cards. The H sets the font's cap height.
