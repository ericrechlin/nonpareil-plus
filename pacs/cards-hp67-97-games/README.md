# HP-67/97 Games Pac I

All 19 programs of the Games Pac in one pac: the archive programs, which keep every original card word, and the
programs transcribed from the printed manual listings.

## Archive programs

**10/19 programs,17 accepted sides.** The Teenix archive has19 program numbers,
20 program sets (Space War1 and2 are separate sets), and37 HPP sides. The other
9 program numbers /20 sides have no acceptance from this batch.

Included:01 Game of21 (Blackjack),02 Dice,03 Slot Machine,07 Super Bagels,08 NIM,09 Queen Board,11 Tic-Tac-Toe,
14 Teaser,16 The Dealer and18 Biorhythms. These retain every original card word, including status and
checksum. They are execution-qualified archive conversions, **not certified
factory-card images or proof of complete manual instruction-stream equality**.
Load both sides of01/07/08/11/14/16/18, and the single supplied side of02/03/09.

The primary reference is HP Games Pac I, English Revision A,1976,
part00097-90134, [HPcalc catalog988](https://literature.hpcalc.org/items/988).
All original archive members remain available
in unchanged `../games-audit/games.zip`; no archive code or artwork was executed.
Manifest steps=0 means instruction counts have not been independently certified.

The bounded tests check selected published numeric examples, actual printer
bitmap rows, and ordered timed displays on real67/97 ROMs. They do not qualify
timed key-entry games or every branch. Teaser covers its initial board and first
two published moves, not an invented completion of the manual's omitted moves.

See [full scope and reproduction](../../doc/native/games-pac.md).
No 0.11 release artifact changed.

NIM covers the complete W-mode example only. The Dealer covers both published
examples, including reseeding and Bingo review/shuffle. Bowling remains excluded:
its HP97 paper has an extra starred row relative to the PDF124 marker contract.

Biorhythms covers birthdate/biodate and the published maximum, critical and
minimum-day routines; the continuous daily listing and timed R/S are unqualified.

Blackjack covers both fixed-seed games, ace-value change, account totals and
actual97 paper plus win/loss display blank/reappear sequences. The manual
seed is entered using physical STO E; shuffle timing/randomness is unqualified.

## Programs from the printed manual listings

Ten program cards for the nine Games programs the archive does not cover, plus
Bowling 17: 20 ROM-written sides. With the archive programs above (11, including
Bowling), all 19 Games programs have selected published-example coverage. The
archive programs and `../games-audit/` keep their own evidence and tests. The
Card Library uses the archive pair for Bowling Scorekeeper. The manual transcription
and its captures are exercised through `bowling-verification.xml`.

| ID | Card | Program |
| --- | --- | --- |
| GM04 | GA1-04A | Submarine Hunt |
| GM05 | GA1-05A | Artillery |
| GM06A / GM06B | GA1-06A1 / GA1-06A2 | Space War (two program cards) |
| GM10 | GA1-10A | Hexapawn |
| GM12 | GA1-12A | Wari |
| GM13 | GA1-13A | Racetrack |
| GM15 | GA1-15A | Golf |
| GM17 | GA1-17A | Bowling Scorekeeper |
| GM19 | GA1-19A | Timer |

Method: as for the Navigation Pac (`../cards-hp67-97-navigation/README.md`).
Only deterministic published inputs count: published seeds, keyed random
numbers and published keystrokes. **No randomness, timing or reaction-time
behaviour is qualified.** Timer covers only its initialization results, and
Wari stops before its timing-dependent moves.

Real card chain: `GM06A.chain-gm06b.examples` plays the complete published
Space War session (PDF 39-44) with 14 card swaps and registers kept, so card 2
starts from card 1's own state.

### Errata and negative evidence

- GM17 / PDF 124: `1 C -> 148.091110` is printed without `***`. The listing's
  strike path executes step 183 PRTX, like every other starred C result, and the
  ROM prints the marker. This is an accepted erratum; `GM17.c10.outputs`
  asserts the printed row, and the literal unmarked assertion is kept as
  `GM17.c10-unmarked.negative`. The archive Bowling card is byte-identical to
  this listing when printed by the ROM (`../games-audit/evidence/acceptance-bowling/printback/`).
- GM13 / PDF 88: move-1 Turtle y is published as 4.32. Both ROMs give 4.23
  (9·sin 110°/2), and the next published y confirms it. The literal plan is
  kept as `GM13.move1-published.negative`.
- GM04: PSE blink displays print nothing. The HP-97 paper oracle is `-`, which
  asserts that no row is inked.

Original Hewlett-Packard content retains its copyright.

Card filenames separate the pac prefix and program number with a hyphen. The manifest keeps the original IDs for saved selections.
