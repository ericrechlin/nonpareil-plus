# HP-41 Users' Library Solutions: 1983 Taxes

- Manual: `pacs/manuals-ul-41/hp41-ul-taxes1983-en.pdf`
- SHA-256: `0a6d7a43914ad2df8bb5f1b50376acd9410cfa4f3893e988e3c42e948d2cf7d6`
- Title: HP-41 Users' Library Solutions: 1983 Taxes (programs by Anthony A. Vertuno). Part number and date as printed: 00041-90455 2/84.
- Book page n is PDF page n + 6. All programs need the common routines "O" (07) in memory; the tax programs also need a rate program ("T3").
  Every program is over 340 bytes except the routines, so the scripts use `model: 41cx`.

| NN | Program | Book pages | Steps | Bytes | SIZE | Example | Status |
|----|---------|-----------|-------|-------|------|---------|--------|
| 01 | FT Form 1040 | 1-17 | 160 | 440 | 029 | script (sample problem) | ok |
| 02 | SA Schedule A, Itemized Deductions | 18-31 | 129 | 396 | 051 | script | ok (see DUES note) |
| 03 | SG Schedule G, Income Averaging | 32-45 | 120 | 326 | 060 | script | ok |
| 04a | T3 1983 Tax Rate Schedules | 46-52 | 128 | 350 | 029 | script ($32,147, status 2) | ok |
| 04b | T4 1984 Tax Rate Schedules | 46-50, 55-56 | 134 | 374 | 029 | none | listing only (see below) |
| 05 | SD Schedule D, Capital Gains and Losses | 59-77 | 274 | 651 | 048 | script | ok |
| 06 | AM Form 6251, Alternative Minimum Tax | 78-92 | 179 | 452 | 052 | script | known difference (below) |
| 07 | O Common Routines | 93-97 | 111 | 235 | - | used by every script | ok |

Byte counts agree with those printed in each book's Program Detail.

## 04b T4 (no script)

The book gives no worked example for "T4" (the sample problem uses "T3") and prints no rate equations, only the
coefficient tables inside the listing. It is therefore not formula-settled and has no script; the listing is checked
only by the ROM readback (and the keyed compile). `ul_41.py check` imports a program without a script into a 41CV, which
cannot hold 374 bytes, so it reports an import error for 04b alone. With a throw-away `model: 41cx` script the readback
and keyed compile of 04b pass (that script is not kept). This is a tool gap, not a listing problem.

## Known differences

- 06 AM, example (book page 81): the book prints LIN4L= 3,811., LINE5= 48,457., LINE7= 8,457., LINE8= 1,691. The inputs
  shown in the table (200, 1361, 900, 1200) add to 3,661, and the calculator gives LIN4L= 3,661., LINE5= 48,307.,
  LINE7= 8,307., LINE8= 1,661. The book's table appears to omit a 150 input; the listing is verified by its byte count
  (452) and the readback. The script expects the calculator's values. Everything after (LINE9 onward) agrees.

## Printed oddities

- 02 SA: the prompt `DUES : 0.` prints with a space before the colon; on the 41 display the colon shares the space's cell,
  so the script checks `DUES: 0.`.
- 05 SD: the book prints `LIN20= -1,019` without the period.
- 07 O: step 02 is six `=` signs on the tape (the description's separator text shows twelve); the 235-byte count agrees with six.
- Wrapped printed lines (long texts, `GTO IND 01`, long numbers such as `.4142445353` printed in two pieces) are written
  as single steps.
- Every program ends in `.END.`.
