# HP-41 Users' Library Solutions: Optometry I

- Manual: `pacs/manuals-ul-41/hp41-ul-optometry1-en.pdf`
- SHA-256: `41ad018d0147895501970f25b522a1bbf6edc256c99dc5fadc1bfea4a947be7e`
- Title: HP-41 Users' Library Solutions: Optometry I (General). Part number and date as printed on the back cover:
  00041-90143 Rev. B 11/80.
- Book page n is PDF page n + 6.

| NN | Program | Book pages | Steps | SIZE | Example | Status |
|----|---------|-----------|-------|------|---------|--------|
| 01 | Aniseikonia | 1-11 | 387 | 027 | script (spectacle magnification, 2 cases) | known difference (below); 673 bytes, `model: 41cx` |
| 02 | Crossed Prism Resultant | 12-16 | 53 | 005 | script | ok |
| 03 | Oblique Cylinder Sums | 17-22 | 118 | 011 | script | ok |
| 04 | Acuity Demand from Letter Size and Working Distance | 23-26 | 79 | 004 | script | ok |
| 05 | Contact Lens/Telescope Calculations | 27-32 | 147 | 004 | script (PCL -45, PSP 25) | ok; FIX 2 set by the script (see below) |
| 06 | Needed Magnification, Add, and Working Distance | 33-37 | 50 | 005 | script | ok |
| 07 | Effective, Equivalent, and Neutralizing Power | 38-42 | 55 | 005 | script | ok |
| 08 | Positional Effective Power | 43-46 | 37 | 003 | script | ok; FIX 2 set by the script |
| 09 | Pratt, Sheard, and Percival Methods of Near Rx | 47-52 | 186 | 011 | script | ok; FIX 2 set by the script |
| 10 | Four Accommodative Rx's and Their Average | 53-57 | 109 | 007 | script | ok |

All ten programs have a worked example, so none is formula-settled. The scripts all pass.

## Known differences

- 01 Aniseikonia, first example (page 3): the book shows the second axis as `30 DEG.` after the `-1.21 %`
  line. The listing is transcribed as printed (re-read at 400 dpi). Steps 56-60 (`90`, `X<=Y?`, `-`, `X>Y?`, `+`)
  leave the stack residue -2.8 (3.5 times the entered 0.8 delta) in Y after the `-`, so `X>Y?` is true and
  the `+` adds it: the calculator shows `27. DEG.`. The script expects 27. The second example (pages 4, two
  eyes with their lens data) matches the book exactly, including its `30.` and `120.` axes.

## Notes

- 01 prints 387 steps (673 bytes) and does not import on the 41CV; its script uses `model: 41cx`.
- 01 uses the same local label several times (03, 04, 05, 06, 11, 12, 13, 01, 02 at two places each) as printed; the
  41 searches forward from the calling step, so the program works as the book shows.
- 01 step 07 prints the angle sign (character 0x0D), written `\x0d`. Steps 03, 171 and 173 begin with a space.
- 05, 08 and 09 set no display format; their book examples show two decimals, so the scripts press FIX 2 first.
  Other scripts need none (the programs set FIX themselves, or the book shows four decimals).
- 09 and 10 print the prompt `"B0?"` with the printer's slashed zero (digit 0); the book text calls it BO (base out).
- Prompts print with a space before the question mark in several programs (`"PCL ?"`, `"INDEX OF R. ?"`) where the
  book's display column shows none; the listings and scripts follow the printed listings.
- 09 step 107 prints as `REL 07` in the scan (a printing artefact of the `C`); transcribed `RCL 07`, which the
  ROM listing check confirms is a valid step and the example confirms.
