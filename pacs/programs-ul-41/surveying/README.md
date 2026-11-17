# HP-41 Users' Library Solutions: Surveying

- Manual: `pacs/manuals-ul-41/hp41-ul-surveying-en.pdf`
- SHA-256: `006804c0c3326e6323d28d9bf115fdb1aa8e71b2cef96ba1d219ebcc48e70ee8`
- Title: HP-41 Users' Library Solutions: Surveying. Part number and date as printed on the back cover:
  00041-90141 Rev. C 5/83.
- Book page n is PDF page n + 6.

| NN | Program | Book pages (listing) | Steps | SIZE | Example | Status |
|----|---------|----------------------|-------|------|---------|--------|
| 01 | Spiral Curve Layout | 1-14 (7-10) | 331 | 026 | script (all displays of the example); 41CX (624 bytes) | ok |
| 02 | Two Instrument Radial Survey | 15-23 (19-20) | 188 | 014 | script | ok |
| 03 | EDM Slope Reduction | 24-31 (27-28) | 180 | 014 | script (both parts) | ok |
| 04 | Stadia Reduction | 32-37 (35) | 89 | 008 | script | ok |
| 05 | Three Wire Leveling | 38-47 (43-44) | 127 | 008 | script | ok |
| 06 | Azimuth of the Sun | 48-56 (52-53) | 182 | 016 | script; 41CX (333 bytes) | ok |
| 07 | Taping Reduction | 57-64 (61-62) | 126 | 013 | script | ok |
| 08 | Triangle Solutions | 65-74 (70-71) | 198 | 008 | script (SAS example, the only one printed); 41CX (331 bytes) | ok |
| 09a | Traverse for Auto Adjust Routines (TRVAA) | 75-89 (84-86) | 221 | 026 | script, run to the first card prompt; Card Reader module | ok; card write not fed |
| 09b | Auto Adjust for Compass Rule (AACMP) | 75-89 (86-87) | 131 | not read | script: first display only (card I/O); Card Reader module | ok; card read not fed |
| 09c | Auto Adjust for Crandall's Rule (AACDL) | 75-89 (87-89) | 228 | not read | script: first display only (card I/O); Card Reader module | ok; card read not fed |

Every example with printed numbers is keyed as printed (FIX/USER as the program sets them) and passes. No program is
formula-settled; nothing is a known difference.

## Notes

- 09: the book prints all three listings as one item (TRVAA, then AACMP, then AACDL, each with its own `.END.`/`END`).
  The data cards written by TRVAA (WDTAX) and read by AACMP/AACDL (RDTAX) cannot be fed in a script. 09a is run through
  the whole six-course traverse (courses 2-5 are keyed from the sketch on book page 77, the book prints values only
  for courses 1 and 6): the book's closure values N6=100.0320, E6=200.1251 and LAT ERR=0.0320, DEP ERR=0.1251 are
  reproduced. 09b and 09c are checked to the card prompt ("CARD"); the book's following displays need the card.
  The book says Crandall's Rule "works similarly" and gives no numbers for it.
- 09a step 202 is printed `1 E` (1 followed by EEX with no exponent digits). The compiler has no form for a number
  ending in `E`, so the line is `BYTES 11 1B` (the same two bytes the 41 stores for 1, EEX); the ROM-listing check
  skips BYTES lines. This is a gap in the compiler, not a synthetic program line.
- 09a has three `LBL 04` (steps 154, 173, 195) as printed.
- 01, 02, 03, 06, 08 and 09 programs exceed what a 41CV imports (about 310-340 bytes) or need the card reader, so their
  scripts use `model: 41cx`.
- Text lines: the tape wraps long text at 12 columns after a space, so a text such as `"BEG N↑ BEG E"` is printed on two
  lines; the listing joins them (the book's example displays confirm the spaces). Step 329 of 01 `"⊢SPIRAL"` has no
  trailing space (display "ENTR SPIRAL" comes from the trailing space of "ENTR "). The tape's angle glyph is byte 0x0D
  (`\x0D`); the up arrow in prompts is `↑`.
- Display checks: the 12-character display shows only the last 12 characters of a long line, and `↑`, `∠` and `Σ`
  appear as `?`, so the scripts expect those forms.
