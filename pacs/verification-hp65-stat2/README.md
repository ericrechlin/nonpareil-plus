# HP-65 Stat Pac 2 — inventory, verified and excluded programs

**31 numbered programs, 40 listed sides** (04 and 13 have two cards, 12 and 14
three, 10 four). `inventory.json` records every title and page; its
`verification_status` is the source of truth for counts.

Primary source: HP's *HP-65 Stat Pac 2*,
https://literature.hpcalc.org/community/hp65-pac-stat2-en.pdf, 50,548,691
bytes, SHA256 `9e4a39a3c12c13550fc7f63a680937680a2b2b5f7f66738a94ffb3f3ad066915`
(pinned in `tools/fetch_pac_manuals.py`). PDF page = printed page + 2;
listings are printed pp124–163. This manual prints **KEYS before CODE**;
transcriptions are still stored as `CODE | KEYS` and OCR runs with
`--keys-first`. No archived program bytes are known for this pac.

## Method

Same as Stat Pac 1 (see `../verification-hp65-stat1/README.md`):
hand CODE|KEYS transcription, CODE-vs-KEYS decoding, OCR second reader,
`tools/hp65_manual_pac.py` trial/admit/verify (full ROM key entry, blank-card
capture equal to the transcription, examples on the ROM-written card in a
fresh process and on the packaged card, hashes, wrong-display control).
Stat Pac 2 examples print exact keystrokes; scenarios follow them.

## Verified programs

| Program | Sides (printed p) / exported steps | Published example (p) | Exact ROM displays |
| --- | --- | --- | --- |
| 01 Partial and multiple correlation | 01A (124) 78 | r₁₂ −.96, r₁₃ −.1, r₂₃ .12 (9) | partials −0.96, 0.05, 0.09; multiples 0.96, 0.96, 0.13 |
| 02 Moving averages | 02A (125) 73 | order 5 on nine values (11) | 0., 5., x̄₅…x̄₉ 13.36, 14.38, 15.42, 16.44, 17.42 |
| 03 Histogram | 03A (126) 81 | example 1, 16 values, 0–24 (14) | 0.000000001; R1–R4 0.001000001, 0.000002000, 0.001003001, 0.002001002 |
| 04 F distribution, odd df | 04A1 (127) 93; 04A2 (128) 100 | ν=3,5 at x=.907 and 5; ν=1,15 at 3.07 (18) | A 0.84, Q 0.50; A 0.99, Q 0.06; A 0.90, Q 0.10 |
| 05 Erlang | 05A (129) 99 | n=2, λ=0.5, x=10 (21) | 4.00, 8.00, 2.00, f 0.02, P 0.96 |
| 06 Geometric curve fit | 06A (130) 99 | seven pairs (24) | 7.00, a 101.66, b 1.06, r² 0.90, ŷ 150.17, 309.94 |
| 07 Gompertz curve fit | 07A (131) 100 | 15 years in three groups (29) | i 1.00–5.00, a 2.99, b 1.05, c 74.63, ŷ(16) 687.06, ŷ(18) 843.35 |
| 08 Weibull parameters | 08A (132) 99 | six failure times (31) | 6.00, a 0.00, then DSP .4: 0.0001, b 1.9531, r² 0.9975 |
| 09 Weighted regression | 09A (133) 98 | nine x groups (34) | Sum₁…Sum₉ 36.20 … 21.00, a₀ 5.71, a₁ 0.27, ŷ(40) 16.35, ŷ(50) 19.01 |
| 10 Polynomial approximation | 10A1 (134) 97; 10A2 (135) 100; 10A3 (136) 100; 10A4 (137) 97 | third-order fit of eˣ, nine points (39–40) | 8.00, 9.00, 0.00; 0.00; 1.00, 1.00; d₀…d₄ −1.79, 7.03, −3.85, 1.31, 0.00 (R/S then SST) |
| 11 Two-way ANOVA, no replications | 11A (138) 100 | 3×4 table (44) | RS 28.00, 14.00, 18.00; 0.00; CS 13.00, 16.00, 17.00, 14.00; F₁ 11.70, df₁ 2.00, F₂ 1.00, df₂ 3.00; RCL 7,1–4: 6.00, 36.00, 26.00, 3.33, 6.67 |
| 12 Two-way ANOVA, replications | 12A1 (139) 94; 12A2 (140) 88; 12A3 (141) 78 | 2×3 cells of three (50–51) | 11 cell/row/column sums; TSS 96.00, RSS 56.89, CSS 20.33, ISS 1.44, ESS 17.33; fixed 56.89, 39.38, 1.00, 12.00; mixed 78.77, 1.00, 2.00; 10.17, 7.04, 2.00, 12.00; 0.72, 0.50, 2.00, 12.00; 1.44, 12.00 |
| 13 Latin square | 13A1 (142) 100; 13A2 (143) 60 | 3×3 square (55–56) | RS 2.11, 1.66, 1.24; 0.76, 0.13; CS 1.32, 1.60, 2.09; 0.76, 0.10; TrS 0.82, 1.69, 2.50; 0.76, 0.47, 0.05; card 2: 0.06, 2.33, 0.05, 1.84, 0.24, 8.70, 0.03, 2.00, 2.00 |
| 14 Analysis of covariance | 14A1 (144) 100; 14A2 (145) 95; 14A3 (146) 63 | k=3 groups of four (x,y) (63–64) | Sx 8.00, 15.00, 7.00; 17.00, 9.50, 7.50; 2.00, 9.00, F_x 5.70; Sy 37.00, 47.00, 26.00; 71.67, 55.17, 16.50; 2.00, 9.00, F_y 15.05; 1.00–3.00; SP 27.00, 20.75, 6.25; 28.79, 11.29, 17.50, 8.75, 1.41, F 6.20, 2.00, 8.00 |
| 15 One-sample test for the mean | 15A (147) 96 | 16 values, μ₀=2, σ=1 (67) | 0.00, 16.00, x̄ 1.86, s 0.82, 2.00, z −0.57, t −0.69 |
| 16 Correlation coefficient tests | 16A (148) 72 | r=0.12, n=31, ρ₀=0 (69) | t 0.65, z 0.64 |
| 17 Differences among proportions | 17A (149) 73 | three samples (71) | k 3.00, χ² 6.47, df 2.00, θ̂ 0.53 |
| 18 Behrens-Fisher | 18A (150) 100 | 8 x, 10 y, D=0 (74) | n₁ 8.00, s₁²/n₁ 34.60, n₂ 10.00, d 1.73, θ 47.88 (DEG) |
| 19 Kruskal-Wallis | 19A (151) 74 | four rank samples (77) | 6.00, 1.00, 2.00, 3.00, 4.00, H 2.29, df 3.00 |
| 20 Mean-square successive difference | 20A (152) 71 | 30 values (79) | 1.00, 30.00, η 2.81, z −2.29 |
| 21 3×k contingency | 21A (153) 99 | 3×4 table (82) | C₁…C₄ 125.00, 214.00, 178.00, 180.00; χ² 3.36, C 0.07; SST R₁…N 210.00, 194.00, 293.00, 697.00 |
| 22 Run test | 22A (154) 55 | n₁=14, n₂=11, u=9 (86) | μ 13.32, σ 2.41, z −1.79 |
| 23 Intraclass correlation | 23A (155) 92 | eight groups of two (90) | T₁ 142.00, T₂ 141.00, T₈ 138.00, r_I 0.70, F 5.61, df 7.00, 8.00 |
| 24 Fisher's exact test | 24A (156) 98 | table 5,8 / 10,7 (94) | p₀ 0.16, p₁ 0.06, p₂ 0.01, S₄ 0.23, S 0.23 |
| 25 Birthday problem | 25A (157) 60 | m=365; n=4, 23, 48 (97) | P/Q 0.98/0.02, 0.49/0.51, 0.04/0.96 |
| 26 x̄ and R control charts | 26A (158) 100 | three samples of five (100–101) | 5.00, x_max 10.04, x_min 10.00, x̄ᵢ/Rᵢ 10.02/0.04, 10.01/0.03, 10.02/0.03; x̿ 10.02, R̄ 0.03; L/U 10.00/10.04; 0.00/0.07 |
| 27 p and c control charts | 27A (159) 85 | p chart, c chart, c₀′=7 (105–106) | 1.00, 4.00, p̄ 0.0184, four L_p/U_p pairs; 0.00, 10.00, c̄ 7.50, 0.00, 15.72; 0.00, 14.94 |
| 28 OC curve type A | 28A (160) 100 | N=200, n=20, c=0 (110) | P_a 1.00, 0.65, 0.42, 0.27, 0.17, 0.11, 0.07, 0.04 |
| 29 OC curve type B | 29A (161) 68 | n=200, c=1 (113) | 1.00, 0.40, 0.09, 0.02, 0.0027 |
| 30 Queues, infinite customers | 30A (162) 95 | μ=.5, λ=1.2, n=3 (118) | ρ 2.40, P₀ 0.06, P_b 0.65, L_q 2.59, L 4.99, T_q 2.16, T 4.16, P(2) 0.36 |
| 31 Queues, finite customers | 31A (163) 100 | m=12, n=1, s=4, a=60 (122) | 12.00, ρ 0.07, L 1.64, T 98.66, L_q 0.95, T_q 57.24, F 0.92 |

Program 02's printed procedure keys `STO 5` into the program in W/PRGM right
after loading (step 3 of its table); the scenario does exactly that. Program
03's second example (random-number generator) is **not asserted**: p15 says
its counts depend on how long the program runs. Exported step counts are the
library card as printed, before program 02's user insertion. Step counts in
these tables are copied from `evidence.json`. Program 10 runs all four cards in
the printed order; program 12 runs the fixed-model path and then the printed
mixed-model alternative (B) on card 3; where printed keystrokes elide data with
"…" (14 card 2, 15, 18–20, 23) the scenario keys the printed data table in order; SST in RUN mode is the printed way to step through d₁–d₄.

Program 23's elided groups 3–7 have no printed T_i and are keyed but not
asserted. Program 28 has no `LBL A`; A runs from the top of memory as printed.
Program 18's θ is printed in three angle modes; only the default DEG value is
asserted. Transcription review: the OCR reader and the shape check caught a
miscounted NOP run in 22A and one hand misreading in 13A2 and one OCR dropout in 13A1 before any ROM run; see
`review/README.md`.

**Stat Pac 2 is complete: 31/31 programs, 40/40 sides, 34 published examples,
307 display assertions per path (614 across written and packaged cards).**

## Previously excluded, now verified

| Program | Why it was excluded | Evidence (kept) |
| --- | --- | --- |
| 01 Partial and multiple correlation | The p124 listing (0 CODE/KEYS mismatches, 0 OCR disagreements) keyed into the ROM computes the first partial correctly inside D (−0.9597), but D then calls `E` at step 50; the ROM's forward label search finds the second `LBL E` (step 53, multiple correlation) instead of the register-rotation `LBL E` at step 1, so D displays the multiple coefficients (0.96, 0.13, 0.96; 9 digits 0.960302983 = R₁.₂₃) instead of the printed partials −0.96, 0.05, 0.09. The listing has two `LBL E`; D's internal `E` call reaches the second (multiple) one under the ROM's forward label search — the same search Stat1-08's two `LBL E` rely on, which passes. The listing was not altered to fit the answers. **Resolved:** the HP-65 Owner's Handbook (rev. 7/74 p.76) says a subroutine call searches from the top of memory; the emulator's controller was fixed in core (70c6643, `doc/native/hp65-label-search.md`). With the same transcription and card, every printed value now matches; the exclusion record is kept as `superseded_exclusion` in `inventory.json`. | `logs/Stat2-01A-exclusion-probe.log`, `Stat2-01A.examples`, the transcription (hashes in `inventory.json`) |

## Reproduce

```sh
python3 tools/hp65_listing_check.py pacs/verification-hp65-stat2/transcriptions/<side>.transcription.txt \
  --pdf <65-stat2.pdf> --page <printed+2> --keys-first
python3 tools/hp65_manual_pac.py verify stat2 build/hp65 <65.kml> --manual <65-stat2.pdf>
```
