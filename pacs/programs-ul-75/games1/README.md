# Games I (HP-75 Users' Library Solutions)

- Scan: https://literature.hpcalc.org/community/hp75-ul-games1-en.pdf
  (item https://literature.hpcalc.org/items/1078), 60 PDF pages, 21,144,675 bytes,
  SHA-256 `820bb9b9be049e8aeabbab65e733290fb97f20deabb3dfdf844872e03416b9b2`.
- Title as printed (cover): "HP-75 Users' Library Solutions / Games I".
- Back cover: "00075-90065 Printed in U.S.A.", reorder no. 00075-13006; undated. Every
  listing reads "Revision 11/01/82".
- Book page N is PDF page N + 6. Table of contents on PDF page 5.
- Author of all five programs, as the table of contents prints it: Dennis Corliss.

The listings are printed by an HP-75 printer, 35 characters a line; each was
read from the scan by eye and its spacing counted cell by cell on the page image.
The text layer of PDF pages 18 and 55 is upside down, but the pages themselves are
listing pages (Adventure lines 2190-2530; Word Scramble lines 1160-1180).

| NN | Title | File | Listing book pages (PDF) | Lines | Verification |
|----|-------|------|--------------------------|-------|--------------|
| 01 | Adventure | VENTURE | 5-13 (11-19) | 263 | user instructions steps 2-3, page 2 (no sample game): banner and "Waking up monsters !!!" only; see below |
| 01 | Adventure: data file ADVFILE | ADVFILE | 14-15 (20-21) | 59 | type-in and read-back only (a data file, no example) |
| 02 | Rocket Lander | LANDER | 20-23 (26-29) | 133 | user instructions steps 1-9, pages 17-18 (no sample play): all four endings, max-burn refusal, Jupiter, END OF GAME; random new conditions: labels only |
| 03 | Echo | ECHO | 27-29 (33-35) | 97 | user instructions steps 1-5, page 25 (no sample play): easy, medium and hard games to END OF GAME; key choices rely on the emulator's repeatable RND |
| 04 | Blackjack | BLACKJ | 36-42 (42-48) | 300 | user instructions, pages 31-33 (no sample game): refused bets, quit with $200, play again; one hand on the emulator's repeatable deal |
| 05 | Word Scramble | SCRAMBLE | 46-49 (52-55) | 118 | user instructions, page 44 (no sample game): 5 wrong answers, continue, Medium; one right answer on the emulator's repeatable word and time; end |

The book prints no sample game for any program; each example follows the user
instructions. The file names come from each listing's first line (`10 ! VENTURE`,
`! LANDER`, `! ECHO`, `! BLACKJ`); the book never names Word Scramble's file, so
SCRAMBLE was chosen (from `10 ! SCRAMBLE - unscramble the`). ADVFILE is named by the
book (instructions, notes and line 2190).

## Randomness

Every example runs on a freshly cold-started HP-75 with the same clock, and RND repeated exactly from run to run (two or more full runs gave
identical traces for Rocket Lander, Echo, Blackjack and Word Scramble), even after
RANDOMIZE. The examples check everything that does not depend on the random
numbers (banners, prompts, rules, refusals, endings). Where they go further they
rely on that repeatable sequence, and the script says so:

- **Rocket Lander:** the burns are typed, so each game is fixed; only the random
  "new conditions" (lines 1190-1200) are checked by their labels alone.
- **Echo:** the keys pressed (`key: 49`-`56`, the digits 1-8) answer the notes the
  emulator plays; on a real HP-75 the notes differ. The bells and the random praise
  message are not checked.
- **Blackjack:** the one hand played (T 9 = 19, player loses $20) is the
  emulator's repeatable deal. The dealer-natural branch (the only KEY$), split and
  double are not run.
- **Word Scramble:** the right answer (ANSWER, the sixth word) comes from the
  emulator's repeatable words. The solution time, and the score made from it, are
  checked by their wording only: they depend on where a second falls while the
  answer is typed.

## Adventure

Adventure is two files: the program VENTURE and its data file ADVFILE, which the
book lists as DATA lines (record N = line N) and which VENTURE reads and rewrites
with READ # and PRINT #. The book says to load a fresh copy of ADVFILE before every
game and that the program needs a memory module.

- On the emulated HP-75C (16K, no memory module) VENTURE takes 10,813 bytes; with
  ADVFILE also typed in, 610 bytes are left and RUN stops at once with
  `ERROR: not enough memory`. The examples run on an HP-75C without a memory
  module, so no game is played; the 8 KB module is in HP-75 Modules.
- Run alone, VENTURE displays its banner and `Waking up monsters !!!`, then stops
  with `ERROR line 2210: no data` (line 2190's ASSIGN # made an empty ADVFILE).
  That is what the example checks.

## Not as printed

None.

## Notes on the book

- **Adventure:** the instructions show `Waking up monsters!!!`; the program
  displays `Waking up monsters !!!`. The notes call the program "VENTURE", its
  listing's name; the table of contents and instructions call it Adventure.
- **Rocket Lander:** the description (PDF page 22) has "the next one sec  d." with
  the "on" missing. The instructions show `*** ROCKET LANDER ***`, `*** MERCURY ***`,
  `OUT OF FUEL!!!` and `You made a new crater!!!`; the program displays
  `* * * ROCKET LANDER * * *`, `* * MERCURY * *`, `OUT OF FUEL !!!` and
  `You made a new crater !!!`, and ends the astronaut and next-of-kin messages with
  a period.
- **Echo:** the instructions show `OOPS!!!`; the program displays `O O P S  !!!`.
  `GOOD JOB!!!` is one of four praise messages picked at random.
- **Blackjack:** "the pays the bet" (book page 30) and "If a players enters" (page
  31). The instructions show `SHUFFLING...Please wait`, `Cannot split`, `Play first
  hand`, `You don't have enough money`, `has BLACKJACK` and `WIN $(bet) * 1.5`; the
  program displays `SHUFFLING ... Please wait.`, `CANNOT SPLIT`, upper case hand
  prompts, a closing period, `has BLACKJACK.` and `Win $`.
- **Word Scramble:** "form a single word form the group" (book page 43, for "from");
  step 2 is numbered twice (page 44).

No disc copy was available to cross-check: the transcription rests on the scan,
the spacing check and the worked examples.
