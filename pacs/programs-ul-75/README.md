# HP-75 Users' Library Solutions books

The HP Users' Library Solutions books for the HP-75 as Program Library books:
BASIC programs the Program Library types into the HP-75 as files. Source
scans: literature.hpcalc.org community scans. Every listing here is a
transcription of the printed page, read from the scan; nothing is constructed.

The I/O Utilities book's four sample programs (`io`: TALK, LOAD, MODEM, VMETER) use
SENDIO and ENTIO$, which the book's LEX file adds to the HP-75. An HP-75 without
HPILCMDS refuses those lines, so it is loaded first (the test does the same). Each
program talks to a device on the HP-IL loop (an HP-85, a modem or a multimeter) that
we do not have; its note in the library says so, and `io/README.md` says what was
checked.

## Layout

```
<book>/README.md               the book: scan and SHA-256, title, part number and date
                               as printed, pages, one row per program, and any line
                               that is not as printed
<book>/NN Title.txt            the listing as printed
<book>/NN Title.script         the book's worked example
<book>/NN Title.hpgl           what a plot program sends the plotter in that
                               example (Graphics)
<book>/NN NAME.sent            what a program sends its device in that example (io)
```

`<book>` is the scan's name: `hp75-ul-math1-en.pdf` is `math1`. `NN` is the
program's number in the book's table of contents.

## The listing (`NN Title.txt`)

```
model: 75c
title: Simultaneous Linear Equations
name: CROUT
source: HP-75 Users' Library Solutions: Math I, program 1, by Dennis Corliss (listing book pages 7-8; PDF pages 13-14)
10 ! CROUT - Solves simultaneous
...
```

- **name** is the HP-75 file the program is typed in as (the name the book's
  listing gives it). Loading replaces a file of that name.
- The program's lines follow the headers exactly as the HP-75 lists them
  (`LIST`/`PLIST`): one per line, the printer's wrapping (35 columns; 38 or
  72 in Graphics) undone.
  Spaces inside quoted strings are as printed, counted on the scan.
- `# Note: ...` lines are shown with the program in the library: what a user
  must know (a line that is not as printed, and why).

The Program Library (format `hp75` in `programs/library.xml`) types the lines
into the HP-75 at full speed, `EDIT 'NAME'` and then each line and RTN, and
stops at the first line the HP-75 refuses.

## The worked example (`NN Title.script`)

```
model: 75c
source: HP-75 Users' Library Solutions: Math I, ... sample problem (book pages 2-3; PDF pages 8-9)
show: Number of sets?
type: 2
```

`tests/program_library.c` loads each program through the Program Library on a
freshly started HP-75, reads it back with `PLIST` to a DOSLINK file (it must
equal the listing), types `RUN` and replays the example: `show: TEXT` waits
until the display line holds TEXT; `type: TEXT` types TEXT and RTN two emulated
seconds later, as a person reading the display would (`type:` alone is RTN);
`key: BACK` presses one key with no RTN (`key: N` presses the key whose
key-buffer code is N, in decimal), for a program that reads `KEY$`.
The `show:` lines are the book's sample results, in the program's own format.
An example whose first step is a `type:` starts at the prompt instead of with
`RUN`: it can first change a line, as a book's instructions say (`type: 80 DEF
FNF(X)=SIN(X)/X` for an integrand), and then `type: RUN`. A later sample
problem does the same after the program has ended.

The Graphics book's plot programs draw on an HP 7470A plotter, the PRINTER IS
device. Their examples first make the data file: `load: NN` types listing NN of
the same book into the same HP-75 (the edit program), whose sample the script
then runs. The HP-75 has DOSLINK on its loop in place of the plotter (the script
answers `ASSIGN IO` with DL and types `PRINTER IS ':DL'`), and `plot: FILE`
compares everything DOSLINK has received with FILE beside the script, byte for
byte. Each such file was drawn and compared with the plot the book prints before
it was kept (see `graphics/README.md`). `NP_HP75_PLOT_SAVE=1` writes `FILE.new`
instead of comparing.

The I/O Utilities programs have DOSLINK on the loop in the place of their device in
the same way (`ASSIGN IO ':8X'`), and `plot: FILE` compares what they send it.
