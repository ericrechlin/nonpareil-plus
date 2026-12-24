# HP-67/97 Standard Pac — partial executable checkpoint

Thirteen of15 programs (01–13) now have selected published-example verification.
There are29 library sides:27 exact archive sides and two ROM-written Calculus
sides. Moon Rocket Lander14 and Diagnostic15 are included but not verified, and
their descriptions say so. The
archive has28 sides; its one Calculus side is used as a listing source, not
included as an exact converted card. Standard is a separately
requested extension to the original25-pac list, not another completed original
application pac. Business Decisions remains22 verified programs/39 sides;
the existing49 HP-65 sides are unchanged.

Except the explicitly ROM-written Calculus pair, each XML preserves all34 source
card words, including side/status headers and
checksums, from the unchanged `../sources/teenix/standard.zip`. No card words were fabricated,
normalized or repaired. Optional BMP references are inert metadata.

Examples come from HP's Standard Pac English RevisionD, November1978:
https://literature.hpcalc.org/community/hp67-pac-standard-en.pdf
SHA256 `cb6003c270100f04848457acdf415722aef48a9ea5cd45cb7adfeaccf0540027`.
`tools/fetch_pac_manuals.py` pins the download. Labels are ASCII renderings of the archive's corresponding
BMP labels, checked against manual descriptions; they do not change program data.
Original Hewlett-Packard and source-archive copyrights remain unchanged.

## Evidence and limits

Each `.examples` runs through real calculator keys and checks ROM-rendered
numeric displays on fresh HP-67 and HP-97 instances. Most programs load both
source sides; English–SI Conversions has two independent single-side programs.
Calculus loads the explicitly ROM-written pair described below. `.listing` preserves HP-97 ROM SST source slots, including unused padding.
Calculus additionally has nine manually transcribed function instructions; it is
the only hybrid listing in this library. A separate test keys
that listing, executes the scenario, writes cards through the ROM, then loads
and executes the ROM-written cards on fresh instances of both models. That
roundtrip corroborates the harness but does not replace the original manual
example comparisons. No exhaustive branch or instruction-correctness claim is made.

| Program | Published scenario coverage |
| --- | --- |
|01 Moving Average|Selected running averages; real data-card write/read; no power-cycle claim|
|02 Tabulator|Column totals and grand total; paused row percentages not asserted|
|03 Curve Fitting|Three fits and predictions; only final fit coefficient asserted|
|04 Calendar Functions|Date difference, weeks/days, weekdays and resulting date|
|05 Annuities and Compound Amounts|Selected financial outputs from all six examples|
|06 Follow Me|Example1 first and memory-minimal teaching sequences; examples2–3 pending|
|07 Triangle Solutions|All three example areas plus stored dimensions; decimal98.2 substitutes for98deg12min conversion|
|08 Vector Operations|Final outputs of all three examples; transient pause values not asserted|
|09 Polynomial Evaluation|Final quadratic root, three polynomial values and final real part of complex roots; intermediate roots not asserted|
|10 Matrix Operations|Two determinants, three inversions, final products from examples1 and3; paused matrix elements not asserted|
|11 Calculus and Roots|Manual example4 root3.21 and derivative3.31; source algorithm plus manually keyed function|
|12 English–SI Conversions|Examples1 (unrounded),2 and4 on independent sides; rounding and cross-side example3 pending|
|13 Arithmetic Teacher|Example1 deterministic multiplication prompts and wrong-answer retries; final paused score not asserted|

Vector Operations ends its scenario by returning to the documented2D mode,
so the ROM-written card preserves the initial mode for the next fresh run.
Moon Rocket Lander still needs a controlled gameplay scenario. Diagnostic did
not match the manual final display: the source cards displayed10000000.00 on
both models after100million ticks and again after500million ticks. The later
edition audit identifies HP97-style logic but two missing manual
RCL I instructions (published155/163). It is included as the archive has it;
matching the HP97 final value does not certify official equivalence. See
`../../doc/native/standard-pac-identities.md` for separate manual-keyed
HP67/HP97 catalogs and exact alignment. No archive words were repaired.
Math and the two additional HP-65 Reed Relay sides remain pending.

Calculus source contains only the112-step algorithm. Manual example4's
nine-step function (PDF79–80) was keyed at113–121 after the ROM-dumped algorithm;
both resulting sides were ROM-written and tested on fresh67/97 instances.
An
attempt to combine the standalone archive card directly with the generated
function side failed on HP-67; the manual's MERGE workflow has not been
implemented in the harness. No source header was rewritten to hide that failure.
The included pair is a disclosed derivative containing the published example.

CTest cases `card-standard-*` check source integrity and direct execution;
`card-stamp-standard-*` check ROM keying/write/reload. Source integrity checks reject
unsupported model65 envelopes, oversized artwork metadata, invalid nibbles,
and mismatched archive/member/output hashes. Existing Business source tests
retain the known BD12 published-output mismatch rejection on both models.

Card filenames separate the pac prefix and program number with a hyphen. The manifest keeps the original IDs for saved selections.
