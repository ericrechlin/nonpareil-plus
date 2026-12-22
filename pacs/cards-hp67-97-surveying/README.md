# Surveying Pac — programs from the printed manual listings

All 19 Surveying Pac programs: 22 program cards and 44 ROM-written sides,
with selected published examples on fresh HP-97 and HP-67 instances. Program 13,
Azimuth of the Sun, was added on November 15, 2026 (see below).

Primary manual: https://literature.hpcalc.org/community/hp6797-pac-surveying-en.pdf
(local `../manuals-hp67-97/67-surveying.pdf`).
No archive card bytes are used.

The method is the same as for the Navigation Pac (`../cards-hp67-97-navigation/README.md`):
1. Visual transcription of the HP-97 printed listings (PDF 128-178).
2. ROM PRINT: PRGM print-back must equal the transcription.
3. Published examples run on the keyed program. The ROM then writes the card
   with the listing's SET STATUS, which the tests decode from each card header.
4. Fresh HP-97 and HP-67 reloads rerun the examples.
5. Printed rows are checked on actual HP-97 paper, including PRST stack rows
   with the ROM's T/Z/Y/X labels where the manual typesets `***`, and against
   HP-67 pause displays (`<ID>*.outputs`).

Data cards (Lambert 17, Transverse Mercator 18, Alaska 19) are built from their
published register printouts. The values are stored (secondary registers via
P<>S), written with WDTA, the registers cleared, and the card read back
through the ROM before the examples run (`SU17.data.txt`, `SU18.data.txt`,
`SU19A.data.txt`, `SU19B.data.txt`).

## Settled from the manual's own maths

- SU13 Azimuth of the Sun: listing step 168 (PDF 153) has a printed step number
  but no instruction, and there is no ink at 400 ppi. It is settled as `-`: the
  manual's comment column reads "Sin(DEC) − ( )", the azimuth formula needs the
  subtraction there, and of all 250 HP-97 one-step instructions only `-`
  reproduces the published example (`evidence/SU13-step168/README.md`).

## Accepted differences and disclosures

- SU18A: PDF 117 y is published as 2357247.284. Both ROMs and an independent
  10-digit model give 2357247.278 (10th significant digit; same class as
  Navigation NAV06). The ROM value is asserted; program and data are unchanged.
- SU12 step 008 reads .069 in the scan; the PDF 83 instruction table says .009 in².
  It is transcribed as printed, and no published example uses it.
- SU16: the listing SET STATUS is FIX 4 but the published values have 3
  decimals, so the scenarios press `fix 3` before comparing.
- SU07 step 004 is printed FRST and transcribed PRST (the only fitting
  instruction; the A path has no example).
- SU19B label A tests RCLC without storing Z in C. It is transcribed as
  printed: the zone 6 example is unaffected, and zones 7/9 would differ.
- SU06's spiral constants are stored from the published register map and moved
  with P<>S. The manual loads them by running SU05 f E R/S; the hand-off is
  documented in SU06.constants.setup.

Original Hewlett-Packard content retains its copyright.

Card filenames separate the pac prefix and program number with a hyphen. The manifest keeps the original IDs for saved selections.
