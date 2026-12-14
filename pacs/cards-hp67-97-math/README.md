# HP-67/97 Math Pac I — executable source corpus

**All19 programs,39 exact source sides** are included, each with selected
published numerical examples executed on HP-67 and HP-97. This is one of the
original ten requested HP-67/97 application pacs, not the extra Standard Pac.
This completes Math source-program coverage, not every example or branch, and
does not complete the other original25 pacs.

All34 words of each included side are preserved exactly from the original
Teenix archive, including status/header and checksum words. No instruction,
status, or checksum is synthesized or repaired. `../sources/teenix/math.zip` is the
unchanged original from https://www.teenix.org/HP-67%20Math%20Pac%20I.zip;
its digest also matches the independently recorded incoming inventory.

The numerical oracle is Hewlett-Packard's published manual:
https://literature.hpcalc.org/community/hp6797-pac-math-en.pdf,
SHA256 `7f64927104070d8b2e4af8be60bb0d0cfb936634871262e9127a7d6994bb9d58`.
The fetch tool already pins this manual.
A–E labels are ASCII renderings of the corresponding source BMP labels, with
shifted functions included where relevant. Original copyrights remain unchanged.

## Execution coverage

Every included program executes selected published examples after loading the
exact source side(s) on fresh HP-67 and HP-97 instances. Except Matrix Solutions (see below), a second check keys
the `.listing` through the HP-97 ROM, runs the scenario, writes cards through
the ROM, and reloads/runs those cards on fresh instances of both models.
Except MA02, listings are ROM SST display dumps of all224 slots, including
unused padding, not independent manual transcriptions. The roundtrip supports
the harness; the published numerical outputs are the external execution oracle.

| Program | Checked published outputs and limitations |
| --- | --- |
|01 Factors and Primes|All factors of924 and3623; AUTO prime-search completion; transient prime displays not asserted|
|02 GCD, LCM, Decimal to Fraction|GCD14, LCM7714 and fraction approximations through173; printed coefficients s,t and AUTO pi sequence not asserted|
|03 Base Conversions|Three octal-address conversions from example1; other bases/examples pending|
|04 Optimal Scale, Plotting|Final scale efficiencies100% and80%; plotting/user-function example pending|
|05 Complex Operations|Final imaginary component of each operation in all three examples; transient real components and earlier cube roots not asserted|
|06 Polynomial Solutions|Final root/component in each of the four examples; intermediate roots not asserted|
|07 4x4 Matrix Operations|Both examples: four circuit currents, determinant and all16 inverse entries; manual output instead of AUTO, optional data-card recording omitted|
|08 Solution to f(x)=0|Both published root examples, including residual in example2; manual functions entered through physical keys|
|09 Numerical Integration|Discrete example: trapezoidal16.68 and Simpson16.58; explicit-function example pending|
|10 Gaussian Quadrature|Both finite and infinite interval examples,2.30 and0.92; manual functions entered through physical keys|
|11 Differential Equations|Both examples: first-order three (x,y) pairs; second-order five pairs through x=0.5, using manual output instead of AUTO|
|12 Interpolations|All published linear, Lagrangian and finite-difference example values|
|13 Coordinate Transforms|Both 2D and3D examples; final coordinate of each transformation asserted, preceding printed coordinates excluded|
|14 Intersections|All three examples; final y coordinates asserted, preceding printed x coordinates excluded|
|15 Circles|Examples2–3 radius and final y coordinates; AUTO example1 and preceding printed coordinates excluded|
|16 Spherical Triangles|All three examples, every solution component; example3 uses manual output instead of AUTO|
|17 Gamma Function|All three published gamma arguments/results|
|18 Bessel and Error Functions|All four examples: J5,J0,J1,I3 and both erf/erfc pairs; stack exchange checks the retained companion value|
|19 Hyperbolics|All twelve ordinary and inverse function examples|

The source MA01 card starts with AUTO enabled. Its direct-load scenario presses
E to select manual mode; the ROM-keyed listing begins in manual mode and uses
`MA01A.stamp.examples` without that initial toggle. The numeric examples are
otherwise identical. This does not alter the source status header.

Scenario `fix N` presses the calculator's display-format keys, and `key XY`
presses stack exchange on each model. These are physical operations, not direct
state edits. Display format is set explicitly when the manual specifies it or
a preceding run changed it before ROM-card writing.

## MA02 prefix: independent evidence

The original L02b prefix is `[0,7050ab5,7050ab5]`; the last two source words also
equal7050ab5. The earlier strict decoder rejected this. Before accepting it,
manual pages108–109 (L02-01..02) were independently transcribed into199
instructions and physically keyed into the HP-97 ROM. The resulting ROM-written
cards pass the published GCD/LCM/fraction examples and fresh HP-67/97 reloads.

All224 ROM SST instruction displays match between that manual-derived oracle
and the candidate exact source words. All program payload words match; only
word0 (status) and word33 (checksum) differ on each side. The oracle was written
after the example, which leaves display/flag status different from source.
The exact differences and original oracle card bytes are preserved under
`../sources/teenix/math-ma02-oracle/`, including its runtime log and manual
mnemonics. They are reference artifacts, not extra library sides.

The converter now accepts only the observed prefix forms: three zero words,
or zero followed by two copies of the final checksum, with the existing final
checksum-duplicate check still required. Tests reject altered prefix words and
mismatched duplicate checksums. No general permission to ignore prefix data or
repair checksums is inferred. Source-integrity tests additionally compare the
current MA02 ROM displays against the independently written oracle.

## Remaining work

Program09 explicit-function coverage and additional examples/branches remain
pending. Matrix Solutions has direct four-side execution coverage but no separate
ROM-keyed stamping scenario. Other original requested pacs remain unfinished;
downloaded manuals and unverified source bytes do not count as implementation.

CTest `card-math-*` covers source integrity and direct-load scenarios;
`card-stamp-math-*` covers ROM keying/write/reload. Passing these scenarios
does not prove every branch or every published example.

## User-function authoring and source boundaries

MA08 and MA10 scenarios replace the documented user-function slots with the
primary manual's functions through the stock PRGM/GTO/SST/DEL and instruction
keys on each model. `patch OFFSET:COUNT` selects the preceding slot and removes
COUNT slots; each `instruction HP67_CODES/HP97_CODES` supplies one instruction's
physical key sequence; `run 0` requires exactly COUNT records and returns to RUN.
The harness bounds slots to224, checks key syntax/existence, rejects unfinished
edits, and does not write program memory. Scenario authors remain responsible
for supplying one complete instruction per record and choosing the documented
user area. Regression tests reject malformed edits and prevent card publication.
`key DEG` and `key RAD` use the physical mode keys.

The source XML cards remain unchanged; example functions exist only in the
runtime calculator and temporary ROM-written validation cards. The second
function overwrites the first at the same documented entry point, including
when examples repeat after reload. MA09 has only one112-slot source side; its
224-slot ROM display listing includes the unused second half. The harness's
second written side is a temporary validation artifact, not another source side.
The archive's Math L09.txt appears to repeat MA08 text, so it is not used as an
instruction or numerical oracle. MA09 uses the pinned HPP bytes and the original
HP numerical-integration manual example instead.

MA11's manual function belongs immediately after LBL E at step148, before
existing algorithm steps149–168. Its scenario replaces the76-slot tail with
that function followed by all20 original algorithm instructions and unused
R/S padding. This preserves the algorithm order and gives the same layout as
inserting the function with the manual's editor procedure. Replacing the whole
tail makes the two examples and post-write reloads repeatable without accumulating
functions. The first function is the PDF60 sequence; the second uses ENTER and
multiply for the PDF61 square operation. All changes go through physical keys;
the archived card bytes remain exact. Example2 selects manual output to check
each published pair rather than inspecting transient printer output.

## Four-side matrix workflow

MA07A and MA07A-2 are Matrix Setup; MA07A-3 and MA07A-4 are Matrix Solutions.
The direct scenario keeps one calculator alive, enters the primary manual's
matrix, and loads Solutions without resetting the matrix registers. Both manual
examples pass on fresh instances of each model. The second example selects
manual output to assert every inverse entry. FIX1 before Setup follows the manual's
intermediate display; Solutions' source card restores FIX2. Optional magnetic
data-card recording in example1 is omitted; input uses the same matrix directly.

Scenario `card BASENAME` loads a card beside the scenario file via the existing
reader and waits for completion. It is permitted only during direct verification;
ROM-key/write/reload mode rejects it, so a scenario cannot replace the program
being stamped. The Matrix Setup listing and `.stamp.examples` validate Setup's
published example2 intermediate result through ROM writing and fresh reloads.
Matrix Solutions has no separate ROM-keyed stamping claim. Missing and wrong
Solutions second-side regressions fail on both models against numerical outputs.

Card filenames separate the pac prefix and program number with a hyphen. The manifest keeps the original IDs for saved selections.
