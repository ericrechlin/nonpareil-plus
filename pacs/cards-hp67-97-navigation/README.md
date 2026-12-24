# Navigation Pac I — programs from the printed manual listings

All 14 programs of the HP-67/97 Navigation Pac I, plus its six STAR DATA
program cards: 20 program cards, 39 ROM-written sides. Every program has
selected published examples checked on fresh HP-97 and HP-67 instances. Coverage is limited to the examples checked.

Primary manual: https://literature.hpcalc.org/community/hp6797-pac-navigation-en.pdf
(local `../manuals-hp67-97/67-navigation.pdf`).
No Teenix archive exists for this pac; no card bytes come from any archive.

## Method

1. Each listing (PDF 98-137) is an HP-97 printout. It is transcribed visually,
   step by step, in the printer's own mnemonics (`<ID>.transcription`, with
   PDF page citations and every zoom-resolved glyph noted).
2. `tools/pac_transcription.py check` keys the transcription into the stock
   HP-97 ROM through a key table that the ROM itself printed. The ROM then
   prints its program (PRINT: PRGM), and the decoded paper must equal the
   transcription at every step (see `../manual-transcription/README.md`).
3. `tools/pac_collection.py stamp` runs `<ID>.examples` on the keyed program,
   restores the listing's SET STATUS, and has the ROM write the magnetic card.
   It then reruns the examples on fresh HP-97 and HP-67 instances loaded from
   that card. The card header's recorded flags, angle mode and display format
   are checked against the listing's SET STATUS.
4. Printed results are checked on actual HP-97 paper glyphs and HP-67 pause
   displays (`<ID>*.outputs`, `tests/pac_outputs.c`).
5. Real card chains keep registers between cards, as the manual's workflows do:
   `NAV02.chain-nav01` (great circle -> ETA, PDF 11), `NAV07.chain-nav11-ex4`
   (two sun sights -> P<>S -> fix, PDF 70) and `NAV08-SD3.chain-nav08`
   (STAR DATA 3 f c Deneb -> star LOP, PDF 52).

## Errata (accepted)

| Program | Page | Published | Asserted | Basis |
| --- | --- | --- | --- | --- |
| NAV05 Star Sight Planner, Alioth Hc | PDF 39 | 66.57 | 68.57 | computed independently from the manual's star table (dec N56, SHA 167, PDF 35-36) with the sidereal value fixed by the other 58 matching outputs; equals both ROMs |
| NAV05 Star Sight Planner, Gienah Zn | PDF 39 | 206.2 | 208.2 | same method (dec S17, SHA 176) |

Each erratum's star data is in its own register (S3, S2). Both registers read
identically in the typeset map (PDF 106) and the dot-matrix dump (PDF 88). No
6/8 reading change moves only these two outputs, and no whole-degree dec/SHA
pair reproduces both published values for either star (`NAV05.notes.md`).
The transcription and data were not changed.

## Other disclosed differences

- NAV06: Example 1 sextant altitude is published as 66.5327, while both ROMs
  give 66.5326. This is accepted as unexplained rounding or a ROM-revision
  difference. It is recorded, not asserted; the print-back is identical.
- NAV12: Examples 1-2 omit the optional step-7 B, which alone stores his
  course/speed (R D/E) that E/e read. The scenarios press B first. The
  literal keystrokes give 33. and 36.; that negative evidence is kept in the notes.
- NAV13: Example 4 keys a distance in feet into a nautical-mile input. The
  unit-converted run is kept only as `NAV13.ex4-converted.research` and is not counted.
- NAV08 STAR DATA: four entries in the printed listings disagree with typeset
  Appendix 1 (Achernar D, Nunki D, Regulus E, Shaula E). The listings are
  printouts of the cards themselves, so they are transcribed as printed. No
  published sight uses these stars and they are not asserted.
- NAV03: the card picture shows Print? over a and Var+Dev over b. The
  program and instructions use b and c, and the labels follow the program.
- Judgement calls inspected again: NAV08 step 135 (faint 0)
  and NAV10 step 121 (faint RCL6). Both are documented in the notes.
- NAV05 data card: the scenario writes and reads side 1 (primary registers)
  through the ROM. The harness has no second data side, so the secondary
  registers are keyed via P<>S.

## Reproduction

    cmake -S . -B build/card-pacs-check
    cmake --build build/card-pacs-check --target np-stamp-card np-pac-listing-print np-pac-outputs uasm build_ncd
    python3 tools/prepare_models.py --models 67 97 --tools build/card-pacs-check --output build/stamp-calculators
    cmake -S . -B build/card-pacs-check
    ctest --test-dir build/card-pacs-check -R 'nav|NAV|manual-collections'

Original Hewlett-Packard content retains its copyright.

Card filenames separate the pac prefix and program number with a hyphen. The manifest keeps the original IDs for saved selections.
