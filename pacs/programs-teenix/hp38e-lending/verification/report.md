# HP-37E & HP-38E/38C Lending, Savings and Leasing Applications: check against the printed book

> Since this report: the emulated-38E faults described here (i with a payment, g ŷ,r, the key after IRR, RCL after √x in a running program) were the emulation of the 38E's ROM bank select, fixed in the emulator (doc/native/upstream-notes/spice-38e-bank-select.md). Every check that was commented out as "# FAILS" for them was restored and passes; none is disabled.

Book: HP-37E & HP-38E/38C Lending, Savings and Leasing Applications, 00038-90025 Rev. D 9/79,
https://literature.hpcalc.org/community/hp37e38e-lending-en.pdf (48 PDF pages, SHA-256
`e8a631a1c848b54e23417fdd70a962055abd197bf35025d36421a084d4545924`). PDF page = book page + 2.
Listings `hp38e-lending/*.txt` were not modified. Every printed listing and example was read from the page
images, not the OCR.

Runner: `np-program-loader-test` on a temp copy of the whole folder: 6/6 listings loaded and verified, 15/15
active checks PASS, no FAIL; 2 checks commented out as `# FAILS:` (below).

Key notes:
- CLEAR FIN = `f CHS`; CLEAR ALL = `f CLx`.
- The Payment switch is at END on power-on (KML `switch 1`, default 1), which every example uses, so no
  `switch:` line is needed.
- Keystroke procedures that do not use the program are not transcribed (e.g. APR Examples 1-3, pp.5-7;
  nominal-to-effective Example 1, p.18). Each script keys the examples the book runs with the program, as
  printed.

**Emulator finding (01, 02).** On the emulated 38E, any i solution involving PMT ends in `Error 3` (later
ones show `Error 7`). Hand-keyed `3 n 100 PV 40 CHS PMT i` gives `Error 3` on the 38E, and 9.70 on the
emulated 38C and 37E. i from PV and FV alone works (`10 n 1000 CHS PV 2000 FV i` = 7.18). Run on the 38C
with the commented checks enabled, all 17 checks pass, including 9.23 and 12.39. So the book and the
listings agree; the two checks are left as `# FAILS:` lines, each with its keys.

## 01 Annual Percentage (Annual Percentage Rate Calculations With Fees)
- Listing: book p.5 (PDF 7). Instructions and program example: p.6 (PDF 8).
- Listing vs book: steps 01-15 identical; book step 16 `25 7 00` is trailing filler only.
- Checks: PASS 1/1 (-402.31). 49,000.00 is shown only during the PAUSE at step 12 and is not checked. APR
  9.23 is `# FAILS:` (38E Error 3; the 38C gives 9.23).

## 02 Add On Rate Loan (Add-On Rate Loan With Credit Life)
- Listing: pp.13-14 (PDF 15-16). Example 1: p.15 (PDF 17).
- Listing vs book: steps 01-76 identical (step 76 printed `22,25 12`); book step 77 `25 7 00` is trailing
  filler only.
- Checks: PASS 3/3 (-107.42, 116.02, -651.10). APR 12.39 is `# FAILS:` (i solved at step 75; 38E Error 3;
  the 38C gives 12.39).

## 03 Interest Rebate 78s (Interest Rebate - Rule of 78's)
- Listing: p.16 (PDF 18). Program example: p.17 (PDF 19); the problem is Example 1 on p.15.
- Listing vs book: steps 01-25 identical; book 26 `25 7 00` is trailing filler only.
- Checks: PASS 2/2 (5.81, 190.84).

## 04 Nominal to Effective (Nominal Rate Converted to Effective Rate)
- Listing, instructions and Example 2: p.19 (PDF 21).
- Listing vs book: steps 01-12 identical; book 13 `25 7 00` is trailing filler only.
- Checks: PASS 1/1 (5.38).

## 05 Savings Componded Daily (Savings Account Compounded Daily)
- Listing: p.25 (PDF 27). Example: pp.26-27 (PDF 28-29).
- Listing vs book: steps 01-37 identical; step 37 `25 7 13` (g GTO 13) is part of the program.
- Checks: PASS 7/7 (125.00, 185.67, 256.20, 206.94, 383.64, 285.58, RCL 3 = 5.58). Dates are keyed as
  printed (MM.DDYYYY).

## 06 Advanced Payments (Advance Payments)
- Listing: p.31 (PDF 33). Program example: p.32 (PDF 34); the problem is Example 1 on p.30.
- Listing vs book: steps 01-17 identical; book 18 `25 7 00` is trailing filler only.
- Checks: PASS 1/1 (64.45).

## First-run failures
- 01 and 02: Error 3 at the i solution. Diagnosed with hand-keyed problems as above; this is an emulator
  fault, not the script or the listing.
