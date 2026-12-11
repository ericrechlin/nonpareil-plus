# Games II (HP-75 Users' Library Solutions)

- Scan: https://literature.hpcalc.org/community/hp75-ul-games2-en.pdf
  (item https://literature.hpcalc.org/items/1079), 60 PDF pages, 18,770,078 bytes,
  SHA-256 `7c8d279eb97d343b57c7de50d72e1bba60563aa85e6b7105c0bc8b1e83bdd8a7`.
- Title as printed (cover): "HP-75 Users' Library Solutions / Games II".
- Back cover: "00075-90133 Printed in U.S.A.", reorder no. 00075-13007; undated. The
  listings read "Revision 11/01/82" (REVERSE: "Revision 11/01/81").
- Book page N is PDF page N + 6. Table of contents on PDF page 5.
- Authors, as the table of contents names them: Dennis Corliss (programs 1-5) and
  Ed Groth (program 6).

The listings are printed by an HP-75 printer, 35 characters a line; each was
read from the scan by eye and its spacing counted cell by cell on the page image.
No disc copy was available to cross-check: the transcription rests on the scan,
the spacing check and the worked examples.

The book names no files. GOLF, REVERSE and SLOT are the names the listings give
themselves (line 10); FB, HAMRBI and BREAKOUT are the names of the Users' Library
disc's file list. All six agree with that list.

| NN | Title | File | Author | Lines | Listing book pages (PDF) | Example book pages (PDF) | Verification |
|----|-------|------|--------|-------|--------------------------|--------------------------|--------------|
| 01 | Football | FB | Dennis Corliss | 514 | 6-16 (12-22) | 2-3 (8-9) | user instructions: one whole game (play list, toss, kickoffs, plays both ways, a penalty, touchdowns and extra points, a field goal, two-minute warnings, halftime and final statistics, Another game? N) |
| 02 | Golf | GOLF | Dennis Corliss | 259 | 21-26 (27-32) | 18-19 (24-25) | user instructions steps 1-9: hole 1 played out, the club list on hole 2 |
| 03 | Hamurabi | HAMRBI | Dennis Corliss | 116 | 31-33 (37-39) | 28-29 (34-35) | user instructions steps 1-5: the first year's report, a "Think again", a year with no food ("Things aren't looking too well!", continue Y), resigning by selling all land |
| 04 | Reverse | REVERSE | Dennis Corliss | 72 | 37-38 (43-44) | 34-35 (40-41) | user instructions steps 1-7: three games, one for each end message |
| 05 | Slot Machine | SLOT | Dennis Corliss | 133 | 42-44 (48-50) | 40 (46) | user instructions steps 1-7: seven pulls on two machines, the total |
| 06 | Breakout | BREAKOUT | Ed Groth | 116 | 47-49 (53-55) | 45 (51) | needs the HP 82163A video interface: only the HP-75's own display is checked, up to line 160 |

The book prints no sample games, only the displays of each program's user
instructions. Each example follows those instructions; every display it waits
for is one the instructions show or one the program's listing gives (a prompt,
a message, or a figure that comes from the program's own starting values or
DATA lines).

**Random numbers.** FOOTBALL, GOLF, REVERSE, SLOT and BREAKOUT run RANDOMIZE,
which seeds RND from the clock; HAMURABI has no RANDOMIZE and uses the seed of a
cold-started HP-75. The examples run on a freshly cold-started emulated HP-75
whose clock always starts at the same time and is typed at fixed times, so the
random numbers come out the same on every run (each example was run twice).
Where a game's moves need the outcome (REVERSE's shuffles, the shots in GOLF,
FOOTBALL's plays), the examples play the emulator's outcome, and the script
says which displays come from it: those are the emulator's numbers, not the
book's, and would change with a different starting clock or typing pace. HAMURABI's
example shows no random figure, and its moves do not depend on one.

**Breakout** draws on a monitor through the HP 82163A video interface, which the
emulator does not have. The program shows nothing on the HP-75's display before
line 160 (`PRINTER IS ":TV"`), where an HP-75 without the interface stops with
"ERROR line 160: ASSIGN IO needed"; its example checks just that, and nothing of
the game. Its listing's note says it needs the interface.

## Not as printed

- **GOLF, line 2390.** Printed `DISP ' IRONS *** Partial swing only` with no
  closing quote: the line is 36 characters, so the quote would print alone on a
  second row, and no such row is on PDF page 31 (the last line of the page) or
  page 32. The HP-75 refuses the line without it ("string expected"); the quote is
  added, and the entry's note says so.
- **BREAKOUT, lines 1110 and 1120.** Printed `IF (K$='' OR ...`: each string holds
  one character the printer did not print (the rows wrap at 35 characters only if
  it is there: line 1110's first row is 34 printed characters, and its next row
  starts with the space before THEN). The description says the up and down arrow
  keys move the paddle, and line 1110 moves it up (U$, "Paddle up"), line 1120
  down; on the HP-75 KEY$ returns CHR$(132) for the up arrow and CHR$(133) for the
  down arrow, which cannot be typed inside quotes. The lines are typed as
  `K$=CHR$(132)` and `K$=CHR$(133)`, and the entry's note says so.

## Notes on the book

- The table of contents says Breakout requires the "HP 62163A Video Interface";
  the description and the listing say 82163A.
- **Hamurabi, line 520** (`IF I=C1 THEN 1090`) and **Reverse, line 270** (`NEXT I`):
  the I prints with only the left half of its top bar and looks like a 1; the
  program's logic (selling all the land resigns, as the instructions say) and the
  HP-75's syntax take I.
- **Reverse:** the instructions give "WOW! You won in m moves!" for exactly n
  moves; the program gives it for n moves or fewer (line 550).
- **Breakout:** the description heads the program "BREAK-OUT".
- **Football:** step 4 of the instructions (PDF page 8) prints "Kick of Receive?"; the
  program displays "Kick or Receive?". Step 10 (PDF page 9) prints "socre" for "score".
  Note 2 (PDF page 11) says to delete lines 140-280 to drop the play list; the listing
  has no line 140 (nor 230 or 4990).
- **Football:** the example's game never reaches "Kick or Receive?" (the HP-75 wins the
  toss), a safety, a blocked or missed field goal or an interception.
