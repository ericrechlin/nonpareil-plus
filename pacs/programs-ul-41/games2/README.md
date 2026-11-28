# HP-41 Users' Library Solutions: Games II

- Manual: `pacs/manuals-ul-41/hp41-ul-games2-en.pdf`, SHA-256
  `81fd3389aea413d738ca285a3727b6cfedf6ed5b02fa960d23d0e7432861847b` (172 PDF pages, a scan; the text layer is OCR).
- Title as printed: "HEWLETT-PACKARD HP-41 USERS' LIBRARY SOLUTIONS Games II".
- Part number and date as printed (back cover): 00041-90443 Rev. B 6/83.
- Contents: 7 items, 10 programs (entry 2 holds MCHESS and two versions of the print routine P; entry 3 holds PINBALL and the
  appendix utility DTXR/W). Book pages are the printed page numbers; PDF pages 123-171 are quick-reference card layouts,
  not programs.
- The book says the programs need three memory modules (entries 1: four; entries 2, 7: a card reader).

| NN | Program | Book pages (PDF) | Steps | Bytes | SIZE | Verified by | Status |
|----|---------|------------------|-------|-------|------|-------------|--------|
| 01 | CAVES, The Caves | 1-19 (9-23) | 578 | 1703 | 076 | sample problem (seed .741), steady cave prompts | script-checked (one book misprint, see below) |
| 02a | MCHESS, 5 X 5 Chess | 20-36 (24-40) | 532 | 972 | 097 | start-up prompts only | ok; bytes agree with the book's 972 |
| 02b | P, print board (HP-82143A) | 36 (40) | 41 | 80 | (097) | no keyed example (picture output); runs to the documented X | ok; bytes agree with the book's 80 |
| 02c | P, print board (HP-82162A) | 36 (40) | 42 | 82 | (097) | no keyed example (picture output); runs to the documented X | ok; bytes agree with the book's 82 |
| 03a | WIZARD, Pinball | 37-54 (41-58) | 539 | 1000 | 064 | credit and player prompts | ok |
| 03b | DTXR/W, data card utility (Appendix C) | 47 (51) | 25 | 108 | (064) | first display only (card I/O) | ok; with 03a the bytes agree with the book's 1108 |
| 04 | TRUCK | 55-70 (59-74) | 676 | 1640 | 019 | sample problem (seed .987654321, route 89, speed 55), first prompts | script not runnable by `check` (too large to import, see below); bytes agree with the book's 1640 |
| 05 | FLIPO | 71-90 (75-94) | 613 | 1071 | 103 | sample game, plays 1-13 | ok; bytes agree with the book's 1071 |
| 06 | CC, Code Crack | 91-97 (95-101) | 142 | 269 | 024 | both sample games | ok; bytes agree with the book's 269 |
| 07 | ADV, Adventure | 98-118 (102-122) | 564 | 1116 | 096 | one hand-keyed room, first display of the sample (the data cards cannot be fed) | listing check reports the four `"^N"` label lines (tool gap, see below); bytes agree with the book's 1116 |

The byte totals the book prints in its status boxes are an independent check of the transcription (a missing or extra step,
a wrong operand length, a wrong number of characters in a text line changes the total). Where a text line's trailing or
inner spaces cannot be seen on the tape, the total settled them: Flipo steps 546 and 554 (two spaces), Adventure steps 78
(four spaces) and 81 (two spaces).

## Notes on the listings

- The up-arrow glyph in the global label `"↑"` (Caves steps 63, 66, 161) is printed as the character 5E. The compiler
  cannot encode the glyph in a label name (`UnicodeEncodeError` in `compile_line`), and `\x5E` is taken literally in a label
  name, so the listing writes `^` (the same byte). `ul_41.py check` then reports the three lines because the ROM shows the
  character as `?` where the checker expects `^`: this is a tool gap, not a transcription difference. The Adventure labels
  `"↑N"` etc. (steps 206, 209, 212, 215) are written `"^N"`, `"^S"`, `"^E"`, `"^W"` for the same reason; `ul_41.py check`
  reports those four lines too.
- The listings use local labels more than once (Chess `LBL 12`, `13`, `00`, `01`; Adventure `LBL 00`, `01`, `02`): this is as
  printed, the 41 takes the next one found going forward.
- Pinball WIZARD step 10 (`LBL a`) and Truck step 8 are lower-case local labels, Flipo step 111 is lower-case text (`"Hdc="`).
- The last step prints `.END.` (Chess P 82162A prints `END`, written as such).
- Wrapped tape lines: the tape prints 8 characters after the opening quote. A closing quote alone on the next line means the
  line was full (so a trailing space is possible and was read from the position of the quote). Caves steps 518 and 520
  (`"⊢WATER "`, `"⊢KNIFE "`) and Truck step 432 (`"CLOSED "`) are read this way; Caves steps 183, 260, 274, 371 and 388 have no
  trailing space (their print line is full). The Caves total (1703 bytes) cannot confirm this: the book gives only
  "243 program registers" (1703 bytes needs 244 registers if the END is counted, 243 if it is not).
- Caves step 154 is `"⊢* "` (a space after the star, as the following `"⊢, "` steps): the cave prompt is `0* 1, 3, 5`, the
  book prints it without the spaces.

## Known differences and tool gaps

- Caves and Truck (1703 and 1640 bytes) import only with a smaller SIZE: the Caves script keys SIZE 070, imports, then keys
  SIZE 076 (the book's value); Truck keys SIZE 019 before the import. Both scripts run in `ul_41.py check`.
- Caves: the display shows `0* 1, 3, 5` for the book's `0* 1,3,5` (the text steps 154-158 carry spaces); the 16-character
  prompt `5* LT/RT, 45, 10` shows as its last 12 characters. The book prints `30* 29,31,27` (page 9); the calculator shows
  `30* 29, 31, 37`, and the book's next input (37) is that neighbour, so 27 is a book misprint (KNOWN DIFFERENCE, the script
  expects 37). The script waits after each R/S, since the AVIEW/PSE messages between prompts run for seconds.
- Truck: only the start-up prompts (SEED ?, ROUTE ?, SPEED ?, CH. SPEED/RT.?) are keyed; the rest of the sample run is random.
- Chess: the sample game needs the two-track data card (R18-R49, read by RDTAX), and the book's `SET SIZE 097` display is
  `SET SIZE 97` in the listing (step 5). Only the start-up prompts are keyed.
- Pinball (WIZARD): the displays show the radix point after a number (`1. CREDIT`, `PLAYERS =1.`), where the book prints
  `1 CREDIT` and `PLAYERS = 1`; flag 29 is set at power-on and the program never clears it for these displays. A digit key is
  pressed before the first `XEQ C` because the first key typed over the title message is otherwise lost.
- Flipo: the same radix point (`1. B65.01 W?`), and the book writes `YOU 1ST? <D>` where the program shows `YOU 1ST?<D>`.
