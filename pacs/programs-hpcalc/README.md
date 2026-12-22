# Community programs from the HP Calculator Archive

Six 15C pacs and one 12C program from
[hpcalc.org](https://www.hpcalc.org), in the Program Library format
([doc/native/program-loader.md](../../doc/native/program-loader.md)).
`tools/program_library.py` ships them as books beside the HP application books.

Each archive was downloaded from `https://www.hpcalc.org/other/apps/<file>` into
its own directory. The details pages state no licence of their own beyond the
archive's notice ("Part of the HP Calculator Archive, Copyright 1997-2026 Eric
Rechlin"). Each listing's `source:` lines name the item and author, the archive URL
and SHA-256, and the member used and its SHA-256. The authors' memory images are
kept in each book's `source/`; their guides (PDF) are referenced, not copied.

## How each listing was obtained and checked

The 15C pacs ship the authors' HP 15c CE memory images (2048 bytes: 256
little-endian 8-byte words). Program memory is at word = RAM address − 2, from the
program-start pointer (RAM 0x016, word 36) to RAM 0xff; the memory partition
(DIM (i), RAM 0x004) is word 18. The step count is not in the image.

- **Decode** (`tools/hpcalc_programs.py decode`): the image's registers are
  written into a freshly powered calculator and the program is read back through
  the calculator's own program display. The step count is the one whose listing,
  keyed in again, reproduces the image's pointer. Then every program register
  must equal the image word for word.
- **Text listings agree:** wherever the author also gave a text listing (`.15c`),
  it equals the decode step for step: Stopwatch 14/14, Windowing Functions 156/156
  and 134/134, Audio EQ 346/346, Partial Fractions 148/148.
- **CTest `hpcalc-image-*`** keys each listing in (the image's partition preset)
  and requires every program register to equal the image.
- **CTest `hpcalc-programs-examples`** keys every shipped listing into a fresh
  calculator of its model and runs its `.script`.

| Book | Item | Model | Steps | Checks | Status |
| --- | --- | --- | ---: | --- | --- |
| `hp12c-black-scholes` | [9734](https://www.hpcalc.org/details/9734), Peter Carr (1988), packaged by Tony Hutchins | 12C | 99 | Carr's published example, 9 checks | verified (two printed values differ from the ROM, below) |
| `hp15c-aviation` | [9732](https://www.hpcalc.org/details/9732), Geoff Quickfall | 15C-192; crew rest: 15C | 456 and 144 | the earlier guide's worked examples, 27 checks; crew rest: keycodes only | verified against the author's listings (below) |
| `hp15c-finance` | [9733](https://www.hpcalc.org/details/9733), author not named | 15C-192 | 407 | 13 checks against independent maths | **settled by formula, not verified** (the guide has no worked examples) |
| `hp15c-stopwatch` | [9697](https://www.hpcalc.org/details/9697), Pepin Torres | 15C | 14 | the guide's countdown behaviour | verified (behaviour; no numbers printed) |
| `hp15c-dsp-windows` | [9698](https://www.hpcalc.org/details/9698), Pepin Torres | 15C | 156 + 134 | 7 + 7 checks against independent maths | **settled by formula, not verified** (no worked examples) |
| `hp15c-audio-eq` | [9649](https://www.hpcalc.org/details/9649), Pepin Torres | 15C-192 | 346 | 7 checks against independent maths | **settled by formula, not verified** (no worked examples) |
| `hp15c-partial-fractions` | [9657](https://www.hpcalc.org/details/9657), Pepin Torres (after Wayne Scott's PF) | 15C-192 (Max) | 148 | the guide's example (order 5), 5 checks; order 7 and order 4 worked independently | verified (below) |

Routing: Finance, Aviation, Audio EQ and Partial Fractions need the 15C-192, the
15C's Max firmware: the CE's 15.2 mode (`ncd/15c/README.md`). On the 15C, Finance's
memory fills at step 301 of 407, and Aviation's at step 286 of 456. Audio EQ's author says it "can only run in 15.2 mode due to program size".

### Printed values that differ from the ROM

- **Black-Scholes:** Carr prints the first implied-volatility approximation as
  0.3002 and the call at strike 35 as $6.87. The ROM gives 0.3003 (0.300280802) and
  6.88. Hutchins' reprint (DataFile V23N3 p25) prints 0.3003 and 6.88, and exact
  Black-Scholes gives 6.8798, so Carr's values are truncations.
- **Aviation:** the listings are the author's update of December 13, 2026
  (`hp15c-aviation/source`), with no new guide. Each keycode matches its
  mnemonic. The examples are the earlier guide's, keyed as the update takes
  them: west longitude negative, TAS from IAS altitude first, time between
  events later time first, crosswind before headwind. Where its results differ
  from the guide's they follow from the formulae: the cold temperature
  corrections are the ICAO formula's (9,329 ft for 9,375), density altitude
  starts from pressure altitude, and the fuel check's percentage is of the fuel
  uplifted. Mach .85 at -52 C shows 493 (the guide prints 492; 492.57). The
  crew rest program has no worked example.

### Finance Pac: the image does not match its documentation

**For the archive, which hosts the file:** the CE memory image in `finance15c.zip` does not
match the listing printed in its own guide (`Finance_15c_2.pdf`). The shipped listing
is the printed one. The image's decode is kept in
`hp15c-finance/verification/01 Finance Pac-image.txt` and the CTest checks that
decode against the image.

| Step | Guide's listing | Image |
| ---: | --- | --- |
| 31, 35, 54, 102, 114 | `22 .0` GTO .0: the label the guide leaves empty as the TVM error exit | `22 0` GTO 0: a jump into Weighted Average |
| 137 | `45 .9` RCL .9: the NPV year count, as the guide says | `45 .1` RCL .1 |

Following the guide (years in R.9), the image computes the NPV of −1000, 500, 600 at
10 % as −1,909.0909. The printed listing gives −49.5868, as the maths does. Keying the
printed listing does not reproduce the image: GTO .0 is a two-byte step, so every
later register shifts.

### Partial Fraction Expansion: the partition

The guide says denominators go up to order 4 in the CE's default mode and up to
order 7 in its 15.2 mode. It was held in 0.16 because every case gave Error 10.
The cause was the partition, not the memory size:

- The 15C-192 powers on with DIM (i) 94, which commits 95 registers to data.
- The CE sets DIM (i) 19 when it enters 15.2 mode.
- The program uses R0 to R.9.

So the listing's note asks for `19 DIM (i)` first, and the example script keys it.
With that, on the Max firmware:

- the guide's fifth-order example gives the guide's B, 0.0556 0.0185 -0.0741 -0.1111
  -0.6667 (`01 Partial Fraction Expansion.script`);
- an independent seventh-order case, (s+5)/((s-4)(s+2)(s-3)(s+1)(s-1)^3), gives all
  seven coefficients.

On the CE firmware (99 registers), a fourth-order case works and the fifth-order
example gives Error 10, as the guide says. CTest `voyager-firmware`
(`tests/firmware.c`) checks all three cases.

The original 15C (64 registers) still gives Error 10 at order 4
(`verification/order-4-on-15c.script` and `.log`), as recorded in 0.16. The
program, its 20 data registers and matrix A need more than 64 registers. The
guide's "order 4 in default mode" means the CE's 99.

## The 15C's firmware

Any 15C skin or face now runs:

- the original 15C;
- the CE's default mode (99 registers);
- Max, the CE's 15.2 mode (195 registers): Nonpareil's `15c-192`.

The CE's 15.2 code turned out to be the same 15C-192 patch plus a GTO CHS limit
fix, now included. Provenance and every Nut address: `ncd/15c/README.md`.
