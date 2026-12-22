# HP-65 Electrical Engineering Pac 2 — inventory, verified and excluded programs

**27 numbered programs, 40 listed sides. Every program has been processed: 22 verified, 5 excluded from verification (05, 10, 15, 20, 25).** Sides (05, 06 and 20 have three cards, 25
six, 26 and 27 two). `inventory.json` records every title and page; its
`verification_status` is the source of truth for counts.

Primary source: HP's *HP-65 EE Pac 2*,
https://literature.hpcalc.org/community/hp65-pac-ee2-en.pdf (SHA256
`2a2e7db1535233338d7dde9abe88db3b38ff90949a98618c883cd5772cd5e8f1`, pinned in
`tools/fetch_pac_manuals.py`). PDF page = printed page + 2; listings are
printed pp102–141 in **KEYS | CODE** order (OCR runs with `--keys-first`). No
archived program bytes are known for this pac.

Method: as for Stat Pac 1 and 2 (`tools/hp65_listing_check.py`,
`tools/hp65_manual_pac.py`; see `../verification-hp65-stat1/README.md`).

The Card Library includes all 40 sides. The 14 `catalog_only_sides` in
`inventory.json` retain the verification limits described below. The checker
re-keys these listings and compares the resulting cards. For 10A program step 46 the
catalog follows KEYS (RCL 3), for 25A1 step 38 it follows KEYS (R/S), and for
25A2 step 75 it follows CODE (÷). The manual transcriptions retain both
readings as source evidence. The Card Library notes explain the settled
misprints and the workarounds for the published procedures.

## Listing-page swap (03A/04A)

Printed p104 is headed **"EE2-03A Smith Chart: Impedance⇄Reflection
Coefficient"** and p105 **"EE2-04A Smith Chart: Radially Scaled Parameters"**,
but the contents, the instruction pages (pp10–12 for 03A radially scaled,
pp14–16 for 04A impedance⇄Γ) and the card artwork all agree the other way: the
p104 code uses LBL A for Z₀ and C/D/R→P as the 04A table describes, while p105
implements the σ/SWR/ρ/R.L./M.L. shift-key scheme of 03A. Programs are
identified by content; `inventory.json` records the page notes.

## Verified programs

| Program | Sides (printed p) / exported steps | Published example (p) | Exact ROM displays |
| --- | --- | --- | --- |
| 01 Mismatch error limits | 01A (102) 58 | three SWR pairs, accumulated (7) | 0.013, −0.013, 0.023, −0.023, 0.050, −0.050, totals 0.086, −0.087, θ 0.332 |
| 02 Multiple mismatch error limits | 02A (103) 91 | 3 dB and 50 dB pads (9) | 0.090, −0.089; 0.087, −0.086 |
| 03 Radially scaled parameters | 03A (105) 94 | 6 dB SWR→σ; σ=5 → M.L. (12) | 2.00; 2.55 |
| 04 Impedance ⇄ reflection coefficient | 04A (104) 100 | 62∠37° in 50 Ω; 0.5∠7° in 72 Ω (16) | 0.35, 70.19; R 209.75, X 34.08 |
| 06 Transmission line calculations | 06A1 (109) 85; 06A2 (110) 92; 06A3 (111) 87 | exact solution, 2 GHz, 3.5 cm (28) | (1.26), 48.0078, 28.4799 |
| 07 Cutoff frequency in coax | 07A (112) 86 | air line; εr 2.7; outer radius for 15 GHz (31) | 1.91×10¹⁰, 1.16×10¹⁰, 0.49 |
| 08 Rectangular waveguide | 08A (113) 100 | 2.286×1.016 cm, TE₁₀, TE₂₁ at 25 GHz (34) | 3.00×10¹⁰, f_c 6.56×10⁹, 1.97×10¹⁰, v_p 4.89×10¹⁰ |
| 09 Frequency conversions | 09A (114) 97 | 12 MHz → λ; 10 cm → T (37) | 24.98; 3.34×10⁻¹⁰ |
| 11 Spurious responses | 11A (116) 100 | 0.5–3.5 MHz, M≤6, N≤7, 7/5 MHz (44) | ±M.N −1.01, then E− / R/S pairs 2.00, −1.02, −3.00, −2.03, −1.00, −3.04, 1.00, −4.05, 3.00, −4.06, −2.00 |
| 12 FM sideband levels | 12A (117) 81 | m=1.774, n=0 (47) | −8.99 |
| 13 Modulation index for carrier suppression | 13A (118) 98 | 5 dB; 1000 dB (48) | 1.41; 2.40 |
| 14 Constant-excess noise measurement | 14A (119) 62 | T_c 90, T_h 375, Y 0.85 dB; F 6.3 dB (51) | 7.19; 947.08 |
| 16 Impedance matching | 16A (121) 93 | 50+j0 → 9−j19 (56) | C flashes (not asserted); 23.43, −38.21, −23.43, 0.21 |
| 17 Unilateral figure of merit, max gain | 17A (122) 95 | HP35876E s-parameters at 4 GHz (59) | u 0.08, G_u 6.17, G_min 5.49, G_max 6.91 |
| 18 Unilateral gain circles | 18A (123) 87 | same transistor; 0, .5, 1 dB circles (62) | 2.92, 1.31, 1.94, 6.17; r₀₁/ρ₀₁ 0.40/0.40, 0.44/0.32, 0.48/0.20; r₀₂/ρ₀₂ 0.44/0.44, 0.48/0.38, 0.52/0.30 |
| 19 Unilateral noise-figure circles | 19A (124) 89 | HP-21, F_i 3.5, 4, 7 dB (67) | r/ρ 0.21/0.19, 0.19/0.35, 0.10/0.72 |
| 21 Bilateral gain circles | 21A (128) 98; input card 20A1 (125) 99 | 10 dB circle, transistor of p73 (73) | card 1 (−64.83); r₀₂ 0.781, ∠ 33.85, ρ₀₂ 0.214 |
| 22 Bilateral stability circles | 22A (129) 82; input card 20A1 | p77 transistor (77) | r_s1 −8.37, ∠ 122.4, ρ_s1 −9.27; r_s2 1.18, ∠ 29.88, ρ_s2 0.19 |
| 23 Load and source mapping | 23A (130) 95; input card 20A1 | Γ_L = 0.567∠33.85, p81 transistor (81) | card 1 (−64.83); |Γ_ms| 0.276, ∠ 93.330 |
| 24 Linear and Lagrangian interpolation | 24A (131) 99 | linear at 1.27, 1.29; Lagrange at 1.7, 9 (83) | 0.28113, 0.27540; −2.94, 21.29 |
| 26 Parameter conversion S⇄T | 26A1 (138) 91 shipped; 26A2 (139) cross-checked, catalog only (no published example) | S→T of the p93 2N3571 matrix (93) | t₁₁ 0.07 ∠ 9.18, t₁₂ 0.07 ∠ −174.00, t₂₁ 0.11 ∠ 44.00, t₂₂ 0.11 ∠ −130.00 |
| 27 Complex matrix operations | 27A1 (140) 99; 27A2 (141) 86 | 2×2 complex product (96) | 0.203 ∠ −55.393, 0.289 ∠ 57.097, 0.090 ∠ 131.826, 0.470 ∠ −91.513 |

Scientific displays are asserted as the ROM shows them (mantissa and exponent,
e.g. `1.9110` = 1.91×10¹⁰). Where a printed result is below FIX 2 resolution,
the scenario adds `DSP 2` (display format only); 07 example 3 adds `DSP . 2`
to return to the printed fixed format. 11's final "flashing zeroes" state is
not asserted. 16's C ends in flashing zeros; per the p55 note ("Simply press
R/S and continue") R/S clears them before D. The ROM consumes the first key
after a flashing error, so the printed `C D` without that R/S shows 0.00 first
(`logs/EE2-16A-flash-probe.log`). 13 waits for its iteration to finish.

**18A blank printed row — treated as a layout gap on execution evidence.**
p123 column 2 has one row with no glyph in either column, between step 53
(`R/S`) and step 54 (`RCL 9`). A 400 dpi crop (`logs/EE2-18A-blank-row.png`)
shows nothing there, and OCR also reads 34 rows. It is transcribed verbatim as
`BLANK` (99 printed steps, no invented instruction). It is accepted only on
behavioural evidence, which `tools/test_hp65_ee2_18a_trace.py` reproduces
(log `logs/EE2-18A-step-trace.log`). The new `tests/hp65_step_trace.c` samples
the HP-65 controller's own main-pointer marker in program memory while the
published p62 example runs on the ROM-written card. Results:
(1) after each B/C the pointer stops at step 54, and each of the six published
ρ R/S continuations executes steps 54–68 contiguously and stops at 69 — the
code immediately after the blank row's position; (2) all 16 published displays
match. A missing step there would have changed those outputs. The p61 table
also documents the R/S "then compute radius" continuation that this code
implements.
18's keystroke column prints "12" for ρ₀₁ at 1 dB; the results table on the
same page gives .20, which is what the ROM shows and what is asserted.

Notes. 02's printed outputs carry three decimals (left at DSP .3 by the
preceding EE2-01 example); the scenario keys `DSP . 3` first on its fresh
instance. **03 example 2** prints `5 A E B E D`; its leading `A` (dB→σ) makes
the ROM show 0.35 (log `logs/EE2-03A-example2-keystroke-probe.log`). The p12
instruction table converts σ→ρ with `E B` and ρ→M.L. with `E D`; that
documented path is keyed and gives the printed 2.55. The program is unchanged.
06's example 1 statement says ∠28.4788°, the keystroke column prints 28.4799;
the ROM shows 28.4799. 06's example 2 chains cards of excluded program 05 and is
not counted (it does reproduce every printed value; see below).

**Input card EE2-20A1.** Program 20 is excluded from verification. Its card 1
(S-parameter input and Δ) is verified on its own: the printed (−64.83) and all
eight registers it stores match independent complex arithmetic
(`logs/EE2-20A-stack-probe.log`). It is recorded in program 21's evidence
(`input_cards`) and program 20's `shipped_input_cards`.

**21A printed conflict, resolved under the two-run rule.** p128 column 2
row 3 (step 38, after `STO`) reads KEYS `0` but CODE `09`. The rule: a
conflict may be resolved only when a published example executes the step and
the chosen reading passes while the other reading fails a printed output.
`hp65_manual_pac.py` re-proves this on every admit and verify
(`logs/EE2-21A-conflict-runs.log`): the step trace shows step 38 executes in the
p73 example, `09` (STO 9) passes, and `00` fails the printed 0.781. Supporting
notes only: both register charts give R9 = G, the program recalls R9 at steps
60 and 91, and `STO 0` stores nothing on the ROM (`logs/HP65-STO0-probe.log`).
`tools/test_hp65_conflict_rule.py` keeps this as a positive control and EE2-25
as a negative one.

**23 and 24 printed-input misprints.** 23's p81 keystroke line keys s₂₂ as
"848"; the S-matrix on the same page (and p71) gives .848, the printed (−64.83)
requires it, and with it the ROM gives 0.276 and 93.330, which matches independent
complex arithmetic (0.27595 ∠93.330). The chain skips excluded card 20A2, which
changes no register 23A reads; outputs are identical with and without it
(`logs/EE2-23A-chain-probe.log`). 24's keystroke line keys f(x₁) as ".30110"; the
example's data table gives 0.30119, and only the table value reproduces the
printed .28113/.27540 (by hand and on the ROM, `logs/EE2-24A-input-probe.log`).
In both cases the problem statement's own data is keyed. 26's p93 keystrokes key
the s₂₂ angle as "630 CHS"; the S-matrix on the same page gives −6, and only −6
reproduces the printed t₁₁ (0.07, 9.18) and ∠t₂₁ (44) (`logs/EE2-26A-input-probe.log`).

**26A2 (T→S).** The manual examples exercise S→T. The reverse card is
transcribed and cross-checked on every `verify` and is available in the catalog.

**22 needed the label-search fix.** Its A and C routines call duplicated
labels (`C`, `B`) from inside the program; they reproduce the printed values
only with subroutine calls searching from the top of memory (core 70c6643,
`doc/native/hp65-label-search.md`; open-question record
`logs/HP65-label-search-fidelity.md`). On the fixed core all six printed outputs
match. Card 1's printed intermediate "(65.4)" is a misprint: the ROM shows
−65.04, the angle of Δ from independent complex arithmetic on the p77 S-matrix
(|Δ| 0.4017 ∠ −65.04°), so card 1's display is not asserted.

## Excluded (negative evidence)

| Program | Why | Evidence |
| --- | --- | --- |
| 05 Microstrip calculations (3 cards) | All three listings cross-check and example 1 (Z_c 125.31) passes. Example 2 as printed (cards 1, 2, 3; non-uniform current) gives α_c 1.06×10⁻³ on the ROM; printed 1.64×10⁻³. With the same inputs, the uniform path (p21 step 5, card 2 skipped) gives exactly 1.64×10⁻³. Card 2 clears flag 2 (`f⁻¹ SF2`) and card 3 branches on it (`f⁻¹ TF2`), so the printed value matches the uniform branch. Unresolved whether the manual's answer omitted card 2 or real hardware's flag state after a card read differs. Cards 1 and 3 reproduce every printed value of the EE2-06 p29 chain. Not fitted to the answer. | `logs/EE2-05A-example2-probe.log`, `logs/EE2-06A-example2-chain-probe.log`, scenario and transcriptions (hashes in `inventory.json`) |

| 10 Line and pulse spectrum analysis | The card uses RCL 3 at program step 46 (transcription line 48). The next steps multiply by the recalled pulse width, then by the printed literal 1.5. The CODE column misprints the recall as STO 4. The published example does not exercise this path. See the off-procedure ROM check below. | `logs/EE2-10A-col2-row11-conflict.png`, transcription (hashes and the recorded conflict in `inventory.json`) |

| 15 Noise figure of cascaded networks | The p120 listing cross-checks, but the printed p53 keystrokes error at stage 1 on a fresh ROM. B begins `g DSZ`, `GTO 1`; the ROM decrements R8 and skips the GTO only when R8 reaches zero (verified with a four-case DSZ probe), so the first stage needs R8 = 1. Neither the listing (A = `1 STO 1 R/S`) nor the procedure sets R8. Diagnostic only: keying `1 STO 8` before A gives both printed answers (2.58, 2.05) exactly. Because that step is not in the manual, the program is not admitted. A follow-up pass found no documented source for R8 = 1: no `STO 8` or set-up row in the p53 table, only R1–R3 for NET-F in the p98 register allocation chart, and no preceding or data card in the procedure. | `logs/EE2-15A-dsz-probe.log`, scenario, transcription (hashes in `inventory.json`) |

| 20 Bilateral design: K, G_max, optimum matching (3 cards) | All three listings cross-check (OCR dropped two lone rows in 20A2 column 1; `logs/EE2-20A2-col1-review.png` shows `A 11` and `↑ 41`). Card 1 reproduces the printed (−64.83). Card 2's A starts `RCL 6, x², ↑, ↑, 1, −`; the subtraction drops the stack, so the later `g R↑` fetches the X value present when A was pressed (the −64.83 display), not |Δ|². The printed procedure gives K −215.78 (printed 1.03) and G_max 45.49 (printed 12.81). Diagnostic only: with |Δ|² placed in X first, card 2 gives exactly 1.03 and 12.81 and card 3 the printed 0.73, 135.44, 0.95, 33.85. Card 1 never computes |Δ|² (it uses R→P for |Δ|), so no card-read side effect could supply it. Not repaired. | `logs/EE2-20A-stack-probe.log`, crop, scenario, transcriptions (hashes in `inventory.json`) |

| 25 Parameter conversion S⇄Y, Z, G, H (6 cards) | Step 38 on 25A1 is R/S. The three parallel blocks end g R↑, STO n, R/S, and step 39 starts the next label. On 25A2, step 75 is division (CODE 81), which implements HP’s T22 formula (p85). HP’s p89 S→H example gives all nine printed displays. HP gives no published example for the reverse direction. The [independent G-to-S check](EE2-25A2.checks) gives R4 = 7 ÷ 2. | `logs/EE2-25A-step38-two-run.log`, `logs/EE2-25A-conflict-probe.log`, `EE2-25A.examples`, transcriptions (hashes and both conflicts in `inventory.json`) |


### EE2-10A step 46 on the ROM

The B routine stores the pulse width in R3. E uses it in HP’s p39 formula
`V_RMS = 1.5 × Vd × τ × BW`. The C routine stores the pulse spacing in R4. STO 4 in E overwrites that value and leaves the calculation dependent on the old stack. HP’s direct procedure happens to leave τ on that
stack, and either reading gives 0.50 for SW 3, L 2, BW 2, Vd 0.5. After the
resolved-lines inputs change the stack, RCL 3 still gives 0.50 while STO 4 gives
2.50. The [independent replay](EE2-10A.checks) checks the corrected packaged card. The original probes are in `logs/EE2-10A-step48-*-procedure.log` and
`logs/EE2-10A-step48-*-offprocedure.log`.

## Reproduce

```sh
python3 tools/test_hp65_conflict_rule.py build/hp65 <65.kml>
python3 tools/test_hp65_ee2_18a_trace.py build/hp65 <65.kml>
python3 tools/hp65_manual_pac.py verify ee2 build/hp65 <65.kml> --manual <65-ee2.pdf>
```
