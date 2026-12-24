# HP65 Standard archive verification

The archive contains **20 distinct programs**, covering the **19 numbered
positions** in two official Standard Pac editions. STD01A Personal Investment
and STD01B Day of the Week are separate programs: June 1974 replaces Investment
with Weekday as program 1. They are not halves of one program.

All 20 archived programs have selected primary-manual examples executed by the
HP65 ROM: **147 exact display assertions**, plus two deliberately failing
old-edition controls. This is example coverage, not exhaustive verification of
branches, input domains, every printed example, or physical magnetic hardware.
No new runtime cards are needed. Legacy bytes, filenames, metadata, shared
catalog, core, and frontends are unchanged.

## Sources and revisions

The original English manual is pinned in `inventory.json`:
https://literature.hpcalc.org/community/hp65-pac-standard-en.pdf
SHA256 `c85bea9017473f8cb707bb21b1e6901e263792e58fb6b3da3a8867ae23e0643d`.

The additional primary source is HP's **June 1974 / Rev 6/74** English manual:
https://literature.hpcalc.org/community/hp65-pac-standard-en-rev674.pdf
26,856,197 bytes; SHA256
`897cd305a882900e122d15254996d30b6cd2ed92bb162b719ce8eb07afbf899e`.
It was retrieved for this verification and retained locally at
`/tmp/np65-standard-rev674.pdf`; the runner can verify a supplied local copy.
PDF pages are printed pages plus two. Key boxes and expected outputs were read
from rendered primary scans, not inferred solely from OCR.

`inventory.json` pins the complete bytes of each of the 20 legacy files,
including CARD/HELP text. Nineteen instruction streams independently match the
pinned Teenix HPP conversion (all 100 steps). Teenix has Weekday but no Investment.
The overlaps include archive STD14A versus Teenix STD14B, and STD15A versus
STD15B; suffix equality alone would miss these matches. Source files and the
existing source-overlap record remain unchanged. Stream equality is supporting
provenance, not execution verification.

| Card | Primary manual used | Selected evidence |
| --- | --- | --- |
| STD01A | Original p10 | Savings, withdrawal, changed rate, future anniversaries and monthly earnings |
| STD01B | June 1974 p9 | August 27, 1939 is Sunday |
| STD02A | Original p13 | Ten ages; mean, sample/population deviation and standard error |
| STD03A | Original p16 | Chicago–St Louis–New Orleans distances and headings |
| STD04B | June 1974 p17 | Binary 110 to octal 6 |
| STD05A | Original p19 | Body surface area and cardiac index |
| STD06A | Original p22 | PI matching capacitances, inductance, recalled inputs |
| STD07B | June 1974 p25 | Horizontal distance at station, sea level, specified elevation |
| STD08A | Original p27 | 212 F to 373.15 K |
| STD09A | Original p29 | 10 pounds to 4.54 kg |
| STD10A | Original p31 | 2400 cubic cm to 146.46 cubic inches |
| STD11A | Original p33 | Present value of quarterly compounded investment |
| STD12A | Original p36 | Mortgage payment, inverse principal, changed rate and frequency |
| STD13A | Original p40 | Reconciliation, outstanding totals and counts |
| STD 14B | June 1974 pp44–45 | User function, bracket changes, root and residual |
| STD 15B | June 1974 p47 | Real roots and complex conjugate components |
| STD16A | Original p50 | Right triangle, composite area with circular cutout |
| STD17A | Original p53 | Complete published NIMB game ending in 55178 |
| STD18A | Original p54 | Diagnostic I final display from fresh calculator |
| STD19A | Original p56 | Diagnostic II final display from fresh calculator |

Revision distinctions are intentional:

* 04B takes bases with A/B and the integer with C; the earlier 04A has a
  different stack-input workflow.
* 07B takes two station elevations and an optional target elevation. Running
  the earlier 07A elevation-difference example produces 9987.64, not 9987.34.
  The runner requires this mismatch as a revision control. June 1974 p25 also
  has an internal typo: narrative reflector height 4.75 versus instruction
  table 5.75. The accepted scenario follows the explicit table's 5.75 and
  obtains all three printed results; it does not silently substitute 4.75.
* STD 14B accepts tolerance at A,
  bracket endpoints at B/C, solves with D, and calls a user function at E.
  The June example function is keyed through the ROM, saved, then reloaded
  into a fresh calculator. Its constant is entered after reload because the
  magnetic program does not carry data-register contents. No live program
  memory or register injection supplies answers.
* STD 15B computes real or complex roots. June p47 explicitly prints real roots
  -1.50 then -1.00; the earlier edition prints the reverse. The second failure
  control requires the earlier root-order expectation to fail. The complex
  example agrees with both editions.

No claim is made that missing older 04A/07A/14A/15A *revisions* were imported or
executed. Every numbered position has a verified archived version; the archive
is a mixture of editions. There are no unresolved source discrepancies for the
selected accepted examples, with the 07B printed-input conflict disclosed above.

## Reproduce

From the checkout, after building the HP65 core:

```sh
python3 tools/test_hp65_standard_examples.py build/hp65 \
  build/all-calculators/65/65.kml \
  --manual pacs/manuals-hp65/65-standard.pdf \
  --revised-manual /tmp/np65-standard-rev674.pdf
```

The dedicated runner validates inventory, evidence/scenario hashes, legacy
hashes, and HPP step overlaps; compiles the existing approved ROM harness with
warnings as errors; runs all scenarios and requires both numerical controls to
fail for their exact expected reason. The PDF options are optional for offline
execution, but were supplied for qualification. Full run log:
`/tmp/np65-standard-complete.log`.

`evidence.json` records per-program primary edition/pages, coverage, exact
assertion counts and hashes. These records supersede load-only coverage for the
selected scenarios; source-file counts are never counted as numerical passes.
