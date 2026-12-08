# HP-41 Users' Library Solutions: Applied Statistics I

- Primary manual (English, Eric Rechlin's private scan, authorised; low quality, 150 dpi grey):
  `pacs/manuals-ul-41/hp41-applied-statistics-1-en-eric.pdf`
  SHA-256 `34976aa6074cbbc0be54370c182b6bb95819555e00906507f94a6cc535f1f0f5`
  (also in `<local copy>`, see its PROVENANCE.txt)
- Cross-check manual (French edition, community scan, 300 dpi):
  `pacs/manuals-ul-41/hp41-ul-appliedstat1-fr.pdf`
  SHA-256 `558d92a9076599648fe19cc22899184070b5f0f4dc3166561f8fb4338705c0b7`
- Title: HP-41C User's Library Solutions: Applied statistics I (English cover). The contents page reads "Volume I",
  programs STAT.01 to STAT.09. Part number on the English back cover: 00041-90246, Printed in U.S.A.; no date is printed.
  The French back cover reads "Statistiques appliquees I", part number 00041-90166.
- English book page n is PDF page n + 4 (cover, notice, introduction and contents are PDF pages 1-4). PDF page 70 is the back cover.
- The book is a translation of a French original: the program texts are French (`"MOY."`, `"D.S."`, `"E.S."`, `"D.L."`, `"S.C."`,
  `"C.M."`, `"TRAIT"`, `"BLOC"`, `"ERR."`, ...), the tape prints decimal commas in the examples (`34,30`, `P=0,008`) and the
  listings write a decimal point (same bytes). The programs come from HP-67 cards: they use the card reader's `7ISZ`, `7DSZ`
  and `7DSP` (XROM 30,29 / 30,23 / 30,12-21), so the scripts plug `CARD-RDR.MOD`; the printer (`PRX`, `ADV`) needs `82143a.mod`.

## Programs

| NN | Program | English book pages | Lines (incl. END) | Bytes | SIZE | Example | Status |
|----|---------|--------------------|-------------------|-------|------|---------|--------|
| 01 | Mean and Confidence Interval (INTCONF) | 8-12 (listing 11) | 87, `.END.` | 189 | 026 | script, examples 1 and 2 (final `L.S.=35.01`, `L.S.=35.23`) | ok |
| 02 | Histogram - Normality Test (HIST) | 13-19 (listing 17-18) | 291, `END` | 411 | 050 | script, example 1 (ungrouped data, final `?F%=100.000`); example 2 not keyed | ok, 41cx |
| 03 | Two Independent Samples "F" and "t" Tests (ECHIND) | 20-25 (listing 23-24) | 368, `END` | 551 | 026 | script, example 1 (R02 mean 142.72, `DL=15.00`, t 3.04, `P=0.008`); example 2 not keyed | ok, 41cx |
| 04 | Two Related Samples "t" Test (ECHPAIR) | 26-30 (listing 29) | 169, `END` | 262 | 026 | script, example 1 (one-tailed: `D.L.=8.00`, mean 17.22, `P=0.016`) | ok |
| 05 | Single Classification ANOVA (ANVA1) | 31-37 (listing 35-36) | 314, `END` | 590 | 055 | script, examples 1 (Model I, `CHI.2.0,05=6.02`) and 2 (Model II, `CHI.2.0,05=11.08`, `VAR.E%=71.93`) | ok, 41cx |
| 06 | Complete Block ANOVA (ANVA2) | 38-42 (listing 41) | 281, `.END.` | 502 | 055 | script, example 1 (all five `?.B` totals, final `S.C.=220.24`) | ok, 41cx |
| 07 | Latin Square ANOVA (ANVA3) | 43-48 (listing 46-47) | 318, `.END.` | 555 | 055 | script, example 1 (row sums 990, 894, 982, 998; final `S.C.=6,388.64`) | ok, 41cx |
| 08 | Comparisons Among Means (STAT8) | 49-57 (listing 55-56) | 291, `.END.` | 479 | 055 | script, example 1 (after STAT.05: LSD, Dunnett, subdivision `P=0.003`, `P=0.420`); example 2 not keyed | ok, 41cx |
| 09 | Nested ANOVA (ANVA5) | 58-65 (listing 63-64) | 349, `.END.` | 640 | 055 | script, example 1 (Model II: `S.C.=10.27`, `VAR.ERR.%=1.25`) | ok, 41cx |

All nine have worked examples, none is formula-settled. Every `=>` value in the scripts is a value printed in the English book.
`ul_41.py check appliedstat1`: clean (raw files current, ROM listings agree, keyed entry agrees, scripts pass).

## How the listings were made

The English tape pages are blurred but readable. Each page was read from the image, step numbers checked at column tops
(the totals 87, 291, 368, 169, 314, 281, 318, 291, 349 equal the last printed step numbers). The French edition was then
compared mechanically: a template reader built from the French page 65 (STAT.09), whose glyphs were matched to the listing, read
every French listing page (PDF pages 13, 19-20, 25-26, 31, 37-38, 43, 48-49, 57-58, 65-66) and each of its lines was compared
with the transcribed listing; every reported difference was looked at in the French image (reader noise, or one of the
differences below). Cells the English scan could not settle were read from the French scan (marked `; LOOK` in the listings).

## Differences between the two editions (the listings shipped follow the English print except where stated)

| Program, step | English (read from) | French (read from) | Listing uses |
|---------------|---------------------|--------------------|--------------|
| 02, 03, 04, 05 last line | `END` | `.END.` | English (`END`) |
| 05 step 142 | `.196654` (blurred; the same constant is `.196854` in STAT.03 107, STAT.06 206, STAT.07 231, ...) | `.196854` | French / `.196854` |
| 08 step 29 | `CF 0.` (blurred) | `CF 01` | French / `CF 01` |
| 08 step 48 | `48-29` (a dash glued to the step number) | `48 29` | French / `29` (the pointer `30.0xx` needs +29; the example reproduces the book) |
| 08 step 41 | `"T?"` followed by a stray dot below the line | `"T?"` | `"T?"` |
| 08 constants (steps 4, 8, 246, 251, 257, 263) | decimal comma (`2,3777`, `,96`, `,196854`, ...) | decimal point | decimal point |
| 06 step 99 | `23` | a dot before the number (`·23`, same value) | `23` |
| 03 step 256 | smudged single glyph; read as `2` from the logic | `2` | `2` |
| STAT.10 | not in this book (9 programs) | present: a STAT.10 listing (the cover lists "ANVA deux facteurs", i.e. the Two-Way ANOVA that the English edition has in Applied Statistics II) | not transcribed |

Other French-only differences: the page breaks differ (French listing pages carry 280 steps, English 285), the French back cover lists
10 programs, and its front matter is in French. Apart from the entries above, no step or number differs.

## Printed oddities (listings as printed in both editions)

- 04 step 154 is the text `"FS?C02"`, not `FS?C 02` (STAT.03 347, STAT.05 169 and STAT.06 234 have the function). The one-tailed
  example matches the book (the text step makes `XEQ 17` always halve P).
- 06 step 8 and 07 step 8 are `GTO 09`, but neither listing has a `LBL 09` (06 step 9 is `STOP`, 07 step 9 is `ADV`).
- 05 step 269 `"N0"` (zero), 06 and 07 use the lower-case local label `e` (`LBL e`), 03 and 04 `LBL a` and `LBL b`; the scripts key
  them with `shift E`, `shift A` and `shift B`.
- The append marker is written `"⊢="` as on the tape.

## Scripts

- 41cx scripts (program over about 300 bytes): 02 to 09. 01 and 04 run on the 41cv.
- Names with digits are keyed `XEQ ALPHA A N V A shift 1 ALPHA` (05, 06 `shift 2`, 07 `shift 3`, 09 `shift 5`); `xeq: ANVA1` would type
  a letter.
- The programs print with the printer; without one the AVIEW lines flash by, so the scripts `wait:` after each `B`/`D` and check
  the last display (`Sigma` shows as `?`: `?.B=26.00`, `?R=990.00`, `?F%=100.000`), or a register with `RCL` where the book
  prints a value that is not on the display (03 `RCL 02` 142.72, `RCL 10` 3.04; 04 `RCL 00` 17.22).
- 08 example 1 follows the book's procedure: STAT.05 is imported and run on its example data, cleared (`CLP "ANVA1"`), then STAT.08
  is imported and run on the registers STAT.05 left (`raw:` twice in one script).
- Not keyed: 02 example 2 (log transform), 03 example 2, 08 example 2 (after STAT.06), 09 example 2 (same data, fixed treatments).

## Known differences

None: every keyed example value agrees with the book.
