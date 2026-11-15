# HP-25 Applications Programs AP45-AP55: check against the printed book

Book: HP-25 Applications Programs 00025-90011 Rev. E 7/76 (/tmp/np-teenix-15b/manuals/hp25-apps-en.pdf), PDF page = book page + 4.
Listings were compared step by step (step number and CODE column) against page images rendered at 110 dpi.
Each script was run alone in a fresh temp dir with np-program-loader-test. Every listing "Loaded and verified" with the expected step count.
The only FAIL line in each run was the generic "only 1 handbook programs found" line, which comes from the one-program temp dir.

## How the scripts key things (applies to all)
- The book's `f PRGM` (CLEAR PRGM, which goes to step 00 in RUN mode) is keyed `f #32`. `PRGM` is not a key legend in the 25 keymap.
- `f REG` (CLEAR REG) is keyed `f #33`, `g 1/x` is `g #22`, `g ->H` is `g 0`, g ABS is `g 3`, and FIX n is `f #11 n`.
- The book's up-arrow key is ENTER.
- In a script, a key pressed while the program is still running halts it. The first AP45 run showed this: a value keyed after a mid-line R/S gave wrong results.
  - So every R/S whose result is not printed is on its own `keys:` line followed by `wait:`.
  - A `wait:` also follows any check the program can reach before it actually stops.
  - This changes the timing only. No printed key or value was changed.

## Results

| Program | Book pages (PDF) | Listing vs book | Examples | Notes |
|---|---|---|---|---|
| AP45 Field Angle Traverse | listing 131, instr/example 132-133 (135-137) | identical, 47/47 | PASS 11/11 | FIX 3 / FIX 2 keyed for 3-decimal coordinates; area sign dropped with ABS (see below) |
| AP46 Area by Double Meridian Distance | 134-135 (138-139) | identical, 38 steps; printed step 39 GTO 00 (13 00) = blank memory, not in our file | PASS 1/1 | inputs read from the figure |
| AP47 Inverse from Coordinates | 136-137 (140-141) | identical, 49/49 | PASS 2/2 | FIX 3 / FIX 1 keyed; area sign dropped with ABS |
| AP48 Coordinate Translation and Rotation | 140-142 (144-146) | identical, 18 steps; printed 19 GTO 00 = blank | PASS 4/4 | |
| AP49 Triangle B, b, c | 143-145 (147-149) | identical, 39/39 | PASS 8/8 | both solutions |
| AP50 Triangle a, b, c | 146-148 (150-152) | identical, 49/49 | PASS 5/5 | extra check of the area-only path (GTO 29) against the same printed area |
| AP51 Triangle a, A, C | 149-151 (153-155) | identical, 32 steps; printed 33 GTO 00 = blank | PASS 4/4 | our title says "a, A, c"; the book says "a, A, C" (C is an angle) |
| AP52 Triangle a, b, C | 152-154 (156-158) | identical, 40 steps; printed 41 GTO 00 = blank | PASS 5/5 | extra area-only check (GTO 33) |
| AP53 Triangle a, B, C | 155-157 (159-161) | identical, 39 steps; printed 40 GTO 00 = blank | PASS 5/5 | B, C converted with g ->H as the book says; extra area-only check (GTO 25) |
| AP54 Hyperbolic Functions | 158-159 (162-163) | identical, 23 steps; printed 24 GTO 00 = blank | PASS 6/6 | |
| AP55 Inverse Hyperbolic Functions | 160-161 (164-165) | identical, 30 steps; printed 31 GTO 00 = blank | PASS 6/6 | |

All 11 listings match the printed CODE column at every step. There are no keycode differences.

## Details and anything unusual

### AP45
- Book page 133 example: Solution keystrokes and results for N2/E2, N3/E3, N4/E4, the closing N1/E1, Sum H Dist 667.144 and Area 26590.68. All match.
- The book prints the coordinates with 3 decimals but gives no format keys, so `f FIX 3` (display only) is keyed after the 0.00 check and `f FIX 2` before the area.
- Instruction step 8 says "Display area for closed traverse (ignore sign)".
  - In the emulator, RCL 4 shows -26590.68.
  - The script keys g ABS, then checks the printed 26590.68.

### AP46
- Only the final area is printed in the book (20937.44 sq. ft.).
- The course data were read from the figure on page 135 at 250 dpi, in this order:
  - 1-2: S 51°06'56" W, 199.123, quadrant 3
  - 2-3: S 13°29'44" E, 128.550, quadrant 2
  - 3-4: N 63°26'06" E, 111.803, quadrant 1
  - 4-1: N 7°07'30" E, 201.556, quadrant 1
- The quadrant codes come from the book's note (NE 1, SE 2, SW 3, NW 4).
- The intermediate outputs (bearing in decimal degrees, Az D.MS) are not printed, so they are not checked.

### AP47
- The coordinates were read from the figure on page 137: 1 (N 100, E 200), 2 (150, 300), 3 (350, 325), 4 (225, 170), then back to 1.
- The bearing step (R/S, then R↓) is done for every course, because the area accumulates on that path.
- Printed results:
  - "Total distance inversed = 641.033": checked in FIX 3.
  - "Area = 20937.5 Sq. ft.": checked in FIX 1, with g ABS because the instruction says "ignore the sign". RCL 4 shows -20937.5.
  - The FIX modes were chosen to match the printed digit counts. The book gives no format keys.
- The exact shoelace area for these coordinates is also 20937.5.
- Per-course H Dist and bearing are not printed, so they are not checked.
- The AP47 figure labels course 4-1 "S 13°29'45" E", while the AP46 figure says 44". This is irrelevant here because AP47 takes coordinates.

### AP50, AP52, AP53
- Each also runs instruction step 4 (area only: GTO 29, GTO 33 and GTO 25) on the same triangle. The result is compared with the same printed Area.
- The book shows no separate example for that path.

### AP51
- Keycodes are identical.
- Our file's title is "Triangle Solutions and Areas: a, A, c". The printed heading is "TRIANGLE SOLUTION a, A, C", and register R3 = C is an angle. The listing file was not edited.

### Trailing GTO 00 steps
- AP46, AP48 and AP51 to AP55 end with a printed GTO 00 (13 00). That is the same as cleared memory, so it is correctly absent from our files.
- The programs stop at step 00 as the book intends, and the examples confirm this.

### No-digit-count fudging
- No printed expected value was changed.
- Every check compares the exact printed string. The display format was set with FIX where the book prints a non-FIX-2 digit count (AP45 and AP47 only).

## Scripts
/tmp/np-teenix-15b/scripts/hp25/HP25-AP45.script ... HP25-AP55.script
