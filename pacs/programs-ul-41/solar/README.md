# HP-41 Users' Library Solutions: Solar Engineering

- Manual: `pacs/manuals-ul-41/hp41-ul-solar-en.pdf`
- SHA-256: `3e9ebcc6bd08854bb535d8f916c92de3ade55747e68f941bea067dd00a90d937`
- Title: HP-41 Users' Library Solutions: Solar Engineering. Part number as printed on the back cover:
  00041-90138 Rev. D 1/84.
- Book page n is PDF page n + 6.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Solar-Beam Irradiation | 1-13 | 372 | 026 | script (Los Angeles collector) | ok; 41CX model (617 bytes) |
| 02 | Sun Altitude, Azimuth, Solar Pond Absorption | 14-21 | 205 | 009 | script | ok |
| 03 | Energy Equivalents - Fuels and Prices | 22-28 | 112 | 005 | script | known difference (printed value, below) |
| 04a | Heat Exchangers: Main Routine HEATX | 29-45 | 234 | 023 | script (counterflow example) | ok; 41CX model; printer module for PRA |
| 04b | Heat Exchangers: Parallel Flow subroutine | 46 | 35 (no END printed) | 023 | script (area 45.1494) | ok |
| 04c | Heat Exchangers: Counter Flow subroutine | 47 | 58 (no END printed) | 023 | run by the 04a script | ok |
| 04d | Heat Exchangers: Parallel-Counter Flow subroutine | 48 | 61 (no END printed) | 023 | script (area 42.2776) | ok |
| 04e | Heat Exchangers: Cross Flow subroutine | 49-50 | 54 (ends with END) | 023 | script (area 42.7940) | ok |
| 05 | View Factor | 51-55 | 119 | 006 | script | ok |
| 06 | Heat Transfer Through Composite Cylinders and Walls | 58-63 | 83 | 009 | script (cylinders) | ok |
| 07 | Black Body Thermal Radiation | 64-72 | 170 | 009 | script (lamp, SI) | known difference (display only); printed constant, below |
| 08 | Economic Break Even for Solar Equipment | 73-78 | 64 (ends with END) | 005 | script | ok (FIX 2 set for the book's 19.10) |
| 09 | Solar Panel Array | 79-87 | 190 | 012 | script (both cases) | ok |
| 10 | Conduit Flow | 88-96 | 165 (ends with END) | 015 | script (ENG 3) | ok |
| 11 | Energy Cash Flow | 97-109 | 426 | 031 | scripts (sample problems I and II) | ok; 41CX model; printer module for the ROM-listing check |

All eleven programs have a worked example, so none is formula-settled. Program 4 is five separate programs sharing the
global labels ACON and ECON: the controller (04a) is loaded first and one configuration subroutine after it; each script
imports 04a and one subroutine (04c for the 04a script). Programs 04b, 04c and 04d print no END; the compiler adds one.

## Known differences

- 03 Energy Equivalents, example (page 22): the book shows `31.14 TCF` for 10 GJ. 10 x 1.055 / 0.30 / 1.03 = 34.14, which is
  what the calculator shows (the listing is checked against the ROM). The printed 31.14 is a typo in the book; the script expects 34.14.
- 07 Black Body, example (page 66): the book shows `EbTOT=188.094`; in FIX 4 the 41 shows `EbTOT=188.0938`. The book's value is
  the same number rounded; the script expects the 41's display.
- 07 step 023 (the English-units constant) is printed `25998.4`. The digits were read at 400 dpi (9, 9, 8). 1.8 x 14388 would be
  25898.4, so this may be a printing error in the book; it is kept as printed. The example uses SI units and does not test it.

## Notes

- 11 Energy Cash Flow calls printer-module functions (PRA, PRBUF, ACA, ACX, SKPCHR), so the printer module is plugged in for the
  ROM-listing check and in the first script, which checks the first five echoed tape lines. The tape lines after that cannot be
  written in a script (the tape prints `$` as `#`, and a `#` after a space starts a script comment), so the book's values are
  checked on the display by `11b Energy Cash Flow No Printer.script` (sample problems I and II, with the Y and Sigma rows).
- 01 needs `wait: 60` after the total-energy key because the run outlasts the checker's 30 s window.
- 04 prints `STO Y` at step 039 of the cross flow subroutine and `E↑X-1` at 048 (54 steps); the HVAC book's reprint of the same
  program has `ENTER↑ ENTER↑` and `E↑X 1 -` (56 steps). Each listing is transcribed from its own book.
- 08: the printed prompts `"$/BTU?"`, `"%INT?"`, `"%INF?"` have no space before the `?` (the book's example display shows one).
- 04a: the printer module makes the program return to the SELECT KEY prompt after printing, so the book's `[R/S]*` presses are
  not needed and the results are checked on the tape.
