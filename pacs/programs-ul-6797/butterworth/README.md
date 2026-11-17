# Butterworth and Chebyshev Filters

- Manual: `pacs/manuals-ul-6797/hp6797-ul-butterworth.pdf` (108 PDF pages; book page N is PDF page N+6)
- SHA-256: `0b8bcfe2efc5e40647a907e944513e1a8e5ee9bf7191af1690c74d92de172af7`
- Title as printed (cover): HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions, Butterworth and Chebyshev Filters
- Part number and date as printed (back cover, PDF page 108): Reorder No. 00097-14003 Printed in U.S.A. 00097-90178 Revision C 3-79

Ten programs (table of contents, PDF pages 4-5). Every listing is a "97 Program Listing" form (09's
forms read "Program Listing") carrying an HP-97 printer tape, so the listings are in `97/` and the
`67/` listings are generated twins. Program 10 is on two cards.

| NN | Title | Book pages | Steps | Model | Verification |
|----|-------|-----------|-------|-------|--------------|
| 01 | Butterworth Active Filter Design, Low Pass | 1-5 | 139 | 97 | example p. 2 (problems 1-3: n, A(w), the poles to "Error") |
| 02 | Butterworth and Chebyshev Filter Response | 6-14 | 191 | 97 | examples pp. 9-11 (Butterworth band pass, Chebyshev low pass and band pass) |
| 03 | Butterworth and Chebyshev Filter Group Delay | 15-21 | 206 | 97 | examples pp. 17-18 (Butterworth 1-3, Chebyshev a-c) |
| 04 | Butterworth and Chebyshev Filter Order Calculation | 22-28 | 102 | 97 | examples pp. 25-26 (highpass, bandpass, bandstop) |
| 05 | Butterworth and Chebyshev Lowpass Normalized Coefficients | 29-38 | 205 | 97 | example p. 35 (5th order 1 dB Chebychev, then f b; 97 tape, 67 registers) |
| 06 | Normalized Lowpass to Bandpass Filter Transformation for Types 1, 2, 6 and 7 | 39-49 | 204 | 97 | example pp. 44-45 (type 6; run after 05 with `load:`) |
| 07 | Normalized Lowpass to Bandpass Filter Transformation for Types 8, 9, 10, and 11 | 50-62 | 199 | 97 | example pp. 57-58 (type 11; run after 05 with `load:`); see note 5 |
| 08 | Normalized Lowpass to Bandstop, Lowpass, or Highpass Transformation | 63-81 | 178 | 97 | examples pp. 67-68, 71, 75-76 (lowpass, highpass, bandstop; run after 05 with `load:`); see note 6 |
| 09 | Y-Delta Transform for L, R, or C | 82-87 | 94 | 97 | FAILING: examples pp. 83-84; all pass except the delta-to-Y sum, printed 40.60-09 where the program gives 40.80-09 (a printed error, see note 7) |
| 10a | Chebyshev Active Lowpass Filter Design and Pole Locations (card 1) | 88-97 | 171 | 97 | example pp. 92-93 (7th order, 1 dB); card 2 read at the .111111111 stop (`card:`) |
| 10b | Chebyshev Active Lowpass Filter Design and Pole Locations (card 2) | 98-99 | 160 | 97 | read by the 10a script (`card:`): C1C, C2C, C3C |

## Notes

1. **01, f c never finishes.** User Instructions step 9 (f c, the transfer function numerator
   (wL')^2n) is LBL c at step 120, which runs on into LBL d (the pole routine) and its RTN; the
   steps Yˣ R/S that would finish it are printed after that RTN (138-139) and are never reached. Kept
   as printed (a `# Note:` in the listing); the book gives no value for it. The example's poles are
   written -alpha + j omega; the display shows the conjugate poles' omega negative (-347.52,
   -838.98), and R/S after the last pole shows Error, as step 8 says. A(w) is checked in DSP 4 (the
   book gives four decimals).
2. **Display format.** Where the book's text differs from what the program's display shows, the
   script expects the display, with the book's text in a comment: 02 (-0.00 at 11 and 13 MHz is
   -4.239089689-03 in FIX 2), 04 (n = 3.001, lambda and As keyed in DSP 3 and 4), 09 (FIX 5
   shows microfarads in full scientific notation; the 6 uF sum prints 0.00001).
3. **Printer.** The 97 scripts set the print switch to MAN so the tape holds only program output
   (the book's tapes were printed in NORM and also list the keyed lines). Headings printed while
   the number is still being entered (06, 07, 08: "6.", "11.", "31." ...) print with no ***, as on
   the book's tapes. The 67 scripts are hand-written: PRTX pauses there, so the book's tape values
   are checked where the programs leave them (registers, the last X), and RAD/DEG/FIX/ENG/P⇄S/x≷y
   are keyed with the 67's keys.
4. **05-08 chain.** 06, 07 and 08 transform the coefficients 05 leaves in S0-S9, A-C (n in R6). Their
   scripts `load:` 05 first (the solutions' step 1), run it, then `load:` the program itself
   (registers kept, as when a card is read), keying each program's SET STATUS.
5. **07 SET STATUS.** The form marks GRAD and SCI 3, but the book's tape is in ENG 3
   ("267.7-09"); the script keys ENG 3. The program uses no trigonometry.
6. **08 tape readings.** On page 71 the w-3dB line reads 1.017205 (the slashed 0 looks like a 6 at low
   resolution; cosh(acosh(1/eps)/7) = 1.0172051) and C4 reads 8.372-12 (its first digit is faint
   and looks like a 6, its upper right dots missing; the schematic on the same page gives this
   capacitor as 8.37 pF, so the script reads it as 8.372-12, a reading for a later reader to
   confirm). On page 76 the tape's last
   line is retouched by hand, "38.52-89"; it is 38.52-09, the value of L1 above it.
7. **09 FAILING (printed error).** The delta-to-Y tape (page 84) ends "40.60-09" for the sum of
   Ca, Cm, Cb; the book's own values give 202.0-12 + 40.40-09 + 202.0-12 = 40.80-09, and the
   program prints and shows 40.80-09. A 400 dpi crop shows the tape plainly reads 40.60-09. The
   book's value is kept in both scripts (the 97 print: and display checks, the 67 display check),
   which therefore fail. The User Instructions' SET STATUS marks flag 0 on and FIX 5; f a
   (capacitors) clears flag 0.
8. **10, two cards.** For an odd order card 1 stops showing 1/9 (".111111111"; ENG 5 shows
   111.111-03): the user reads card 2 and presses A. The script reads card 2 there with `card:`.
   A card read also sets the status recorded on the card; the harness's card is written by a
   calculator in its power-on status, so card 2's SET STATUS (RAD, ENG 5) is keyed after the read.
   The 67 script checks card 2's C1C and C2C from S0 and S9 divided by R3 and R6, as LBL 1 does.

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 9, 18, 25, 33, 42, 53, 66, 84, 91, 100, 101; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 11 programs.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 02: the CHEBYSHEV and BUTTERWORTH rows are drawn over each other across the last three keys.
- 03: the words CHEBYSHEV and BUTTERWORTH head the fourth key's two rows.
- 05: the inverse-function labels read Sinh^{-1}(x), Cosh^{-1}(x), Tanh^{-1}(x).
- 09: the second key's lower cell reads "element M".
