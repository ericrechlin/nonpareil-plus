# HP-12C Leasing Applications Handbook

157: only the two programs with a step listing in this book (book pages 54-55 and 93-94); the rest of the book is
keystroke procedures, which are not programs.

- Manual: `pacs/manuals-voyager/hp12c-leasing-en.pdf`
  (https://literature.hpcalc.org/community/hp12c-leasing-en.pdf), SHA-256
  `bd5447cec27e6edab55d4ad8f6e87b50ad474fc1d124e869343c8ad6114e3cf4`. Community colour scan; the text layer is OCR
  with errors, so every step was read twice: the PDF's own layer and tesseract 5.3.4 on a 400-dpi render of the page
  (1200 dpi where the two disagreed), settling digit-shape questions by ink-box and glyph-profile comparison on the
  page image. Book page n is PDF page n + 2.
- Title page: *HP-12C Leasing Applications Handbook*, part 00012-90021, December 1982.

| NN | Program | Book pages | Steps | Example | Status |
|----|---------|-----------|-------|---------|--------|
| 01 | Program to Structure Gross Pretax Lease Payments | 54-55 | 45 | page 56: 48-month lease, 2 in advance, 3% monthly pretax yield, 46% tax → 2,892.22 | ok |
| 02 | Program to Structure After-Tax Lease Payments | 93-94 | 64 | pages 95-97: 48 payments, 2 in advance, 1.5% monthly after-tax yield, ACRS PV 24,872 → 3,044.78; ACRS PV 30,286 → 2,758.78 | ok |

Differences from the book:

- **02, step 40**: the DISPLAY column prints `40` ( + ); the KEYSTROKES column on the same row prints `-` (the same
  glyph as steps 30, 36, 38 and 44, which all print `30`). With `40` the program adds the refundable security deposit
  to the amount to be recovered and both worked examples come out $264.12 high (3,308.90 / 3,022.91); with `30` the
  deposit is subtracted and both examples give the printed answers to the cent, exactly $2 x 2,500 lower. The listing
  keeps `30` ( - ), as the book's keystrokes say; the printed `40` is a book error.
- The listings keep the book's space-separated DISPLAY style (`43 8`); the 12C's own display uses commas (`43,8`).

Notes for whoever runs these:

- 01 uses `g END` (step 01) so the annuity factor is computed in END mode; 02 does not set the mode and assumes the
  power-on END mode.
- In 02, steps 22-26 use the 12C's TVM-key behaviour on purpose: after `CLx PMT` (a store) the following `PV`
  (step 25) *computes* the present value of the net residual stored in FV at step 22, which step 26 stores in R0 as
  the starting (negative) amount. The same behaviour is what makes 01's step 19 compute the discounted residual.
- 01's worked example keys the equipment cost as `100000 ENTER 1500 + STO 5` (the book prints the two display rows
  `100,000.00` and `101,500.00`, "Calculates and stores cost plus initial direct costs").
