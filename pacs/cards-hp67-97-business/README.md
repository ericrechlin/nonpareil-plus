# Business Decisions Pac — 22 verified executable programs

All **22 programs (39 card sides)** pass published numerical examples on fresh
HP-67 and HP-97 instances through the shared card library. This completes this
pac's program inventory, not all 25 requested pacs or every possible input path.

BD01–13 and BD19 use manually checked listings written through the stock
HP-97 ROM. BD14–18 and BD20–22 preserve the exact card words decoded from
Teenix HPP files. Their listings come from the HP-97 ROM's program-mode display;
they also pass independent keying, ROM writing, and fresh cross-model reload.

| Program | Steps / sides | Listing PDF pages |
| --- | --- | --- |
| BD01A: Internal Rate of Return | 166 / 2 | 100, 101 |
| BD02A: Internal Rate of Return—Groups of Cash Flows | 177 / 2 | 102, 103 |
| BD03A: Discounted Cash Flow Analysis—Net Present Value | 74 / 1 | 104, 105 |
| BD04A: Direct Reduction Loans—Sinking Fund | 181 / 2 | 106, 107 |
| BD05A: Accumulated Interest/Remaining Balance | 133 / 2 | 108, 109 |
| BD06A: Wrap-Around Mortgage | 135 / 2 | 110, 111 |
| BD07A: Constant Payment to Principal Loan | 108 / 1 | 112, 113 |
| BD08A: Add-On Rate Installment Loan/Rule of 78’s | 165 / 2 | 114, 115 |
| BD09A: Savings Plan—Leases | 198 / 2 | 116, 117 |
| BD10A: Advance Payments | 135 / 2 | 118, 119 |
| BD11A: Savings—Compounding Periods Different from Payment Periods | 168 / 2 | 120, 121 |
| BD12A: Simple Interest/Interest Conversions | 191 / 2 | 122, 123 |
| BD13A: Depreciation Schedules | 220 / 2 | 124, 125 |
| BD14A: Days Between Dates | 149 / 2 | 126, 127 |
| BD15A: Bond Price and Yield | 191 / 2 | 128, 129 |
| BD16A: Interest at Maturity/Discounted Securities | 164 / 2 | 130, 131 |
| BD17A: Linear Regression—Exponential Curve Fit | 207 / 2 | 132, 133 |
| BD18A: Multiple Linear Regression | 213 / 2 | 134, 135 |
| BD19A: Break-Even Analysis | 78 / 1 | 136, 137 |
| BD20A: Invoicing | 108 / 1 | 138, 139 |
| BD21A: Payroll | 157 / 2 | 140, 141 |
| BD22A: Inventory | 97 / 1 | 142, 143 |


## Sources and execution

Primary manual: https://literature.hpcalc.org/community/hp6797-pac-business-en.pdf
(local `../manuals-hp67-97/67-business.pdf`, SHA-256
`06a1318eb9dc0c1679851edf62309af82c32f7fb42ab9376767a853f3f8d4db6`).
Each scenario cites printed/PDF example pages. The table lists the corresponding
manual listings; converted listings are identified explicitly in their headers.

Archive: https://www.teenix.org/Business%20Decisions%20Pac.zip,
retained byte-for-byte at `../sources/teenix/business.zip`. See
`../sources/teenix/README.md` for format evidence, source defects, hashes, and the
comparison against the original 13-program oracle. The archive's BD12 is
rejected: it calculates 64.29 instead of the published 600.00. The library keeps
the verified manual-derived BD12, and also retains the manual BD05/BD09 versions.

Payroll uses the historical manual's 1976 rates. Payroll and Inventory scenarios
create, read, update and reload real data cards through the ROM, including
published deductions, net pay, totals and inventory balances. These are executable
illustrative programs; they are not current tax tables. BD15's date prerequisites
are tested in BD14; its scenarios enter equivalent coupon periods explicitly,
without claiming a live inter-program card switch. Some simple arithmetic in
examples is entered as its exact resulting value; rounded intermediate financial
results are not substituted for calculator state.

For a two-side program load the base ID (e.g. `BD01A`) and its `-2` ID
(`BD01A-2`). Filename `<base>.xml.side2.xml` is a separate required side.
The ROM side marker also permits reversed insertion order, verified for BD01.

## Reproduction

```sh
cmake -S . -B build/card-pacs-check
cmake --build build/card-pacs-check --target uasm build_ncd np-stamp-card
python3 tools/prepare_models.py --models 67 97 \
  --tools build/card-pacs-check --output build/stamp-calculators
cmake -S . -B build/card-pacs-check
ctest --test-dir build/card-pacs-check -R '^card-' --output-on-failure
```

`np-stamp-card <97.kml> <listing> <examples> <new-output.xml|-> <67.kml>`
keys up to 224 steps, executes the scenario, writes one/two blank sides through
the ROM, and reruns the scenario after fresh HP-97 and HP-67 reloads. `-` checks
without publishing. Existing destinations are refused. Publication is one
no-replace link per side, **not an atomic multi-file transaction**. If a later
link fails, public paths are preserved because another writer may have replaced
them; the failure reports partial publication and cleans private candidates.
Inspect partial outputs before retrying.

`--verify <kml> <manifest> <id1,id2> <examples>` tests library loading.
`--dump <97.kml> <manifest> <id1,id2>` records all 224 instruction displays
using the stock ROM's SST operation. It is not OCR or an inferred opcode decoder.

Listings support `@fix N`. Scenarios support numeric input; A–E/a–e; ENTER,
CHS, MUL, DIV, ADD, GSB, RTN, WRITE, RS; register recall/store (0–9, A–E, I);
bounded waits; and private ROM data-card write/read/update. The harness remains
a Linux authoring/testing tool, not a general translator or frontend.

The 70 card CTests include regeneration and fresh library execution for all 22
programs, the HP-65 load/example tests, library unit checks, 11 publication/input
rejections, reversed-side execution, and the Teenix source regression. The latter
compares complete card words, all 224 ROM-displayed instructions, and published
outputs for the original 13 programs; the known bad source BD12 must fail.
Reproducibility and codec roundtrips are additional checks, not execution proof.

Original Hewlett-Packard content retains its original copyright. No new license
for HP or Teenix source content is claimed.

## Card-status restamp (0.13)

The 20 ROM-written sides of BD01-03, 05-10, 12 and 13 recorded flags left over
from their scenarios: mostly flag 3, plus BD01 flags 0/1, BD07 flag 1 and BD12
flag 2. The manual SET STATUS is DEG FIX 2 with no flags (BD02 is FIX 4). Each
was rewritten through the stock ROM from `BDnnA.listing` plus `BDnnA.status.examples`
(the unchanged examples followed by a status trailer). Only word 0 (header) and
word 33 (checksum) changed. Every new header now equals the original HP card's
header in the Teenix archive. BD12 is the accepted manual-derived version.
Originals are kept in ../card-status-audit/original/cards-hp67-97-business/.

Card filenames separate the pac prefix and program number with a hyphen. The manifest keeps the original IDs for saved selections.
