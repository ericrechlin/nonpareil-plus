# HP-41 Users' Library Solutions: Optometry II (Contact Lens)

- Manual: `pacs/manuals-ul-41/hp41-ul-optometry2-en.pdf`
- SHA-256: `f640138134e41fe62f64266f9c8042b812f7637d634bd268c8189966bb64b7cf`
- Title: HP-41C Users' Library Solutions: Optometry II (Contact Lens). Part number as printed on the back
  cover: 00041-90144 (no date printed).
- Book page n is PDF page n + 6.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Back Vertex Power of PMMA Contact Lens | 1-5 | 54 | 006 | script | ok |
| 02 | Effective Power of Spectacle Lenses at Corneal Plane | 6-10 | 33 | 002 | script | ok |
| 03 | Residual Cylinder Induced at Tear/Cornea Interface by Contact Lens | 11-15 | 24 | 001 | script | ok |
| 04 | Cylinder Induced by Toric Contact Lens | 16-19 | 52 | 005 | script | ok |
| 05 | Contact Lens Power Necessary to Correct Ametropia | 20-23 | 62 | 007 | script | known difference (below) |
| 06 | Toric Contact Lens Parameters | 24-27 | 71 | 008 | script | ok |
| 07 | Tabb Contact Lens of 1st Approximation | 28-33 | 160 | 012 | script (41CX: 322 bytes) | ok |
| 08 | May-Grant Contact Lens of 1st Approximation | 34-37 | 66 | 003 | script | ok |
| 09 | Roggenkamp Specifications for Prism Ballast Front Toric or Prism Ballast Contact Lens | 38-43 | 169 | 006 | script (41CX: 402 bytes) | ok |
| 10 | Brungart I and II | 44-51 | 404 | 026 | script (41CX, printer) | ok (see below) |

All ten programs have a worked example, so none is formula-settled. FIX 2 is set in the scripts of programs
that do not set it themselves (the book's status page names FIX 2).

## Known differences

- 05 Ametropia, example (page 20): the book shows `AX=180`; the program does `ARCL 03` with FIX 2 in effect, so
  the 41 shows `AX=180.00` (program 06 prints the same kind of line as `AX=180.00` in the book). The script expects
  `AX=180.00`.

## Notes

- 10 Brungart: the output section (steps 115-157, 373-387) has no STOP; every result is an `AVIEW` followed by `ADV`,
  i.e. it is written for the printer. Without a printer the display ends on the last line, `160. DEG`, and the book's
  four R/S presses cannot step through the four lines. The script plugs in the printer (`82143a.mod`) and checks the
  four tape lines (`42.84 DIOP`, `70. DEG`, `42.66 DIOP`, `160. DEG`) with `print:`, which match the book.
- 07 and 09 are over the 41CV import size (322 and 402 bytes) and 10 is 642 bytes: their scripts use `model: 41cx`.
- 08: the book's display line `THICK.=0,15` shows a comma; the 41 shows `THICK.=0.15`, which the script checks.
- 07: the prompt `"B CURVE "` is followed by the append text `"⊢="`: the 12-character display shows `CURVE =44.50`.
- 03 step 02, 05 and 07 etc.: text wraps on the tape (`"STEEPES` / `T K?"`) and is written unbroken.
- The 82143A tape prints `↑` in `"SPH↑ CYL↑ AX"` and `"⊢ D↑D↑DEG?"`. The listings keep `↑` and display checks use `^`.
