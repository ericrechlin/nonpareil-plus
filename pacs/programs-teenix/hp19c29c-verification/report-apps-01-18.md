# HP-19C/29C Applications Book, programs 01-18 (Saved from the verification report)

Book: hp19c29c-apps-en.pdf, PDF page = book page + 2. Listings are 19C printer tapes (mnemonics only); our keycodes were decoded to 29C mnemonics (one consistent mapping in all 19 listings) and compared step by step at 400-600 dpi. 185/185 checks pass. FIX 2 (f #11 2) is set only to show printed digits, stated in each script's source line.

| program | listing vs book | examples | notes |
|---|---|---|---|
| 01 Quadratic | steps 17/30 printed GTO0/*LBL0, Teenix GTO 8/LBL 8 (label 8 unused elsewhere: same behaviour) | 9/9 | 600 dpi |
| 02 Base Conv | identical (67) | 4/4 | FIX 9/SCI 9 as printed; wait: 300 for long runs; display 1.0510030-20 for printed "1.0510030 -20" |
| 03 Vector | identical (98) | 17/17 | |
| 04 Complex | identical (98) | 24/24 | GSB 0 on its own line + wait |
| 05 Linear 3 | identical (85) | 4/4 | |
| 06a Annuities 1 | identical (94) | 24/24 | GSB 0 toggles R.2 flag |
| 06b Annuities 2 | identical (98) | 11/11 | printed "1. -06" is the digit-entry display: checked before STO .5 |
| 07 Disc. Cash | identical (54) | 10/10 | 5 s wait after unchecked GSB 4 |
| 08 Calendar | identical (97) | 8/8 | program sets FIX 0/6 |
| 09 Moon Lander | identical (92) | none | no worked example; real-time burn key during PSE |
| 10 Queen Board | step 79 printed GTO9, Teenix GTO 5 (no LBL 5); step 49 not printed (ours RCL 2 fits comment) | 3/3 | step 79 is dead code (simulated: "44" test never reached); comment suggests GTO 6 |
| 11 Biorhythms | identical (94) | 10/10 | day number checked in FIX 0 |
| 12 Countdown | identical (31) | 9/9 | real-time lengths not checked |
| 13 Body Surface | identical (84) | 3/3 | |
| 14 Pulmonary | identical (92) | 23/23 | example 1 age echo "28" unchecked |
| 15 Great Circle | identical (66) | 8/8 | |
| 16 Rhumb Line | identical (95) | 4/4 | |
| 17 Sight Reduction | identical (58) | 12/12 | |
| 18 Newton | identical (45) | none by the reader | f(x) must be keyed in PRGM mode |

Pages (book/PDF): 01 listing p7/9 ex p8-9/10-11; 02 p12/14 ex p13/15; 03 p15/17 ex p17-18/19-20; 04 p20/22 ex p22-23/24-25; 05 p25/27 ex p26-27/28-29; 06a p30/32 ex p33-36/35-38; 06b p31/33 ex p37-38/39-40; 07 p40/42 ex p41-43/43-45; 08 p46/48 ex p48/50; 09 p50/52; 10 p53/55 ex p54/56; 11 p56/58 ex p57/59; 12 p58/60 ex p59-60/61-62; 13 p62/64 ex p63/65; 14 p66/68 ex p68-69/70-71; 15 p71/73 ex p72/74; 16 p75/77 ex p76/78; 17 p78/80 ex p79-80/81-82; 18 p83/85 ex p84/86.
