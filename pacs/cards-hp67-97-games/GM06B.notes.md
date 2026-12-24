# GM06B: Games Pac I, program 6 Space War, card 2 (SPACE WAR 2)

## Sources
- Manual: pacs/manuals-hp67-97/67-games.pdf
- Listing: L06-03/L06-04, PDF pages 154-155 (224 steps, two-sided card).
- Instructions and example: PDF 34-44 (card-2 steps on PDF 41-44).
- Card 1 (L06-01/02, PDF 152-153) is GM06A; the card relationship and register map are in
  GM06A.notes.md and the GM06B.examples header.

## Card identity (PDF 34 card picture)
"SPACE WAR 2", card ID GA1-06A2. A = SHORT SCN, C = TORP: θ->, D = PHASR: EN->, E = DOCK;
f a = ->EN.TORP. B, b-e blank.
Listing label table (L06-04): A Short scan, C Torpedo, D Phaser, E Dock, a ->En.torp; 0 used,
1 torp hit?, 4 phaser hit?, 5 10x, 6 flash zeros, 7 KH to Alglog, 8 print reg., 9 clear reg.

## SET STATUS (L06-04)
Flags 0, 1, 2, 3 OFF; DEG; FIX; n = 2. Transcription uses `@fix 2`.

## Transcription notes (glyphs zoomed)
- Slashed 0: 008 and 212/222 digits; 013/064/126/178 STO0; 036/092/155/190 RCL0; 040 and
  210 *LBL0; 016-028 GSB0; 206 GTO0; 063/078 CF0; 082 F0?; 101 SF0.
- 068 GTOB: B with straight left side, compared with the 8 of 031 *LBL8/035 GTO8. There is
  no *LBLB on the card, so GTOB with no torpedoes left produces "Error" as documented
  (PDF 36, 39: "Error" means no torpedos remain).
- 058 10ˣ; 067 X>Y?; 096/156/188/199 X≤Y?; 045/088/145/173 X≠Y?; 214 X⇄Y; 123 →P; 151 X².
- 174/189/200 GTOa and 207 *LBLa: lowercase a (label table "a ->En.torp").
- 010/100/160 STOi, 032/084/106/141 RCLi, 060 ST+i (indirect); 007/030/052/073/130 STOI.
- Unresolved steps: none.
- Supporting cross-check only (scan decides): after normalizing mnemonics, archive listing
  GA1-06A2.txt (pacs/games-audit/games.zip, extracted to scratch) matches all 224 steps.

## Closed loop
`pac_transcription.py check`: 224 steps; ROM PRINT PRGM equals transcription: PASS.

## Examples (GM06B.examples) — card-2 steps of PDF 41-44
The card-1 state is keyed with `store` instead of loading card 1 (harness has no card chain):
R6=1000, R7=3, R9=3 (documented initial values), A=65.43, C=5.03, D=15.69 (published
positions), E = published KH positions 5.62/15.62/15.68/65.68 re-keyed between steps.
B=36.01 is NOT published: it is the third Alglog that GM06A START produces from the published
seed on the HP-97 ROM (scratch probe after `key A` gave A=65.43 B=36.01 C=5.03 D=15.69
E=50.53, R4=10, R6=1000, R7=3, R8=18, R9=3). Q36 is outside every quadrant scanned in the
example, so it cannot affect a published output.
| PDF | keys | expected | HP-97 | HP-67 |
|---|---|---|---|---|
| 41 | A (KH 5.62) | 0.004000000 (row 0) | PASS | PASS |
| 41 | 80 CHS C | 2.000000000 | PASS | PASS |
| 42 | A (KH 15.62) | 0.000000000 (row 0) | PASS | PASS |
| 43 | E (KH 15.68) | 1000.3 | PASS | PASS |
| 44 | A (KH 65.68) | 0.000000000 (row 0) | PASS | PASS |
| 44 | 200 D | 1.000000000 | PASS | PASS |
6/6 on the keyed HP-97 and on the ROM-written card reloaded into fresh HP-97 and HP-67.

## Printed outputs (GM06B.outputs, setups GM06B.setup, .s2, .s3, .s4)
All 30 published short-scan rows (three scans of 10 rows, PDF 41, 42, 44) checked:
HP-97 actual paper 10/10 starred rows per scan, PASS; HP-67 ordered pause displays PASS
(consecutive equal rows named once, as in GM13). Final displays 0.004000000, 0.000000000,
0.000000000 and 1.000000000 PASS on both. Card stamped only into scratch.
Negative evidence (setup fix, not a program change): first run had `expect 15.62` after
`store E` in GM06B.s2.setup; under DSP9 the display is 15.62000000, so that expect (a keyed
value, not a manual output) was removed; the remaining setup expects are published outputs.

## Not used / not checked
- ->EN.TORP (f a): no published value. "Error" (no torpedoes) and flashing zeros (energy
  exhausted): no published example.

## Open points
- Replace the `store` state with the real card chain: CARD CHAIN block at the end of
  GM06A.examples (16 steps, PDF 39-44, exact keystrokes and outputs).
- On real hardware a program-card load also restores the card's recorded status (FIX 2, DEG,
  flags off); every routine sets its own DSP n, so the published outputs do not depend on it.

## Real card chain (supersedes the stored registers above)
GM06A.chain-gm06b.examples runs the full published PDF 39-44 session from the seed with the
exact keystrokes and real card swaps (`card GM-06B.xml`/`GM-06B-2.xml` and back to
`GM-06A.xml`/`GM-06A-2.xml`; SET STATUS re-applied after each load). All card-2 state, including
the unpublished third Alglog B, now comes from card 1 itself, so the `store` state in
GM06B.examples is superseded (that file is left unchanged as a single-card check).
`np-stamp-card --verify ... manifest.xml GM06A,GM06A-2 GM06A.chain-gm06b.examples`:
15/15 published displays PASS on HP-67 and on HP-97 (9 card-1, 6 card-2), all 14 card loads
PASS, exit 0 on both.
