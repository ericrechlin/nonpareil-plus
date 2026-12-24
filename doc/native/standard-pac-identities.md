# HP-67 and HP-97 Standard Pac identities

Research checkpoint, 2026-11-13, against repository base `3a5be2a`.
These must be separately identified catalog products. Their inventories have
the same fifteen titles, but at least their Diagnostic programs have different
instruction sequences and expected results. Executing the current archive on
both calculator models does not certify both official packs.

## Primary sources

Downloaded the complete Hewlett-Packard manuals, retaining local research
copies at `/tmp/np-standard-manuals/hp67.pdf` and `hp97.pdf`:

| Manual | Scan/catalog | SHA256 |
| --- | --- | --- |
| HP-67 Standard Pac, Revision D, November 1978; rear-cover 00067-90021 | [catalog](https://literature.hpcalc.org/items/992), [PDF](https://literature.hpcalc.org/community/hp67-pac-standard-en.pdf) | `cb6003c270100f04848457acdf415722aef48a9ea5cd45cb7adfeaccf0540027` |
| HP-97 Standard Pac, Revision C, May 1977; rear-cover 00097-90011 | [catalog](https://literature.hpcalc.org/items/2152), [PDF](https://literature.hpcalc.org/community/hp97-pac-standard-en.pdf) | `eb5e8f80c6babe2d10206da355fd20841316157a5f3d1ba02d8cfda0e393bedb` |

The HP-97 catalog metadata says part number 00097-90010; its scanned rear cover
says 00097-90011. Preserve that distinction instead of silently changing either.
These are different publication dates: a difference is established between
these editions, not necessarily between every historical revision.

## Program mapping

The contents and listing locations map one-to-one in both scans. PDF pages are
one-based; the listing references below are printed page labels.

| Number | Title in both inventories | Listing pages (PDF) |
| --- | --- | --- |
| 01 | Moving Average | L01-03/04 (98–99) |
| 02 | Tabulator | L02-03/04 (102–103) |
| 03 | Curve Fitting | L03-03/04 (106–107) |
| 04 | Calendar Functions | L04-03/04 (110–111) |
| 05 | Annuities and Compound Amounts | L05-03/04 (114–115) |
| 06 | Follow Me | L06-03/04 (118–119) |
| 07 | Triangle Solutions | L07-03/04 (122–123) |
| 08 | Vector Operations | L08-03/04 (126–127) |
| 09 | Polynomial Evaluation | L09-03/04 (130–131) |
| 10 | Matrix Operations | L10-03/04 (134–135) |
| 11 | Calculus and Roots of f(x) | L11-03/04 (138–139) |
| 12 | English–SI Conversions | L12-01/02 (140–141) |
| 13 | Arithmetic Teacher | L13-03/04 (144–145) |
| 14 | Moon Rocket Lander | L14-01/02 (146–147) |
| 15 | Diagnostic Program | L15-01/02 (148–149) |

This is an inventory mapping, **not an all-instructions equality certificate**.
OCR of listing glyphs is unreliable; this pass visually verified the decisive
Diagnostic listing differences. A complete normalized comparison of 01–14
remains work, even where their described functions agree.

## Differences with implementation consequences

Diagnostic, printed 15-01 and L15-01: HP-67 starts with a clear-registers
subroutine at LBL 0; LBL A occurs at step 035. Its first checkpoint is 57.0 and
final checkpoint is -8.888888888 E-88. HP-97 instead starts with LBL A at 001,
clears flag 3 at 005, then enters the digit-pattern test. Its first checkpoint
is -7.777777770 E-77 and final checkpoint is 10000000.00. This is different
program logic, not different printed numeric keycodes for the same operation.

The archive's `SD1-15A.txt` identifies itself as HP-67, yet its opening sequence
matches the HP-97 listing, including LBL A/CF3/digit entry and the subsequent
register test. The existing rejected final 10000000.00 matches the HP-97 oracle.
This strongly identifies an oracle/provenance mismatch; it does not by itself
accept the binary card, verify every intermediate diagnostic, or prove why the
archive carries that label. Do not repair source bytes to make it match HP-67.

Vector Operations, L08-01 (PDF124), documents another important distinction:
the same PRST instruction at steps 064/090/112 prints the stack on HP-97 but
temporarily displays its registers on HP-67. A model-specific output contract
can therefore differ without different card instructions. HP-97's running
instructions (PDF6, printed iv) select MAN printer mode. Numeric-only tests
cannot certify the printer behavior of that official pack.

Archive member SHA256 values, read directly without extraction or modification:

| Member | SHA256 |
| --- | --- |
| SD1-15A.txt | `9dc1c192665b39fa9b35d64c5cb6cc9d0069d82ebdb6aca4aa40651554959578` |
| SD1-15A_1 Diagnostic Program.hpp | `7e9a8852d18125a42390e5ca14dfe0d64e0453d997fefefc1192ff2fd8526bb5` |
| SD1-15A_2 Diagnostic Program.hpp | `742513606b521297383ede18832479dd987d04160265ab68674658651994e41f` |

## Scoped implementation plan

1. Add separate HP-67 Standard and HP-97 Standard catalog identities with manual
   edition metadata. Retain existing identifiers as compatibility aliases;
   share content-addressed card payloads only where source equivalence is proved.
   Do not immediately relabel every existing archive card as official HP-97.
2. Audit Diagnostic first: compare all ROM-decoded card instructions with the
   HP-97 listing, then test initial/intermediate/final checkpoints and paper on
   97. Obtain or independently key the HP-67 edition through the real ROM for
   a separately attributed derivative; do not stamp an unverified source card.
3. Normalize operation names/operands, not raw model keycodes, when comparing
   all 01–14 listings. Record every differing slot and publication revision.
   Use visual review to resolve OCR; keep disagreements explicit.
4. Extend paired acceptance with model-specific output checks: HP-97 paper in
   MAN mode, HP-67 timed stack review, and controlled Moon Rocket Lander input.
   Reuse numeric examples where independently verified for both manuals.

At this base the library's 13/15 programs and 26 sides are a partial archive
execution checkpoint across two models. They are not 13 verified official
programs from each of two separately audited packs. Calculus contains a disclosed
ROM-written example function rather than an exact second archive side. Preserve
that provenance and all existing coverage limits during the catalog split.

No pac data, emulator, frontend, or runtime acceptance was changed or executed
in this research checkpoint. Only source downloads, inventory/listing inspection,
and read-only archive/hash checks were performed.

## Implemented edition variants — November 13, 2026

The follow-up adds two separate catalog identities:

| Collection | Pac identity | Included manual programs | Coverage |
| --- | --- | --- | --- |
| `cards-hp67-standard` | `standard-hp67-revd` | 01,02,05,06,07,08,09,11,12,14,15 | 11/15 programs, 21 sides |
| `cards-hp97-standard` | `standard-hp97-revc` | 01,02,05,06,07,08,09,11,12,14,15 | 11/15 programs, 21 sides |

These are explicitly **manual-keyed, ROM-written derivatives**, not original
factory-card images. Each collection pins its own manual edition, pages,
authoring calculator and output hashes in `provenance.json`. The existing
`standard67` archive collection and all its identifiers/payloads remain intact.
The original eight variant sides plus34 common derivative sides do not mean
two complete official packs. No
core, UI, stamping tool, or 0.11 artifact changed.

### Complete listing comparison, with four unresolved glyphs

All fifteen programs were compared by normalized operations and operands,
retaining case-sensitive labels, direct I versus indirect i, and every digit
instruction. Full transcripts and detailed methods are retained under
[`pacs/standard-identities`](../../pacs/standard-identities/README.md).
Page render hashes and original PDF hashes identify the reviewed sources.
This is manual visual review, not two independent OCR extractions.

- 01, 02, 05, 06, 08, 09, 11, 12, and14 have no differing operation/operand slots found.
- 03 has 182 resolved equal slots; faded slot173 remains `UNKNOWN` in both.
  The archive corroborates multiplication, but does not establish the manual.
- 04 has 190 resolved equal slots; the faded STO operand at062 could be6 or8.
  The archive corroborates8; this remains explicitly unresolved.
- 10 has faded RCL operand086 (6/8);13 has faded digit016 (6/8). Earlier
  confidence in reading these as6 was withdrawn after actual ROM rejection.
  Matrix039 was separately resolved as RCL9. Programs03/04/10/13 are excluded
  from official-manual additions; archive agreement is not primary proof.
- 07 differs at129: HP67 `GTO 9`, HP97 `RTN`. HP67 adds `LBL 9; RDN; RDN; RTN`
  before the terminal R/S: 177 versus173 printed slots.
- 15 is a different algorithm: 224 versus203 printed slots, separately
  transcribed and separately ROM-keyed. HP67's LBL A is035; HP97's is001.

Same manual instructions alone do not certify existing archive bytes. The
common programs were therefore not silently duplicated into the new manifests.
Calculus keeps its existing disclosed example-function derivative provenance;
Moon gameplay remains outside this executable variant checkpoint.

### Diagnostic archive is not an exact HP97 manual card

Full ROM SST auditing found two missing instructions in the unchanged archive:

| HP97 manual slots | Archive slots | Alignment |
| --- | --- | --- |
| 001–154 | 001–154 | equal |
| 155 | absent | RCL I missing |
| 156–162 | 155–161 | equal |
| 163 | absent | RCL I missing |
| 164–203 | 162–201 | equal |

Archive slots202–224 are R/S padding. The unchanged archive does reach HP97's
final `10000000.00`, but that does not certify its instruction stream. The
archive audit fixture, source member/payload hashes and full224-slot dump are
retained separately; no source card words were edited to repair it.

The HP97 derivative was keyed from the complete203-slot manual listing using
unchanged `np-stamp-card`, then ROM-written and reloaded. The HP67 derivative
was keyed directly into the HP67 ROM from its224 physical-key instructions.
Every one of its224 SST readback slots must equal the manual operation's keycode;
this caught a wrong ABS mapping that final-value testing alone missed. Rejected
attempts and readbacks remain evidence. The included card uses h,6 (35,64) for
ABS, confirmed by the ROM key table, and passes the full exact listing check.

### Actual ROM acceptance

`tests/test_standard_identities.py` builds only a test driver that includes the
existing `tools/stamp_card.c` helpers unchanged. It performs no direct
program-memory/card-word/register construction. Every subprocess has a180-second
bound. Accepted output cards are reproduced byte-for-byte by fresh ROM keying,
execution and card writing, then loaded on fresh67/97 instances.

| Case | Asserted result |
| --- | --- |
| HP67 Diagnostic | initial57.0; timed -888.9-90 and -8.889-88; final -8.888888888-88; no HP67 paper |
| HP97 Diagnostic | initial -7.777777770-77; final10000000.00; all3 MAN-mode paper lines |
| HP67 Diagnostic on97 | same numeric oracle plus its three distinct published formatted paper lines |
| Triangle, both editions | published examples1–3 numeric/stored dimensions; all21 printed numeric outputs on97 |
| HP97 Triangle example3 | paper area1610.64, GS132.24, HDG10.02; final X25.00 |
| HP67 Triangle example3 | paper area1610.64, GS132.24, HDG10.02; final X1610.64 |
| Existing Vector example1 |67 timed T/Z/Y/X review:0.00,90.00,216.97,219.64;97 MAN paper with matching T/Z/Y/X labels |

The HP97 Triangle listing's final display difference is preserved. An initial
HP67-derived display expectation failed; the corrected test asserts the manual's
printed outputs and records returned X separately, without changing the listing.
The first full-suite failure was a test decoder's incorrect Z font index; it is
retained, and the final suite uses the correct index37 with unchanged expected
published output. This does not qualify every branch of every program.

Reproduce with a prepared, isolated calculator tree containing67/67.kml and
97/97.kml (stock ROM assets), and an isolated host build:

```sh
python3 tools/prepare_models.py --output build/stamp-calculators --models 67 97
cmake -S . -B build/identity -DCMAKE_BUILD_TYPE=Release
cmake --build build/identity --target np-stamp-card -j4
python3 tests/test_standard_identities.py --build build/identity \
  --calculators build/stamp-calculators --output /tmp/new-standard-identity-run
```

The output directory must be new. No ADB, Windows execution, release publication,
or upstream push was used. Better primary scans are still needed to resolve
03/173,04/062,10/086 and13/016; their uncertainty does not affect07/15.
Negative evidence and rejected key listings are retained outside this repository.

### Legible common-program continuation

The two edition catalogs now each contain **11/15 programs, 21 sides**. The
34 added sides cover 01,02,05,06,08,09,11,12 and14. Both editions' normalized
operations and operands match for these programs; payload equality is disclosed,
not presented as proof of original factory-card identity. Programs03/04/10/13
remain excluded in their entirety. Existing07/15 payloads and the legacy archive
are unchanged. Program12's 81- and90-step sides are independent programs, while
11 includes all112 algorithm instructions plus25 printed function instructions.

`tests/standard_operations.py` translates the reviewed normalized operations to
physical HP97 keys. `tests/test_standard_common.py` keys them through the existing
stock-ROM harness, writes actual cards, reloads fresh67/97 ROM instances and
compares every active SST slot. Regenerated payloads must match both edition
catalogs byte for byte. No card words or program memory are synthesized. Every
subprocess is bounded to180 seconds. The paired listing-page hashes remain in
`reviewed-page-hashes.json`; each catalog records PDF hashes and listing pages.

Additional selected runtime coverage, beyond the numeric stamping scenarios:

| Program | Actual model-specific checks |
| --- | --- |
| 01 Moving Average | Both averages; C reviews225,240,198,222,207,183 as67 timed displays/97 paper; real data-card write, close/reopen, program+data reload,225 A gives7.00 then212.50 |
| 02 Tabulator | First12-input percentage/row sequences; five-column D percentages and C totals,67 timed/97 paper |
| 05 Annuities | Six financial scenarios; five-decimal refinement1.17700 and annual14.12399; mortgage review360,.75,241.39,30000,0 as timed/paper outputs |
| 06 Teaching | Selected example1 variants; complete retail/wholesale pairs in example2; physical EXP between I/O stops yields3.24,7.40,47.26,210.32; no MAN paper |
| 08 Vector | Three examples; example1 stack review0,90,216.97,219.64 with T/Z/Y/X paper labels on97 |
| 09 Polynomial | Full quadratic4.18,-.10 and cubic2,-1,1.73,1 output sequences; HP97's unstarred-1.00 indicator preserved |
| 11 Calculus | Physical ROM pi, n3/n10 integrals1.685750251/1.685750355; root timed.25,.24,.24; published graph example and changed step size; no paper |
| 12 Conversions | Both independent sides;9.53 rounded to10 then10.00;75 b b gives807.29, load independent side2 preserving full X, B gives851739.50 |
| 14 Moon | Published initial-50.0500, fuel60, countdown3,2,1,0; controlled first-window burn5 and zero-burn paths; no paper |

Moon has no published complete numerical flight. Its terminal-90 and-85 checks
are explicitly **listing-derived**, supplementary to the published initial and
input-window contract. Runtime coverage is selected examples, not every branch:
Tabulator's printed-input example3 and Teaching's middle example1 variant are
not added coverage. No claim is made for the four ambiguous programs.

Failures on the way include an initial Calculus
fixture that failed to set up the correct function parameters, an omitted
unstarred HP97 cubic indicator, an incorrect test-only physical pi key mapping
(f EEX instead of f divide), and a temporary SST-test manifest missing required
provenance. These were fixture corrections, not listing changes.

Reproduce the continuation after the same isolated build/model preparation:

```sh
python3 tests/test_standard_common.py --build build/identity \
  --calculators build/stamp-calculators --output /tmp/new-standard-common-run
python3 tests/test_standard_identities.py --build build/identity \
  --calculators build/stamp-calculators --output /tmp/new-standard-baseline-run
```

This is new development data only. Released0.11 artifacts remain immutable.

### Alternate primary scan follow-up

A distinct Internet Archive English HP67 scan is the **same RevD November1978**
printing, confirmed from rear cover00067-90021 Rev.11/78 rather than its catalog's
1976 date. It still leaves03/173,04/062,10/086 and13/016 unresolved. German HP67
July1976 and HP97 May1979 scans offer stronger8 readings for Teacher016 and
corroboration for Calendar062, but belong to different editions and do not
certify the accepted English sources. Curve173 remains near-absent, and
Matrix086 remains ambiguous. No normalized instruction, accepted card, or
catalog changed. Provenance, edition crops and all four cell comparisons
are retained outside this repository for review before any additions.

## The four cells settled; both editions complete — November 15, 2026

No scan prints 03/173, 04/062, 10/086 or 13/016 legibly, so each is now settled
by the manual's own maths instead: its published example, or for 03/173 its
printed formula, worked independently, with every other candidate keyed into the
HP-97 ROM and rejected. Archive agreement is corroboration only. The transcripts
keep the cells `UNKNOWN` as read; `pacs/standard-identities/normalized/resolved-cells.json`
records the readings, and `tests/standard_operations.py` substitutes them.

| Cell | Reading | Settled by | Rejected |
| --- | --- | --- | --- |
| 03/173 | `×` | the printed exponential curve y = a e^(bx): steps 152–172 leave ln(y/a) and 1/b, so x = ln(y/a)/b; a constructed fit projects 2 ln 10 = 4.61 only with `×` (no published example reaches this step) | the other 48 one-key operations |
| 04/062 | `STO 8` | example 04-03/04 | `STO 6` gives 12.111976, printed 12.281976 |
| 10/086 | `RCL 8` | the cofactor R3·R8 − R2·R9, and example 1's printed inverse (all twelve lines) | `RCL 6` (and `RCL 0`) print α2 −0.02, printed −0.03 |
| 13/016 | `8` | example 13-03's 22 prompts | `6` gives 8.5, printed 1.4 |

Both edition catalogs now hold **15/15 programs, 29 sides**. The eight added
sides per edition are byte-identical between editions, ROM-written from the
transcripts like the other common programs, and carry the manual SET STATUS
(DEG, FIX 2, flags clear: the same box in both manuals for all four).
`tests/test_standard_common.py` now covers 13 common programs. Two plans were
added because the published examples alone did not reach the settled steps:
`STD10.plan` checks the printed inverse (HP-97 paper; HP-67 timed displays) and the
products, and `STD03.plan` adds the exponential projection. With these readings,
each transcript equals the archive card's instruction stream step for step.
Candidate runs, including the ones that show why the plans were needed, are
retained outside this repository.
