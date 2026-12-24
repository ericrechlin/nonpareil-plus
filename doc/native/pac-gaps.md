# Application pacs: what is not verified

This lists every application pac that is not complete
or not fully verified, and every magnetic card that still has no usable picture
of the printed card, so that you can supply what is missing. It is generated
from the repository's own records by `tools/pac_gaps_report.py`; CTest
`pac-gaps-doc` fails when those records change and this page is not updated.

"Verified" means: the program was keyed from the HP manual's listing (or taken
from an exact archive copy) and the manual's published examples run with the
printed results on a fresh calculator. It does not mean every path of every
program was exercised. "Settled by the manual's formula" is a separate, weaker
status, listed in its own section below.

The programs are Hewlett-Packard's. Teenix and Greendyk transcribed many of them.

## Programs in the library that do not agree with their book, or could not be checked

Every program of the 25 requested pacs (15 HP-65, 10 HP-67/97) is in the card library.
These are not verified, and each card's description says why; every other program of
those pacs is verified. They are included so that others can correct them. The last line is
a program of a Users' Library Solutions book, which is not one of the 25 pacs.

| Pac | Programs | What does not agree | What would help | Record |
| --- | --- | --- | --- | --- |
| HP-65 Electrical Engineering Pac 2 | 05, 10, 15, 20, 25 (22 of 27 verified) | 05: example 2 as printed (cards 1, 2, 3) does not give the printed answer, which only the branch without card 2 gives; 10: the RCL 3 correction follows the operands required by the formula, and no published example reaches it; 15: the printed keystrokes need a register set that no step of the manual sets. Storing 1 in R8 before A gives both printed answers; 20: card 2 as printed does not reproduce the printed results. With |Δ|² in X before A every printed value of cards 2 and 3 matches; 25: the listing pattern settles R/S on 25A1 and the T22 formula settles division on 25A2. The reverse direction has no published example | 05: which case example 2 means (its printed 1.64×10⁻³ is exactly what the uniform-current branch gives, without card 2); 15 and 20: an errata sheet from HP | [README.md](../../pacs/verification-hp65-ee2/README.md) |
| HP-65 Machine Design Pac 1 | 03, 04 (33 of 35 verified) | 03 uses g NOP at step 76, matching the padding. 04 uses the printed g roll down code at step 34. Both rolls give the same solution | — | [README.md](../../pacs/verification-hp65-machine/README.md) |
| HP-65 Navigation Pac 1 | 27 (25 of 27 verified; 04 settled by the manual's formula, below) | 27 (Star Almanac Cards): the manual prints only a skeleton program and a table of star positions. The card has the skeleton's steps and no data; the user inserts a star's four values. Cards 17A1 to 17A8 of the same pac hold HP's ready-made data | — | [README.md](../../pacs/verification-hp65-navigation/README.md) |
| HP-67/97 Standard Pac (archive) | 14 Moon Rocket Lander, 15 Diagnostic (13 of 15 verified) | 14 has no game played through against the book; 15: the archive copy lacks two HP-97 manual instructions although its final display matches. Both programs are also in the HP-67 Rev D and HP-97 Rev C manual-edition collections | the original HP-97 Diagnostic card would show whether the archive copy or the manual is the factory program | [README.md](../../pacs/cards-hp67-97-standard/README.md) |
| HP-67/97 Users' Library Solutions: Calendars | 05 In What Year Is a Given Date an M-Day (12 of 14 cards run their examples) | 05: for months after February the program gives other years than the book, so examples 1, 3 and 5 do not come out; 2 and 4 do. The listing is exactly as printed. A label between CLX and the next number turns the stack lift back on, which the program does not expect | the same examples on a real HP-67 or HP-97, or a corrected listing | [README.md](../../pacs/programs-ul-6797/calendars/README.md) |

## Loaded but settled by the manual's formula, not verified

Each of these programs has one printed step that no published example runs and
that the listing prints ambiguously. The manual's own formula or note decides it,
checked on a case worked out independently and run on the calculator ROM, where
every other reading fails. They are loaded under this separate status, never
counted as verified: please overrule any of them.

| Program | Step and reading | Formula or note | Constructed case | Rejected readings | Record |
| --- | --- | --- | --- | --- | --- |
| HP-65 Navigation Pac 1 04 | card NAV1-04A, step 58: code 61 (CODE column) | p10 Note 2: a pitch output such as 8.12 (8'12") is to be read as 9'0", i.e. the output is INT + FRAC x .12, the inverse of B's input INT + FRAC ÷ .12; this needs + (CODE 61) | `pacs/verification-hp65-navigation/NAV1-04A.formula.examples` | ÷ (KEYS, 81): the constructed round trip 200 RPM, pitch 9.03, 18% slip -> 14.98 knots -> pitch gives 300.00 instead of 9.03; the published 16.19 passes with either reading | [README.md](../../pacs/verification-hp65-navigation/README.md) |
| HP-67 and HP-97 Standard manual editions 03 | step 173: * (printed illegibly) | 03-03: the exponential curve y = a e^(bx); the x projection (key D on a fit chosen with c) is x = ln(y/a)/b, and steps 152-172 leave ln(y/a) in X and 1/b in Y, so step 173 must multiply | y = 3 e^(0.5x) at x = 1..4, then project y = 30: x = 2 ln 10 = 4.61 (common/STD03-exponential.examples) | the other 48 one-key operations (-, +, /, LN, x<>y, ...) each give a different projection or an error (evidence/cell-resolution/03e/) | [standard-pac-identities.md](../../doc/native/standard-pac-identities.md) |

## Every card collection

| Collection | Pac | Programs verified | Gaps |
| --- | --- | --- | --- |
| `cards-hp65-aviation` | HP-65 Aviation Pac 1 | 29 of 29 | — |
| `cards-hp65-chemical` | HP-65 Chemical Engr. Pac 1 | 18 of 18 | — |
| `cards-hp65-ee1` | HP-65 EE 1 (archived card data) | All 35 numbered programs on 40 sides plus a corrected program 18 | — |
| `cards-hp65-ee2` | HP-65 E.E. Pac 2 | 22 of 27 | in the library, not verified: 05, 10, 15, 20, 25 |
| `cards-hp65-finance` | HP-65 Finance Pac 1 | 38 of 38 | — |
| `cards-hp65-machine` | HP-65 Machine Design Pac 1 | 33 of 35 | 03 corrects the trailing NOP code, and 04 keeps the printed roll code |
| `cards-hp65-math1` | HP-65 Math Pac 1 | 40 of 40 | — |
| `cards-hp65-math2` | HP-65 Math Pac 2 | 37 of 37 | — |
| `cards-hp65-medical` | HP-65 Medical Pac 1 | 27 of 27 | — |
| `cards-hp65-navigation` | HP-65 Navigation Pac 1 | 25 of 27 | in the library, not verified: 27; settled by the manual's formula, not verified: 04 |
| `cards-hp65-standard` | HP-65 Standard Pac | All 20 archived programs (19 numbered positions in two editions) | — |
| `cards-hp65-stat1` | HP-65 Stat Pac 1 | 37 of 37 | — |
| `cards-hp65-stat2` | HP-65 Stat Pac 2 | 31 of 31 | — |
| `cards-hp65-stress` | HP-65 Stress Analysis Pac 1 | 25 of 25 | — |
| `cards-hp65-surveying` | HP-65 Surveying Pac 1 | 34 of 34 | — |
| `cards-hp67-97-business` | HP-67/97 Business Decisions | 22 of 22 | — |
| `cards-hp67-97-ce1` | Civil Engineering Pac I | 18 of 18 | — |
| `cards-hp67-97-clinical` | HP-67/97 Clinical Lab and Nuclear Medicine Pac | 19 of 19 | — |
| `cards-hp67-97-ee1` | EE Pac I (HP; transcribed by Teenix) | 18 of 18 | — |
| `cards-hp67-97-games` | HP-67/97 Games Pac I | 19 of 19: 10 from the archive, 9 from the manual listings | — |
| `cards-hp67-97-math` | HP-67/97 Math I | 19 of 19 | — |
| `cards-hp67-97-me1` | Mechanical Engineering Pac I (HP; transcribed by Teenix) | 23 of 23 | — |
| `cards-hp67-97-navigation` | HP-67/97 Navigation Pac I | 14 of 14 | — |
| `cards-hp67-97-standard` | HP-67/97 Standard | 13 of 15 | in the library, not verified: 14, 15 |
| `cards-hp67-97-stat1` | Statistics Pac I (HP; transcribed by Teenix) | 21 of 21 | — |
| `cards-hp67-97-surveying` | HP-67/97 Surveying Pac I | 19 of 19 | — |
| `cards-hp67-standard` | HP-67 Standard, Rev D manual edition | 14 of 15 (04, 10 and 13 each with one illegible listing cell settled by a published example) | settled by the manual's formula, not verified: 03 |
| `cards-hp97-standard` | HP-97 Standard, Rev C manual edition | 14 of 15 (04, 10 and 13 each with one illegible listing cell settled by a published example) | settled by the manual's formula, not verified: 03 |

## Cards without a usable picture

Of 1052 card sides in the library, 965 show the printed card on the card
band. The other 87 fall back to typeset text:

- **1 have no picture in any manual we have.** A scan or photo of the
  physical card would let them show the printed card.
- **0 have a picture we could not read** (printed ID not found, or labels
  not where expected). A clearer scan may help.
- **86 have a good picture whose label layout the card band cannot
  express yet** (a label spanning two keys, or overlapping label rows). That is
  a limit of our card band, not of the scan; nothing is needed from you.

### No picture in any manual

| Collection | Card | Title | Manual |
| --- | --- | --- | --- |
| `cards-hp65-navigation` | NAV1-27A | Star Almanac Cards (skeleton program, no data) | 65-navigation |

### Picture found but not readable

| Collection | Card | Printed ID | Manual, page | Problem |
| --- | --- | --- | --- | --- |
| — | — | — | — | none: see the supplied images below |

### Closed: readable scans and photographs supplied

35 sides have drawings based on supplied images of the physical cards.
600 dpi scans of 18 of those sides were made on
2026-11-17. Drawings for 13 HP-65 Electrical Engineering Pac 2 sides follow the photograph
of the original cards.

| Collection | Card | Printed ID |
| --- | --- | --- |
| `cards-hp65-chemical` | ChmE1-05A | CHM E1-05A |
| `cards-hp65-chemical` | ChmE1-06A5 | CHM E1-06A5 |
| `cards-hp65-ee1` | EE1-33A | EE 1-33A |
| `cards-hp65-ee2` | EE2-05A1 | EE 2-05A1 |
| `cards-hp65-ee2` | EE2-05A2 | EE 2-05A2 |
| `cards-hp65-ee2` | EE2-05A3 | EE 2-05A3 |
| `cards-hp65-ee2` | EE2-10A | EE 2-10A |
| `cards-hp65-ee2` | EE2-15A | EE 2-15A |
| `cards-hp65-ee2` | EE2-20A2 | EE 2-20A2 |
| `cards-hp65-ee2` | EE2-20A3 | EE 2-20A3 |
| `cards-hp65-ee2` | EE2-25A1 | EE 2-25A1 |
| `cards-hp65-ee2` | EE2-25A2 | EE 2-25A2 |
| `cards-hp65-ee2` | EE2-25A4 | EE 2-25A4 |
| `cards-hp65-ee2` | EE2-25A5 | EE 2-25A5 |
| `cards-hp65-ee2` | EE2-25A6 | EE 2-25A6 |
| `cards-hp65-ee2` | EE2-26A2 | EE 2-26A2 |
| `cards-hp65-finance` | Fin1-16A | FIN 1-16A |
| `cards-hp65-finance` | Fin1-20A | FIN 1-20A |
| `cards-hp65-finance` | Fin1-25A | FIN 1-25A |
| `cards-hp65-finance` | Fin1-38A | FIN 1-38A |
| `cards-hp65-ee1` | EE107A1 | EE 1-07A1 |
| `cards-hp65-ee1` | EE107A2 | EE 1-07A2 |
| `cards-hp65-ee1` | EE110A1 | EE 1-10A1 |
| `cards-hp65-ee1` | EE110A2 | EE 1-10A2 |
| `cards-hp65-ee1` | EE115A | EE 1-15A |
| `cards-hp65-standard` | STD01B | STD 01B |
| `cards-hp65-machine` | MD1-03A | MD1-03A |
| `cards-hp65-machine` | MD1-04A1 | MD1-04A1 |
| `cards-hp65-machine` | MD1-04A2 | MD1-04A2 |
| `cards-hp65-math1` | Math1-22A | MATH 1-22A |
| `cards-hp65-math2` | Math2-15A | MATH 2-15A |
| `cards-hp65-math2` | Math2-19A1 | MATH 2-19A1 |
| `cards-hp65-stat2` | Stat2-12A3 | STAT 2-12A3 |
| `cards-hp67-97-ee1` | EE1-18A | EE1-18A |
| `cards-hp67-97-ee1` | EE1-18A-2 | EE1-18A |

### Closed: picture located by hand in a pinned manual

The HP-67 Standard Pac's English-SI Conversions card SD-12B (one card, two independent programs; its
second side is read with the card turned upside down) is pictured on page 12-01 (PDF 82) of
hp67-pac-standard-en.pdf, which no detection found; the second side is drawn as the same card turned
180 degrees.

| Collection | Card | Printed ID |
| --- | --- | --- |
| `cards-hp65-ee2` | EE2-25A3 | EE 2-25A3 |
| `cards-hp67-97-standard` | SD12A | SD-12B |
| `cards-hp67-97-standard` | SD12A-2 | SD-12B |
| `cards-hp67-standard` | STD12-1 | SD-12B |
| `cards-hp67-standard` | STD12-2 | SD-12B |
| `cards-hp97-standard` | STD12-1 | SD-12B |
| `cards-hp97-standard` | STD12-2 | SD-12B |

### Good picture, layout not supported yet

| Collection | Cards |
| --- | --- |
| `cards-hp65-aviation` | AV1-18A |
| `cards-hp65-chemical` | ChmE1-14A3 |
| `cards-hp65-ee1` | EE1-35A, EE103B, EE122A |
| `cards-hp65-finance` | Fin1-15A, Fin1-18A1, Fin1-23A, Fin1-28A, Fin1-33A |
| `cards-hp65-math1` | Math1-40A |
| `cards-hp65-navigation` | NAV1-09A, NAV1-17A1, NAV1-17A3, NAV1-17A7 |
| `cards-hp65-stat2` | Stat2-01A, Stat2-14A2, Stat2-14A3 |
| `cards-hp65-stress` | SA1-03A, SA1-07A1, SA1-10A |
| `cards-hp65-surveying` | Surv1-05A, Surv1-09A |
| `cards-hp67-97-business` | BD16A, BD16A-2, BD17A, BD17A-2 |
| `cards-hp67-97-ce1` | CE1-02B2, CE1-02B2-2, CE1-07A, CE1-07A-2, CE1-09A, CE1-09A-2, CE1-11A, CE1-11A-2, CE1-13A, CE1-13A-2, CE1-08A, CE1-08A-2, CE1-15A, CE1-15A-2 |
| `cards-hp67-97-ee1` | EE1-17A, EE1-17A-2, EE1-03A, EE1-03A-2, EE1-09A1, EE1-09A1-2, EE1-09A2, EE1-09A2-2 |
| `cards-hp67-97-games` | GA08A-1, GA08A-2, GA16A-1, GA16A-2, GM10, GM10-2 |
| `cards-hp67-97-math` | MA01A, MA01A-2, MA06A, MA06A-2, MA14A, MA14A-2, MA07A-3, MA07A-4 |
| `cards-hp67-97-me1` | ME1-04A, ME1-04A-2, ME1-05A, ME1-05A-2, ME1-06A, ME1-06A-2, ME1-07A, ME1-07A-2, ME1-21A, ME1-21A-2, ME1-02A2, ME1-02A2-2, ME1-11A, ME1-11A-2, ME1-23A2, ME1-23A2-2 |
| `cards-hp67-97-navigation` | NAV12, NAV12-2, NAV13, NAV14, NAV14-2 |
| `cards-hp67-97-stat1` | ST20A, ST20A-2 |

Per-side details (page, crop, the exact reason) are in
[pacs/card-art/inventory.json](../../pacs/card-art/inventory.json).
