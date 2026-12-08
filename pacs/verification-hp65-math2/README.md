# HP65 Math Pac 2 — inventory and verified programs

**37 numbered programs, 40 listed sides; all 37 programs / 40 sides verified (selected published examples).**
Programs 16, 19 and 24 each occupy two cards. The manual's listing introduction
is printed p69; the actual 40 listing pages are pp70–109. Instruction and
listing pages for every program are recorded in `inventory.json`.

Primary source: HP's 1974 *HP-65 Math Pac 2*,
https://literature.hpcalc.org/community/hp65-pac-math2-en.pdf,
39,809,962 bytes, SHA256
`aecf5a20ce9768eff0e1b646e82e2b93ba286207e6baec5e00b1e85b4a8f3cfa`.
Read-only local copy:
`pacs/manuals-hp65/65-math2.pdf`.
PDF page = printed page + 2. Existing `tools/fetch_pac_manuals.py` already pins
this source. No manual or shared fetcher was changed.

## Source availability

The pinned Teenix HP65.zip contains Aviation, Math1, EE1, Standard and Demo
folders, but no Math2. The received hp65-cards.zip contains Standard/EE1 only.
The public Teenix index yielded no separate Math2 download. These are bounded
search findings, not proof that no other archive exists. No stronger concrete
existing-byte lead for another remaining pac was found; priority stays Math2.
Potential individual overlaps with other pacs are not yet fully audited.
No archived Math2 program stream is claimed as a source for this checkpoint.

The primary manual supplies all 40 listing sides. Inventory presence does not
constitute transcription or execution verification. Remaining programs 19–37
are explicitly unverified and excluded from the runtime manifest.

## Math2-01A Octal Arithmetic

`Math2-01A.listing.json` independently transcribes the **numeric CODE columns**
on printed p70, checked against adjacent KEYS mnemonics. Column lengths are
35, 35 and 30 instructions, including 19 trailing `g NOP` instructions. This
transcription was fixed before executing the examples; expected answers were
not used to derive or repair program instructions.

The new `tests/hp65_manual_card.c` driver opens a fresh HP65, switches to
W/PRGM, and sends physical key events through the ROM. It clears program memory
with the normal f PRGM keys, keys all 100 printed instructions, inserts a blank
virtual card and exports the captured card with the existing card API. It does
not inject calculator memory/registers or expected answers.

The existing serializer omits trailing NOPs, yielding `PROG 81`. The full
100-step manual transcription is retained, and the runner requires the export
to equal the first 81 transcribed instructions exactly. No handwritten program
bytes are substituted for the captured result. The selected runtime payload is
the captured export, now reproduced byte-for-byte on each run.

A separate process opens a fresh HP65, loads this exported card and executes
the four published p7 examples. Only after this succeeded was the new library
entry created. The packaged card is separately loaded and tested too:

| Operation | Published octal inputs | Exact ROM display |
| --- | --- | --- |
| Add | 213 + 37507 | 37722.00 |
| Subtract | 12 − 37 | -25.00 |
| Multiply | 12345 × 4567 | 61341563.00 |
| Divide | 16 ÷ 4 | 3.40 |

The manual gives the mathematical results in octal; the display oracle adds the
calculator's default fixed-two formatting. There are **four distinct published
examples**, executed twice (**eight exact display assertions**), not eight
independent examples or programs. A negative control changes the addition
opcode to subtraction in a temporary valid card and requires the numerical
failure `37722.00` versus `-37274.00`.

Limits: these examples exercise all four operations but are not exhaustive
input-domain or branch verification. The printed non-octal-digit behavior is
not tested. Card write/read here uses the existing functional virtual-card
controller; no physical magnetic waveform or hardware is tested.

## Math2-02A and Math2-03A conversions

Both additions use independent primary numeric CODE transcriptions, checked
against mnemonic columns, followed by ROM key/write/fresh-reload verification.
Program 02 is the original stack-input Integer Base Conversion, not the later
Standard 04B A/B/C input workflow. No Standard archive bytes were reused.
The full 100-step listings are retained; exported lengths are 85 and 93
instructions respectively, omitting 15 and 7 trailing NOPs.

| Program | Primary listing / examples | Published inputs and exact outputs |
| --- | --- | --- |
| Math2-02A | pp71 / 8 | binary 110 to octal 6.00; decimal 346 to base-5 2341.00 |
| Math2-03A | pp72 / 10 | decimal .2937 to octal .226277543; decimal 1.23e-12 to hexadecimal encoded 1.051003061e-20; octal 7.200067 × 8^-10 to decimal 6.752284070e-9; hexadecimal D.2EE4 × 16^12 to decimal 3.710731485e15 |

Program 03 follows pp9–10's numeric encoding for bases above 10: each
hexadecimal digit occupies two decimal display positions (A=10, B=11, etc.).
The second example's display is therefore **1.051003061−20**, exactly as printed,
not a decimal approximation of the hexadecimal value. The specified DSP . 9
and DSP 9 formats are exercised. The input `13.02141404 EEX 24` for D.2EE4
is copied from p10's explicit instructions. Added cycle waits allow the normal
ROM loops to finish; they do not alter data or expected outputs.

The conversion checkpoint checked **3/37 programs and 3/40 sides**, with **10
distinct published examples / 20 exact assertions** across newly written and
packaged-card reloads. The original Octal Arithmetic card, transcription,
scenario and evidence hashes remain unchanged, as does its wrong-operation
negative control. All subprocesses have finite 60-second limits; timeout
failures preserve diagnostics and clean temporary test artifacts.

Coverage remains selected published examples, not exhaustive domains or every
behavior mentioned in the notes. Programs 19–37 remain unverified. The primary
manual transcription is the source; numerical answers are only execution
oracles and were not used to construct instructions.

## Math2-04A and Math2-05A complex arithmetic/functions

Independent numeric CODE transcriptions of pp73–74 were checked against the
adjacent KEYS columns and keyed through the ROM. All published p13/p15
examples pass on freshly written/reloaded cards and separately on packaged
cards. Export lengths are 58 and 90 instructions, with all 42/10 trailing NOPs
preserved in the full primary transcriptions.

| Program | Published examples | Exact ROM outputs |
| --- | --- | --- |
| 04 Complex Arithmetic, p13 | (3+4i)+(7.4−5.6i); subtraction of the same operands; (3.1+4.6i)(5−12i); (3+4i)/(7−2i) | (10.40,−1.60), (−4.40,9.60), (70.70,−14.20), (0.25,0.64) |
| 05 Complex Functions, p15 | modulus of 3+4i; square of 7−2i; square root of 7+6i; reciprocal of 2+3i | 5.00, (45.00,−28.00), (2.85,1.05), (0.15,−0.23) |

Complex results are checked as real then imaginary components using the printed
E key. Program 05 checks the positive square-root branch shown in the example;
it does not exhaust all branches or the special negative-real case.
Four examples for program 04 yield eight display assertions; four examples for
05 yield seven. Across programs 01–05 there are **18 distinct published
examples and 25 display outputs**, tested on both written/reloaded and packaged
cards for **50 exact ROM assertions**. The first three programs' pinned
artifacts and evidence records remain unchanged. The original wrong-operation
control and finite subprocess bounds are preserved.

## Math2-06A through Math2-08A powers, roots and logarithms

The primary p75–77 listings were independently transcribed and ROM-keyed,
written, and freshly reloaded before inclusion. Program 06 exports 53 active
instructions, 07 exports 60, and 08 exports 85. All trailing NOPs remain in the
100-step source transcriptions. Printed instructions set degree mode for 06's
root enumeration and radian mode within 07/08; no external numeric injection
or oracle-driven program adjustment is used.

| Program | Published examples / page | Exact component outputs |
| --- | --- | --- |
| 06 Integer powers/roots, p17 | (3+4.5i)^5; all three cube roots of 5+3i | (926.44,−4533.47); (1.77,0.32), (−1.16,1.37), (−0.61,−1.69) |
| 07 Exponential/logarithms, p19 | exp(3+4i); ln(i); 2^(3+4i); log₂(−7.46+2.89i) | (−13.13,−15.20), (0.00,1.57), (−7.46,2.89), (3.00,4.00) |
| 08 Complex powers/roots/logarithms, p21 | (1+i)^(2−i); (1.49+4.13i)^(1/(2−i)); log_(1+i)(1.49+4.13i) | (1.49,4.13), (1.00,1.00), (2.00,−1.00) |

The round-trip examples explicitly key the published rounded operands
−7.46+2.89i and 1.49+4.13i; they do not reuse hidden higher-precision answers.
Program 06 has two numbered examples, even though the root example has three
complex results. Component outputs are counted separately from examples.

The 06–08 checkpoint covered **8/37 numbered programs, 8/40 sides; 27 distinct
published examples, 47 output assertions per card path, 94 exact ROM assertions
across written/reloaded and packaged-card paths**. Programs 19–37 remain
unverified. All first five programs' artifact bytes and evidence records are
unchanged. The original numerical negative control and 60-second subprocess
bounds remain required. Published example coverage does not certify all
branches, singularities, branch cuts, or input domains.

## Math2-09A through Math2-11A trigonometric and hyperbolic functions

Independent primary listings pp78–80 export 83, 80 and 84 active instructions;
the full 100-step transcripts retain all trailing NOPs. Fresh ROM-key/write/
reload and packaged-card paths pass all twelve published examples on
pp23,25,27. Each input is keyed as imaginary component then real component,
and R/S reveals the second component as specified in the printed table.
The programs set RAD mode themselves.

| Program | Published examples | Exact outputs |
| --- | --- | --- |
| 09 | sin(2+3i), sinh(3−2i), csc(2+3i), csch(1+2i) | (9.15,−4.17), (−4.17,−9.15), (0.09,0.04), (−0.22,−0.64) |
| 10 | cos(2), cosh(1+2i), sec(2+3i), sech(1+2i) | −0.42, (−0.64,1.07), (−0.04,0.09), (−0.41,−0.69) |
| 11 | tan(4), tanh(1+2i), cot(4+0.01i), coth(1+2i) | 1.16, (1.17,−0.24), (0.86,−0.02), (0.82,0.17) |

For the two real-only examples the printed real result is asserted; R/S is
pressed to finish the workflow without inventing a printed imaginary display.
This adds 22 output assertions per path. The 09–11 checkpoint covered **11/37 programs,
11/40 sides, 39 distinct published examples and 138 exact ROM assertions**
across newly written and packaged-card paths. All prior 01–08 artifact bytes
and evidence records remain unchanged. The original negative control and finite
subprocess bounds still pass. Programs 19–37 remain unverified;
singularities, all input domains and every branch are not certified.

## Math2-12A through Math2-14A inverse functions

Independent numeric listings pp81–83 retain all 100 instructions. Exports are
100, 99 and 72 steps respectively. Program 12's opening sequence has no LBL B
in the primary listing; it is reproduced exactly, with no invented label or
code repair. Its published B workflow passes on the ROM. All twelve examples
on pp29,31,33 pass through the same key/write/fresh-reload and packaged-card
paths as the earlier programs.

| Program | Published inputs (functions in A–D order) | Exact outputs |
| --- | --- | --- |
| 12 asin/asinh/acsc/acsch | 5+8i; 3.14+10.3i; 5+8i; 3.14+10.3i | (0.56,2.94), (3.07,1.27), (0.06,−0.09), (0.03,−0.09) |
| 13 acos/acosh/asec/asech | 0.9; 5+8i; 5; 5+8i | 0.45, (2.94,1.01), 1.37, (−0.09,1.51) |
| 14 atan/atanh/acot/acoth | 5; 8−5i; 5+8i; −7i | 1.37, (0.09,−1.51), (0.06,−0.09), 0.14i |

The primary notes on pp28,30,32 specify radians and a single answer **k=0**
for these multivalued functions. Only the printed result components are
asserted for real-only and imaginary-only examples. No claim is made about
other branches, branch cuts or singularities. This batch adds 20 display
assertions per path. The 12–14 checkpoint covered **14/37 programs, 14/40 sides,
51 distinct published examples and 178 exact ROM assertions** across both
paths. All 01–11 artifact bytes and evidence records remain unchanged; the
original negative control, pac mapping checks and subprocess limits remain.
Programs 19–37 / 21 sides are still unverified.

## Math2-15A and Math2-16A1/A2 polynomial evaluation and intersections

Primary numeric listings pp84–86 were transcribed independently, checked
against the adjacent KEYS columns, and keyed through the ROM. Program 15
exports 47 instructions; program 16's two cards export 97 and 98. The full
100 instructions on each page, including trailing NOPs, remain in the source
transcriptions. No earlier card bytes or evidence records were changed.

Program 15 follows p35's coefficient entry order for
(3+4i)z⁴ + 18z³ + (−2+i)z² − 10z + (5−7i), at z=2+i.
Its single published example yields real −106.00 and imaginary 220.00.

Program 16 follows both p37 examples, loading card 1, entering the line and
conic coefficients through A/B/R/S, loading card 2, and reading x₁,y₁,x₂,y₂
through A/R/S. Card 1 is loaded again before the second example. Its two cards
are one numbered program, not two independent verified programs.

| Line / conic | Published and ROM x₁,y₁,x₂,y₂ |
| --- | --- |
| 3x+4y+5=0 / 2x²−3xy+y²+x+10y+7=0 | −0.82, −0.64, 1.00, −2.00 |
| y−1=0 / x²+y²=4 | 1.73, 1.00, −1.73, 1.00 |

The second example exercises the a=0 coordinate interchange described on
p36. No-real-intersection, tangent/degenerate cases and arbitrary polynomial
degrees are not verified. The scenario uses only keyed coefficients and normal
card switching; it does not inject saved registers or expected values.

The runner now validates each side against its inventory page and side ID,
independently keys/writes both cards, then replaces every card reference in
the fresh-process scenario with that newly written capture. A second process
runs the packaged-card workflow. Existing single-card evidence retains its
original schema and bytes; program 16 records both sides under one evidence
entry. The original numerical negative control and all subprocess timeouts
remain in place.

The 15–16 checkpoint covered **16/37 programs, 17/40 sides, 54 distinct published examples,
198 exact ROM assertions** across written/reloaded and packaged-card paths.
Programs 19–37 / 21 sides remain unverified.

## Math2-17A vector products and angle

The independent p87 numeric listing contains 96 active instructions and four
trailing NOPs. All 100 were keyed through the ROM before the written card was
reloaded and the p39 example verified. The vectors (2.34,5.17,7.43) and
(0.072,0.231,0.409) yield dot product 4.40, lengths 9.35 and 0.48, and cross
product (0.40,−0.42,0.17). The angle is checked in each printed mode: 7.82
degrees, 0.14 radians, 8.68 grads, selecting RAD/GRD with normal keys and
rerunning C. One pair of vectors is counted as **one published example**,
with nine distinct expected display assertions per path. Repeated dot products
and lengths while changing angle modes are not counted again.

The program 17 checkpoint covered **17/37 programs, 18/40 sides, 55 distinct published
examples and 216 exact ROM assertions** across both paths. Programs 01–16
retain their artifact bytes and evidence records. The example does not verify
zero-length or arbitrary vectors or every angle-domain boundary. Programs
19–37 / 21 sides remain unverified.

## Math2-18A partial sums and products

The p88 CODE listing was independently transcribed, including the blank
function area following LBL C. The ROM capture exports 57 instructions; all
43 trailing NOPs remain in the full primary transcription. The library card
contains the general program with its function area blank, as printed.

The p41 workflow requires entering a user function. The scenario loads the
base card, keys GTO C in RUN, switches to PRGM, and keys the explicitly printed
function RCL 1 / g x↔y / g yˣ / RTN for the sum. It writes that customized
program to a temporary card and reloads it into a fresh calculator before
entering n=1,N=10,x=0.5 and pressing A. The published result is **0.999023438**.
Fixed-nine display is selected with DSP . 9 to compare the printed precision.
An initial development attempt used scientific DSP 9; correcting the display
mode required no program or mathematical oracle changes.

For the second example, the scenario reloads the original base card, follows
GTO C / PRGM again, and enters only RTN (the manual says no function keys
for g(k)=k). It writes/reloads this temporary customization too, selects
fixed-two display, and enters n=1,N=10,x=1 with B. The published factorial
product is **3628800.00**. Neither example function is silently baked into
the library card. All coefficients, function instructions and mode changes
are entered through normal keys; no registers are injected.

Current coverage is **18/37 programs, 19/40 sides, 57 distinct published
examples and 220 exact ROM assertions** across both paths, retaining all
prior artifact bytes/evidence, finite subprocess bounds and the original
wrong-operation control. General user functions and other ranges are not
certified. Programs 19–37 / 21 sides remain unverified.

## Math2-19A through Math2-24A (quadrature, special functions, gamma)

Method change from program 19 on, recorded so it can be audited. Each listing
side is read by hand from the primary scan into
`transcriptions/<side>.transcription.txt`, one `CODE | KEYS` line per printed
step with both printed columns. `tools/hp65_listing_check.py` then checks:

1. **CODE vs KEYS** — every CODE is decoded with the HP-65 keyboard table and
   must equal the separately read KEYS text. A lone `31 f`/`32 f⁻¹`/`35 g`
   step shifts the next step's printed name (e.g. `31`/`61` = `f`/`TF1`).
2. **Shape** — exactly 100 printed steps in 35/35/30 columns.
3. **OCR second reader** — the pinned PDF page is rendered, the orange listing
   boxes are located, and tesseract reads the CODE column. Every disagreement
   is reported for another look at the scan. OCR never edits the transcription.

All eight sides below had zero CODE/KEYS mismatches and zero OCR
disagreements. Seeded single-digit misreads were caught by both detectors (a
CODE/KEYS mismatch and an OCR diff), and `tools/test_hp65_listing_check.py`
keeps that control for every committed transcription. The listing JSON adds a
`keys` array beside `steps`. The ROM path is unchanged: f PRGM, all 100 printed
steps keyed physically, blank-card capture equal to the non-NOP prefix,
examples run in a fresh process on the written card and on the packaged card.

| Program | Sides (printed pp) / exported steps | Published examples (p) | Exact ROM display |
| --- | --- | --- | --- |
| 19 Gaussian quadrature, finite | 19A1 (89) 74; 19A2 (90) 82 | ∫₁¹⁰dx/x; ∫ₑ^{e²}dx/(x(ln x)³) (43) | 2.30; 0.37 |
| 20 Gaussian quadrature, infinite | 20A (91) 76 | ∫₀^∞e⁻ˣx^0.8dx; ∫₀^∞dx/((x²+1)(x²+4)²) (45) | 0.92; 0.05 |
| 21 Bessel Jn(x) | 21A (92) 100 | J₀(4.7); J₅(9.2) (47) | −0.27; −0.10 |
| 22 Kelvin functions | 22A (93) 62 | ber(4.4); bei(0.6) (48) | −3.93; 0.09 |
| 23 Euler Φ | 23A (94) 57 | Φ(30); Φ(251) (49) | 8.00; 250.00 |
| 24 Gamma | 24A1 (95) 95; 24A2 (96) 69 | Γ(5.25); Γ(8)=7!; Γ(3.34)=2.34! (50) | 35.21; 5040.00; 2.80 |

Workflows follow the printed instruction tables exactly. For 19 and 20 the
user's f(x) is keyed in PRGM mode after `GTO A` on the second card, with the
printed key sequences; the second example of each follows "for a new f(x), go
to 3" by reloading the second card (card 1's constants stay in R1–R6). Program
20 uses card 19A1 first, as its p45 table directs; the runner substitutes the
ROM-written 19A1 capture there as well. The limits e and e² in example 19.2 are
keyed as `1 f⁻¹ LN` and `2 f⁻¹ LN`. Programs 20, 21 and 19A2 have no `LBL C`
/`LBL A` at the top; the printed C/A keys are pressed as instructed and the ROM
starts at the top of memory, as program 12 already showed. The example
functions are not stored in the library cards (their f(x) areas are as printed).

Checkpoint: **24/37 programs, 27/40 sides, 70 distinct published examples,
246 exact ROM assertions** across written/reloaded and packaged-card paths.
Programs 01–18 keep their artifact bytes and evidence records. Card labels
come from the card pictures on the instruction pages (21: `Jn(x)`, 23: `Φ(n)`;
the others print none). Overflow notes, out-of-range inputs and other
branches are not certified. Programs 25–37 / 13 sides remain unverified.

## Math2-25A through Math2-37A (series functions and orthogonal polynomials)

Same method as 19–24: hand CODE|KEYS transcription, CODE-vs-KEYS decoding,
OCR second reader, full 100-step ROM key entry, blank-card capture, fresh
process on the written card and again on the packaged card. All 13 sides had
zero CODE/KEYS mismatches and zero OCR disagreements (on p106 the OCR read one
extra smudge line below the 30th row of column 3; rows 1–30 agree, and the
printed column has 30 steps like every other third column). Every example
passed on its first ROM run; no instruction was changed after execution.

| Program | Printed p / exported steps | Published examples (p) | Exact ROM display |
| --- | --- | --- | --- |
| 25 Incomplete gamma γ(a,x) | 97 / 30 | γ(1,2); γ(1,0.1) (51) | 0.86; 0.10 |
| 26 erf / erfc | 98 / 44 | erf(1.34), then R/S erfc(1.34) (52) | 0.94; 0.06 |
| 27 Confluent hypergeometric M | 99 / 35 | M(0.6,0.8,0.1); M(−1,1,8) (53) | 1.08; −7.00 |
| 28 Gaussian hypergeometric F | 100 / 50 | F(1,1;2;0.3) (55) | 1.19 |
| 29 Chebyshev Tn | 101 / 39 | T₃(0.4) (56) | −0.94 |
| 30 Legendre Pn | 102 / 46 | P₁₀(0.98) (57) | 0.16 |
| 31 Hermite Hn | 103 / 43 | H₅(3) (58) | 3816.00 |
| 32 Laguerre Ln | 104 / 52 | L₆(3) (59) | −0.01 |
| 33 Sine integral | 105 / 32 | Si(0.69); Si(9.8) (60) | 0.67; 1.67 |
| 34 Cosine integral | 106 / 47 | Ci(1.38); Ci(5) (61) | 0.46; −0.19 |
| 35 Exponential integral | 107 / 40 | Ei(1.59); Ei(0.61) (63) | 3.57; 0.80 |
| 36 Fresnel C, S | 108 / 69 | C(0.42) with A; S(−3) with B (65) | 0.42; −0.50 |
| 37 Complete elliptic CEI | 109 / 93 | CEI(0.5;1,1)=K(0.5) (67) | 1.69 |

erf and erfc from one input are counted as one example with two outputs.
Labels come from the card pictures (25 `γ(a,x)`, 26 `erf x`, 27 `M`, 28 `F`,
29–32 `Tn(x)`/`Pn(x)`/`Hn(x)`/`Ln(x)`, 33–35 `Si(x)`/`Ci(x)`/`Ei(x)`,
36 `C(x)`/`S(x)`, 37 `CEI`).

**Math2 is complete: 37/37 programs, 40/40 sides, 89 distinct published
examples, 286 exact ROM assertions** across written/reloaded and packaged-card
paths. These remain selected published examples: overflow notes (all-9s
display), flashing-zero failure modes (28, 36), invalid-argument displays (37),
negative or large arguments, and every branch are not certified.

## Reproduce

```sh
python3 tools/test_hp65_listing_check.py
python3 tools/test_hp65_math2_examples.py build/hp65 \
  build/all-calculators/65/65.kml \
  --manual pacs/manuals-hp65/65-math2.pdf
```

The runner checks the optional primary PDF hash/size, inventory, source
transcription, evidence hashes and manifest. It builds both drivers with
warnings as errors, keys/writes/reloads the card, compares exported bytes,
runs packaged-card examples, and requires the numerical negative control.
Temporary test artifacts are automatically removed. Programs 19–24 qualification log (durable):
`logs/programs-19-24.log`, `logs/programs-25-37.log`. Earlier qualification log:
`/tmp/np65-math2-eighteen.log` (first-program historical run: `/tmp/np65-math2-first.log`).

Only new Math2 data, tests and docs are included. Legacy bytes, shared catalog,
core/UI, previous pac checkpoints and release artifacts are unchanged.
