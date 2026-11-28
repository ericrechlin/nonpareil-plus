# HP-41 Users' Library Solutions: Fluid Dynamics and Hydraulics

- Manual: `pacs/manuals-ul-41/hp41-ul-fluid-en.pdf`, SHA-256
  `a79bc7e8286806c2334934b22e1f8ef0a4e36e41fcfc6430b21b82bbd34efbab` (92 PDF pages, a scan; the text layer is OCR).
- Title as printed: "FLUID DYNAMICS AND HYDRAULICS" (HP-41 Users' Library Solutions).
- Part number and date as printed (back cover): 00041-90139 Rev. F 1/84.
- Book page n is PDF page n + 4. Contents: 10 programs. Entry 6 needs an extra memory module (the example is run on a 41CX).

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Conduit Flow | 1-9 | 165 | 015 | script (heat exchanger) | ok |
| 02 | Flow with a Free Surface | 10-17 | 183 | 007 | script (Q and K) | ok; 41CX (323 bytes) |
| 03 | Pipe Slide-Rule | 18-25 | 218 | 013 | script (D/d and V) | ok; 41CX (335 bytes) |
| 04 | Forces at Bends and Fittings | 26-31 | 50 | 002 | script (water deck gun) | ok |
| 05 | Valve Sizing | 32-38 | 118 | 004 | script (gas valve) | ok |
| 06 | Pipe Network Analysis | 39-52 | 239 | 023 (book: 7 + loops + 2 x pipes) | script (two loops, 7 pipes, pressure drops) | ok; 41CX; printer module named (PRX is only reached with flag 55 set) |
| 07 | Restriction Metering Orifice Calculations | 53-60 | 202 | 011 | script (nitrogen orifice) | ok; 41CX (319 bytes) |
| 08 | Energy Equation for Steady Flow | 61-66 | 71 | 013 | script (turbine head) | ok |
| 09 | Compressible Flow in Variable Area Ducts | 67-74 | 138 | 009 | script (K = 1.4, A/A* = 1.5) | ok |
| 10 | Flood Routing and Hydrographs | 75-90 | 192 | 009 | script (SCS hydrograph and routing, with the printer) | ok; 41CX (356 bytes) |

All ten programs have a worked example, so none is formula-settled. `ul_41.py check fluid` is clean: raw files current,
the ROM lists every program back as its listing, the keyed compile agrees, all scripts pass.

## Known differences

None: every example gives the book's values.

## Script notes

- 06 and 07 iterate for a long time; the scripts use `wait:` (120 s) so the check sees the finished display. 06 also names the printer
  module because the listing has `PRX` (step 168).
- 08 final display: the book shows `HT HEAD=364.00`; the 12-cell display holds the last 12 characters, `T HEAD=364.00`, and the script expects that.
- 07: the book prints `d=.585`; the calculator shows `d=0.585`. `HM=209.` agrees.
- 10: the example needs the printer (the book says so). The script prints with `82143a.mod`, checks the tape from `T=0.00` to
  `OUT=86.00` at T = 1.50 (the book prints T=0.00, 0.25, 1.25, 1.50 explicitly; the other lines are what the program prints) and then stops it.

## Printed oddities (listings kept as printed)

- 03 step 174 is `GTO 17`; the program has no `LBL 17` (labels 00, 01, 02, 04, 05, 09, 10, 11, 12, 14, 15, 20, A, B). It is
  only reached for a D/d value between about 82 percent and 100 percent on the second pass; the worked example does not take it.
- 06 step 19 prints `"PIPE NO ?"` and step 36 `"NO. OF PIPES?"`; the book's example display reads `PIPE NO. ?` and `NO. OF PIPES ?`.
  The listing follows the tape (no period after NO, no space before the ? of PIPES), and the script expects what the calculator shows.
- 10 and 09: the tape prints `"TIME, PEAK Q?"` (10 step 08) and `"GUESS FOR M?"` (09 step 27) with no space before the question mark;
  the book's example displays show `TIME, PEAK Q ?` and `GUESS FOR M ?`. Listings follow the tape.
- 09 steps 93, 97, 122 and 128: the tape glyph after `T/T` and `P/P` is a lower-case `a` (`"T/Ta"`, `"P/Pa ?"`); the book's example displays
  read `T/To` and `P/Po`. Listed as printed (lower-case a), so the calculator shows `T/Ta=0.9643`; the script expects that. If the program
  was really typed with an `o`, only these four text bytes differ.
- 01 and 03 end with `END`, the others with `.END.`, as printed.
- 04 prints the angle sign in `"⊢∡"`; written `\x0D` as in the other books.
