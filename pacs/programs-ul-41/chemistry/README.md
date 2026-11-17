# HP-41 Users' Library Solutions: Chemistry

- Manual: `pacs/manuals-ul-41/hp41-ul-chemistry-en.pdf`
- SHA-256: `5379c2f0e43bfeb3f66136ce4eacee4c6f689d18f06750b9383d2a21722b286b`
- Title: HP-41 Users' Library Solutions: Chemistry. Part number and date as printed on the back cover:
  00041-90102 Rev C 11/83.
- Book page n is PDF page n + 4.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | pH of Weak Acid/Base Solutions | 1-12 | 260 | 011 | two scripts: example 1 (no printer) and example 2 (printer module, display prompts only) | ok |
| 02 | Acid-Base Equilibrium (Diprotic) | 13-22 | 204 | 015 | script | known difference (prompt text, below) |
| 03 | Weak Acid/Base Titration Curve | 23-31 | 236 | 026 | script (all 15 points) | ok; step 79 is `BYTES` (below) |
| 04 | Equations of State | 32-41 | 230 | 015 | script (ideal gas, Redlich-Kwong) | known difference (36.29 vs 36.27) |
| 05 | Van der Waals Gas Law | 42-51 | 243 | 014 | script (three examples) | known differences (below) |
| 06 | Beer's Law and Absorptivity Calculations | 52-59 | 138 | 010 | script | ok; keyed check: tool limit (`ΣREG`) |
| 07 | Activity Coefficients from Potentiometric Data | 60-66 | 141 (no END printed) | 015 | script | ok; keyed check: tool limit (`ΣREG`) |
| 08 | Crystallographic to Cartesian Coordinate Transformations | 67-77 | 246 | 026 | script | ok |
| 09 | Kinetics Using Lineweaver-Burk or Hofstee Plots | 78-88 | 215 | 026 | script (Lineweaver-Burk, with and without inhibitor) | ok; keyed check: tool limit (`ΣREG`) |
| 10 | Mixture Viscosities | 89-end | 139 | 029 | script | ok |

All ten programs have a worked example, so none is formula-settled. Programs 02, 03, 04, 05, 08 and 09 are
longer than the emulated 41CV's free program memory (about 320 bytes), so their scripts use `model: 41cx`.
Programs 03, 08 and 09 name the memory module in the book; the scripts only set SIZE as the book says.

## Known differences

- 02, example (page 14): the book shows the prompts `K1?`, `K2?`, `Ca?`, `CS,1?`, `CS,2?`. The listing (step 25) is
  `"⊢=?"`, which appends `=?`, so the calculator shows `K1=?` and so on. The book's text prints K1 = 5.9 x 15^2 and
  K2 = 6.5 x 10^-5; the keystrokes (5.9E-2, 6.4E-5) are used. The values (5.54E-3, pH 2.26) agree. The `<H30+>=` line
  is wider than the display and shows from `H`.
- 04, example 2 (page 34): the book shows P=36.29; the program gives 36.27, which is also what the printed
  Redlich-Kwong equation gives for these inputs (36.2669). Example 1 (2.51) agrees.
- 05, example 3 (page 44): the book shows N=42,143.70, Vc=0.06152, Pc=12.78, Tc=33.16. The program gives
  N=42,144.14 (the exact root of the Van der Waals equation is 42,144.14) and ends on Tc=33.17 (8a/(27Rb) = 33.1698).
  Pc: 12.7855 rounds to 12.79, so the book's 12.78 and 33.16 look truncated. The three critical-property lines are
  shown one after another with no stop, so only the last one is steady and checked. Example 1 and 2 values agree.
  The book runs in FIX 2 without keying it for example 1 (N=0.25); the script sets FIX 2.
- 07: the book prints the point counts as `1.000` ... `6.000`; the calculator starts in FIX 4 and shows `1.0000`.
- 10: the book prints the result as `MUMIX-1714.30`; the listing appends `=` and the calculator shows `MUMIX=1714.30`.
- 01, example 2 (printer, page 2): the script plugs the 82143A module (the ROM listing of ACA, PRBUF and ACCHR
  needs it) and checks only the display prompts. The emulated printer shows characters it has no glyph for
  (the printout's lower-case letters and square brackets) as `#`, which a script cannot write, and `print:`
  consumes printed lines in order, so the printed lines are not checked. Example 1 (no printer) is a second script,
  `01 pH of Weak Acid-Base Solutions (example 1).script`, without the module.

## Printed oddities (listings kept as printed)

- 03 step 79 prints ` E-14` with no mantissa digit. The compiler has no form for it, so the line is
  `BYTES 1b 1c 11 14` (EEX, CHS, 1, 4); the emulated 41's ROM lists those bytes as ` E-14`, and the example
  (all 15 pH values) passes with them. 03 step 14 is `LBL E` and step 116 is `LBL B` (a second `LBL B`, the first is
  step 38); `GTO E` at step 20 needs the first `LBL E` to be the only one.
- Duplicate local labels as printed: 03 `LBL B`; 04 `LBL 00` (steps 14, 38, 58, 92, 100), `LBL 05`, `LBL 01`;
  08 `LBL 00` (69, 194, 196, 198) and `LBL 01` (106, 207).
- 05 step 241 prints the 12-character text `"P V N T VPTc"` wrapped over two lines.
- 08 step 242 is the text `∡123=` with the angle sign (character 0x0D); written `"\x0d123="`.
- 07 prints 141 steps ending at `RTN`; no `.END.` is printed. The compiler adds the END.
- 01, 04, 05, 06, 08, 09 and 10 end with `.END.`; 02 and 03 print `END`.
- 03 step 1 is `LBL "A/B"`; 01 step 1 is `LBL "PH"`.

## Check status (`ul_41.py check chemistry`)

Raw files current, ROM listing agrees with every listing, and all eleven scripts pass. The check reports three
failures that come from the check tool, not from the listings:

- `hp41_raw_keyed.py` types `ΣREG nn` as the text `SIGMAREG` and the 41 compiles that as an XEQ of a name, not
  the function: 06 (step 5), 07 (step 3) and 09 (step 2) are reported. The ROM-listing check shows `ΣREG 04`
  and `ΣREG 14` as printed.
