# HP-65 Finance Pac 1 — inventory, verified and excluded programs

**38 numbered programs, 40 listed sides; all 38 programs verified (selected published examples), no exclusions.** (18 and 21 have two cards; program 32
is designated FIN1-32B). `inventory.json` holds every title and page; its
`verification_status` is the source of truth for counts.

Primary source: HP's *HP-65 Finance Pac 1*,
https://literature.hpcalc.org/community/hp65-pac-finance-en.pdf, 61,330,924
bytes, SHA256 `e3d6c6ddb1eebc401d009b31bee3a414ff9cec38912631a6c4d8e203ce92304c`
(pinned in `tools/fetch_pac_manuals.py`). PDF page = printed page + 2; listings
are printed pp131–170 in **KEYS | CODE** order (OCR with `--keys-first`). No
archived program bytes are known for this pac.

Method: as for Stat Pac 1/2 and EE Pac 2 (`tools/hp65_listing_check.py`,
`tools/hp65_manual_pac.py`). Printed CODE/KEYS conflicts follow the two-run
rule (see `../verification-hp65-ee2/README.md`). The Finance scans print some
column rules faintly; the OCR box finder now falls back to weaker thresholds
(first tier unchanged), which affects navigation only.

## Verified programs

| Program | Side (printed p) / exported steps | Published examples (p) | Exact ROM displays |
| --- | --- | --- | --- |
| 01 Compound amount | 01A (131) 84 | $155 at 5¾% for 9 and 5 yr; house appreciation (7) | 0.00 inputs; FV 259.74, 206.49; i −1.16 |
| 02 Direct reduction loan, n/PMT/PV | 02A (132) 82 | 30-yr mortgage; $250 payment; junior mortgage; annuity (8–9) | 241.39; 31070.47; 6610.83; n 24.28, 6.07 yr |
| 03 Direct reduction loan, i | 03A (133) 80 | three loans (11) | 0.67/8.00; 2.75/11.00; 0.42/5.00 |
| 04 Balloon loan, n/PMT/PV/BAL | 04A (134) 99 | three problems (13) | BAL 675.27; n 11.26, 5.63; 0.00, 40347.88, PV 45600.94 |
| 05 Balloon loan, i | 05A (135) 92 | three problems (15) | 0.96/11.53; 1457.48, 11.19; 12.14 |

<!-- programs 06-19 rows go below this line -->
| 06 Sinking fund, n/PMT/FV | 06A (136) 79 | equipment fund; cost savings (17) | PMT 3780.69; FV 67645.12 |
| 07 Sinking fund, i | 07A (137) 93 | $180/month to $45,000 (19) | 0.35, 4.19 |
| 08 Periodic savings, annuity due, n/PMT/FV | 08A (138) 90 | boat; college fund; raised payment (21) | n 42.55, 3.55; PMT 176.12; FV 15330.66 |
| 09 Periodic savings, annuity due, i | 09A (139) 94 | $25/month to $10,000 (23) | 0.79, 9.52 |
| 10 Present value, annuity due, n/PMT/PV | 10A (140) 92 | equipment lease 5 and 6 yr; purchase vs contract (25) | PMT 4106.52, 3535.13; PV 28949.34 |
| 11 Present value, annuity due, i | 11A (141) 85 | $340/month lease on $13,000 (27) | 1.01, 12.17 |
| 12 PV annuity due with balloon, n/PMT/PV/BAL | 12A (142) 99 | mini-computer lease, three variations (29) | PMT 1300.16; BAL 18494.00; PV 60645.71 |
| 13 PV annuity due with balloon, i | 13A (143) 97 | truck lease with and without purchase option (31) | 0.92/11.03; 0.88/10.56 |
| 14 Savings, compounding ≠ payment periods | 14A (144) 99 | quarterly deposits/monthly compounding, three variations; daily compounding (33–34) | FV 3203.59, 3372.20; PMT 171.24; FV 18699.33 |
| 15 Nominal ⇄ effective rate | 15A (145) 95 | 21% effective monthly; 5% continuous (37–38) | NOM 19.21, 1.60; EFF 5.13 |
| 16 Loan accumulated interest / balance | 16A (146) 89 | $20,000 at 7%, periods 1–3 and 4–15 (41) | 349.57, 19925.37; 1384.89, 19613.46 |
| 17 Loan amortization schedule | 17A (147) 95 | $30,000 at 7%, periods 1, 2 and 36 (43–44) | 175.00, 25.00, 29975.00, 175.00, 2.00; 174.85, 25.15, 29949.85, 349.85; 169.36, 30.64, 29001.75, 6201.75, 37.00 |
| 18 Add-on rate installment loan | 18A1 (148) 51; 18A2 (149) 96 | 36-month $3,500 car loan, 6% add-on, 18 odd days (47) | PMT 115.01, FC 640.36; APR 10.89 |
| 19 Constant payment to principal schedule | 19A (150) 79 | $100,000, 8%, $5,000/yr, periods 1–2 (49–50) | 8000.00, 13000.00, 95000.00, 8000.00, 2.00; 7600.00, 12600.00, 90000.00, 15600.00 |
<!-- end programs 06-19 -->
<!-- programs 20-38 rows -->
| 20 Interest Rebate - Rule of 78's | 20A (151) 47 | pp 52 | 2 printed displays (scenario `Fin1-20A.examples`) |
| 21 Internal Rate of Return; up to 12 Cash Flows | 21A1 (152) 99; 21A2 (153) 97 | pp 56 | 1 printed displays (scenario `Fin1-21A.examples`) |
| 22 Internal Rate of Return; up to 7 Cash Flows | 22A (154) 100 | pp 59 | 2 printed displays (scenario `Fin1-22A.examples`) |
| 23 Discounted Cash Flow Analysis - Net Present Value | 23A (155) 63 | pp 61, 62 | 8 printed displays (scenario `Fin1-23A.examples`) |
| 24 Straight Line Depreciation Schedule | 24A (156) 81 | pp 65, 66 | 13 printed displays (scenario `Fin1-24A.examples`) |
| 25 Sum-of-the-Years' Digits Depreciation Schedule | 25A (157) 99 | pp 69, 70 | 10 printed displays (scenario `Fin1-25A.examples`) |
| 26 Variable Rate Declining Balance Depreciation Schedule | 26A (158) 99 | pp 74 | 11 printed displays (scenario `Fin1-26A.examples`) |
| 27 Crossover Point - Declining Balance to Straight Line | 27A (159) 98 | pp 78, 79 | 10 printed displays (scenario `Fin1-27A.examples`) |
| 28 Days Between Dates (Actual) | 28A (160) 100 | pp 81 | 2 printed displays (scenario `Fin1-28A.examples`) |
| 29 Days Between Dates (30/360 Basis) | 29A (161) 88 | pp 83 | 2 printed displays (scenario `Fin1-29A.examples`) |
| 30 Bond Price | 30A (162) 97 | pp 86, 87 | 11 printed displays (scenario `Fin1-30A.examples`) |
| 31 Bond Yield (One or More Remaining Coupon Periods) | 31A (163) 96 | pp 90, 91 | 9 printed displays (scenario `Fin1-31A.examples`) |
| 32 Bond Yield (Less than One Remaining Coupon Period) | 32B (164) 55 | pp 93 | 3 printed displays (scenario `Fin1-32A.examples`) |
| 33 Accrued Simple Interest | 33A (165) 44 | pp 95 | 4 printed displays (scenario `Fin1-33A.examples`) |
| 34 Linear Regression (Trend Line) | 34A (166) 94 | pp 98 | 7 printed displays (scenario `Fin1-34A.examples`) |
| 35 Exponential Curve Fit (Growth Curve) | 35A (167) 100 | pp 101 | 4 printed displays (scenario `Fin1-35A.examples`) |
| 36 Total, Average, and Percent of Total | 36A (168) 98 | pp 103 | 14 printed displays (scenario `Fin1-36A.examples`) |
| 37 Moving Averages | 37A (169) 94 | pp 105 | 7 printed displays (scenario `Fin1-37A.examples`) |
| 38 Invoicing | 38A (170) 54 | pp 107, 108 | 16 printed displays (scenario `Fin1-38A.examples`) |
<!-- end programs 20-38 -->

Every "0.00" acknowledgement printed after an input key is asserted too. The
iterative i solutions (03, 05) wait for the ROM loop to finish. Displays the
manual does not print (05's intermediate B before ×12, 04's possible all-9s
state per the p12 note) are not asserted.

## Excluded (negative evidence)

<!-- exclusions 06-19 -->
<!-- exclusions 20-38 -->

## How the programs were admitted

Programs 01–19 and 20–38 were worked in two parts. Each part added its own `transcriptions/`,
`.examples`, `pending/<n>.spec.json` (and `pending/<n>.exclude.json`), and `logs/`/`review/` items
prefixed with the program. `inventory.json`, `evidence.json`, `programs.json`, `manifest.xml`, this
README and `cards-hp65-finance/` were edited in one place only, by running
`hp65_manual_pac.py admit|exclude` on the pending specs (then moving each spec to `specs/`).
Programs 20–29 came from commit be3b261 and 30–38 from 9484a95; their per-program and batch specs
are kept in `specs/programs-20-38/`.

## Reproduce

```sh
python3 tools/hp65_manual_pac.py verify finance build/hp65 <65.kml> --manual <65-finance.pdf>
```
