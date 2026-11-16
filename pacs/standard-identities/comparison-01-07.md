# Primary-manual audit: Standard programs 01–07

Read-only audit, 2026-11-13. Source editions: HP-67 Revision D (November 1978), HP-97 Revision C (May 1977). Scope is comparison of printed program operation/operand slots, not numerical execution, card byte identity, or printer/output equivalence. No repository writes, emulation, device/process intervention, or commits performed.

Source PDF SHA256:

- HP-67: cb6003c270100f04848457acdf415722aef48a9ea5cd45cb7adfeaccf0540027
- HP-97: eb5e8f80c6babe2d10206da355fd20841316157a5f3d1ba02d8cfda0e393bedb

## Results

| Program | PDF pages both editions | Printed listing pages | Slots HP-67 / HP-97 | Result |
|---|---|---|---|---|
| 01 Moving Average | 98–99 | L01-03/04 | 115 / 115 | All 001–115 normalized operations/operands equal after enlarged visual review |
| 02 Tabulator | 102–103 | L02-03/04 | 146 / 146 | All 001–146 visually equal |
| 03 Curve Fitting | 106–107 | L03-03/04 | 183 / 183 | No differing slot found in visual comparison of 001–183; slot173 faint in both |
| 04 Calendar Functions | 110–111 | L04-03/04 | 191 / 191 | All slots visually match; 190 normalized slots equal, operand062 unresolved in both |
| 05 Annuities and Compound Amounts | 114–115 | L05-03/04 | 216 / 216 | All 001–216 visually equal |
| 06 Follow Me | 118–119 | L06-03/04 | 134 / 134 | All 001–134 visually equal |
| 07 Triangle Solutions | 122–123 | L07-03/04 | 177 / 173 | Different at129 and trailing173–177; all001–128 and130–172 equal |

## Exact program07 differences

| Slot | HP-67 | HP-97 |
|---|---|---|
|129|GTO 9|RTN|
|173|LBL 9|R/S|
|174|R↓|no printed slot|
|175|R↓|no printed slot|
|176|RTN|no printed slot|
|177|R/S|no printed slot|

The HP-67 edition changes the conditional exit after slot128 X≤Y? into a jump to an appended stack-drop subroutine. It is an actual instruction-stream difference, not a model keycode or OCR spelling difference. The appended R/S corresponds to HP-97's earlier final R/S, so an aligned edit diff consists of the129 replacement and the four-instruction insertion preceding the final R/S. No claim is made about historical revisions outside these two PDFs.

07-hp67-normalized.tsv and 07-hp97-normalized.tsv contain full manually transcribed sequences. Canonical spellings: RDN/RUP are roll down/up, X<>Y is exchange, LASTX is LSTX, TO_RECT/TO_POLAR are →R/→P, SQRT/ASIN/ACOS are printed mathematical functions. Operand case is retained. These are review transcriptions, not machine-verified card decodes.

## Method and limitations

Rendered every listed page at 2400-pixel long dimension using pdftoppm. Reviewed the printed operation/operand column slot by slot in paired images, not raw numeric keycodes or OCR text. pair-N.png order is HP-67 left column, HP-67 right column, HP-97 left column, HP-97 right column. Full original renders MODEL-N.png retain annotations and page labels. Enlarged crop-67-123.png and crop-97-123.png decisively show129 GTO9 versus RTN. sha256.json records source and evidence-image hashes.

OCR was demonstrably unreliable (e.g., program01 slots084/086 were misread although visuals clearly show RTN/SPC in both). Enlarged program01 comparisons resolve the earlier caution:006/012 are X>Y?,057 RDN,058 RTN in both. No unresolved canonical operation remains in01.

Full normalized TSVs are now supplied for01–06 as well. They were prepared using the Teenix source text as a transcription aid, then checked against the reviewed manual images, preserving discrepancies/uncertainties below. This is archive-assisted manual transcription, not independent agreement from two blind transcriptions. The original archive member hashes are in archive-corroboration-sha256.json. Canonical comparison ignores model-specific shift keystrokes and raw keycodes, retains label/register operand case, distinguishes direct I from indirect i, and preserves instruction slots. Additional spellings: SUM+/SUM- are Σ+/Σ−; EXP is e^x; DSZI/ISZI are the printed DSZI/ISZI; P<->S is the printed primary/secondary exchange. Both editions' TSVs include every printed slot and terminal R/S, excluding unprinted card padding.

Two manual slots remain explicitly unresolved, rather than silently filled from the archive:

- 03/173: both PDFs have only a few surviving dots. 600dpi renders and enlarged crops remain insufficient to read the operation confidently. Teenix SD1-03A.txt says X (multiplication), and existing SD03A.listing slot173 says -35 (HP-97 multiply), corroborating candidate *. The TSV operation is UNKNOWN with archive_candidate *. The initial division guess was withdrawn; it was not reliable. There are182 resolved equal slots and one visually matching but unresolved operation.
- 04/062: both scans' operand resembles6, whereas Teenix SD1-04A.txt says STO8. Adjacent printed RCL6/RCL8 and STO8 examples show that missing upper-right dots could account for this, but do not establish that they actually do. The TSV operation is STO UNKNOWN, manual_status ambiguous_operand_6_or_8, archive_candidate STO8. This is not asserted as a definite archive/manual mismatch. There are190 resolved equal slots and one visually matching but unresolved operand. compare-sto.png preserves nearby comparison glyphs.

01/02/05/06 therefore have complete normalized equality in this review;03/04 have matching visible listings with the two stated transcription gaps.07 has the definite differences above. This evidence supports a concrete07 catalog-content split. It does not certify shared binary payloads for any program or close model-specific behavior acceptance. The TSVs are manual-review artifacts, not card import sources; unresolved slots must not be treated as executable operations.

## Update — November 15, 2026

The unresolved cells above are settled by the manual's own published examples or
printed formula, worked independently, not by archive agreement:
`normalized/resolved-cells.json` and `evidence/cell-resolution/README.md`.
The transcripts keep them `UNKNOWN`, as read.
