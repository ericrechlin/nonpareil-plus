# HP-67/97 Users' Library Solutions books

The HP Users' Library Solutions books for the HP-67/97 as Program
Library books, keyed in by the program loader (no cards). Source scans:
literature.hpcalc.org community scans, pinned in `tools/fetch_pac_manuals.py`
(`--users-library`; `pacs/manuals-ul-6797/hp6797-ul-<book>.pdf`), used with
Eric Rechlin's authorisation. Every listing here is a transcription of the
printed page, read from the scan; nothing is constructed.

## Layout

```
<book>/README.md               the book: manual file and SHA-256, title, part number
                               and date as printed, pages, and one row per program
                               (book pages, steps, model, how it is verified)
<book>/<model>/NN Title.txt    the listing as printed
<book>/<model>/NN Title.script the book's worked example(s)
<book>/<model>/NN Title.formula.py   only for a program without a worked example
<book>/<other>/NN Title.txt    generated twin for the other model (do not edit)
<book>/<other>/NN Title.script copied from <model> unless hand-written there
```

`<book>` is the manual's name: `hp6797-ul-games2.pdf` is `games2`. `NN` is the
program's number in the book's table of contents (01, 02 ...).

## The listing (`NN Title.txt`)

```
model: 97
title: Craps
source: HP-67/97 Users' Library Solutions: Games of Chance, program 1 (book pages 1-5; PDF pages 5-9); key codes are HP-97 (the form reads "67 Program Listing")
# SET STATUS: flags 0-3 off, DEG, FIX 2.
001  *LBL A  21 11
002  SCI  -12
003  DSP 1  -63 01
...
```

- **model** is the keyboard the KEY CODE column belongs to, not the form's
  header (forms headed "67 Program Listing" often carry HP-97 codes). HP-97 codes
  include negative lower-keypad codes (`-21` ENTER, `-55` +, `-63 02` DSP 2);
  HP-67 codes do not (`31 25 11` f LBL A, `35 22` h RTN, `84` R/S).
- One line per step: the 3-digit step number, two spaces, the KEY ENTRY column
  as printed (the book's spelling: `f STF 2`, `*LBL A`, `GTO f a`), two spaces,
  the KEY CODE column with a space between codes (the form writes `162302`
  for `16 23 02`). The step numbers run 001, 002 ... with no gaps.
- `# SET STATUS:` records the form's flags, angle mode and display setting.
- Comments (`# ...`) may record anything a reader should know (an illegible
  cell and how it was settled, a printed error).
- A program that reads constants from a data card: record the book's register
  values as `# Data card (page N): R0 v, R1 v, ...` (continuation lines start
  with a register name, `# R5 v ...` / `# S0 v ...`). Users are shown them, to store
  before running; the script stores them the same way.
- `# Note: ...` lines before the first step are shown to users with the program
  (with the SET STATUS): say there what a user must know, such as a printed error
  kept as printed and what it does, or that the program continues on card 2.
- A program on two cards: one listing per card, `NNa Title (card 1).txt` and
  `NNb Title (card 2).txt`. The card 1 script runs the example and, where the
  user reads card 2, has a line `load: NNb Title (card 2).txt`: the harness keys
  that listing in after CLEAR PRGM, registers kept as when a card is read, and
  the script goes on. A card listing loaded that way needs no script of its own.
  A card read while the program runs (a MERGE, or a card change at a pause):
  write `card: NNb Title (card 2).txt` where the user reads it. The harness keys
  that listing into a second calculator, whose ROM writes it on a real card, and
  the calculator under test reads it: its own ROM merges or loads it, as for a
  user. Prefer `card:` whenever the book reads a card during a run.
- A program that writes its own data card and reads it back later (W/DATA, the
  calculator showing `Crd`): `data: write NAME` inserts a blank card at that
  point (the ROM writes the registers on it), and `data: read NAME` inserts that
  card again where the book reads it.

## The example script (`NN Title.script`)

The program loader's script format (`native/program_loader.h`): `keys:` lines in
RUN mode, `=> text` compares the steady display (runs of spaces count as one;
the 97 shows `3.6     09` for 3.6 x 10^9 in SCI 1, written `3.6 09`). `print:`
compares the 97's next printed line (the 67 has no printer). A source line cites
the book page.

- Start from the book's starting state: the loader opens a freshly switched-on
  calculator (registers zero, FIX 2, DEG, flags clear) and keys the listing.
  Key the SET STATUS settings first if they differ from that.
- Key names: digits, `.`, `CHS`, `EEX`, `ENTER`, `R/S`, `CLx`, `A`-`E`,
  `f A` (for a; the same on both), `STO`, `RCL`, `x≷y`, or `#nn` for a key code.
  A script copied to the other model must run there: where a key differs
  (the 97's `FIX DSP 2` is the 67's `f DSP DSP 2`; `print:` exists only on the
  97), write the other model's script by hand in its folder.
- On the HP-67 a check waits for the display to stay unchanged for 7 s (up to
  60 s): the 67 shows PRINTx output in a pause of about 5 s, which a shorter
  window would take for the result. No `wait:` is needed for those pauses.
- Use the book's own values. If an example does not pass after the listing has
  been re-read and is right, do not change the expected value: leave it, and
  report it (a printed error, or an emulator problem) in the book README.

## Formula-settled programs

A program whose book gives no worked example is verified against its documented
formula instead: `NN Title.formula.py` computes, independently of the program
(from the equations on the Program Description page), the values for a few
chosen inputs and prints the script's `keys: ... => value` lines; the script
holds exactly those lines. The book README marks the program "formula-settled".

## Checking

`python3 tools/ul_6797.py check <book>` (after building `build/native-small`):
codes are instructions of the model; KEY ENTRY is compared with the ROM's
printer mnemonic for the same program byte (every `LOOK` line needs a second
look at the scan, and a fix or a comment saying why it stands); twins are
generated; everything loads, verifies and runs on both models.
`python3 tools/ul_6797.py page <book> <pdf page>` renders a page to read.

## The label card (`labels.cards`)

The books show how to hand-label a magnetic card so its A-E keys carry the program's names. Each
program's User Instructions page draws that card: the title, a gold (f) row of small labels above a
white row of A-E labels, the side numbers 1 and 2. `<book>/labels.cards` holds each program's drawing as
text, transcribed from the page, and `tools/ul_cards.py build` turns them into the card library's vector
cards (`pacs/card-vector/cards-hp67-97-ul-<book>.cards`, one block per card side, each side of a program carrying
the program's labels).

```
[05]                 the program's number in the book's table (08a, 08b for two cards)
page: 29             the PDF page of the drawing (a program with two cards draws two)
title: PIG           the card's title as drawn; leave the line out when the drawing prints none (the book's program title is used)
f: ||||# Of Players  the gold row, A to E separated by |, an empty field where nothing is printed
n: THROW|STAND|ROLL||SEED
```

- The five columns are the ones between the card's black tabs; a label belongs to the column it starts
  in.
- The drawings are hand lettering in one ink, so a line above another is gold only when the program
  has that shifted label: the f row is for what f A to f E run (LBL a to LBL e). A label of two lines
  on an unshifted key (`New` over `Moon`) is one white label, its lines separated by `\\`
  (`n: New\\Moon`); its first line is drawn where a gold label would stand. A single line drawn
  high goes in the n row as `LINE\\`. CTest `card-shift-labels` (tools/test_card_shift_labels.py)
  checks every gold label against the card's program; the few kept without one are listed there
  with their reasons.
- Two spaces mark a wide gap, as in pacs/card-vector/README.md; arrows are `→`; `_{}` and `^{}` for sub- and
  superscripts. Keep the case and punctuation as drawn.
- A label you cannot read is marked `# LOOK: ...` on the line after it, never guessed.
- Where the labels do not come from the card drawn on `page` (the drawing is blank, or the book draws no card),
  `source:` says where they come from: the User Instructions table and the listing, or the printed card. Each
  program's `provenance.json` entry repeats it as `labels`.
- `turned:` is a line printed upside down along the bottom edge (a two-way card's other legend), and `rotate: 180`
  marks a side read with the card turned (pacs/card-vector/README.md).
- Where the book prints one of HP's own application-pac cards for the program instead of drawing one (pasted into
  the page, white on black), the block gives that card's code: `pac:` and `card:` as in pacs/card-vector/README.md,
  and `printed:` for the PDF page that shows it when that is not `page`. The card then draws the pac card's white
  squares. The code is read off the squares on the page, and `tools/card_vector.py codes` checks that a pac card
  carries it. `provenance.json` names the pac card as `card_code`.
- Find the drawings with `python3 tools/ul_cards.py sheet BOOK OUTDIR` (contact sheets, each crop named with its
  program; `survey` lists programs with no or several drawings), check with `python3 tools/ul_cards.py check BOOK`,
  and look at a result with `ul_cards.py render BOOK NN out.png`. The README of each book lists its drawings'
  provenance (PDF pages) and any LOOK cells.

## The Card Library cards

Every program above is also a card in the Application Pac Library (the card catalog): each book is its own collection,
`pacs/cards-hp67-97-ul-<book>` (42 books, 501 programs, 766 sides), holding one pac:
id `ul-<book>`, name `Users' Library Solutions: <printed book title>` (one name per pac id; the manifests are the
ordinary `pacs/cards-*/manifest.xml` format, nothing new). The drawn label card of a side is its `.vector` sidecar
(`pacs/card-vector/cards-hp67-97-ul-<book>.cards`, from `labels.cards` above); `taxes1979` draws no card, so its 16 sides
carry no labels and no drawn card.

Each card is made by `python3 tools/ul_pacs.py build`: the HP-97 listing is keyed into the stock HP-97 ROM through its
keyboard (`np-stamp-card`), the book's own worked-example script (`NN Title.script`, this directory) runs on it, the card is
written through the ROM, and the written card is read back into a fresh HP-97 and a fresh HP-67 where the script runs again.
Nothing is constructed: no program word, no card word. Next to every card are the `.listing`, the `.examples` scenario and the
two script copies it ran; `ul_pacs.py check` requires them to be what these books say now, the manifest, provenance and README
to be current, and every card to record the SET STATUS of its form (angle, FIX/SCI/ENG and digits, flags 0-3).

* What the form leaves blank is the calculator's power-on state (DEG, FIX 2, flags 0-3 clear); the note of each listing
  ("# SET STATUS: ...") is the source, and `provenance.json` holds the status each card records.
* 451 of the 501 programs run the whole worked-example script on the card. A script that loads another program, reads a
  card or a data card is cut before that line; 50 programs (listed in each collection's README) have no script left that
  checks anything on its own, so their card is checked only by the display after clearing, in the recorded status.
* A card side is the program's steps in blocks of 112 (the card holds 112 steps; two sides for longer programs).
* In the manifest the `<label>` of a key is `unshifted; f: shifted` limited to 39 bytes and the `<title>` to 79 bytes
  (native/card_library.h); longer ones end in "...". The complete text is on the drawn card.
* The Card Library has no HP-65 Users' Library books (none exist in this tree); the HP-41 books are in the Program
  Library.

Tests: `ul-pacs-current` (`ul_pacs.py check`, fast) and `ul-pacs-cards` (`ul_pacs.py verify`: every card read back into a
fresh HP-67 and HP-97 and its scenario run; slow).
