# HP-41 Users' Library Solutions: 1982 Taxes

- Manual: `pacs/manuals-ul-41/hp41-ul-taxes1982-en.pdf`, SHA-256 `3ed17a7a3b2b2a3da01ff9779fb43f744202cb8cb665971469beb0852b56f7f4`
- Title as printed: Hewlett-Packard HP-41 Users' Library Solutions, "1982 Taxes" (programs based on code by Anthony A. Vertuno). Part number and date are not printed on the cover or contents pages read.
- 116 PDF pages; book page = PDF page - 4 (contents on PDF page 4).

| # | Program | Book pages (PDF) | Steps | Bytes | SIZE | Settled by | Status |
|---|---------|------------------|-------|-------|------|------------|--------|
| 01 | FT Form 1040 | 1-17 (5-21) | 159 | 438 | 029 | worked example | check ok |
| 02 | SA Schedule A | 18-30 (22-34) | 142 | 432 | 051 | worked example | check ok, 1 known difference |
| 03 | SG Schedule G | 31-43 (35-47) | 126 | 336 | 060 | worked example | check ok |
| 04a | T2 1982 tax rate schedules | 44-52 (48-56) | 122 | 332 | 029 | worked example | check ok |
| 04b | T3 1983 tax rate schedules | 44-52 (48-56) | 129 | 355 | 029 | listing readback only | no script: the book gives no example for T3 |
| 05 | SD Schedule D | 57-74 (61-78) | 267 | 665 | 056 | worked example | check ok |
| 06 | MN Form 4625 | 75-87 (79-91) | 140 | 343 | 050 | worked example | check ok |
| 07 | AM Form 6251 | 88-102 (92-106) | 236 | 552 | 055 | worked example | check ok |
| 08 | O common routines | 103-107 (107-111) | 111 | 235 | 028 | used by every example | check ok (235 bytes = the book's stated length) |

The tax-rate data in T2 and T3 (bracket and rate constants) is transcribed as printed; T2 is exercised by the T2, FT and SG examples, T3 only by its listing readback.

## Known differences

- 02 SA: the book shows `DUES : 0.`; the emulated display reads `DUES: 0.`. The listing (`"DUES "`, bytes f5 44 55 45 53 20) reads back from the ROM as printed, so the script expects the emulator's display.

## Notes

- Long displays show their last 12 characters; the 07 AM script expects `IN4c= 106,100.` and `INE5= 107,000.` for the book's `LIN4c=` and `LINE5=`.
- Texts printed wrapped (`"FORM 10 / 40"`, `"SCHEDUL / E A"`, `"MINIMUM / TAX"`, `"ALT MIN / TAX"`, `"82 TAX / RATE"`) are written as one string; the book's displays (`MINIMUM TAX`, `ALT MIN TAX`, `82 TAX RATE`) confirm the spaces.
- Numbers printed wrapped over two lines (e.g. `.2311102 / 1`) are one step, written as the joined number.
- All scripts use the 41CX (programs over about 340 bytes do not import on the 41CV) and key R/S at each output line because no printer is attached.
- No printed errors found.
