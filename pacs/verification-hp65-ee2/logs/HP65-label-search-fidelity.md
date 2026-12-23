# HP-65 label search: emulator rule vs two HP pac programs (open question)

Generated 2026-11-14T03:01:51Z. Cards are fresh ROM key-ins of the cross-checked transcriptions.

## Emulator rule (src/proc_classic_hp65.inc, hp65_label / storage ops 0x100, 0x280)
Search for LBL n starts at the current pointer and goes forward, wrapping to step 1.
Same rule for keyboard label keys and for label keys executed inside a program.
Probe program `LBL B 1 RTN | LBL A B R/S | LBL B 2 RTN | LBL C 3 R/S`:
```
printed in-program-B-from-A(1=top,2=forward)  ROM 2.00
printed      after-C  ROM 3.00
printed keyboard-B-after-stop-at-C(1=wrap-forward)  ROM 1.00
printed            A  ROM 2.00
printed keyboard-B-after-A-stop(2=forward)  ROM 2.00
```
(in-program B from A reaches the *second* LBL B; keyboard B searches forward and wraps.)

## EE2-22A stability circles (p129 listing, p77 example)
Duplicate labels: LBL B (step 1, complex subtract) and LBL C (step 14, complex multiply) are
subroutines; LBL C (step 62) and LBL B (step 77) are the user's output-plane/rho keys.
A (step 48) calls C at step 55 and B at step 58, intending steps 14 and 1.
Printed procedure (card 20A1 then 22A):
```
printed         65.4  ROM -65.04
printed        -8.37  ROM -9.27
printed        122.4  ROM 0.39
printed        -9.27  ROM -9.27
printed         1.18  ROM 2.06
printed        29.88  ROM 0.15
printed         0.19  ROM 0.19
```
The routines without internal label calls (B rho_s1 -9.27, D rho_s2 0.19) match exactly; the two
that call C/B internally (A, C) do not. Independent complex arithmetic from the printed formulas
gives r_s1 -8.37 (angle 122.4 with the sign folded), r_s2 1.18 at 29.88: the printed values.

## Stat2-01A (already excluded)
D calls E at step 50 intending the register-rotation LBL E at step 1; the emulator's forward
search reaches the second LBL E (step 53). See pacs/verification-hp65-stat2/logs/Stat2-01A-exclusion-probe.log.

## Observation
Both programs' printed answers are consistent with: label keys executed inside a program search
from the top of program memory (first matching label), while keyboard label keys search forward
from the current position. Stat1-08 (two LBL E, keyboard-alternated) and every other admitted
program are consistent with that rule as well. No manual text found states the rule explicitly.
The core was not changed here; whether it should be was left open.
