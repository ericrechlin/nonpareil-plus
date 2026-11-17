# HP-41 Users' Library Solutions: Structural Design

- Manual: `pacs/manuals-ul-41/hp41-ul-structdesign-en.pdf`
- SHA-256: `400023f8d450db3c9b50a9b8a8b2728af9810fbccfcff795861c7829def27408`
- Title: HP-41 Users' Library Solutions: Structural Design. Part number on the back cover: 00041-90441 (no date is printed).
  Written for the HP-41CV (or a calculator/memory configuration with the same memory) and an HP 82161A digital cassette drive; the
  book says a printer is recommended. Programs by Charles J. Dinsmore.
- Book page n is PDF page n + 6.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | STLSOL (steel columns and beams) | 2-14 | 795 (no END printed) | 030 | script (sample 1 W12x53 beam, sample 2 W14x90 column) | ok; 41CX; cassette read keyed by hand (below) |
| 02 | MAG (moment magnification factor) | 15-19 | 265 (no END printed) | 016 | script (10 x 10 in. column) | ok; 41CX |
| 03 | UL2CON (biaxial rectangular concrete column) | 20-34 | 818 | 30 + 2n (046) | script (sample 1, 22 x 22 in., 8 bars) | known difference (sign of a 1E-8 residual); 41CX; lone `.` step |
| 04 | CIRCON (biaxial circular concrete column) | 35-44 | 640 (no END printed) | 24 + n (032) | script (sample 1, 16 in. column, P solution) | ok; 41CX |
| 05 | CONBM (concrete beams) | 45-55 | 609 (no END printed) | 021 | script (samples 1, 2 and 3) | ok; 41CX |
| 06 | MWALL (masonry shear wall) | 56-59 | 219 (no END printed) | 017 | script (sample problem) | ok; 41CX |
| 07 | TILTUP (tilt-up wall) | 60-65 | 273 (no END printed) | 017 | script (sample problem) | ok; 41CX |
| 08 | RIGID (rigidity of walls and piers) | 66-68 | 133 (no END printed) | 005 | script (piers 1-3) | ok; 41CX |
| 09 | REBAR (development length) | 69-73 | 252 (no END printed) | 006 | script (samples 1 and 2) | ok; 41CX |
| 10 | TRUSS (method of joints) | 74-76 | 172 (no END printed) | 010 | script (joints 1 and 2) | ok; 41CX |

All ten programs have a worked example, so none is formula-settled. A listing printed without `.END.` is compiled with an END added.
Every program is over 300 bytes, so every script is `model: 41cx` with `xeq: SIZE` keyed before `raw:`. All scripts plug in the printer
(`module: 82143a.mod`): the programs test flag 55, the emulated printer prints their output, and the program then does not stop at each
AVIEW as it does on a 41 without a printer (the book's "if printer is in use, you need not perform this keystroke"). The scripts therefore
check the printed lines with `print:` (a `#` in an expected line stands for a character with no Unicode form, such as a lower-case letter
or the angle sign, and is written `print:#...` where it would start a line). The book's display format FIX 2 is keyed where the book gives it.

## How the examples differ from the book (cassette and chaining)

- The programs load each other and their section data from an HP 82161A cassette (`READP`, `READR`, `SEEKR`, `CREATE`, `WRTRX`); the
  emulator has no tape drive. The listings keep these steps; in the listing they are written `XROM 28,nn` (see "Tool gap" below).
  STLSOL's examples read W12X53 and W14X90 from tape; the scripts answer DESIGNATION? with R/S alone and key the ten properties
  (Appendix C of the book, PDF pages 87 and 89) through the special-section prompts. CIRCON and UL2CON expect "MAG" to have run (MFX and MFY
  in R13 and R14 and "MAG" in the X register); the scripts set those directly (`1 STO 13`, `1 STO 14`, ALPHA MAG, ASTO X) for the examples,
  where MFX = MFY = 1.00.
- UL2CON takes minutes of 41 time per output; the script waits.

## Tool gap

- `tools/hp41_xrom_names.tsv` has no HP-IL module set, so the cassette-drive functions have no name in the compiler. They are written
  `XROM 28,nn` (READP 28,07; READR 28,08; SEEKR 28,14; CREATE 28,01; WRTRX 28,22 from HPIL.MOD's own table) with the printed name in a
  comment. With the printer module only (no HP-IL module), the ROM lists them as `XROM 28,nn`, so the ROM-listing check agrees.
- UL2CON step 260 prints `.` (a number line that is only the decimal point). The compiler has no spelling for it; it is written
  `BYTES 1A` with a comment.
- The angle sign inside text is written `\x0D` (character 0D of the 82143A table); the ROM listing shows it as `?`.

## Known differences and printed errors

- UL2CON, sample 1 (book page 25): the book prints `MX=2.92 E-8` in the second output (N.A.=-1.00E-8); the calculator prints `MX=-2.92E-8`.
  Same digits, opposite sign; it is round-off of about 1E-8 beside 414.16 and every other number of the example agrees (P=621.00,
  MX=414.16, MY=2.68E-8, S=3.71E-9, B=0.00, MY=414.16, S=-90.00, B=0.00). Likely cause: the sign of the residual depends on the exact
  rounding path; the listing was read twice independently and agrees. The script expects what the calculator shows.
- UL2CON sample 1, the UNIAX./X,Y? row (book page 24): the row shows only `[R/S]` with the comment "Yes response". The program takes only
  `Y` as yes (a blank answer is no, and with INC=0 the angle then never advances); the script keys `Y R/S`. The book's own user
  instructions say to press Y.
- CONBM, "CHK MOM?" in samples 1 and 3 (book pages 48-49): the rows show only `[R/S]` where the program needs `Y` (a blank answer is no and
  ends the run); the scripts key `Y R/S`. The book's display column reads `A?/D?` and `RECT/T` where the listing prints the prompts
  `A/D?` and `RECT/T?`.
- RIGID, pier 2 (book page 66): the book prints `DEF=0.67`; the program prints `DEF=0.067` (R=15.02 = 1/0.0666). A typographical error.
- CIRCON, sample 1 (book page 38): the display column reads `nbR=1929.63`; the listing (step 409) prints `"MbR="`, as the second sample does.
- REBAR, sample 2 (book page 70): the book's rows show a blank answer at `SPA>=6?` although the text says the spacing is above 6 in.; it is
  keyed as printed and Ld=12.00 is the minimum length either way.
- The back cover names the programs `CIRON` and `RGBAR`; the contents and the listings say `CIRCON` and `REBAR`.
- STLSOL step 401 prints `LLL 08` (a misstruck B); it is `LBL 08` (the GTO 08 at step 398 needs it).
- UL2CON step 82 prints `"P<8%MIN"` (CIRCON's step 266 prints `"P>8%MAX"`); kept as printed.
- Text strings with leading spaces (STLSOL 58, 60, 180, 212; CIRCON 612; MWALL 18; REBAR 64, 79, 112; TRUSS 153) were counted from the
  character pitch of the tape; the ROM cannot confirm a space count.
