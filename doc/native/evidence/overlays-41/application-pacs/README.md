# Application Pacs overlays: conversion notes

Sources: the Application Pacs' overlay images, from hp41.org (survey:
[../survey.md](../survey.md)). Every pac's legends were transcribed from its
640x920 render and cross-checked against the pac's own manual and Quick
Reference Card on the HP Calculator Literature site (`literature.hpcalc.org`), which
prints each overlay's mnemonics.

Every legend was read by eye from the photograph (cropped and enlarged) and,
where the pac manual prints the overlay or names its keys, checked against it.
Legends are tied to the key they hang from (gold above the key below it, blue
below the key above it, the parts of one legend to one key), so they stay with
their keys on the landscape face. A table of unreadable legends is no longer
kept: see "Redrawn symbols" below for the one place the photograph is too
small to copy exactly.

## Financial Pac - BOND (`financial-bond`)

Manual: `literature.hpcalc.org/community/hp41-pac-financial-en.pdf` (the Bonds
section prints the overlay's mnemonics) and the Quick Reference Card. Gold
toggles above the top row: `CLR`, `360/365`, `SEMI/ANN`, `MAT/CALL`,
`BTAX/ATAX`; blue data keys: `SETL DATE`, `MAT DATE`, `COUPON`, `PRICE`,
`YIELD`, `CALL PRICE`, `INCM TAX`, `GAINS TAX`, `32nds`, `LIST`; the standard
`CATALOG`, `CLx/A`, `FIX`, `LASTx`, `VIEW` legends are kept as in the render.
Nothing marked.

## Financial Pac - MONEY (`financial-money`)

The manual's Compound Interest section and the QRC name the five special keys
(`12x`, `12÷`, `BEGIN/END`, `LIST`, `CLR`; the QRC: "Multiplies N by 12.
Divides I by 12. Toggle between BEGIN and END... List values. Clears
memories.") and the five variables `N i PV PMT FV`; the assignment labels are
the pac's ten program names (`MONEY`, `AMORT`, `NPV`, `IRR`, `FMRR`, `DAYS`,
`SL`, `DB`, `SOYD`, `BOND`) plus `SIZE`, `FIX` and the kept `CATALOG`,
`CLx/A`, `LASTx`, `VIEW`. All legends read.

## Securities Pac - BONDS (`securities-bonds`)

Manual and QRC (`hp41-pac-securities-en.pdf`, `-qrc-en.pdf`): the Bonds and
Notes section names every key - issue, settlement and maturity dates, annual
coupon rate, price, yield, call price, discount rate, the 360/365, bond/note
and before/after-tax toggles, coupon equivalent yield, clear and list. Gold:
`BOND/NOTE`, `360/365`, `BT/ATAX`, `CALL`, `DISC`; blue: `SET`, `MAT`, `CPN`,
`PRICE`, `YIELD`, `IS`, `C YIELD`, `LIST`, `CL FIN`; kept: `CATALOG`, `FIX`.
Nothing marked.

## Securities Pac - CALL (`securities-call`)

The QRC's "Yield on Call Option Sales" section: the cash-or-margin question,
shares, stock and option prices, premiums, days, commissions, yields if
exercised/unexercised, break-even, annualized. Gold: `CASH/MON` (the cash /
margin-or-no toggle), `DAYS`, `BEP`, `INCL COMM`, `ANNUAL`; blue: `# SHS`,
`STOCK`, `OPTION`, `EX YLD`, `UN YLD`; kept: `CATALOG`, `FIX`. Nothing marked.

## Securities Pac - STOCK (`securities-stock`)

The QRC's portfolio section (load, correct, delete, add groups, current data,
summary). Gold: `SUMMARY`; blue: `OLD`, `CURRENT`, `ADD`, `DELETE`,
`CORRECT`; kept: `CATALOG`, `FIX`. Nothing marked.

## Real Estate Pac (`real-estate`)

One overlay (manual: "An overlay has been included for one of the programs"),
for Compound Interest and Loan Amortization. Gold: `12x`, `12÷`, `BEG/END`,
`LIST`, `CL FIN`; blue: `N`, `i`, `PV`, `PMT`, `FV`, `AMORT`, `x≷y`, `R↓`, `%`, `%CH`; kept:
`CATALOG`, `CLx/A`, `FIX`, `LASTx`, `VIEW`. All legends read.

## Games Pac - CRAPS / PINBALL / SUBHUNT / SWAR

The Games manual's step tables name the keys. CRAPS: `ROLL`, `POINT`,
`GAINS` (the manual: "to check winnings"). PINBALL: `COIN`, `BALLS`, `L FLIP`,
`TILT`, `R FLIP`. SUBHUNT: `DROP`, `STATUS`, `SCAN` (drop charge, review
status, sonar). SWAR: `MISSION`, `STATUS`, `JUMP`, `LONG`, `TORP`,
`POSITION`, `DOCK`, `SHORT`, `PHASORS` (the manual's orders). Nothing marked.

## Home Mgt Pac - STOCKS / TRAVEL

The manual prints the Travel Expense Record overlay as `INIT INPUT TOTALS
DAILY READ` (plus gold `STORE`); the Stock Portfolio section gives the
editing keys. STOCKS gold: `EVAL`, `REVIEW`, `STORE`, `READ`; blue: `ORIG`,
`CURRENT`, `ADD`, `DELETE`, `CORRECT`. TRAVEL as printed in the manual.
Nothing marked.

## Survey Pac - TRAV (`survey-trav`)

The Traverse, Inverse and Sideshots section: inverses, azimuth, deflection
angles, slope and horizontal distances, curved sides, closure, sideshots,
bearing and field-angle modes, beginning coordinates. Gold: `INV`, `N E` (the
small up-arrow before it drawn as lines), `AZ`, `DEF` (lambda glyph drawn as
lines), `SLOPE D`, `CURVE`; blue: `BEG`, `N E`, `BRG`, `FIELD` (lambda as
lines), `HORIZ D`, `CLOSURE`, `BACK AZ`, `TRAVERSE`, `SIDESHOT`; and the
standard legends the render keeps, the whole set from CATALOG to VIEW.
Nothing marked.


## Advantage, Clinical Lab, Math, Survey CURVE, Home Mgt BUDGET and FINANCE

Read from the photographs, with the earlier source files' transcriptions
(made without being able to see the images) replaced:

* **Advantage Pac - TVM**: gold `12x`, `12÷`, `B/E`, `CLR`; blue `N`, `I`
  (a plain capital in the photograph), `PV`, `PMT`, `FV`, `MENU`.
* **Clinical Lab Pac**: gold `ν→Γ(ν/2)` (the fraction in `ν/2` is set on one
  line), `x→F(x)`, `x→P(x)`, `d→tstat`, `CLR`; blue `TYPE A`, `TYPE B`,
  `CORRECT`, `CALC`, `INIT`; the program names `TSTAT`, `CHI`, `BSTAT`.
* **Math Pac - INTG**: gold `a↑b` and `n→∫` with limits `b` over `a` (the
  integral sign is drawn as lines; the font has none); blue `h`, `TYPE B`,
  `→TRAP`, `→SIMP`.
* **Math Pac - TRANS**: gold `x₀↑y₀↑z₀`, `a↑b↑c↑θ`, `x↑y↑z→P'`,
  `x'↑y'↑z'→P`; blue `x₀↑y₀↑θ`, `x↑y→P'`, `x'↑y'→P` (small arrows drawn as
  lines and triangles, subscript zeros as small letters).
* **Survey Pac - CURVE**: gold `RESTART`, `→LTCME`, `→AREAS`, `D–CHD`; blue
  `STA`, `ELEV`, `INTERVAL`, `STAθ/ELθ`; names `VERT`, `HORIZ`, `CURVE`. This
  sheet has no gold `ASN LBL GTO BST` row.
* **Home Mgt Pac - BUDGET** and **FINANCE**: 415 px scans, clear enough to
  read everything. BUDGET: gold `INIT`, `STORE`, `ΣYTD`, `YTD SMRY`; blue
  `ACTUAL BAL READ TAXDED MONSMRY` and `FRCST MONTH YTD MONTH YTD`; names
  `BUDGET`, `FRCST`, `STORE`, `READ`. FINANCE: gold `12x 12÷ BEG/END LIST CL
  FIN`; blue `n i PV PMT FV` and `N₁, N₂`; the name `FINANCE , BAL`. The
  scans' dim ink is drawn in the same gold and blue as the other pacs.

## The former "unreadable" table, settled

All 19 rows were read; nothing is left unreadable.

* MONEY: key 74 `%CH`, 81 `ASN`, 82 `RND`.
* Real Estate: 31 `x≷y`, 22 `R↓`, 23 `%`, 24 `%CH`.
* GNAP 24: `PHASE`; the "mark" after it is the bracket rule (an upright end
  was missing and is now drawn).
* COLSI: 12 `(I)` (the serifed I), 32 `→Pas`, 33 `→Pmax` (and `→Pa` kept).
* SECTION: 13 `x₀↑y₀↑±d`; blue `→x̄,ȳ,A` (bars drawn) and `YOUR(x↑y↑θ)`, as
  printed in the manual's figure 2.
* SIMPLE: gold `I↑E`, `W`, `a↑P`, `d↑W_d↑e↑W_e`, `c↑M` (the manual's overlay
  figure prints the same), blue `x→y`, `x→θ`, `x→M_x`, `x→V`, `M_x`, and the
  `PLT y`, `PLT θ` row's missing `y` and angle sign. The angle sign (a ray, a
  base and an arc) is drawn as lines.
* VECTOR: 12 `R↑`; blue `→V∡` (angle sign drawn) and the `−` legend.
* LNAP: the text `r`, `g`, `m`, `β`, `R_L ↑ X_L` is read; the old `APP` was the
  series-resistor symbol misread. The circuit symbols are **redrawn** from the
  manual's table of elements (series resistor, capacitor, inductor in blue;
  the parallel ones in gold; the controlled sources of `VCIS`/`ICIS`; `LCS`;
  `LCP`): the photograph's symbols are about 15 px high, so their kind and
  place are certain but their fine detail is the manual's, not the photo's.

## Vertical program names

Each pac's name runs up the left edge, blue, reading upward. The earlier
sources recorded them 6 px wide (a third of the photographs' 14 px letters),
too small, and several were missing; all are now measured from the photographs
and set at the photographs' size: `TVM`, `GNAP`, `LNAP`, `TSTAT`/`CHI`/`BSTAT`,
`BOND`, `MONEY`, `CRAPS`, `PINBALL`, `SUBHUNT`, `SWAR`, `STOCKS`, `TRAVEL`,
`INTG`, `TRANS`, `BONDS`, `CALL`, `STOCK`, `COLUMN`, `SODER`, `COLE`/`COLSI`,
`SECTION`, `PROPPED`/`FIXED`/`CANT`/`SIMPLE`, `VECTOR`, `VERT`/`HORIZ`/`CURVE`,
`TRAV`, and the Real Estate sheet's `$` turned on its side.

## Landscape

Every overlay was checked on the landscape face. CATALOG (over the tall
landscape ENTER) is fixed in the core: a key much taller than wide counts as
one row high for placement (`doc/native/overlay-format.md`). Legends of the
row-3 keys (VECTOR `ENTER MAG`, CURVE `STA ELEV INTERVAL STAθ/ELθ`, BOND
`LIST`, BONDS `LIST`, TRAV) were re-anchored to the keys they label. One
collision remains by geometry: Real Estate's `AMORT` (over the row-3 key 35)
sits against `CLx/A` (key 44), which the landscape layout puts beside it.
