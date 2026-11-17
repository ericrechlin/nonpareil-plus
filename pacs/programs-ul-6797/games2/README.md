# Games of Chance (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-games2.pdf`, 64 PDF pages,
  SHA-256 `f8e147b71a796263854b3ee1c8e0a5d4cd7a9e1bdf3602bc6c0f8d5cd28f3dda`.
- Title as printed (cover): "HP-67 HP-97 Users' Library Solutions / Games of Chance".
- Back cover: "Reorder No. 00097-14038 Printed in U.S.A. 00097-90213 Revision C 1-78".
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. Where the KEY ENTRY as printed differs
from the ROM's mnemonic for the same code, the entry is kept as printed and a
`# ...` comment after the step says why (see the LOOK notes below).

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Craps | 1-5 (5-9) | 128 | 97 | sample problem, page 2 |
| 02 | Twenty-six and Thirty-six | 6-12 (10-16) | 193 | 97 | Twenty-six, page 7 (the 13 rolls printed on the 97); Thirty-six 1)-3), pages 8-9, on the 97 only (see notes) |
| 03 | Chuck-a-Luck Dice Game | 13-16 (17-20) | 77 | 97 | sample problem 1)-9), page 14 |
| 04 | Parapar | 17-22 (21-26) | 172 | 97 | sample problems 1-2, pages 18-19 (rolls printed on the 97) |
| 05 | Pig | 23-27 (27-31) | 99 | 97 | sample game, page 24 (the *** values printed on the 97) |
| 06 | Big Six | 28-33 (32-37) | 113 | 97 | FAILING: sample problems 1)-4), pages 29-30, pass; the book's display after the seed (3.657891000-01) is not what FIX 2 shows (0.37) |
| 07 | Roulette Game | 34-38 (38-42) | 203 | 67 | sample problems 1)-2), page 35 (win/loss printed on the 97) |
| 08a | Dog Races (card 1) | 39-45 (43-49) | 224 | 97 | sample race, page 42 (tables A-F and the race chart), both cards: the 08a script loads card 2 (`load:`) |
| 08b | Dog Races (card 2) | 39-47 (43-46, 50-51) | 224 | 97 | run by the 08a script (`load:`), no script of its own |
| 09 | Horse Race | 48-52 (52-56) | 224 | 67 | sample problem, page 49 (payoffs printed on the 97) |
| 10 | Blackjack Betting | 53-56 (57-60) | 49 | 67 | sample problem, page 54 |

## Notes

- Printed output. Where a program prints (PRTX on the 97, a pause on the 67),
  the 97 script sets the print switch to MAN and checks the printed lines with
  `print:`; the 67 script is hand-written without them and checks the displays.
  The printer writes numbers in the display format: the book's Dog Races
  tables (5.10, 29.40 ...) are checked as printed in DSP 1 (`5.1`, `29.4`).
- Long runs. Twenty-six (130 throws), Parapar, Dog Races and Horse Race
  ("90-120 seconds") run for minutes of calculator time; the scripts `wait:`
  before checking the final display.
- 02 Thirty-six: the running sum flashes in a PSE loop and CHS or CLX keyed
  during a pause is taken as data. The 97 script holds the key (`stop:`) and
  waits 0.7 s between presses so that each one lands in the next pause (any
  wait from 0.4 to 1.0 s works). On the emulated 67 no fixed wait put every
  press inside a pause (a press outside it halts the program), so the 67
  script runs Twenty-six only.
- 03: the KEY CODE of step 071 is printed 35 04 (STO 4); KEY ENTRY RCL 4, the
  comment "display winnings" and the example settle it as 36 04 (comment on
  the step).
- 04: the last digit of step 003's code is faded; KEY ENTRY ST-8 and the
  comment settle 35 -45 08.
- 06: the wheel is the book's data card (page 29); the scripts key it in
  (R0-R9, S0-S7 through P⇄S, 10 in RD). R54 is printed with ten digits
  (1364444226) where three 3-digit combinations are expected; it is keyed as
  printed and no example draws from it. The book shows 3.657891000-01 after
  `.3657891 E` (as an SCI 9 display would); the form's SET STATUS is FIX 2
  and E is just STO E, so both calculators show 0.37: left as printed, failing.
  The four games (totals -1.00, -3.00, -2.00, -2.00) pass.
- 07: labels 0, 4 and 7 each occur twice, as printed (the label search runs
  forward from the current step). Step 153 is printed "f F? Ø" with code
  31 71 00, which would be two steps (f x<0, 0); settled as h F? 0 (35 71 00),
  the same GSB 7 / F? 0 / GTO pattern as step 118 (comment on the step). The
  account number is keyed during the PSE PSE after C (the book's "IMPORTANT"
  note); the scripts wait 5 s (67) and 1 s (97) to land in that window.
- 08: two cards, two 224-step listings, both "67 Program Listing" with HP-97
  key codes; the 08a script runs card 1 (odds, tips, countdown), then loads
  card 2 (`load:`, registers kept) for the race and the payoffs. The forms'
  comments say how to adapt the listing to the 97 (delete PSE steps, add
  f -x-); the listings are kept as printed.
- 09: the hand-written form writes shifted keys without their prefix (π, CF 0,
  P⇄S ...) and GSB a / c / d as the bare label (a, c, d); KEY ENTRY is as
  printed.
- 10: low cards are counted by the built-in Σ+ key (n in S9).

LOOK notes (the KEY ENTRY spelling differs from the ROM's printer mnemonic;
each has a comment on its step and stands as printed):

- 03 steps 004, 061: "f LASTX" (ROM LSTX).
- 09 steps 015, 017: "CL REG" (CLRG); 024, 040, 078, 092, 198: "h (STI)" (STOI);
  043, 108, 117, 124: "h (RCI)" (RCLI); 026, 086: "a" (GSBa); 141-192: "c" / "d"
  (GSBc / GSBd).
