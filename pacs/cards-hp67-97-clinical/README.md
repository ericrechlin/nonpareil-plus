# Clinical Lab and Nuclear Medicine — partial primary-manual corpus

Three of19 programs, six ROM-written sides. Other16 programs are manual-listing research only, not included executable entries.01 Beer’s Law uses the complete136 instructions in primary PDF112–113;02 Protein Electrophoresis uses all148 in PDF114–115. 04 Body Surface Area uses all147 instructions in PDF118–119 and both published examples in PDF31–32 (metric Dubois1.78/Boyd1.76; imperial conversions162.56cm/50.80kg and Boyd1.52). No preexisting source card bytes were located for this pac.

The stock HP97 ROM receives the physical key sequences, executes the independent manual examples, writes actual magnetic-card sides and reloads them in fresh67/97 instances. Source listings, mnemonic transcriptions and cards are separately hashed; integrity checks are not numerical proof. Physical keys select the primary FIX2 and print flag0-on state. Actual examples are PDF20 for01 and PDF24–25 for02.

The isolated tests/clinical_outputs.c driver leaves shared stamp/core code unchanged. It decodes actual HP97 printer glyph pixels using the calculator’s character generator and saves PBM paper artifacts; HP67 independently samples ordered pause-display transitions and saves timing logs.01 checks13 printed numerical rows through conversion, concentration and reprint;02 checks30 through all five percentages, five gram amounts, A/G and reprint. 04 adds7 rows through both methods and the imperial reprint. Combined50 rows and corresponding ordered HP67 displays are asserted. Printed paper formatting beyond exact numerical glyph rows is not claimed, nor are unexercised program branches.

The expanded output check caught an early, unpublished02 keycode-mapping error (X=Y encoded as X-not-equal-Y), which stopped after the first fraction despite a passing final A/G result. The corrected mapping is checked against the ROM keyboard table; no early candidate is included here. Negative controls deliberately change3.70 to3.71 and require the intended paper/display mismatch, exit1 and no sanitizer diagnostics. HP97 also rejects a missing expected paper row.

No catalog/core/UI/frozen-release edits. This is selected published coverage for3/19, not a complete pac claim.

Clinical03 is held outside the manifest: its five percentages and reprint match the primary example, with the expected final range error, but one CLX restores6.53 on both ROMs while PDF29 shows0.00. Research files preserve this mismatch without treating the observed6.53 as a published oracle. See research-cl03/README.md. The isolated driver's final-display assertion also rejects a deliberately wrong1.79 after correct1.78 output on both models.

## Completion: 19/19 programs from the printed listings

CL03 and CL05-CL19 were added from the manual's HP-97 printed listings (PDF 116-149)
with the closed loop in `../manual-transcription/README.md`:
1. ROM PRINT: PRGM print-back must equal each `<ID>.transcription`.
2. Published examples and printed rows (actual HP-97 paper, HP-67 pause displays) run
   on the keyed program.
3. The ROM writes the card with the listing's SET STATUS, decoded from each card
   header by `tools/test_manual_collections.py`.
4. Fresh HP-97/HP-67 reloads rerun the examples.

The collection now has 19/19 programs and 33 sides. The CL01/CL02/CL04 checkpoint
above is unchanged: its files, manifest entries and the integrity test in
tools/test_clinical_cards.py are kept.

- CL03 (accepted): a blind re-transcription reproduces every published value.
  On both ROMs, the first key pressed while Error is shown only clears it. So the
  manual's single CLX (PDF 29) shows 6.53, and a second CLX gives 0.00.
  CL03.clx.examples presses CLX twice, and CL03.single-clx.negative keeps the
  literal sequence. research-cl03/ keeps the earlier attempt.
- Real card chains, with registers kept between cards:
  - CL04.chain-cl05 (PDF 37): the unrounded BSA gives the published 82.53 and
    109.76. Keying the rounded 2.15 fails (CL05.ex2-keyed-bsa.negative).
  - CL14.chain-cl13 (PDF 72): prior-activity correction, 15.70.
  - CL18.chain-cl19 (PDF 100-104): both t-statistics examples finish on CL19.
- CL13's printed-row plan still derives the CL14 decay factor on the keyboard
  (CL13.setup). The real chain covers the displayed values.
- Disclosures: CL15 Remark 2 swaps the r/b registers relative to the listing.
  Judgement calls are documented in the notes: CL14 step 131 (7), CL19 step 093
  (LSTX), and CL05 step 037 (SPC).

## Card-status restamp of CL01, CL02 and CL04 (0.13)

The checkpoint sides recorded flags 0 and 3; the manual SET STATUS is flag 0 only,
DEG FIX 2. Each was rewritten by the stock ROM from `CLnn.listing` plus
`CLnn.status.examples` (the unchanged examples followed by a status trailer). Only
header word 0 and checksum word 33 changed. CL01 reproduces byte-identically from
that scenario.

The original bytes are in ../card-status-audit/original/cards-hp67-97-clinical/; CL01.xml
there is the former sha256 059042d2.... The live card-art sample pin
(doc/native/card-presentation-samples/hp67-clinical/CL01.xml.art-anchors.xml card-sha256)
now names the new card. Earlier card anchor checks used the previous captured bytes, which are preserved.
No test validates those historical stages against the working tree.

Card filenames separate the pac prefix and program number with a hyphen. The manifest keeps the original IDs for saved selections.
