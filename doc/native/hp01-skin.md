# HP-01 skin

The 0.12 HP-01 skin was hard to use: an unrealistic faceplate, a nearly
illegible display, hard-to-read key legends and **missing legends above the
second-to-bottom row**. `tools/make_hp01_skin.py` now draws a new skin. It is
still **generated art, not a photograph**, and uses no third-party images.
Every layout, colour and legend decision follows a primary source:

- HP, *HP-01 Owner's Guide*, 00001-90001 Rev. C, May 1977
  (`hp01-og-en.pdf` from literature.hpcalc.org, SHA-256
  `59b00832…cc272982`, external input, not bundled). "HP-01 Highlights",
  printed page 7 (PDF page 9), has a colour figure of the watch face. The
  "HP-01 Keyboard Summary", printed pages 8-9, names every key and shift
  function.
- The *HP-01 Quick Reference Guide* (`hp01-qrg-en.pdf`, SHA-256
  `ac00ef9e…d7650997`) for the key glyphs.

| Area | 0.12 skin | Now (from the figure) |
| --- | --- | --- |
| Display | Overlapping segment chart: decimal-point and colon areas punched black holes into lit digits, which came out blocky | Slanted LED digits on black. No segment shares a pixel. A point, colon or minus cell lights only its own dots or bar (the cricket display gives them separate cells) |
| Face | Flat grey panel | Steel case and black display window with HEWLETT • PACKARD; dark slate keyboard field |
| Keys | Light-grey discs with small dark squares and ASCII stand-ins (`x`, `/` for ÷, `^`) | Black round keys with white legends: ×, ÷, −, ▲ drawn as shapes. **Gold** S, D, A, M, T and the gold ▲ shift key. Rings around the recessed R and S keys (Owner's Guide p. 10: "recessed slightly") |
| Shift legends | Missing | Gold, above the `: + − × ÷ = p` row: **DW, 21, −/+, ⇄, T▸, ▸T, a** (day of week, 21st century, change sign, exchange, H.MS→decimal hours, decimal→H.MS, AM; Keyboard Summary pp. 8-9) |

Key codes, the scancode map, the display segment bits and the 9-cell display
are unchanged. The 18 px above each key that `tools/layouts.py` carries into
the generated portrait layout now holds that key's own shift legend and
nothing from neighbouring keys. The portrait's panel takes the keyboard-field
colour. Text uses Pillow's bundled Aileron font, so `tests/test_hp01_assets.py`
can still require the generator to reproduce `nui/01` byte for byte.
The `hp01-assets` CTest also checks that no point or colon pixel touches a
digit bar (the 0.12 chart had 70 such contacts), and that gold legend ink
sits above exactly the seven keys of the `: + − × ÷ = p` row. It needs
Pillow; when CMake's Python lacks it, the test exits 77 and CTest reports it
as skipped.

Honesty limits: colours were matched by eye to the colour scan, not measured.
The figure is a drawing in the guide, not a photograph of a specific watch.
Font and glyph shapes are approximations, and HEWLETT • PACKARD is drawn in
the bundled font, not HP's lettering.
