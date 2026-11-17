# HP-41 Users' Library Special Collection SC-2: Civil Engineering

- Manual: `pacs/manuals-ul-41/hp41-ul-sc2-civil.pdf`, SHA-256 `561e9321f95938aa5c9122e7c08da39a2a3bda6649316dc3947e4a3dc40d8385` (168 PDF pages, a scan;
  the text layer is OCR and unreliable).
- Title as printed: Users' Library Special Collection, "Civil Engineering" for the HP-41, SC-2. Copyright Hewlett-Packard
  Company 1987. No part number or revision date is printed on the cover or contents page; the programs carry their own
  Users' Library numbers (02248C, 01154C, 01168C, 02420C, 00782C, 02308C).
- Six programs (contents page). Book page n is PDF page n + 4 for the first five programs; each program has its own page
  numbering inside (Page 1 of 31 ...) as well. The listings are of three kinds: a printed 82143A tape (01, 03, 04, 06), a
  handwritten keystroke listing (02) and a typed keystroke listing with overstrikes (05).
- The programs are the Standard-pac-era keystroke programs; the examples run on a 41CX (programs over about 310 bytes do not
  import on a 41CV) and use SIZE as stated below.

| NN | Program | Book pages (PDF) | Steps | SIZE | Verified by | Status |
|----|---------|------------------|-------|------|-------------|--------|
| 01 | Beam Design (BEAM) | 1-50 (5-54); listing 20-30 (24-34) | 949 | blank in the book; 058 keyed | worked example 2 (fixed one end, live load rerun, beam data H) | ok |
| 02 | Retaining Wall Loads (WALL) | 51-76 (55-80); listing 62-65 (66-69) | 399 | blank in the book; 021 keyed | worked example (passive, active, no-load rerun) | ok, see notes |
| 03 | Slope Stability Analysis (SLOPE) | 77-102 (81-106); listing 86-91 (90-95) | 460 | 062 + 4 per slice beyond 3 (table); 082 keyed | problems 1 and 2 | ok, see notes |
| 04 | Masonry Wall Analysis (MAS2) | 103-118 (107-122); listing 107-110 (111-114) | 299 | 021 | worked example (initial and revised data; FU of both printouts) | ok; printer module |
| 05a | CO, concentrated load | 119-139 (123-143); listing 125-130 (129-134) | 46 | 014 in the example | worked example 1 | ok |
| 05b | M, couple | same | 49 | 014 | formula-settled (beam theory) | ok |
| 05c | WB, linear load 0 to w from a | same | 70 | 014 | formula-settled | ok |
| 05d | DC, deflection dislocation | same | 29 | 014 | formula-settled | ok |
| 05e | TC, rotation dislocation | same | 49 | 014 | formula-settled | ok |
| 05f | EE, built-in left end | same | 4 | 014 | formula-settled (used as the end code of 05b-05e) | ok |
| 05g | Q, general load input | same | 14 | 014 | worked example 1 | ok |
| 05h | GE, guided left end, built-in right | same | 19 | 014 | formula-settled | ok |
| 05i | GS, guided left end, simply supported right | same | 14 | 014 | formula-settled | ok |
| 05j | WA, uniform load from a | same | 66 | 014 | formula-settled | ok, see notes |
| 05k | SS, simply supported both ends | same | 16 | 014 | formula-settled | ok |
| 05l | NE, free left end, built-in right | same | 18 | 014 | formula-settled | ok |
| 05m | BEAM, initialisation | same | 19 | 014 | worked example 1 (data entry) | ok |
| 05n | SE, simple left end, built-in right | same | 21 | 014 | worked example 1 | ok |
| 05o | FF (with GG), function evaluation | same | 98 | 014 | worked example 1 (all four book values) | ok |
| 06 | Truss Deformation (ELTRUSS) | 140-154 (144-158); listing 152-154 (156-158) | 223 | 060 | worked example (superior and inferior polygons, strains) | ok |

All 19 listings read back from the ROM as printed and the keyed compile agrees; every script passes (`ul_41.py check sc2-civil`).

## Notes per program

- 01: the tape prints the beam diagrams of the prompts with angle-bracket glyphs. The 82143A prints the 41 characters ( and )
  that way (also in the High Level Math and Geometry books): steps 36/37 and 80 are written with parentheses, as the displays
  and the example printout show; steps 89 and 92 print `>---<` and `I---<`, the example's printout (page 6) shows `)---(` and
  `I---(`, so those are written with parentheses. The example is example 2 (fixed at one end, supported at the other, flag 03
  set); `1 R/S` at the d.MAX prompt gives a spacing of 1, which is where the book's X = 7.000 comes from (the default 3.000 puts
  the deflection maximum at X = 8). The live-load rerun (`XEQ a`, `4 XEQ B` ...) and the beam data entry `XEQ H` with the
  check `XEQ F` give the book's values (M max 149.361, TRY S>74.681, SX = 74.681). `keys: A` and the like run in USER mode.
  The book leaves SIZE blank; the program stores up to 9 loads from register 38 on (SIZE 058 needed; 040 gives NONEXISTENT).
  Step 949 is printed `END`.
- 02: a handwritten keystroke listing; texts are written without quotes and read as such (the angle sign in the prompts is
  the 82143A character 0x0D, shown by the example's displays; it shows as `?` on the 41's display). In the handwriting `7` is
  `>` and `L` is `<`. Readings settled by the example: the global label `IN` (step 12), the `1/X` of step 195 (a struck-over
  mark), `DATA OK Y/N` without a question mark (the printed dot is a stray mark), `WALPRES Y/N` as written in the listing (the
  example writes `WAL PRES Y/N`). The example's handwriting for R in the active case reads like `R=13,001.36`; PS 9,045.64 plus
  PL 2,955.72 is 12,001.36, which is what the program shows and the script expects. 399 steps ending `END` (no `.END.`).
- 03: the example's handwritten result of Problem 1 reads `BSHP F= 1.8049` (the digit is unclear); the program gives 1.8048
  (OMS F = 1.7003, which equals the ordinary-method value computed independently, and 1.8039 as the next iterate). Problem 2
  matches the printed output exactly (OMS F 1.6008 ... BSHP F 1.7539). Data pairs are keyed as printed (soil I slices 1-6,
  soil II slices 7-8). Step 141 is `"VER I:A-II:B"` (the tape wraps it after `VER I:A`). The listing ends `END`.
- 04: needs the printer module (ACA, ACX, PRBUF, ADV); the example's printed output is produced by the program, so the script
  checks the display prompts and the final `FU` of both runs (92.3 and 124.5, as printed). The display shows digit grouping
  commas the book's printout omits (`P= 1,500.000`). Upper-case letters in text steps print in lower case when flag 13 is set
  (SF 13), which is why the printout shows `units:in-lbs`. The listing ends `.END.`.
- 05: the programs of the book are listed on typed pages; the same typed row may carry two overstruck program lines (the
  margin step numbers every ten steps settle the count: WB steps 46/47, DC 19/20, TC 25/26 and 45/46, WA 44/45, FF 5/6, 13/14,
  56/57, 76/77). Each END-terminated block is one program (05a-05o). Readings settled by the margin numbers and by beam theory:
  WA step 45 is `1` (a blob), FF step 45 is `-` (a blob in front of `X<=0?`), FF step 84 `LBL 02` is the handwritten label
  of the listing, and the `LBL"M"` of the moment load (the typed M is damaged). `X<>Z` and `X<>T` of the typed listing are the
  41 functions `X<> Z` and `X<> T`. The programs end with `END` (the typed note says magnetic cards carry `RTN` instead).
  WA has no `RTN` before its `END`, as printed. Q's prompt text is `a =` (the typed space is between the a and the =).
  - The loader keeps at most four `raw:` lines per script (`tests/program_loader.c`, `raw[4]`; a fifth is dropped without a
    message and the program is then missing). Example 1 needs five programs, so it is split: `05m BEAM.script` runs the data
    entry (BEAM, Q, CO, SE) and checks the load table, `05o FF.script` replaces BEAM by its three effects (`CLRG`, `8 STO 07`,
    L in R05) and checks FF and GG against the book's four results (EIy(50) = -240846.35, EIy(40) = -246420, EI*theta(0) =
    -9084.375, V(0) = 11.4919; the 41 shows -240,846.3542 ... since GG leaves the number in X).
  - Programs without a worked example are formula-settled: `05 36 Beams.formula.py NAME` prints the script (needs sympy). The
    reference is a direct integration of the beam, independent of the 41 code, in the book's convention (EI y'' = M, M' = V,
    V(0) = R_A; reproduces example 1 exactly). Load programs (05b-05e, 05j): the load with both ends built in (EE), checking
    V(0) = R_A, M(0) = M_A, theta(0) = 0, EIy(30), V(60) and M(60). End codes (05h, 05i, 05k, 05l): a load of 100 at mid-span of
    a beam of length 100; the EE-state registers are keyed (the loader's four raw: lines leave no room for CO), then the end code
    runs; EIy at 0, 25 and 50, V, M and EI*theta at 0 and M at 50 agree with the solution of the beam. Two values of the NE
    script differ from the exact ones by 0.003 (4e-10 relative), because the 41 works to 10 digits: the script keeps what the
    41 shows (-7,291,666.670 and -4,166,666.670; exact -7,291,666.667 and -4,166,666.667), and the formula script says so.
  - Digits in the load tables, flags and the `1 E3` of FF are as printed.
- 06: the tape underlines the global labels (`LBL ELTRUSS`). The mark before `WITH ZERO` and `Y OR N` is the append
  character; the angle sign is character 0x0D. The example reproduces all six FP values (0.001159 ... 0.001665), the two
  inclined-bar FPs (1.5523E-4, -1.9023E-4) and the strains (6.18232, 9.96953, 6.91627 and 7.90781, 10.28940, 8.68669).
  FIX 0 puts a point after the numbers in the prompts (`FP1.=0.001159`, `ST 1.=6.18232`); the book prints them without.
  The listing ends `END`.

## Known differences and printed errors

None: no example needed a known-difference entry; the points above are readings of unclear cells, settled by the examples.
Tool limit found: the loader keeps four `raw:` lines per script (above).

## How the 36 Beams programs are checked

CO, Q, BEAM, SE and FF are checked against the book's printed example 1. The other ten (M, WB, DC, TC, WA, EE, GE, GS, SS, NE)
have no printed example: they are checked against beam-theory formulas, not printed examples. `05 36 Beams.formula.py NAME` solves
the beam by an independent method (it needs sympy) and writes the script lines that hold the values; the load programs and end
codes agree with it. No table from outside the book is used. All ten are also read back from the ROM and compiled twice, like every
other listing.
