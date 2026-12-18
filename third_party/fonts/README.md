# Eric Rechlin's keycap fonts

Keycap fonts by Eric Rechlin, used on the faceplates.

## License

By Eric Rechlin. The two fonts are free for anyone to use for documenting HP
calculators.

| File | Name in the font | What it is | Use |
|---|---|---|---|
| `HP_15c_v2.0.ttf` | HP 15C, version 2.0, December 3, 2022 | the keycap font for the HP-15C manuals (made with FontCreator) | key legends and symbols on faces |
| `HP16C.ttf` | HP 16C | the keycap font for the HP-16C | key legends and symbols on faces |

The keycap fonts carry the stylised `<`/`>` tailless arrows, the
square-root sign with its bar, Σ, the x and y variables, the wide slash used in
R/S and 1/x, filled-triangle arrows, and a serifed I for the variable name.
HP used the same general lettering on nearly every model Nonpareil supports, so
these shapes guide the other families too. Plain text on faces stays a
Helvetica approximation.

Faces embed only subsets of the glyphs they use, as they do with DejaVu Sans
Condensed. Checksums are in `SHA256SUMS`.

## Historic calculator emblems

The SVGs in [emblems](../emblems/) are drawings by Eric Rechlin for the nameplate
emblems, with HP's calculators as the reference for their shapes. The logos are
Hewlett-Packard's trademarks. The files are kept unchanged. The face generators use
their filled paths, including the counter in the lowercase p.

| SVG | Calculator families |
| --- | --- |
| `hp-emblem-voyager.svg` | HP-41 and Voyager, in the model's silver or gold |
| `hp-emblem-spice.svg` | Spice, in black |
| `hp-emblem-card.svg` | the HP-65, HP-67 and HP-97 magnetic cards' badge, in the card's ink (U+E000 in the cards' font); its two fields are stroked outlines, which `tools/hp_logo.py` turns into filled ones |
| `hp-emblem-classic.svg` | Classic (including HP-67), Woodstock (including HP-10 and HP-19C), and Topcat, with the SVG's `#0095d5` blue |
| `hp-logo-1979-wordmark.svg` | HP-75C: the HP logo with HEWLETT PACKARD beside it, as on its nameplate (the same file as the Emu42+ and Emu71+ nameplates) |
