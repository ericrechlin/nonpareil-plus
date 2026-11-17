# HP-41 Users' Library Solutions: Time Module Solutions I

- Manual: `pacs/manuals-ul-41/hp41-ul-time-en.pdf`
- SHA-256: `a801545587ce14b870f21b0b9bab769d13a83bec0fb67d900c3fd48809948047`
- Title: Time Module Solutions I, for the HP 82182A Time Module (HP-41 Users' Library). Part number as printed on the
  back cover: 00041-90395, "Printed in U.S.A."; no date or revision is printed.
- Book page n is PDF page n + 4. PDF pages 90-122 are notes, the bar code pages and advertisements.
- Time-module scripts use `module: TIME.MOD` on the 41CV (02, 08). Programs over about 300 bytes, or that use Extended
  Functions, run on the 41CX, which has the Time module and Extended Functions built in (a `module: TIME.MOD` line cannot
  be plugged there), so those scripts have no `module:` line (06 plugs the printer for PRA).
- The emulated Time module clock is deterministic. Where the book's answer depends on the time of day, the script sets the
  clock (SETIME, SETDATE) and, for 04, makes the elapsed time match the book's. Seconds in `=>` values follow the emulated clock.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Appointment Calendar "APPT" | 1-14 | 321 | 7n + 7 (049 in the example) | script (January 1983 week, calendar output) | ok; bytes 605 as printed |
| 01b | LOAD / STORE, cassette version | 14 | 47 | | none | NOT built: see Tool gaps (`.lst.hold`, transcription only) |
| 01c | LOAD / STORE, X Function/Memory version | 14 | 32 | | none (imported in the 01 script) | ok; bytes 73 as printed |
| 01d | LOAD / STORE, card reader version | 14 | 8 | | none (listing readback only) | ok; bytes 27 as printed |
| 02 | World Time Converter "WTIME" | 15-19 | 93 | 003 | script (Corvallis / Singapore) | ok; bytes 180, book prints 201 (below) |
| 02b | CORV / SING sample cities | 16 | 9 | | in the 02 script | the book's numbered list, keyed by the user |
| 03 | Exercise Monitor "RUN" | 20-30 | 260 | markers + splits + 19 (026) | script (10 km in 6 minutes, pulse, REPLAY) | ok; one known difference; bytes 528 as printed |
| 04a | Automobile Trip Computer: "CAL" | 31-44 | 117 | 032 | in the 04 script | ok; bytes 237 as printed |
| 04b | Automobile Trip Computer: "TRIP" | 31-47 | 261 | 032 | script (trip, required speed, ETA, calibration) | ok; known differences; bytes 575 as printed |
| 05 | Four-Channel Controller "4CON" | 48-61 | 251 | 042 | script (examples 1 and 3) | ok; bytes 469, book prints 470 (below) |
| 06 | Logbook "$TIME" | 62-72 | 205 | 003 | script (file creation, [B] [b] [C], printout) | ok; ROM-listing check: tool gap on INSREC; bytes 381 as printed |
| 07a | "Playback" Programmable Timer "PB" | 73-83 | 275 | n * 4 + 11 (031) | script (five exercises, recall, [E]) | ok; known differences; bytes 538 as printed |
| 07b | "FASTP" (example program) | 75 | 24 | | in the 07 script | ok |
| 08 | Random Seed Generator "RZ" | 84-85 | 26 | 000 | none (no example, no formula) | listing readback only |

Programs 01 through 08 all print a worked example except 08, which has none and no printed equation (the seed comes from the
clock), so it is not formula-settled and has no checked result; it has no script; the readback check plugs in the modules so that the
ROM-listing check plugs in the Time module (the check takes modules from scripts).

## Known differences and printed oddities

- 03, register numbers: the book's data-register table and the example list the distance-marker intervals in R19-R24
  (0.003600 ... 0.060000) and the loop control in R18. The listing as printed stores the first distance with
  `17 ST+ 13` (steps 33-37) and uses R17 for the loop (steps 58 and 256), so the six intervals are in R18-R23. The values are
  the book's; the script reads R18-R23.
- 04, chime: the book keys .05 (a 5-minute chime). A chime due at exactly 25 minutes lands on the key presses of the
  ETA step, so the script keys .07. The ETA 5:25 PM is the book's.
- 04, display text: the book's example prints `ARRIVE/HMS?`, `GEAR`, `SPEED`, `1K RPM, 4=21.7`; the calculator shows
  `ARRIVE HMS?` (the tape breaks the text after `ARRIVE` in column 11 of 12, so a space), `GEAR?`, `SPEED?` and
  `1K RPM, 4.=21.7` (FIX 0 shows the gear digit with its radix mark). INDIC=50.8, SPEED=58.5, S/COREX=1.08X and REQ SPD=57.5
  are the book's values.
- 05, example 1: the book prints the first value as `80.0`; the calculator shows `80.000000`. The elapsed times
  (book 00:01:45.41 and 00:31:50.41, marked as approximate) depend on how long the example takes and are not checked.
  Example 2 (the HP-IL voltmeter program "V" run by a control alarm) needs an HP-IL loop and is not scripted. The
  page-68 routine "PA" (print the whole ASCII file, 12 steps) in the Logbook example is printed as a numbered list, not a tape,
  and was not transcribed.
- 05, bytes: the status page prints 470 total program bytes; the listing as transcribed compiles to 469. Every other program
  that prints a byte count compiles to exactly that count, so one byte in 05 is unsettled (a text with one more blank is the
  likeliest). The listing was re-read at 250 dpi (steps 17, 51, 59, 227-229) and kept as read.
- 02, bytes: the status page prints 201 total program bytes; the 93 printed steps compile to 180 bytes. The 21-byte gap is
  not explained by the printed steps (they run 01-93 with no gap) and the CORV/SING routines compile to 49 bytes.
- 06, times: the book prints 01:05:00.00 and 03:00:00.0 for the stopped accounts and a total of 04:04:21; the script uses
  the emulated clock's own values (01:00:38.03, 03:00:20.98, 4.0344) and the printout lines (name, code, remarks, date and
  time records, `========`, total). The book's "FILE NAME?" prompt is `FL NAME?` in the listing (step 199).
- 07, display text: the time line prints as `HMS= 00:01:00` (step 140 is `"HMS= "`; the book's example shows `HMS=00:01:00`).
  For step 4 the book shows `TN=0/00:00:10`; the calculator shows `TN 7/00:00:10` (the tone keyed for that step).
  The timed playback itself (the [R/S] run after [E]) is not scripted; [E] twice gives AUTO as the book describes.
- 01: long messages show their last 12 characters on the 41's display (`H WITH JIM B.`, `HDAY PRESENT`, ...).
- Text wrapping: the 82143A wraps at 12 columns; a text split over two lines is written joined, with the break decided by the
  column (a blank in column 12 is a space). The `↑↑` in alarm names (03, 04, 05, 07) is two ^ characters (byte 5E).
- 06 has two `LBL 04` (steps 173 and 176) as printed; the listing is a deliberate trick (`XEQ 04` twice, then falls into the second).
- 04, 06, 07 and 08 end with `.END.`; 01, 02 and 03, 05 end with `END`.
- Bar codes (PDF pages 91 and 123) are not transcribed.

## Tool gaps found (not fixed; tools/ and tests/ are shared)

1. HP-IL functions are not in `tools/hp41_xrom_names.tsv` (no `hpil` set), so the cassette LOAD/STORE (01b: SEEKR, READRX, READR,
   WRTRX, CREATE) cannot be compiled. The transcription is in `01b Appointment Calendar Load Store Cassette.lst.hold`
   (47 steps, book byte count 105); `.lst.hold` keeps it out of `build` and `check`.
2. INSREC has two rows in the name table (`extfuns 0 38` and `extfuns 25 25`; also in `cx`); the compiler takes XROM 0,38, which
   is NONEXISTENT on the calculator and made the Logbook [B] example stop. 06 writes `XROM 25,25` for INSREC (steps 70, 88, 102, 105),
   which the ROM shows as INSREC, so `ul_41.py check` reports those four lines (and nothing else).
3. `ul_41.py check` plugs modules only from a script, so a program without a script is checked with no module (every module
   function mismatches). 01d and 08 therefore have no script (`ul_41.py check` plugs in the printer, Extended Functions, card reader and Time modules for a program without one), and 01c is imported by the 01 script.
4. On the 41CX a `module: TIME.MOD` line cannot be plugged (the module is built in).
