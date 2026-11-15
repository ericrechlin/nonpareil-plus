# HP-25 Applications Programs AP01-AP11: verification report

Book: HP-25 Applications Programs 00025-90011 Rev. E 7/76 (/tmp/np-teenix-15b/manuals/hp25-apps-en.pdf); PDF page = book page + 4.
Listings: pacs/programs-teenix/hp25-applications/HP25-APnn.txt (read only, unchanged).
Run with build/native/np-program-loader-test on a temp dir holding only the .txt and the .script. Every listing loaded and verified; every check passed (final log of all 11 runs below).

Key notes for all scripts:
- The HP-25 keymap has no PRGM/REG/FIX legends. f PRGM = `f #32` (CLEAR PRGM over CHS), f REG = `f #33` (over EEX), f FIX = `f #11` (over SST). f sqrt x = `f 2`. A digit key code such as `#09` would be read as user keycode 9, which does not exist; shifted digit functions use the digit legend instead.
- After every check that is followed by more keys there is a `wait: 1`. This guards against a check matching while the program is still finishing (x<>y / GTO 00 after the shown value), which would let the next key act as a stop key.
- Checks compare the value shown when the program STOPS. Values shown only during PAUSE (AP01 t, AP02 D, AP07 approximations) are not checked.
- Each program's last printed step(s) GTO 00 (13 00) are not in our listings. On the HP-25, unused memory holds GTO 00, so these steps are equivalent and are noted as "trailing GTO 00 only".

## AP01 Plotting/Graphing
- Pages: listing book p9 (PDF 13); user instructions and example p10 (PDF 14).
- Listing vs book: identical, steps 01-29 (29 GTO 07 ends the program; steps 30-49 are blank in the book).
- Example: stone at 20 m/s, 30 deg, dt 0.25, g 9.8. The book's keystrokes are transcribed exactly (f PRGM as f #32). Checks: x and y for t1..t3: 4.33, 2.19, 8.66, 3.78, 12.99, 4.74. PASS 6/6. The t values (0.25, 0.5, 0.75) are PAUSE-only and not checked.

## AP02 Quadratic Equation
- Pages: listing p13 (PDF 17); instructions and examples p14 (PDF 18).
- Listing vs book: identical, steps 01-35. Book step 36 = 13 00 GTO 00 is not in our listing (trailing GTO 00 only).
- Examples: the book prints no keystrokes, so the keys follow its user instructions (f PRGM; c ENTER b ENTER a R/S; R/S). D (6.25 / 0.44 / -1.94) shows only during PAUSE, so it is not checked. Checks: -3.00, 2.00; -1.00, 0.33; 0.75, 1.39 (u +- iv). PASS 6/6. Step 5 ("new case, go to step 3") works without f PRGM because GTO 00 halts at step 00.

## AP03 Complex Arithmetic
- Pages: listing p16 (PDF 20); instructions and examples p17 (PDF 21).
- Listing vs book: identical, steps 01-33. Book step 34 GTO 00 is not in our listing (trailing GTO 00 only).
- Examples (keys per instructions; b1 STO 1, a1 STO 0, b2 ENTER a2, op, x<>y for the imaginary part):
  1. -1.40 / 5.60. 2. 0.25 / 0.64. 3. Chain add, divide, multiply: 3.61 / 7.16. The book prints only the final result of the chain, so the intermediate steps have no checks.
  PASS 6/6.
- First run: example 3 failed (shown 34.53 / 9.95). Diagnosis: my `wait: 3` between the unchecked chain steps was too short. The ->P/->R steps are slow, so the next keystroke interrupted the running program. Raising the wait to 10 s fixed it. Only the wait changed; no keys or expected values changed.

## AP04 Complex Functions
- Pages: listing p18 (PDF 22); instructions and examples p19 (PDF 23).
- Listing vs book: identical, steps 01-24. Book step 25 GTO 00 is not in our listing (trailing GTO 00 only).
- Examples (b ENTER a; f PRGM / GTO 03 / GTO 11 / GTO 18 R/S; x<>y): |12-5i| = 13.00; (6-i)^2 = 35.00, -12.00; 1/(2+5i) = 0.07, -0.17; sqrt(3+4i) = 2.00, 1.00. PASS 7/7.

## AP05 Determinant and Inverse of a 2x2 Matrix
- Pages: listing p20 (PDF 24); instructions and example p21 (PDF 25).
- Listing vs book: identical, steps 01-26. Book step 27 GTO 00 is not in our listing (trailing GTO 00 only).
- Example A = [3 2; 4 -4]. The book prints Det A = -20; the FIX 2 display shows -20.00 (same value). Inverse 0.20, 0.10, 0.20, -0.15 in the order a11, a12, a21, a22. PASS 5/5.

## AP06 Base b to Base 10
- Pages: listing p22 (PDF 26); instructions and examples p23 (PDF 27).
- Listing vs book: identical, steps 01-27 (27 GTO 20; no trailing step printed).
- Examples (digit-by-digit keys per the instructions; the book gives no intermediate values, so those steps have no checks and are followed by `wait: 5`):
  1. 1777 (base 8): shows 1023.00. The book prints 1023.
  2. 143.2044 (base 5) = 48.4384. The program returns the integer part (shown 48.00) and the fraction part separately (shown 0.44, which is 0.4384 rounded in FIX 2). The fraction output drops the integer part from the stack, so 48.4384 itself is never displayed. The book changes no display format, so FIX 2 was kept. The fraction is therefore checked only to 2 decimals (0.44 vs printed .4384).
  PASS 3/3.

## AP07 Base 10 to Base b
- Pages: listing p24 (PDF 28); instructions and examples p25 (PDF 29).
- Listing vs book: identical, steps 01-37 (37 GTO 12 ends; nothing printed after it).
- Examples: the book's instructions set f FIX 9 (used: f #11 9). The program loops forever, pausing with each approximation, and the user decides when to press R/S and then RCL 3. That decision is user judgment. It is replaced by `wait: 300` (emulated seconds), then R/S, then RCL 3.
  - Measured: in example 1, R3 reaches 403.0501140 between 100 s and 150 s and stays there at 200, 300 and 600 s. The program never errors; later digits fall below the 10-digit precision. In example 2, R3 is already 11.00100100 at 30 s and still is at 300 s.
  1. 67.32 (base 10), b = 16: shows 403.0501140; the book prints 403.050114 (same value; on the 10-digit display FIX 9 shows 7 decimals, so a trailing 0 appears).
  2. pi, keyed as the book's printed 3.141592654, b = 2: shows 11.00100100, exactly as printed.
  PASS 2/2.

## AP08 Vector Cross Product
- Pages: listing p26 (PDF 30); instructions and example p27 (PDF 31).
- Listing vs book: identical, steps 01-23. Book step 24 = 13 00 GTO 00 (printed as part of the program) is not in our listing (trailing GTO 00 only).
- Example A = (2,5,2), B = (3,3,-4): shows -26.00, 14.00, -9.00. The book prints -26, 14, -9. PASS 3/3.

## AP09 Angle Between, Norm and Dot Product
- Pages: listing p28 (PDF 32); instructions and example p29 (PDF 33).
- Listing vs book: identical, steps 01-19. Book step 20 GTO 00 is not in our listing (trailing GTO 00 only).
- Example A = (2,5,2), B = (3,3,-4), keyed per the instructions (f REG f PRGM; a ENTER b R/S x3; RCL 0 f sqrt; RCL 1 f sqrt; RCL 2; GTO 13 R/S), in DEG (the power-on mode): 5.74, 5.83, 13.00, 67.16. PASS 4/4.

## AP10 Simultaneous Equations in 2 Unknowns
- Pages: listing p30 (PDF 34); instructions and example p31 (PDF 35).
- Listing vs book: identical, steps 01-26. Book step 27 GTO 00 is not in our listing (trailing GTO 00 only).
- Example 5x - 3y = 12, 2x + y = 9: x = 3.55, y = 1.91. PASS 2/2.

## AP11 Accumulated Interest / Remaining Balance
- Pages: description p33 (PDF 37); listing p34 (PDF 38); instructions and example p35 (PDF 39); amortization schedule p36 (PDF 40).
- Listing vs book: identical, steps 01-48. Book step 49 GTO 00 (the last memory step) is not in our listing (trailing GTO 00 only). Step 40's code looks like "24 34" in the 120 dpi render, but at 250 dpi it reads 24 04 (RCL 4, matching the key entry column); it matches ours.
- Example: the book's keystrokes are transcribed exactly. 499.33, 24899.33, 1976.65, 24475.98, then the schedule: 1985.00, 24585.00, 3935.56, 24135.56, 5848.81, 23648.81, 7721.67, 23121.67, 9550.77, 22550.77. PASS 14/14.

## Final run log
    HP25-AP01.txt          Loaded and verified 29 steps (87 keys). (29 steps, 87 keys, 99084 cycles)
    PASS line 3: 0.25 STO 0 9.8 STO 1 30 ENTER 20 f #32 R/S => 4.33 (shown 4.33)
    PASS line 5: R/S => 2.19 (shown 2.19)
    PASS line 7: R/S => 8.66 (shown 8.66)
    PASS line 9: R/S => 3.78 (shown 3.78)
    PASS line 11: R/S => 12.99 (shown 12.99)
    PASS line 13: R/S => 4.74 (shown 4.74)
    HP25-AP02.txt          Loaded and verified 35 steps (98 keys). (35 steps, 98 keys, 109336 cycles)
    PASS line 4: f #32 6 CHS ENTER 1 ENTER 1 R/S => -3.00 (shown -3.00)
    PASS line 6: R/S => 2.00 (shown 2.00)
    PASS line 9: 1 CHS ENTER 2 ENTER 3 R/S => -1.00 (shown -1.00)
    PASS line 11: R/S => 0.33 (shown 0.33)
    PASS line 14: 5 ENTER 3 CHS ENTER 2 R/S => 0.75 (shown 0.75)
    PASS line 16: R/S => 1.39 (shown 1.39)
    HP25-AP03.txt          Loaded and verified 33 steps (96 keys). (33 steps, 96 keys, 107472 cycles)
    PASS line 4: 3.7 STO 1 1.2 STO 0 1.9 CHS ENTER 2.6 f #32 R/S => -1.40 (shown -1.40)
    PASS line 6: x<>y => 5.60 (shown 5.60)
    PASS line 9: 4 STO 1 3 STO 0 2 CHS ENTER 7 GTO 1 1 R/S => 0.25 (shown 0.25)
    PASS line 11: x<>y => 0.64 (shown 0.64)
    PASS line 18: 4.6 ENTER 3.1 GTO 1 7 R/S => 3.61 (shown 3.61)
    PASS line 20: x<>y => 7.16 (shown 7.16)
    HP25-AP04.txt          Loaded and verified 24 steps (75 keys). (24 steps, 75 keys, 87900 cycles)
    PASS line 4: 5 CHS ENTER 12 f #32 R/S => 13.00 (shown 13.00)
    PASS line 7: 1 CHS ENTER 6 GTO 0 3 R/S => 35.00 (shown 35.00)
    PASS line 9: x<>y => -12.00 (shown -12.00)
    PASS line 12: 5 ENTER 2 GTO 1 1 R/S => 0.07 (shown 0.07)
    PASS line 14: x<>y => -0.17 (shown -0.17)
    PASS line 17: 4 ENTER 3 GTO 1 8 R/S => 2.00 (shown 2.00)
    PASS line 19: x<>y => 1.00 (shown 1.00)
    HP25-AP05.txt          Loaded and verified 26 steps (76 keys). (26 steps, 76 keys, 88832 cycles)
    PASS line 3: 3 STO 1 2 STO 2 4 STO 3 4 CHS STO 4 f #32 R/S => -20.00 (shown -20.00)
    PASS line 5: R/S => 0.20 (shown 0.20)
    PASS line 7: R/S => 0.10 (shown 0.10)
    PASS line 9: R/S => 0.20 (shown 0.20)
    PASS line 11: R/S => -0.15 (shown -0.15)
    HP25-AP06.txt          Loaded and verified 27 steps (81 keys). (27 steps, 81 keys, 93492 cycles)
    PASS line 10: 7 R/S => 1023.00 (shown 1023.00)
    PASS line 17: 3 R/S => 48.00 (shown 48.00)
    PASS line 25: 4 R/S => 0.44 (shown 0.44)
    HP25-AP07.txt          Loaded and verified 37 steps (116 keys). (37 steps, 116 keys, 126112 cycles)
    PASS line 8: RCL 3 => 403.0501140 (shown 403.0501140)
    PASS line 14: RCL 3 => 11.00100100 (shown 11.00100100)
    HP25-AP08.txt          Loaded and verified 23 steps (69 keys). (23 steps, 69 keys, 82308 cycles)
    PASS line 3: 2 STO 1 5 STO 2 2 STO 3 3 STO 4 3 STO 5 4 CHS STO 6 f #32 R/S => -26.00 (shown -26.00)
    PASS line 5: R/S => 14.00 (shown 14.00)
    PASS line 7: R/S => -9.00 (shown -9.00)
    HP25-AP09.txt          Loaded and verified 19 steps (64 keys). (19 steps, 64 keys, 77648 cycles)
    PASS line 9: RCL 0 f 2 => 5.74 (shown 5.74)
    PASS line 11: RCL 1 f 2 => 5.83 (shown 5.83)
    PASS line 13: RCL 2 => 13.00 (shown 13.00)
    PASS line 15: GTO 1 3 R/S => 67.16 (shown 67.16)
    HP25-AP10.txt          Loaded and verified 26 steps (77 keys). (26 steps, 77 keys, 89764 cycles)
    PASS line 3: 5 STO 1 3 CHS STO 2 12 STO 3 2 STO 4 1 STO 5 9 STO 6 f #32 R/S => 3.55 (shown 3.55)
    PASS line 5: R/S => 1.91 (shown 1.91)
    HP25-AP11.txt          Loaded and verified 48 steps (127 keys). (48 steps, 127 keys, 136364 cycles)
    PASS line 3: .08 ENTER 12 ÷ STO 1 200 STO 2 25000 STO 3 1 STO 4 3 STO 5 f #32 R/S => 499.33 (shown 499.33)
    PASS line 5: R/S => 24899.33 (shown 24899.33)
    PASS line 7: 4 STO 4 15 STO 5 R/S => 1976.65 (shown 1976.65)
    PASS line 9: R/S => 24475.98 (shown 24475.98)
    PASS line 12: 1 STO 4 12 STO 5 R/S => 1985.00 (shown 1985.00)
    PASS line 14: R/S => 24585.00 (shown 24585.00)
    PASS line 16: 24 STO 5 R/S => 3935.56 (shown 3935.56)
    PASS line 18: R/S => 24135.56 (shown 24135.56)
    PASS line 20: 36 STO 5 R/S => 5848.81 (shown 5848.81)
    PASS line 22: R/S => 23648.81 (shown 23648.81)
    PASS line 24: 48 STO 5 R/S => 7721.67 (shown 7721.67)
    PASS line 26: R/S => 23121.67 (shown 23121.67)
    PASS line 28: 60 STO 5 R/S => 9550.77 (shown 9550.77)
    PASS line 30: R/S => 22550.77 (shown 22550.77)
