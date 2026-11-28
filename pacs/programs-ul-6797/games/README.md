# Games (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-games.pdf`, 72 PDF pages,
  SHA-256 `312dfd0753023785b4714531c188c4940bcd0308f6d577460579e19a420bd800`.
- Title as printed (cover): "HEWLETT-PACKARD HP-67/HP-97 Users' Library Solutions / Games".
- Back cover: "Reorder No. 00097-14013 Printed in U.S.A. 00097-90188" (no date or
  revision is printed).
- Book page N is PDF page N + 4. Table of contents on PDF page 4 (eleven programs).

Every listing is a transcription of the printed form, read from the scan; the
KEY CODE column decides what is keyed in. Where the KEY ENTRY as printed differs
from the ROM's mnemonic for the same code, the entry is kept as printed and a
`# ...` comment after the step says why.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Risk | 1-5 (5-9) | 224 | 97 | sample problem "win a standard game", page 2 (scores printed on the 97) |
| 02 | Blackjack with a Permanent Bank | 6-12 (10-16) | 224 | 97 | sample problem (two games), page 8 (cards printed on the 97) |
| 03 | Bell-Fruit (Mills Standard) | 13-18 (17-22) | 112 | 67 | sample game, page 15 (wheels keyed from the data card, page 18) |
| 04 | Turn the Die | 19-23 (23-27) | 184 | 97 | sample problems a) and b), page 20 (tape printed on the 97) |
| 05 | Word Encoder | 24-29 (28-33) | 137 | 67 | sample problem, page 25, with the word card written (`data: write`) and the book's 49 after it |
| 06 | Word Game Subroutine | 30-34 (34-38) | 90 | 67 | sample problem, page 32 (Solutions 1-9), reading the word card written by program 5 (`data: read`) |
| 07 | Hangman Word Game | 35-39 (39-43) | 87 | 67 | sample problem, page 36: program 6 merged from its card (`card:`), the word card written by program 5 and read by A (`data:`) |
| 08 | Pro Football Simulation | 40-44 (44-48) | 138 | 97 | sample problem, page 41 (data card, page 44, keyed in; gains printed on the 97) |
| 09a | Electronic Contract Bridge Score Pad (card 1) | 45-52 (49-56) | 224 | 67 | sample problem, pages 46-48 (eight hands, individual scores), both cards: the 09a script changes cards with `load:` |
| 09b | Electronic Contract Bridge Score Pad (card 2) | 45-50, 53-54 (49-54, 57-58) | 224 | 67 | run by the 09a script (`load:`), no script of its own |
| 10 | Duplicate Bridge Score with Running Totals | 55-59 (59-63) | 136 | 67 | sample problem (a round of Chicago), page 56 |
| 11 | Battleship | 60-63 (64-67) | 112 | 97 | sample problem, page 61 |

## Notes

- Printed output. Where a program prints (PRTX on the 97, a pause on the 67),
  the 97 script sets the print switch to MAN and checks the printed lines with
  `print:`; the 67 script is hand-written without them and waits out the pauses.
- Pauses. Values a program shows only in a PSE (Risk's draws, Bell-Fruit's
  symbols, Battleship's distances, Pro Football's play codes) are not checked;
  the steady display after them is. 11: the book lists the torpedoes left
  (14.00, 13.00 ...) after each shot; that value is a pause (steps 051-052) and
  the program stops on 0.00 (CLX R/S), so the scripts check 0.00 and then the
  book's count with RCL I.
- 03: step 090's KEY CODE is printed 35 61 (h CF); KEY ENTRY g X≠Y and the logic
  settle 32 61 (comment on the step). The wheels and the seed are the data card
  of page 18 (Registers table); the scripts key them in (S9 = 1 through P⇄S).
- 04: several steps of the tape are written in or retouched by hand (comments on
  the steps). Labels 2 and c are "ERROR" labels that are not in the listing. A
  user win stops on 75 N! overflowing (9.999999999 99) before its PRTX; R/S goes
  on and prints it, as on the book's tape.
- 05, 06, 07: word cards, as the book makes and uses them. The 06 and 07
  scripts run the Word Encoder sample (program 5, `load:`) in the same
  calculator; its f a stops on Crd and `data: write words` feeds a blank card,
  which the ROM writes before the program goes on to its initialization (49).
  The next listing is keyed in (`load:`), the program's A enters the
  subroutine's pause loop, and `data: read words` reads the card there (the
  loop's MERGE); the read works at any point of the loop (tried 1-6 s after A).
  06's calling program A (3 STO 8 GSB 3 RTN) is keyed from the keyboard.
- 07: the subroutine (program 6) is merged after step 087 with GTO . 087, MERGE
  and a card written by a second calculator (`card:`), as the book instructs.
  GTO (i) at step 053 jumps back 23 steps (I = -23).
- 08: the data card (page 44) is a register tape in FIX 3; the play codes
  G3.G2G1 have three decimals, so the tape is exact. R0's last digits are
  written in by hand (.5284163).
- 09: two cards, both "67 Program Listing" forms with HP-67 codes; the 09a
  script runs card 1 (f a), changes to card 2 for each set of hands and back to
  card 1 for A (rubber score) and E/B (individual scores), with `load:`. Keying
  a listing in resets the display to FIX 2 (a card read keeps the card's FIX 5),
  so the scripts key FIX 5 again after each load. After a hand with a side
  vulnerable the display alternates in a PSE loop; those hands are checked by
  their printed (97) above-line score and the loop is stopped with R/S.
  09a step 030's middle code is blotted (35 51, SF 2, settled from KEY ENTRY);
  step 119's KEY CODE is printed 35 39, settled as 35 34 (RCI) from KEY ENTRY
  and the same step at 128, 166 ... (comments on the steps). Label 5 appears
  twice in 09a and label 3 twice in 09b, as printed.
- 10: step 116's middle code is retouched; 25 (LBL) as at steps 120 and 129.

LOOK notes (the KEY ENTRY as printed differs from the ROM's mnemonic; each has a
comment on its step and stands as printed):

- 09b step 008: "X≤Y?" printed with code 31 71 (f x<0). Card 1 has the same
  "they"-format routine with RCL4 X<0? 31 71 (steps 028-029); the code is keyed.

## Label cards

`labels.cards` holds the hand-labelled A-E cards drawn on the User Instructions pages (format in
`../README.md`). Drawings, PDF pages: 01 p. 7, 02 p. 13, 03 p. 21, 04 p. 25, 05 p. 30, 06 p. 37, 07 p. 41,
08 p. 46, 09a p. 53, 09b p. 54, 10 p. 61, 11 p. 66. Programs 02, 04-07 and 09a/09b are hand-lettered.

- Program 05 draws a second card on PDF page 31: blank (no title, no labels), so it is not a block of its own.
- The detector found no drawing for 09a and 09b: the two cards are drawn at the top of the "User
  Instructions a" and "User Instructions b" pages (PDF 53 and 54) with a lower outline; found by looking.
- Program 06 labels no key (title only). Card 09b also carries four lines of notes (key-by-key hints) not
  tied to a key; they are quoted in a # comment of the block.
- No LOOK cells. Every program has a drawing.
