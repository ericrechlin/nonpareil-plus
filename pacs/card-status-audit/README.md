# HP-67/97 card status audit (target: 0.13)

A program card records flags 0-3, angle mode, display format and display digits,
taken from the calculator state at the moment the ROM writes it. The header
decoding (`tools/pac_collection.py card_status`) was established with single-change
ROM probes: flags, FIX/SCI/ENG and digits, DEG/RAD/GRAD. Collections stamped
before this audit did not control that state, so their sides record whatever
their last scenario left behind.

**The recorded status is applied on load.** `evidence/flag3-restore-probe/`: a
card written with flag 3 set makes a freshly loaded HP-97 take the "new data"
branch of the program's first `F3?`. Many pac programs start with
`F3? RTN`-style input routines, so a stray flag 3 changes what the first key does.
Existing example scenarios usually start by keying digits, which sets flag 3
anyway, so they do not reveal it.

## Files

- `expected/<collection>.json`: each program's manual SET STATUS box (flags,
  trig, display and digits), with PDF page citations and instruction notes.
  Read from the scans by four independent readings; blank or unclear boxes are recorded,
  not guessed. Collections stamped with `tools/pac_collection.py` (Navigation,
  Surveying, Games manual, and Clinical 03/05-19) carry the same data as
  `status_at_load` in their programs.json, and their tests decode every header
  against it.
- `audit.json` / `audit.md`: every hp67-xml side in every manifest (469). Each
  row has the recorded status, the manual status, a verdict, and the result of
  rerunning that side's CTest `--verify` scenarios. Those scenarios load the card
  through the library into a fresh calculator, so the recorded status is the one
  applied. Regenerate with
  `python3 tools/audit_card_status.py build/card-pacs-check audit.json audit.md`.

## Result (November 13, 2026)

345 sides match, 119 differ and 5 have no comparable manual status: CE1-18A has
no SET STATUS box, ME1-23A2's box is printed empty, and EE1-01A1 marks both
FIX and ENG. Every executed fresh-load scenario passes (0 failures). 82 sides
have no `--verify` CTest of their own: second cards of multi-card programs, and
the Games archive and Standard edition collections, which use their own drivers.

Of the 119 differing sides:
- **70 are ROM-written** by this project and are restamp candidates:
  - Business BD01-13/19: 20
  - Clinical CL01/02/04: 6, which record flag 3 in addition to the manual's flag 0
  - Standard HP-67 and HP-97 editions: 19 + 19, mostly flag 3; also STD02 flag 2,
    STD05 flag 0 and STD14-1 FIX 0 against FIX 2
  - extra Standard SD11B, the ROM-written Calculus pair: 2
  - EE1-01 Output (manual-derived): 2. It records FIX 3 with flag 3, while the
    manual says ENG 3 with flag 0.
  - ME1-12 (manual-derived): 2, recording flags 1 and 3
- **49 are exact archive card bytes**: Math, Teenix EE/ME/CE, Games, and extra
  Standard SD01A/SD12A. Their status is the original cards' own. They are documented
  here and not restamped. Examples include MA07A Setup FIX 2 against the box's
  FIX 1, MA10A FIX 4 against 2, GA11A FIX 9 against 0, EE1-16A FIX 2 against
  ENG 3, and EE1-09A2 RAD against DEG.

Restamps are separate commits. Each one keeps the original bytes under
`original/<collection>/` as negative evidence. It reruns the collection's own
ROM key entry, ending its scenario by restoring the manual SET STATUS, and
requires every program word except the header to be identical to the original.

## After the restamps (regenerated table)

All 70 ROM-written differing sides were restamped through each collection's own
key-entry path, ending with the manual SET STATUS. Each was verified to differ from
its original only in header word 0 and checksum word 33, and each collection got
its own commit:
- Standard HP-67/HP-97 editions + SD11B: 40 sides
- Business: 20 sides. Every new header equals the original HP card's in the Teenix
  archive, and ten programs are now word-identical to the archive.
- Clinical CL02/CL04: 4 sides
- EE1-01 Output: 2 sides
- ME1-12: 2 sides
- Clinical CL01: 2 sides, with the live card-art pin updated and historical stage
  evidence left untouched

Originals are under `original/<collection>/`.

Regenerated table: 469 sides; **415 match**, 49 differ, 5 have no comparable manual
box. **All 49 remaining differences are exact archive bytes**: Games 10, Math 14,
Standard SD01A/SD12A 3, Teenix CE 10, EE 10 and ME 2. They are documented and not
restamped. All 888 fresh-load scenario runs pass, and the full `^card-` CTest suite
passes (866/866).
