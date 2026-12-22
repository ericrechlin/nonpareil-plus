#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""HP-55 Mathematics and Statistics program transcriptions.

Conventions follow pacs/programs-voyager/README.md (the Program Library's
listing and script formats, doc/native/program-loader.md); the differences
the HP-55 forces are recorded here.

The books (the literature site at hpcalc.org, pinned in tools/fetch_pac_manuals.py
--libraries; community scans):
- HP-55 Mathematics Programs (00055-90003 Rev. C, 5/75),
  https://literature.hpcalc.org/community/hp55-math-en.pdf
- HP-55 Statistics Programs (00055-90004 Rev. C, 5/75),
  https://literature.hpcalc.org/community/hp55-stat-en.pdf

The books print each program as a DISPLAY LINE CODE / KEY ENTRY table: every
key is one step, the code column is what the calculator's own program display
shows (digits show as two digits: "02"; GTO nn shows as one step "-nn"; the
scan's 6 can read as 8 - the emulator's readback settles it). Listing format:

    01.  32  g
    02.  00  R→P
    05.  -00 GTO 00

(step number with the book's point, the display code, the key entry). The
HP-55 has 49 steps and no CLEAR PRGM: the loader keys in at step 1 over
whatever is there (its success message says so).

Verification: build/native-small/np-program-loader-test build/all-calculators
<book folder> tests/fixtures/programs keys every listing in on the emulated
55 and reads every step back through its program display, then runs the
worked-example scripts. A step the scan leaves ambiguous is settled by the
book's formulas and comments and the worked example, and carries a `# LOOK`
comment saying how (the Voyager books' rule).
"""
