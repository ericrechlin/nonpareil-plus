#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""HP-95C program transcriptions: the Applications book and the Owner's Handbook.

Conventions follow pacs/programs-voyager/README.md (the Program Library's
listing and script formats, doc/native/program-loader.md); the differences
the HP-95C forces are recorded here.

The programs of the Owner's Handbook, and the examples and problems for which it gives
no program, are in hp95c-owners-handbook/README.md.

The Applications book: HP-95C Applications (00095-90003, 1977), the literature site at hpcalc.org
(https://literature.hpcalc.org/community/hp95c-apps-en.pdf, pinned in
tools/fetch_pac_manuals.py --libraries). A community scan; the listings print
the 95C printer's mnemonics ("A-001 R↓", "A-006 S 2" is STO 2), which the
calculator's own PRGM-mode display shows as keycodes ("A-001 12", "A-006 35 2").
The mnemonic-to-keycode table is the ROM's own: ncd/95c/95c-steps.tsv (its
`display` column; the JUMP target program's letter is relative to the program
the step is in, so a listing for program A prints JPB5 as "62 63 b5").

Listing format: `A-001  R↓  12` — the book's step id (the program letter and
the step number within it; the book prints `A-000 LBLA` as the marker, which is
not a step), then the mnemonic as the book prints it, then the display's
keycodes. A listing keys into the program its steps are numbered in (plain step
numbers mean program A). The loader clears all four programs (g CLEAR A-D)
before keying in.

Verification: build/native-small/np-program-loader-test build/all-calculators
<this folder> tests/fixtures/programs keys every listing in on the emulated
95C and reads every step back through its program display, then runs the
worked-example scripts. A step the scan leaves ambiguous is settled by the
book's formulas and comments and the worked example, and carries a `# LOOK`
comment saying how (the Voyager books' rule). What the book itself prints wrong is in
a `# Note:` comment, which the Program Library shows with the program.
"""
