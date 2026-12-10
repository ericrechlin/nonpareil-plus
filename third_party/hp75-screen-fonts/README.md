# The HP-75C Large Screen's fonts

The Large Screen (`doc/native/hp75.md`) offers the fonts Emu71+'s Large
Screen offers, and the HP-75's own LCD characters scaled up. The scalable
ones are subsets compiled into the program as bytes
(`native/hp75_screen_font_data.c`); the bitmap ones are tables in
`src/ilvideo/`. `tools/hp75_screen_fonts.py` writes them all from these
upstream files, which it checks by SHA-256:

| Upstream file | Source | SHA-256 | License |
| --- | --- | --- | --- |
| `Inconsolata-Regular.ttf` | [Inconsolata](https://github.com/cyrealtype/Inconsolata) 3.000, tag `v3.000`, `fonts/ttf/` | `127875d255d4c5973ca57267a43bb9d1c04397e6c7d236984a595b6cdcb12b7c` | SIL OFL 1.1, `LICENSES/Inconsolata-OFL-1.1.txt` |
| `JetBrainsMono-Regular.ttf` | [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono/releases/tag/v2.304) 2.304, `fonts/ttf/` | `a0bf60ef0f83c5ed4d7a75d45838548b1f6873372dfac88f71804491898d138f` | SIL OFL 1.1, `LICENSES/JetBrainsMono-OFL-1.1.txt` |
| `CascadiaCode-Regular.ttf` | [Cascadia Code](https://github.com/microsoft/cascadia-code/releases/tag/v2407.24) 2407.24, `ttf/static/` | `c33ef522cdfeff99907fb54f3e97152bb18bfb9b56ec2fef4d4ceec51c8974a4` | SIL OFL 1.1 with the Reserved Font Name Cascadia Code, `LICENSES/CascadiaCode-OFL-1.1.txt` |
| `ter-u16n.bdf` | Terminus Font 4.49 (Debian's `xfonts-terminus_4.49.orig.tar.gz`) | `5197662b22bf9f3e68d4af9f969a7fefa3edae40dd82ae969a147381130fb4ae` | SIL OFL 1.1 with the Reserved Font Name "Terminus Font", `LICENSES/Terminus-OFL-1.1.txt` |
| `spleen-8x16.bdf` | [Spleen](https://github.com/fcambus/spleen) 2.3.0, commit `c928e9dbde74c80d89d65f506dc62a0f1e5dc41e` | `f74bbf03d508791629f3b0ba37926851a7c5cd78f4fc069e7a270447d82c48dd` | BSD 2-Clause, `LICENSES/Spleen-BSD-2-Clause.txt` |

Each subset keeps the characters the screen and the HP-75's line can show:
printable ASCII, the HP Roman-8 characters 160-255 the HP-IL video interface
maps, the HP-75's own characters that Unicode has (Delta, alpha, beta, the
umlauts and the rest of `src/hp75/hp75_lcd_font.c`'s codes 0-31), the insert
cursor's left arrow, and the macron that makes the HP-75's x-bar. Hinting and
layout tables are dropped: the screen draws one character per cell.

The subsets are Modified Versions under the SIL Open Font License. Cascadia
Code's license reserves its name, so its subset is named **Nonpareil Terminal
Code**; the bitmap tables from Terminus Font are not named "Terminus Font"
(the menus call that choice "Terminal 8x16"). No font here is Eurostile,
Ascender or Bookman Old Style.

Not every font has every character. Inconsolata lacks the Greek letters and
the black square; JetBrains Mono lacks the lira sign; Cascadia Code lacks
the ⊢ the HP-75 shows for `CHR$(127)`. A character the chosen
font lacks is drawn from the next scalable font that has it, and failing that
from the bitmap (on the screen) or the HP-75's own LCD glyph (on its line).
