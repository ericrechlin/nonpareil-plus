# HP-10 firmware provenance

This supplied asset is Tony Nixon's HP-10 replacement firmware, not an
original HP ROM image. Nixon's replacement-project notes describe the
original HP code as unavailable; this documentation makes no broader claim
about whether any original code has subsequently been recovered.

`10.rom` is **not original HP microcode**. It is Tony Nixon's
HP-10 firmware reimplementation, as transcribed by Mike Turner's x11-calc
(GPL-3) in `src/x11-calc-10.c`, whose change log records
corrections checked against Tony Nixon's listing. The printer opcodes that
firmware uses (01120/01220/01320/01720 octal, plus the print-mode read
through `keys -> a`) are part of that reimplementation's contract with the
CPU, not original HP instructions.

## Modified, 2026-12-18 and 2026-12-20

`10.rom` is a modified version of that transcription. `tools/hp10_patches.py`
holds each change and `tools/import_hp10.py` applies them, so that the tape and
the display match the HP-10 Owner's Handbook (00010-90001):

- G CM prints only `CM` (p. 19).
- A + or - after G / no longer prints as a percentage (p. 34).
- A repeated + or - after M+ or M- prints the number, not the total (p. 36).
- A result in the middle of a chain is shown in full (pp. 16 and 50).

Some behavior follows a real HP-10 where the Handbook says otherwise or
nothing. The source is what the owner of one reported,
in two rounds of answers (the second in December 2026):

- G T prints 15 crosshatches. (The owner first counted 14; his print head is
  faulty, and the last partial pass at the far left makes the fifteenth.)
- With the print switch at DSP, the advance key still advances the paper and
  G S still prints the display.
- The key pressed to clear an Error sets the display to zero and prints
  nothing.
- With two decimal places, 2.53 x 69.4 x shows 175.582: a result in the middle
  of a chain keeps all its decimals.
- A second G . does not leave automatic decimal mode; G with a number of places
  does.

The changes are under GPL-3.0, like the transcription they modify.

Verified source revision: [`070834b50b38`](https://github.com/mike632t/x11-calc/blob/070834b50b38e496e4c3a2826861f341d56faa38/src/x11-calc-10.c).
The source SHA-256 below is recorded in `10.json`.

Reproduce the import:

```sh
curl -o /tmp/x11-calc-10.c \
  https://raw.githubusercontent.com/mike632t/x11-calc/070834b50b38e496e4c3a2826861f341d56faa38/src/x11-calc-10.c
python3 tools/import_hp10.py --source /tmp/x11-calc-10.c \
  --output ncd/10/10.rom --provenance ncd/10/10.json
```

`10.json` records the SHA-256 of both the source transcription and the
generated object file. The transcription is GPL-3-covered creative work;
this repository already carries GPL-3-only components, and the firmware is
loaded as a model asset with its license recorded in the NCD `obj_file`
entry. Do not represent this firmware as HP's.
