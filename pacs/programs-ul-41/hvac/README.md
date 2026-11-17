# HP-41 Users' Library Solutions: Heating, Ventilating & Air Conditioning (HVAC)

- Manual: `pacs/manuals-ul-41/hp41-ul-hvac-en.pdf`
- SHA-256: `5af21b0e4e074172e2633ef07f826b3d80a6e1e6f02e6673ad6e870bdad3664a`
- Title: HP-41C Users' Library Solutions: Heating, Ventilating & Air Conditioning. Part number as printed on the back
  cover: 00041-90140 (no revision or date is printed).
- Book page n is PDF page n + 4.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Overall Heat Transfer Coefficient | 1-5 | 49 (no END printed) | any | script (wall, U and Q) | ok |
| 02 | Insulation Break Even Analysis | 6-10 | 98 (listing stops at AVIEW, no END) | 009 | script (R11, R19 insulation) | ok |
| 03 | Air Flow in Circular Ducts | 11-18 | 294 (no END printed) | 018 | script (examples 1, 2) | ok; 41CX model (628 bytes) |
| 04 | Air Duct Conversion | 19-24 | 122 (no END printed) | 003 | script (examples 1, 2) | ok |
| 05 | Equations of State | 25-32 | 230 | 015 | script (examples 1, 2) | known difference (example 2); 41CX model |
| 06 | Black Body Thermal Radiation | 33-39 | 170 | 009 | script (lamp example) | ok; 41CX model |
| 07 | Psychrometric Properties | 40-48 | 368 (no END printed) | 010 | script (examples 1, 2) | ROM-listing check: tool limit (12-character text); 41CX model |
| 08a | Heat Exchangers: Main Routine HEATX | 49-59 | 234 | 023 | script (counterflow example) | ok; 41CX model |
| 08b | Heat Exchangers: Parallel Flow subroutine | 60 | 35 (no END printed) | 023 | script (area 45.1494) | ok |
| 08c | Heat Exchangers: Counter Flow subroutine | 61 | 58 (no END printed) | 023 | run by the 08a script | ok |
| 08d | Heat Exchangers: Parallel-Counter Flow subroutine | 62 | 61 (no END printed) | 023 | script (area 42.2776) | ok |
| 08e | Heat Exchangers: Cross Flow subroutine | 63 | 56 (no END printed) | 023 | script (area 42.7940) | ok |
| 09 | Decibel Addition and Subtraction | 65-68 | 25 (listing stops at 10↑X, no END) | any | script (examples 1, 2) | ok |
| 10 | Temperature Conversion | 69-72 | 37 | any | script | ok |

Every program has a worked example, so none is formula-settled. The scripts plug in the printer module
(`82143a.mod`) for the programs that print (PRA): with the printer present the programs print their results and go
straight on, so the book's `[R/S]*` (needed only without a printer) is not keyed; the results are checked on the tape
(`print:` lines) or through registers.

Program 8 is five separate programs that share the global labels ACON and ECON: the controller (08a) is loaded first and
one configuration subroutine after it. Each script imports 08a and one subroutine (08c for the 08a script).

## Known differences

- 05 Equations of State, example 2 (book page 27): the book shows P=36.29; the program gives P=36.27. The listing is
  checked step by step; the printed equations evaluated independently give b=45.088, a=9.7467E7, P=36.2669, so the book's
  value is not reproduced.
- 06 Black Body Thermal Radiation (book page 35): the book shows `EbTOT=188.094`; in FIX 4 the display shows the last 12
  characters of the prompt, `bTOT=188.0938` (same value to the printed digits).
- 04 Air Duct Conversion, example 2: the book shows `b=32`; the calculator prints `b=32.00` in FIX 2.
- 09 Decibel Addition and Subtraction, example 2: the book shows `91.19dB`; step 15 is `"⊢ dB"` as printed, so the display
  is `91.19 dB` (as in example 1).
- 10 Temperature Conversion: the book shows 77 and 212 in the examples; the calculator shows 77.00 and 212.00 in FIX 2.

## Printed oddities (listings kept as printed)

- Programs 01, 02, 03, 04, 07, 09 and the configuration subroutines 08b-08e print no `.END.`; the listing ends at the foot
  of the page. The compiler adds the END. (02, 07, 09 stop mid-subroutine at AVIEW or 10↑X: the END returns.)
- 07 step 261 prints `5.2406 E8`; the same constant at step 204 prints `5.24506 E8`. Probable printed error in the
  sub-ice-point vapour-pressure constant; kept as printed (the examples are above freezing and do not reach it).
- 07 step 27 `"TWb  REL  PV"` and 10 step 05 `"F  C  R  K"`: the printed line wraps, so the spaces were counted from the
  character pitch of the scan (two spaces between the letters in both).
- 03 step 33 `762 E-7` and 06 step 27 `.171312 E-08` are written as printed.
- 05 uses the local label 00 five times (steps 14, 38, 58, 92, 100) as printed.

## Check status (`ul_41.py check hvac`)

Raw files current; scripts all pass.

- `hp41_raw_check.py` and the 12-character text `"TWb  REL  PV"` (07 step 27): the ROM lists the step truncated
  (`?TWb  REL`), one reported mismatch. The other 367 lines match.
