# HP-65 Stat Pac 1 — inventory and verified programs

**37 numbered programs, 40 listed sides (07, 10 and 27 have two cards);
all 37 programs / 40 sides verified (selected published examples).** `inventory.json` records every
title, instruction page and listing page.

Primary source: HP's *HP-65 Stat Pac 1*,
https://literature.hpcalc.org/community/hp65-pac-stat1-en.pdf, 39,661,854
bytes, SHA256 `bb080e55bd4d3119c0640603f91cd70226bee4cf54bfc96a299880f563e905e1`
(already pinned in `tools/fetch_pac_manuals.py`). PDF page = printed page + 2;
listings are printed pp84–123. No archived program bytes exist for this pac in
the sources known to this check (Teenix HP65.zip and hp65-cards.zip hold only
Aviation/Math1/EE1/Standard/Demo); the manual listing is the only source.

## Method

Identical to Math2 programs 19–37 and driven by `tools/hp65_manual_pac.py`:

1. Each listing side is read by hand from the scan into
   `transcriptions/<side>.transcription.txt` (`CODE | KEYS`, both printed
   columns, all 100 steps). `tools/hp65_listing_check.py` decodes every CODE
   and requires it to equal the separately read KEYS text, and requires the
   35/35/30 printed shape. With `--page` it also renders the pinned PDF, finds
   the orange listing boxes and has tesseract read the CODE column as a second
   reader; disagreements are re-inspected on the scan. OCR never edits a
   transcription. `tools/test_hp65_listing_check.py` keeps seeded-misread
   controls for every committed transcription.
2. `hp65_manual_pac.py admit` keys all 100 printed steps through a fresh HP-65
   ROM after f PRGM (`tests/hp65_manual_card.c`), writes a blank virtual card,
   requires the capture to equal the transcription's non-NOP prefix, then runs
   the published examples in a fresh process on that ROM-written card
   (`tests/hp65_pac_examples.c`) before anything is recorded.
3. `hp65_manual_pac.py verify` repeats the whole chain from the transcriptions,
   checks every hash, the manifest/inventory/summary, ≤255-byte provenance,
   runs each scenario on written and packaged cards, and requires a wrong
   expected display to fail (negative control).

Examples follow the printed instruction tables; inputs are the printed values,
keyed with normal keys. No registers or program memory are injected.

## Verified programs

| Program | Sides (printed p) / exported steps | Published example (p) | Exact ROM displays |
| --- | --- | --- | --- |
| 01 Mean, std dev, std error | 01A (84) 81 | {2,3.4,7,11,23,3.41} (9) | x̄ 8.30, sx 7.91, sx′ 7.22, sx̄ 3.23, sx̄′ 2.95 |
| 02 Same, grouped data | 02A (85) 81 | six (x,f) pairs (11) | 7.92, 7.52, 7.31, 1.77, 1.72 |
| 03 Permutation, combination | 03A (86) 84 | ₂₇P₅; ₇₃C₄ (13) | 9687600.00; 1088430.00 |
| 04 Arithmetic/geometric/harmonic/generalized means | 04A (87) 70 | {2,3.4,3.41,7,11,23}, t=1 (15) | A 8.30, G 5.87, H 4.40, M(1) 8.30 |
| 05 Sums for two variables | 05A (88) 76 | seven (x,y) pairs (17) | 7.00, 354.00, 19956.00, 481.00, 35451.00, 22200.00 |
| 06 Basic statistics, two variables | 06A (89) 82 | same pairs summed with card 05A (19) | 50.57, 68.71, 18.50, 20.00, 17.13, 18.51, −354.14, −303.55, −0.96 |
| 07 Moments, skewness, kurtosis | 07A1 (90) 100; 07A2 (91) 82 | ungrouped nine values; grouped five (y,f) (21) | 4.21, 1.39, 0.39, 5.49, 0.24, 2.84; 3.13, 1.98, 2.14, 11.05, 0.77, 2.81 |
| 08 Random number generator | 08A (92) 81 | 14 uniform u_i from u0=0; 16 normal n_i with m=2, σ=1, ua=.23, ub=.82 (23) | every printed value, in order |
| 09 One-way ANOVA | 09A (93) 98 | three treatments (25) | Sums 60.00, 36.00, 70.00; F 3.79; df 2.00, 12.00 |
| 10 Normal distribution | 10A1 (94) 71; 10A2 (95) 65 | x=1.18; x=2.28 (27) | f 0.20, Q 0.12; f 0.03, Q 0.01 |
| 11 Inverse normal integral | 11A (96) 100 | Q=0.12; Q=0.05 (29) | 1.18; 1.65 |
| 12 Chi-square distribution | 12A (97) 99 | ν=20: Γ, f/P at 9.591 and 15; ν=3: Γ, f/P at 7.82 (31) | 362880.00, 0.02, 0.03, 0.06, 0.22; 0.89, 0.02, 0.95 |
| 13 t distribution | 13A (98) 100 | I(2.201,11); I(2.75,30) (33) | 0.95; 0.99 |
| 14 F distribution | 14A (99) 99 | ν₁=7, ν₂=6, x=4.21 (E); ν₁=4, ν₂=20, x=2.25 (D) (35) | 0.05; 0.10 |
| 15 Bivariate normal | 15A (100) 69 | μ₁=−1, σ₁=1.5, μ₂=1, σ₂=0.5, ρ=0.7 (37) | f(1,2) 0.04; f(−1,1) 0.30 |
| 16 Log-normal | 16A (101) 65 | m=1, σ²=1 (39) | 2.72, 1.00, 4.48, 34.51; f 0.02, 0.21, 0.24 |
| 17 Weibull | 17A (102) 49 | a=0.1, b=0.8 (41) | f(3.2) 0.05, Q(3.2) 0.78, x(Q=.5) 11.25 |
| 18 Binomial | 18A (103) 95 | p=0.49, n=6 (43) | m 2.94, σ² 1.50, f(4) 0.22, P(4) 0.90 |
| 19 Negative binomial | 19A (104) 87 | p=0.9, r=4 (45) | 0.44, 0.49; f/P(1) 0.26, 0.92; f/P(2) 0.07, 0.98 |
| 20 Hypergeometric | 20A (105) 100 | a=8, b=12, n=6 (47) | f(0) 0.02; 0.32, 0.86; 0.02, 1.00; m 2.40, σ² 1.06 |
| 21 Poisson | 21A (106) 70 | λ=3.2 (48) | f(0) 0.04, f(7) 0.03, P(7) 0.98 |
| 22 Linear regression | 22A (107) 94 | same seven pairs summed with card 05A (51) | 121.04, −1.03, r² 0.92, ŷ(80) 38.27, 6.34, 7.47, 0.14 |
| 23 Exponential curve fit | 23A (108) 91 | five (x,y) pairs (53) | a 3.45, b −0.58, r² 0.98, ŷ(1.5) 1.44 |
| 24 Power curve fit | 24A (109) 92 | eleven pairs (55) | a 0.03, b 1.46, r² 0.94, ŷ(18) 1.76, ŷ(23) 2.52 |
| 25 Logarithmic curve fit | 25A (110) 88 | five pairs (57) | a −47.02, b 41.39, r² 0.98, ŷ(8) 39.06, ŷ(14.5) 63.67 |
| 26 Least squares y=cxᵃ+dxᵇ | 26A (111) 99 | a=0.5, b=3, four pairs (59) | c 10.00, d −1.00, ŷ(6) −191.51 |
| 27 Multiple linear regression | 27A1 (112) 100; 27A2 (113) 98 | four (x,y,z) (61) | nine printed sums via RCL 1–9; a₀ −0.10, a₁ 0.79, a₂ 1.63, ẑ(2,3) 6.37 |
| 28 Parabolic curve fit | 28A (114) 96 | five pairs, then card 27A2 (63) | eight printed sums; a₀ 2.28, a₁ 1.85, a₂ −3.66, ŷ(4) −48.83 |
| 29 Paired t | 29A (115) 71 | five pairs (65) | D̄ −3.20, s_D 1.00, t −7.16, df 4.00 |
| 30 t for two means | 30A (116) 99 | n₁=8, n₂=10, D=0 (67) | t 1.73, df 16.00 |
| 31 Chi-square evaluation | 31A (117) 91 | given E_i; equal E (68–69) | 4.84; 5.00, E 20.00 |
| 32 2×k contingency | 32A (118) 83 | 2×3 table (71) | χ² 0.02, df 2.00, C 0.03 |
| 33 Bartlett's chi-square | 33A (119) 98 | six (s², f) (73) | χ² 0.25, df 5.00 |
| 34 Spearman's rank correlation | 34A (120) 57 | fifteen rank pairs (75) | r_s 0.76, z 2.85 |
| 35 Mann-Whitney | 35A (121) 64 | n₂=10, nine ranks (77) | U 66.00, z 1.71 |
| 36 Kendall's concordance | 36A (122) 87 | 10×3 rank table (79) | W 0.69, χ² 18.64, df 9.00 |
| 37 Biserial correlation | 37A (123) 66 | nine (x,y); z and a from cards 11A/10A1/10A2 (81) | z 0.14, a 0.40, r_b 0.60 |

Notes: program 06 uses card 05A to accumulate the sums, exactly as its p19
table directs; the runner substitutes the ROM-written 05A there too. Program
07's card 1 and program 01/02 have no `LBL A` at the top (printed that way);
A starts at the top of memory. Program 08 has two `LBL E` routines; successive
E presses alternate between them as the printed workflow requires, and all 16
printed normal numbers match. Program 10's constants are keyed by card 1's A. Program 22, like 06,
accumulates its sums with card 05A as printed. Program 14's second example has
both degrees of freedom even; p35's note says to treat the smaller (ν₁=4) as the
even one and press D, which is what the scenario does. Program 20 has no
`LBL A`; A runs from the top of memory as printed. Programs 28 and 37 chain
cards exactly as their tables say (28: sums on 28A, coefficients on 27A2,
ŷ back on 28A; 37: z on 11A stored in R1, a from 10A1/10A2, then 37A); the
runner substitutes every chained card with its ROM-written capture. Program
31's second example uses the printed f SF1 path for equal expected values.

**Stat Pac 1 is complete: 37/37 programs, 40/40 sides, 46 published examples,
202 display assertions per path (404 across written and packaged cards).** Flashing-zero
cases, erroneous-data correction keys (E/B/D "Σ−") and other branches are not
certified.

## Reproduce

```sh
python3 tools/test_hp65_listing_check.py
python3 tools/hp65_manual_pac.py verify stat1 build/hp65 \
  build/all-calculators/65/65.kml \
  --manual pacs/manuals-hp65/65-stat1.pdf
python3 tools/test_card_catalog.py build/hp65/np-card-catalog-test
python3 tests/test_card_pac_packaging.py
```

Logs of each admitted batch are in `logs/` (programs-01-10, -11-22, -23-37).
