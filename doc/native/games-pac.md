# Games Pac I — archive inventory and selected ROM acceptance

## Sources before acceptance

| Source | Exact identity |
| --- | --- |
| Primary manual | [HPcalc988](https://literature.hpcalc.org/items/988), [PDF](https://literature.hpcalc.org/community/hp6797-pac-games-en.pdf), English Games Pac I RevA,1976;00097-90134;190 PDF pages;69,159,416 bytes |
| Manual SHA256 | `95bbd7a707ab174e01b8d70694d44bede764653c0d449f1a60baa61a83431042` |
| Teenix archive | [HP-67 Games Pac1.zip](https://www.teenix.org/HP-67%20Games%20Pac%201.zip),151,743 bytes;78 members |
| Archive SHA256 | `12515129d3db872c198d7d8c7e609f816fc1cc99abbecf6ed689dfbc2c32f8ee` |

The manual introduction explicitly counts19 programs. The rear cover PDF190
shows00097-90134 and revision row `• B C D E`; the1976 year is also in the
copyright page and catalog metadata. The archive contains37 HPP sides,20 text
listings,20 BMP images and one card-index PDF. Space War06 contains two separate
program sets, so **19 program numbers are20 program sets**, not20 official
programs. Both the member/card-index names and full per-member hashes are pinned
in `pacs/games-audit/inventory.json`. The small archive PDF is a card index, not
the primary190-page manual. Only the unchanged strict converter is used; all37
source envelopes decode, which by itself qualified **zero** sides for acceptance.

Archive path/duplicate/symlink checks preceded member reads; no archive program
or helper was run. Conversion preserves all34 words per side. Tests compare
all78 original member hashes and all37 decoded output hashes, then require the
seventeen accepted XML payloads to match source words and converter bytes exactly.
Unqualified decoded candidates remain outside the runtime library. The bundled
archive is source evidence, not37 accepted cards.

The Dice example1 caption says “Load sides1 and2”, but its supplied archive has
one side. The selected examples pass after loading that one side on each real
ROM; this is not a claim that every historical factory-card side was recovered.
Manifest instruction counts stay0 (unknown), rather than treating padded224-slot
SST dumps as active instruction counts. Actual SST dumps are retained for source
inspection; they were not compared against a complete independent manual listing.

## Selected execution contracts

The accepted partial manifest contains10/19 programs and17 sides. All input uses
physical stock-ROM keys; program loading uses normal card transactions. The
Games driver includes the existing Standard test helper read-only, with its
real printer glyph-buffer decoder and PBM exporter. Its observer samples
50million simulator ticks at1000-tick intervals; every subprocess has a180-second
wall-clock bound. There are no direct program-memory or register writes in the tests.

| Program | Primary example coverage | Output evidence |
| --- | --- | --- |
|01 Blackjack|PDF12–13 both fixed-seed games; physical STO E=.9103987; shuffle skipped|67 timed card rows and scores;97 actual starred cards plus separate win/loss blank/reappear display assertions; account100 then0|
|02 Dice|PDF16–17, both complete examples: seed9/five bets/reset; seed1/five individual rolls|Ordered transient rolls on both models; bet totals10,20,10,20,10; individual5.3 08,1.2 03,1.1 02,3.1 04,2.6 08; no MAN printed values|
|03 Slot Machine|PDF19 complete seeded example(.963258741)|Combinations.450,.001,.000,.173,.991,.026,.902,.999; balances97,98,104; no MAN paper|
|07 Super Bagels|PDF48 complete example1, seed1.23456987E-12; six guesses|11.3214,2.3015,21.5234,30.5203,30.5223,40.5253 then6;67 timed output,97 exact starred printer rows|
|08 NIM|PDF52–54 complete W-mode game; initial7.478379895 through7.000000000|All move encodings and32 markers;67 timed rows/97 actual starred paper; L-mode unqualified|
|09 Queen Board|PDF57 complete example55,97,148|75,127,158 on both models; no MAN paper|
|11 Tic-Tac-Toe|PDF68–70 full drawn game plus published next-game opening|Every three-row board, final encoded board and restart;67 timed rows/97 actual starred paper|
|14 Teaser|PDF94 initial board and first two moves5,6|Three rows per board, encoded board/move count;67 timed rows/97 actual starred paper|
|16 The Dealer|PDF115–118 both complete examples: default/reseeded poker, ten Bingo draws, review and shuffle/batch|Every card suit/value and Bingo number;67 timed output/97 actual starred SCI and integer paper|
|18 Biorhythms|PDF128–130 selected birthdate/biodate, maxima, critical and minima routines; continuous daily listing skipped|All3 biodate,3 maxima,7 critical and4 minima values;67 timed rows/97 actual starred paper|

Printed star markers follow manual PDF8's MAN-mode contract. Blank SPACE feeds
are retained and decoded as blank; they are not numerical outputs. Every
unexpected inked row fails the check. Dice uses true PSE output on both machines,
so timed rolls are required on both, independently of printer absence. For the
PRINT-driven programs the HP67 timed sequence and HP97 glyph-buffer sequence
are separate assertions. Scientific compact display text removes spaces and
does not insert a positive-exponent sign, so Dice `5.3 08` is checked as`5.308`.

**No timed key-entry scenario is qualified.** Sampling timed displays does not
qualify reaction-time input games, their randomness, or all branches. No claim
is made for the other9 program numbers, Space War's multi-program workflow, or
an official English/manual/archive equivalence beyond these selected examples.
Teaser's skipped intermediate moves are deliberately not guessed.

## Evidence and reproduction

What failed on the way
includes the first asset-preparation failure (missing assembler tool path),
Dice's initial positive-exponent-sign fixture, an attempted empty-paper save,
and an overly strict zero-feed assumption for Bagels' blank SPACE line. Those
were test/setup corrections; no source card words or published numeric values
were changed. `reviewed-pages.json` pins the rendered primary pages used for
these scenarios; the full manual hash pins the source independently of OCR.

```sh
cmake -S . -B build/games -DCMAKE_BUILD_TYPE=Release
cmake --build build/games --target np-stamp-card uasm build_ncd -j4
python3 tools/prepare_models.py --output build/games-calculators \
  --tools build/games --models 67 97
python3 tests/test_games_cards.py --build build/games \
  --calculators build/games-calculators --output build/new-games-run
```

The output directory must be new. Inspect `build/games-calculators/models.json`
for preparation failures before running the tests. This work adds
only Games data, scenarios, tests and docs.

## Continuation after213a7ff

The original9 payloads remain unchanged. Six unchanged
archive sides for08 NIM,16 The Dealer and18 Biorhythms extend acceptance to15 sides. NIM's
complete W-mode example does not qualify L-mode. The Dealer exercises both
published examples without the optional program modification for a different
deck size. Actual97 SCI paper has a positive exponent sign (`4.+04***`), whereas
the compact67 display is `4.04`; these are asserted separately.

The observer permits `FINAL=-` only when the scenario requires timed or printed
values. Dealer review publishes the ten output rows but no returnedX oracle;
all ten are asserted, with actual finalX retained in the log. Existing finalX
assertions are unchanged. A physical DSP command supports the negative Bowling
audit; it checks its immediate display and absence of ink.

Bowling17 is **excluded**. Its complete two-player published game passes on67,
including DSP6 and the final191.100000. On97, PDF124's `1 C` result148.091110
has no print marker, but the archive emits `148.091110***`. The strict no-ink
assertion fails. This may be
an omitted manual marker or archive behavior difference; neither is assumed.
The failing row is recorded as decoded glyph text in the log; the shared paper
helper fails before saving that row as a PBM. The failure is not converted into acceptance by matching numerical scores.

Biorhythms18 uses the manual's June7,1948 birthdate and May31,1976 biodate,
then invokes instructions5–7 directly. PDF128 explicitly defines those routines
relative to biodate and explains that May31 gives June day numbers. The test
skips continuous `C` and timed `R/S`; it does **not** claim the full continuous
example. Its3 biodate values,3 maxima,7 critical days and4 minima are asserted
in order on67 and as actual starred printer rows on97. ReturnedX is retained
without inventing a finalX oracle where the manual publishes only outputs.

The continuation suite is reproduced by the same command above. Its30 bounded
subprocess checks cover all9 accepted programs, all15 unchanged source payloads,
full inventory validation, nine SST readbacks and both-model scenarios. The
original21-check checkpoint remains separately preserved. Negative Bowling
coverage is deliberately outside the passing default suite and runtime catalog.

The first expanded run was stopped (exit143) after GA16-67, with
no assertion failure in its log. It is incomplete, not a pass. The unchanged suite was rerun in a detached
owned process with an explicit exit file and900-second overall bound; each
individual test retains its180-second bound. No other process was stopped.

## Blackjack continuation afterbb37230

The next two unchanged archive sides cover the deterministic portion of the
published Blackjack example. The scenario resets the account with shiftedC,
keys.9103987 and physically stores it inE exactly as PDF12 directs for example
reproduction. It deliberately omits timed shuffle/start/stop and makes no claim
about randomness or shuffle timing. Both games are complete after seeding:
first bet100, hit4 and stand yield100.21 and account100.00; second bet100,
Ace=11 and stand yield−100.18 and account0.00. All published dealt-card values
are checked separately as67 timed displays and97 actual starred printer rows.

A sixth optional `observe` field checks an additional97 LCD sequence. For both
wins/losses it requires the score, blank, then the same score again, separately
from the printed card values and final account. `_` denotes blank; this is
sampled display-state evidence, not a reaction-time/input or wall-clock timing
qualification. Every existing observer oracle remains active. `store E` invokes
stock physical keys; it does not write registers through a simulator API.

The same documented command reproduces the expanded33 bounded subprocess tests.

All33 subprocess checks passed; the detached wrapper recorded exit0 in164.28s.
That elapsed duration is evidence of bounded completion, not a performance claim.

## Bowling17 accepted (manual erratum, November 13)

The Bowling exclusion above rested only on the PDF124 `1 C` print marker. An
independent transcription of the printed manual listing (`pacs/cards-hp67-97-games/GM17`,
224 steps, stock-ROM PRINT: PRGM identical to the transcription) shows the
strike path LBLC -> LBL0 -> 114 -> STOB GTO5 -> LBL5 -> LBL6 -> step 183 PRTX.
Every other starred C result in the example takes the same path (`2 C` ->
`8.0103***`). The archive GA1-17A sides, read through the ROM card reader and
printed by the ROM, are byte-identical to that listing at all 224 printed lines
(step, mnemonic, keycodes). The archive header records flag 3 set where the
manual SET STATUS shows all flags off; see the card-status audit.

The missing `***` on PDF124 is accepted as a manual erratum. GA17A-1/-2 now
join the accepted archive sides (11 programs, 19 sides). The GA17 plan asserts
the ROM's printed `148.091110***`.
