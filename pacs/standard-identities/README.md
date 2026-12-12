# Standard Pac edition audit and executable variants

The HP-67 Revision D and HP-97 Revision C manuals have the same fifteen program
titles but distinct program07 and15 listings. `comparison.json`, normalized
transcripts, and the two detailed comparison reports cover all fifteen; faded
03/173,04/062,10/086 and13/016 stay `UNKNOWN` in the transcripts, as read.
**Update, November 15, 2026:** each is now settled by the manual's own published
example or printed formula (`normalized/resolved-cells.json`,
`evidence/cell-resolution/README.md`), and programs 03, 04, 10 and 13 are in both
runtime catalogs. `reviewed-page-hashes.json` pins the exact
reviewed page renders; the two complete PDFs are pinned in `comparison.json`.
Rendering commands and local image roots are documented in the detailed reports.

The two runtime catalogs are `../cards-hp67-standard/` and
`../cards-hp97-standard/`. Each includes all fifteen programs (29 sides; 01,02,05,06,07,08,09,11,12,14,15
until November 15, 2026), attributed as manual-keyed ROM-written derivatives. These are distinct edition identities,
not a claim of original factory-card bytes. The old
`standard67` archive catalog stays unchanged and compatible.

`archive-manifest.xml` is an audit fixture, not a runtime catalog: it preserves
Diagnostic's original archive words. Its final result matches HP97 but it omits
published RCL I slots155 and163. `archive-diagnostic-provenance.json` pins the
original members and converted payloads. No archive source bytes were repaired.

`hp*-diagnostic.ops` transcribes each manual independently. The corresponding
key files are physical ROM input; `diagnostic-keymap.json` records key mappings.
HP67's224-step readback must equal `hp67-diagnostic-expected-sst.json`. HP97's203
slots are checked by real SST against its manual listing. Triangle has177 slots
in HP67 and173 in HP97; both full transcriptions are under `normalized/`.

## Results and failed attempts retained

`evidence/acceptance/suite.log` records the passing host suite. Numeric displays,
intermediate diagnostic checkpoints, all three diagnostic paper lines, all21
Triangle printed values, and Vector's timed display versus printed stack are
asserted. Paper PBMs and sampled diagnostic display histories are retained.
Transient partial scan strings in display histories are expected observations;
acceptance uses exact published checkpoints and stable final values.

Initial authoring attempts were rejected, with logs/readbacks retained:

- HP97 uppercase LBL A was incorrectly keyed as lowercase; corrected to21,11.
- HP67 lowercase labels need g,LBL,letter; f,LBL,f,letter produced GSB instead.
- HP67 ABS must be h,6 (35,64), corroborated by `ncd/67-97/67.asm`. Wrong mappings
  produced CHS, CLx or DEL and were rejected by full224-slot SST comparison even
  when an earlier final-value check happened to pass. Only the exact final
  readback and its new ROM-written cards are included in the catalog.
- HP97 Triangle's final X is25.00 in example3, although its paper correctly
  prints1610.64. The initial reused HP67 display assertion failed; the revised
  case checks published paper and stored dimensions, preserving this real
  edition difference instead of editing the program.
- The first full suite failed because its test-only paper decoder assigned the
  wrong character-table index to Z. Correcting index37 made the exact published
  Vector T/Z/Y/X output assertion pass; no printer/core code was modified.

All failed attempts are diagnostic evidence, not accepted payloads. Reproduction
commands and scope are in `../../doc/native/standard-pac-identities.md`.

## Audit correction — November 13, 2026 (after reviewed6620da8)

The initial confidence in Matrix10 and Teacher13 was overstated. Actual ROM
keying of those transcripts rejected the published examples:

- Matrix10 with RCL5 at039 and RCL6 at086 produced determinant4345.00 instead
  of4598.00. Enlarged primary comparison resolves039 as RCL9, but086 remains
  ambiguous between6/8. The normalized086 is now `RCL:UNKNOWN`.
- Teacher13 with digit6 at016 produced first prompt6.8 followed by8.5 instead
  of published1.4. The primary016 glyph remains ambiguous6/8 and is now
  `UNKNOWN`.

The archive and published-example agreement corroborate8 for both ambiguous
slots; neither proves the illegible primary opcode. Programs10/13 join03/04
in exclusion from official-manual additions. No archive byte or released card
was changed. The accepted07/15 variants are unaffected. Negative execution
logs and the rejected physical-key listings are retained under
`evidence/audit-correction/`. No output cards were published by these failures.

The earlier claims above that these glyphs were conclusively resolved are
withdrawn. Both manuals still appear to show the same streams; this is an
uncertainty in reading those streams, not evidence of a new edition variant.

## Legible common-program acceptance

`common/` contains physical-key listings and selected published-output scenarios
for01/02/05/06/08/09/11/12/14. `evidence/common/acceptance/suite.log` records
the passing exact-SST, ROM rekey/write/reload, both-model output and lifecycle
suite. `baseline-suite.log` records the passing unchanged07/15 and Vector suite.
Program12 has two independently loadable programs;11 includes its original25
function instructions. Moon terminal-90/-85 are listing-derived supplements, not
published full-flight examples. The four ambiguous programs remain excluded.
Negative fixtures and explicit selected-example limits are retained; see the
main report for reproducible commands and coverage.
