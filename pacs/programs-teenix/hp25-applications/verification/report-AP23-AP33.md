# HP-25 Applications Programs AP23-AP33: check against the book

Book: HP-25 Applications Programs 00025-90011 Rev. E 7/76 (/tmp/np-teenix-15b/manuals/hp25-apps-en.pdf), PDF page = book page + 4.
Runner: np-program-loader-test, each program in a fresh temp dir with only HP25-APnn.txt + HP25-APnn.script.
Every listing loaded and read back ("Loaded and verified N steps").

## Keys used on the HP-25 (checked on the emulator / key images)
- f PRGM (CLEAR PRGM; in RUN mode = go to step 00) = `f #32` (f CHS). f REG = `f #33` (f EEX). There is no PRGM/REG legend in the keymap.
- f FIX = `f #11` (f SST); f SCI = `f #12`. g RAD = `g EEX`. g ->H = `g 0`. f ln = `f 7`, g e^x = `g 7`, f y^x = `f 3`, g pi = `g .`.
- Runner timing: keys are pressed 0.2 s apart. (a) A key pressed while a program is still running acts as the stop key, so the scripts have `wait: 1` after every line with R/S. (b) After a slow function typed from the keyboard (ln, e^x, y^x) the next key is lost, so the y-hat key sequences of AP30-AP32 are split with `wait: 1`. (c) A `=>` check passes as soon as the display matches, even mid-run; no checked value equals a PAUSE value here.
- Format keys: where the book prints more digits than FIX 2 shows, the script adds f FIX n (AP23 FIX 4 for D.MS and FIX 1 for 183.5; AP26, AP27, AP28 FIX 4) so the printed value is compared literally.

## Per program

| Program | Book pages (PDF) | Listing vs book | Examples |
|---|---|---|---|
| AP23 Sight Reduction Table | 70-71 (74-75), listing p.70 | Identical, steps 01-45 (book step 46 GTO 00 is not in our listing) | PASS 2/2: Hc 42.4447 (FIX 4), Zn 183.5 (FIX 1) |
| AP24 Great Circle Navigation | 72-74 (76-78), listing p.73 | Identical, 01-47 (book 48 GTO 00 not in ours) | PASS 2/2: D 4460.04, Hi 303.29 |
| AP25 Newton's Method | 76-80 (80-84), listing p.78 | 1 difference: step 45, book CODE 15 73, ours 15 03. The book's KEY ENTRY says g ABS; on the HP-25 15 73 is g pi and 15 03 is g ABS (f LASTx is 14 73 in the same book), so the printed code is a misprint and ours matches the printed key. Steps 17-30: user function space; ours GTO 00. Others identical. | PASS 3/3 only with the book's example function in steps 17-22 (see below): x0 0.45, 25.62 deg, last f(x) 2.3000000-09 (book 2.30 -09). Against the canonical listing the script fails (0/3), as it must: the function is not there. |
| AP26 Simpson's Rule | 81-82 (85-86), listing p.81 | Identical, 01-29 | PASS 1/1: 1.5708 (FIX 4) |
| AP27 Differential Equations | 83-84 (87-88), listing p.83 | Identical, 01-17 and 31-49; steps 18-30 user function space (blank in book, GTO 00 in ours) | PASS 5/5 only with the example function in steps 18-21: y = 1.1077, 1.2319, 1.3745, 1.5372, 1.7221 (FIX 4). Canonical listing alone cannot run it. |
| AP28 Linear Interpolation | 85-86 (89-90), listing p.85 | Identical, 01-15 (book 16 GTO 00 not in ours) | PASS 1/1: f(7.37) = 1.9974 (FIX 4) |
| AP29 Linear Regression | 87-91 (91-95), listing p.89 | Identical, 01-43 (book 44 GTO 00 not in ours) | PASS 10/10: n 1.00-6.00, a0 33.53, a1 1.76, r2 0.99, 37 C -> 98.65 |
| AP30 Exponential Curve Fit | 92-94 (96-98), listing p.93 | Identical, 01-45 (book 46 GTO 00) | PASS 9/9: n 1.00-5.00 (instruction-table output "i"), a 3.45, b -0.58, r2 0.98, y(1.5) 1.44 |
| AP31 Logarithmic Curve Fit | 95-97 (99-101), listing p.96 | Identical, 01-44 (book 45 GTO 00) | PASS 10/10: n 1-5, a -47.02, b 41.39, r2 0.98, y(8) 39.06, y(14.5) 63.67 |
| AP32 Power Curve Fit | 98-100 (102-104), listing p.99 | Identical, 01-46 (book 47 GTO 00) | PASS 16/16: n 1-11, a 0.03 (printed .03), b 1.46, r2 0.94, y(18) 1.76, y(23) 2.52 |
| AP33 Covariance and Correlation | 101-102 (105-106), listing p.101 | Identical, 01-39 (book 40 GTO 00) | PASS 10/10: n 1-7, sxy -354.14, sxy' -303.55, r -0.96 |

The four curve fits each have their own listing page (p.89, 93, 96, 99); AP29/AP31 and AP30/AP32 differ only by the f LN steps, and each was compared with its own page.

## AP25 and AP27: user function
The canonical listings leave the function space as GTO 00, and a script cannot switch to PRGM mode, so the examples cannot run on them. To still check the examples, I made copies with the function keyed in, as the book prints it:
- /tmp/np-teenix-15b/scripts/hp25/HP25-AP25.example-listing: steps 17-22 = 14 06 f TAN, 14 73 f LASTx, 41 -, 24 07 RCL 7, 41 -, 13 31 GTO 31 (from the Example User Instructions on book p.80).
- /tmp/np-teenix-15b/scripts/hp25/HP25-AP27.example-listing: steps 18-21 = 21 x<>y, 14 02 f sqrt, 61 x, 13 31 GTO 31 (book p.84: "Key the function in as x<>y f sqrt x x", ending with GTO 31 per instruction step 3).
To run one, copy it as HP25-APnn.txt next to the script. The extension is not .txt, so loaders do not pick these copies up. Everything else matches the canonical listing.

## Display notes
- AP25: RCL 4 shows 2.3000000-09 in FIX 2 (the ROM switches to scientific notation with the full mantissa); the book prints "2.30 -09", which this rounds to. With f SCI 2 the display is "2.30     -09" (the runner keeps the internal blanks).
- AP32: a = 0.03 shown, book ".03".
