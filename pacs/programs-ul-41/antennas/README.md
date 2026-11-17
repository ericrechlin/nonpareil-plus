# HP-41 Users' Library Solutions: Antennas

- Manual: `pacs/manuals-ul-41/hp41-ul-antennas-en.pdf`
- SHA-256: `011c8c794cff1437660839f6d776003360ce8d4daed8ab0abe6bf5f3e5063fff`
- Title: HP-41C Users' Library Solutions: Antennas. Part number as printed on the back cover: 00041-90093
  (no revision or date is printed).
- Book page n is PDF page n + 6.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Loaded Vertical Antennas | 1-5 | 78 | 010 | script | ok |
| 02 | Loaded Dipole Antennas | 6-10 | 80 | 010 | script | ok |
| 03 | Gain of a Horizontal Rhombic Antenna at Zero Azimuth | 11-15 | 159 | 024 | script | ok |
| 04 | Azimuth Pattern of Cylindrical Array of Antennas | 16-22 | 128 | 025 | script (four-sided array) | ok |
| 05 | Colinear Antenna Gain and Pattern | 23-28 | 192 | 011 | script (both examples) | ok |
| 06 | Beam Pattern for Uniform Array | 29-33 | 60 | 009 | script | ok |
| 07 | Radar Antenna Beamwidth and Gain | 34-38 | 87 | 004 | script (rectangular, circular) | ok |
| 08 | Antennas | 39-43 | 92 | 009 | script (examples 1-4) | ok |
| 09 | Parabolic Antenna Calculations | 44-49 | 110 | 007 | script | ok |
| 10 | RF Path Loss, dB | 50-54 | 101 | 008 | script | ok |
| 11 | Antenna Gain or Power of a Remote Transmitter | 55-58 | 34 | 001 | script | ok |
| 12 | Planar Phased Array Radar Beam Positions | 59-64 | 117 | 010 | script | ok |
| 13 | Shortwave Transmission Path Calculations | 65-74 | 267 | 013 | script (examples 1, 2) on a 41CX | ok |

All thirteen programs have a worked example, so none is formula-settled, and every printed result is
reproduced (no known differences).

## Notes on the listings and scripts

- The tape prints the angle sign (an angle glyph) in prompts of 03, 04, 05, 06, 09, 12. It is written
  `\x0D` (82143A character 0x0D, the angle sign) with a comment; the scripts cannot type it, so those
  prompts are not checked, the next prompt or value is. (`tools/hp41_raw_compile.py` CHARS maps the
  Delta glyph to 0x0D as well; the 82143A table in `native/module_info.c` has 0x0D as the angle sign and
  0x08 as Delta. Not touched.)
- 05 prints the numbers on steps 131 and 155 as ` E-9` (no mantissa digit); written `E-9`, which compiles
  to EEX, CHS, 9 as printed. Its second example runs longer than the check's 30 s, so the script lets it
  finish with `wait: 100`.
- 07 step 29 prints `58.4` (the table on the first page gives k=58); 01 step 29 prints `32.8` (the text
  gives 32.81); 10 prints `1.03 E-3`, `.88` for 1.033E-3 and 0.879. Listings as printed; the book's
  results come out.
- 09 labels with lower case or digits (`a`, `d`, `b`, `3dB`, `NdB`, `dB`) are keyed in the script with
  `shift` for the lower case letters and digits. The example expects FIX 2 to be set first, which the
  script does.
- 11 ends with RTN and no display step, so the result shows in the user's display format. The script sets
  FIX 2; the emulated display groups digits (`122,868.76`).
- 13 does not import into the 41CV's default program memory (438 bytes), as the book says it needs an
  additional memory module; its script runs on a 41CX.
- 13: the display shows the last 14 characters of a long AVIEW or PROMPT text, so `RLONG.=` and `TLONG.=` read `LONG.=` in the script (book: RLONG., TLONG.).
- Every listing ends with the printed `.END.`.
