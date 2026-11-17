# HP-41 Users' Library Solutions: Chemical Engineering

- Manual: `pacs/manuals-ul-41/hp41-ul-chemical-en.pdf`
- SHA-256: `e5bbfbe0706b7e7586fb52db96370082359f01d9c7178186245c1b261c9cc271`
- Title: Chemical Engineering (HP Solution Book, "HP-41C Solutions"). Part number and date as printed on the back
  cover: 00041-90100 Rev. D 5/83.
- Book page n is PDF page n + 4. Programs 10 and 11 need one additional memory module (as printed); they run here on
  the 41CX model (see below).

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Straight Fin Efficiency | 1-6 | 86 | 008 | script (race car oil pan fins) | ok |
| 02 | Conservation of Energy | 7-13 | 111 | 009 | script (both water tower examples) | ok; FIX 2 keyed (see below) |
| 03 | Hydrocarbon Combustion | 14-21 | 127 | 010 | script (octane, 40% excess air) | ok |
| 04 | Heat Transfer Through Composite Cylinders and Walls | 22-27 | 83 | 009 | script (steel pipe and asbestos) | ok |
| 05 | Von Karman Analogy for Heat and Mass Transfer | 28-33 | 100 | 009 | script (Schmidt 3.7) | ok |
| 06 | Equations of State | 34-43 | 230 | 015 | script (ideal gas, Redlich-Kwong) | ok; 41CX model; ROM-listing check: tool limit |
| 07 | Reversible Polytropic Process for an Ideal Gas | 44-48 | 77 | 006 | script (compressor) | ok |
| 08 | Conduit Flow | 49-57 | 165 (END printed) | 015 | script (heat exchanger tubes) | ok |
| 09a | Fluid Transport Numbers: Reynolds | 58-62 | 56 | 009 | script (water, 6 inch pipe) | ok; label case (below); check: tool limits |
| 09b | Fluid Transport Numbers: Nusselt, Biot, Nusselt-mass | 63-65 | 65 | 009 | formula-settled | ok; check: tool limit (lower case in text) |
| 09c | Fluid Transport Numbers: Stanton, Lewis | 66-68 | 67 | 008 | formula-settled | ok; label case (below); check: tool limits |
| 09d | Fluid Transport Numbers: Schmidt, Prandtl | 69-71 | 59 | 008 | formula-settled | KNOWN DIFFERENCE (printed program, below) |
| 10 | Single Stage Equilibrium Flash Calculation | 76-84 | 175 | 025 | script (five-component flash) | ok; 41CX model; ROM-listing check: tool limit |
| 11 | Weak Acid/Base Titration Curve | 85-94 | 236 (END printed) | 026 | script (phosphoric acid, 15 points) | ok; 41CX model; check: tool limits |

Program 9 of the book holds four programs (Reynolds; Nusselt/Biot/Nusselt-mass; Stanton/Lewis; Schmidt/Prandtl): the
files are 09a-09d. The book has one worked example for the four (Reynolds); 09b-09d are verified against the documented
equations of the Table of Equations (book page 58) by `09x ... .formula.py`, which prints the script lines. All
other programs are keyed as printed by their worked example(s) and every printed value matches.

## Known differences and printed oddities

- 09d Schmidt and Prandtl: the listing is as printed, and the program returns the reciprocal of the documented
  relation, so the script expects what the calculator shows. Steps 39-46 compute K*PR/(CP*U) and invert only when flag 00
  is set, but `XEQ a` (unknown in K/Dab or PR/SC) clears it, so Pr unknown shows k/(cp mu) = 447.4E0 where
  mu cp/k = 2.235E-3 is expected. For Schmidt the density D (register 04) sits on the denominator side, so the result is
  Dab/(rho mu) = 211.2E-3 where mu/(rho Dab) = 1.220E-3 is expected. (09b and 09c, with the same structure, agree
  with their equations.) The transcription of steps 10-46 was checked at 200 dpi.
- 09a, 09b, 09c lower case: the tape prints the labels and prompts `"Re"`, `"NUab"`, `"Kc"`, `"Dab"`, `"Le"` with lower
  case letters, so they are stored as lower case bytes. The book keys `XEQ ALPHA RE ALPHA` (and `LE`, `NUAB`), which the
  calculator reports NONEXISTENT, and lower case cannot be typed. The scripts start those programs with
  `GTO . 0 0 n` (the line of the label) and R/S.
- 11 step 79 is printed ` E-14` with no mantissa digit (compare `1 E-6` at 10 step 84 and 08 step 126); written `E-14`.
  The emulated 41 runs it as 1E-14 and all printed titration values match. The keyed check enters `1 E-14` (the
  keyboard puts the 1 in), so it reports this one line.
- 02 sets no display format; the book's results (`P=43.33`) are FIX 2, which the script keys first.
- 01 and 02: the 41 shows thousands separators (`Q=20,537.02`), as in the book.
- 08 and 11 end with a printed `END` (no `.END.`); 08 `1 E-3`, `1 E-6`, 05 `1 E-8` and 06 `1 E-4` print with a space.
- 10: after the last component the book shows `?` and then, after the estimate, `V/F=0.80243`; the iteration runs
  several minutes of calculator time with `?` on the display, so the script waits before the check.
- 05 `KC/V` needs `shift /` for the slash in ALPHA; 07 and 11 likewise; the 1/x key is `#12` in 07.

## Check status (`ul_41.py check chemical`)

Raw files current; the scripts all pass (14 of 14). The check reports failures that come from the check tools,
not from the listings:

- Programs over about 323 bytes (06, 10, 11) do not fit the emulated 41CV at import, which the ROM-listing check and
  the script loader use. Those scripts say `model: 41cx`; the ROM-listing check and the keyed check were run by hand
  against the 41CX (`np-hp41-listing`, `np-hp41-keyed` with `41cx.kml`) and are clean for 06 (230 lines, 0
  mismatches) and 10 (175 lines, 0), and for 11 (236 lines; the only difference is step 79, above).
- `hp41_raw_check.py` starts a program with `GTO "label"` typed in ALPHA: a label with lower case (09a "Re",
  09c "Le") or `/` (11 "A/B") cannot be typed, so every line is reported. Run from a dummy `LBL "T"` in front of the
  program, the ROM shows each line as listed (09a 56 lines, 09c 67 lines, 11 236 lines, 0 mismatches).
- 09b: the ROM shows `LBL "NUab"` and the check upper-cases the expected text; the keyed compile reports 09a `Re`,
  09b `NUab`, 09c `Le` because the keyboard types upper case (the listing has the printed lower case bytes).
