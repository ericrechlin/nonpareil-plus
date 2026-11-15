# HP-33E Surveying Applications: verification report

> Since this report: the 12 Elevations example runs on `12 Elevations-book.txt` (step 36 ÷, as HP prints it on page 51), where both commented checks pass; the Teenix-faithful listing has no script and says not to load it.

Book: HP-33E Surveying Applications, 00033-90033 (March 1978), `hp33e-survey-en.pdf` (SHA-256 `6137e2e7a4794490…`). PDF page = book page + 2.
Listings: `pacs/programs-teenix/hp33e-surveying/NN *.txt` (read only, unchanged). I compared each printed listing with ours step by step, keycode against keycode, reading the page images. I then also typed the printed codes into a file and diffed it against the listing mechanically.
I ran the checks with `build/native-small/np-program-loader-test` on a temporary copy of the whole book folder. Every listing loads and verifies. 104 of 104 checks pass, and one pair of checks (program 12) is commented out as `# FAILS` (final log below).

Notes that apply to all the scripts:
- The display is the 33E's power-on FIX 4, which is the format the book prints. No script sets the display.
- `f REG` (CLEAR REG) is `f EEX`; listing 04 step 01 confirms this as `14 33`. A two-digit GSB/GTO address is keyed one digit at a time (`GSB 2 5`). R↓ is `RDN`.
- Values the book prints with a digit separator (for example -8,855.4931) are compared as printed, because the 33E display shows the separator too.
- Each check that is followed by more keys is followed by `wait: 1`. Where a run has no printed result to check, the next keys wait 2-3 s so that they do not stop the running program.
- A trailing `13 00` (GTO 00) printed after a program is the cleared-memory filler and is not in our listings. This is recorded as "trailing GTO 00 only".

## 01 Azimuth Bearing
- Pages: description and manual procedure on book pages 4-5 (PDF 6-7); listing on page 6 (PDF 8); instructions and examples on page 7 (PDF 9).
- Listing vs book: identical, steps 01-39. Book step 40 (GTO 00) is trailing GTO 00 only.
- Examples, using the printed keystrokes:
  - Example 1, azimuth to bearing: 162 15 32 gives 17.4428 with QD 2.0000; 39 42 26 gives 39.4226 with QD 1.0000.
  - Example 2, bearing to azimuth: S 34 56 37 W gives 214.5637; N 85 24 47 W gives 274.3513.
  - PASS 6/6.

## 02 Bearing Traverse
- Pages: description on book page 8 (PDF 10); listing on page 9 (PDF 11); instructions on page 10 (PDF 12); figure and example on page 11 (PDF 13).
- Listing vs book: identical, steps 01-49 (memory full, no trailing step).
- Example, using the printed keystrokes (f REG 180 STO 7, N100 E500, four courses, one of them by zenith angle and slope distance with GSB 27): it checks the azimuth, N and E for each course, then ΣHD 389.0700 and area -8,855.4931. PASS 14/14.

## 03 Field Angle Traverse
- Pages: description on book page 12 (PDF 14); listing on page 13 (PDF 15); instructions on page 14 (PDF 16); figure and example on page 15 (PDF 17).
- Listing vs book: identical, steps 01-48 (step 49 is blank in the book).
- Example: the printed keystrokes do not include the f REG from step 2 of the instructions. The script keys it (`f EEX`) first; it changes nothing on a fresh calculator. The checks are the reference azimuth result 0.0000, N/E for points 2, 3, 4 and 1, ΣHD 667.1471 and area -26,558.8326. The angle-only entries print no value, so they have no checks. PASS 11/11.

## 04 Inverse from Coordinates
- Pages: description on book page 16 (PDF 18); listing on page 17 (PDF 19); instructions on page 18 (PDF 20); example on pages 19-20 (PDF 21-22).
- Listing vs book: identical, steps 01-49.
- Example, using the printed keystrokes: HD, bearing and QD for courses 1-2, 2-3, 3-4 and 4-1, then ΣHD 641.0325 and area -20,937.5000. PASS 14/14.

## 05 Compass Rule
- Pages: description on book page 21 (PDF 23); listing on page 22 (PDF 24); instructions on page 23 (PDF 25); data on page 24 (PDF 26); keystrokes on page 25 (PDF 27).
- Listing vs book: identical, steps 01-43.
- Example: the script follows the printed branch "if traverse program has not been run". It stores 149.9048, 399.7829 and 667.1471 in R1-R3 by hand (values from page 24), and 150 and 400 in R4 and R5. The checks are the adjusted N/E of points 2, 3 and 4 and the closing point 150.0000/400.0000. PASS 8/8.

## 06 Sideshots
- Pages: description on book page 26 (PDF 28); listing on page 27 (PDF 29); instructions on page 28 (PDF 30); figure and example on page 29 (PDF 31).
- Listing vs book: identical, steps 01-49.
- Example: the script follows the printed branch "if not running traverse program". The checks are the reference azimuth 65.2472 (D.d) and the two side shots (149.6862/607.9255 and 344.3223/568.4123). The second shot uses GTO 38 R/S. PASS 5/5.

## 07 Bearing Bearing
- Pages: description on book page 30 (PDF 32); listing on page 31 (PDF 33; the page carries no printed number); instructions on page 32 (PDF 34); figure and example on page 33 (PDF 35).
- Listing vs book: identical, steps 01-40. Book step 41 (GTO 00) is trailing GTO 00 only.
- Example: 598.5457 and 505.2631. PASS 2/2.

## 08 Bearing Distance
- Pages: description on book page 34 (PDF 36); listing on page 35 (PDF 37); instructions on page 36 (PDF 38); example on page 37 (PDF 39).
- Listing vs book: identical, steps 01-48. Step 45 (GTO 00) is a real program step; the book leaves step 49 blank.
- Example: the far solution is 693.2096/668.6089; the near solution, with the azimuth plus 180, is 342.0311/250.0907. PASS 4/4.

## 09 Distance Distance
- Pages: description on book page 38 (PDF 40); listing on page 39 (PDF 41); instructions on page 40 (PDF 42); example on page 41 (PDF 43).
- Listing vs book: identical, steps 01-42. Book step 43 (GTO 00) is trailing GTO 00 only.
- Example: solution 1 is 139.0558/199.8925; solution 2, starting at point 2, is -80.5716/58.7034. PASS 4/4.

## 10 Offset Point Line
- Pages: description on book page 42 (PDF 44); listing on page 43 (PDF 45); instructions on page 44 (PDF 46); example on page 45 (PDF 47).
- Listing vs book: identical, steps 01-47.
- Example, using the printed keystrokes: 79.4143, 750.0009, 1,119.9982 and 323.0748, then RCL 6 999.9991 and RCL 7 500.0018. The instructions add g ABS after each RCL, but the printed keystrokes do not; the script follows the keystrokes, and both values are positive anyway. PASS 6/6.

## 11 Curve Solutions
- Pages: description on book page 46 (PDF 48); listing on page 47 (PDF 49); instructions on page 48 (PDF 50); example on page 49 (PDF 51).
- Listing vs book: identical, steps 01-41. Book step 42 (GTO 00) is trailing GTO 00 only.
- Example: Δ/2 22.7532, radius 223.1810, chord 172.6360, arc 177.2585, sector 19,780.3597 and segment 2,014.9969. PASS 6/6.

## 12 Elevations (vertical curve)
- Pages: description on book page 50 (PDF 52); listing on page 51 (PDF 53); instructions on page 52 (PDF 54); example on page 53 (PDF 55).
- **Listing vs book: one difference.** At step 36 the book prints `÷` with code **71**; our listing has **41** (`−`). I confirmed this on a 250 dpi render. This is not a misprint in the book. The routine at LBL 33 computes the station of minimum elevation as z = (−G1 / 2) / R3, which needs ÷. Our listing computes (−G1 − 2) / R3 instead.
- Example: the checks are 0.0000, then E0 614.0000, and the elevations at stations 18, 19, 20 and 20+40 (613.3269, 613.4376, 614.3322, 614.9095). These pass, 6/6. **GSB 33 (Emin 613.2765) and GSB 40 (station 1,835.8724) are commented out with `# FAILS`.** With our listing they show 618.7715 and 1,461.4259. With step 36 changed to 71 in a scratch copy (the repository listing is unchanged), both printed values pass.
- First run: those two checks failed. The registers were correct (R1 −1.0650, R3 0.3919, R2 614, R6 1700), and R4 after GSB 33 was −2.3858 = (1.065 − 2)/0.3919. That traced the failure to step 36.

## 13 Earthwork (average end area)
- Pages: description on book page 54 (PDF 56); listing on page 55 (PDF 57); instructions on page 56 (PDF 58); figure and example on pages 57-58 (PDF 59-60).
- Listing vs book: identical, steps 01-39.
- Example: the (EL, D) pairs are the printed keystrokes, and they match the cross-sections in the figure on page 57. Station 1 (0 GSB 21) shows 0.0000 where the book prints 0, which is the same value. The other checks are station 2 (100.0000, 100.0000, area 216.0000) and station 3 (597.6852, 497.6852, area 321.5000). There is a `wait: 2` after every point's R/S. PASS 7/7.

## 14 Coordinate Transformation
- Pages: description on book page 59 (PDF 61); listing on page 60 (PDF 62); instructions on page 61 (PDF 63); example on page 62 (PDF 64).
- Listing vs book: identical, steps 01-44.
- Example: the printed keystrokes give the pivot entry (150.0000), the rotation of −3° (1.0000), the default scale factor (1.0000) and the first two points. The keystrokes stop at "Etc.". The third point (232.414/307.327 → 187.1512/261.7672) and the pivot itself (150/400 → 100.0000/350.0000) come from the table on the same page and are keyed the same way. PASS 11/11.

## Final run log (temporary copy of the whole folder)
    10 Offset Point Line.txt Loaded and verified 47 steps (139 keys). (47 steps, 139 keys, 234998 cycles)
    PASS line 6: 350 ENTER 1420 R/S => 79.4143 (shown 79.4143)
    PASS line 9: 53.0748 R/S => 750.0009 (shown 750.0009)
    PASS line 11: R/S => 1,119.9982 (shown 1,119.9982)
    PASS line 13: 350 ENTER 1420 R/S => 323.0748 (shown 323.0748)
    PASS line 15: RCL 6 => 999.9991 (shown 999.9991)
    PASS line 16: RCL 7 => 500.0018 (shown 500.0018)
    06 Sideshots.txt       Loaded and verified 49 steps (134 keys). (49 steps, 134 keys, 227588 cycles)
    PASS line 6: 65.145 ENTER 1 R/S => 65.2472 (shown 65.2472)
    PASS line 11: 88 R/S => 149.6862 (shown 149.6862)
    PASS line 13: R/S => 607.9255 (shown 607.9255)
    PASS line 18: 80.5915 ENTER 121.5 GTO 3 8 R/S => 344.3223 (shown 344.3223)
    PASS line 20: R/S => 568.4123 (shown 568.4123)
    12 Elevations.txt      Loaded and verified 46 steps (125 keys). (46 steps, 125 keys, 214250 cycles)
    PASS line 4: 1.065 CHS ENTER 1.6 GSB 0 1 => 0.0000 (shown 0.0000)
    PASS line 9: 614 ENTER 340 R/S => 614.0000 (shown 614.0000)
    PASS line 11: 1800 R/S => 613.3269 (shown 613.3269)
    PASS line 13: 1900 R/S => 613.4376 (shown 613.4376)
    PASS line 15: 2000 R/S => 614.3322 (shown 614.3322)
    PASS line 17: 2040 R/S => 614.9095 (shown 614.9095)
    04 Inverse from Coordinates.txt Loaded and verified 49 steps (139 keys). (49 steps, 139 keys, 234998 cycles)
    PASS line 7: 150 ENTER 300 R/S => 111.8034 (shown 111.8034)
    PASS line 9: R/S => 63.2606 (shown 63.2606)
    PASS line 11: RDN => 1.0000 (shown 1.0000)
    PASS line 13: 350 ENTER 325 R/S => 201.5564 (shown 201.5564)
    PASS line 15: R/S => 7.0730 (shown 7.0730)
    PASS line 17: RDN => 1.0000 (shown 1.0000)
    PASS line 19: 225 ENTER 170 R/S => 199.1231 (shown 199.1231)
    PASS line 21: R/S => 51.0656 (shown 51.0656)
    PASS line 23: RDN => 3.0000 (shown 3.0000)
    PASS line 25: 100 ENTER 200 R/S => 128.5496 (shown 128.5496)
    PASS line 27: R/S => 13.2945 (shown 13.2945)
    PASS line 29: RDN => 2.0000 (shown 2.0000)
    PASS line 30: RCL 3 => 641.0325 (shown 641.0325)
    PASS line 31: RCL 4 => -20,937.5000 (shown -20,937.5000)
    08 Bearing Distance.txt Loaded and verified 48 steps (138 keys). (48 steps, 138 keys, 233516 cycles)
    PASS line 9: 50 ENTER 350 GSB 0 9 => 693.2096 (shown 693.2096)
    PASS line 11: R/S => 668.6089 (shown 668.6089)
    PASS line 14: 50 ENTER 180 + 350 GSB 0 9 => 342.0311 (shown 342.0311)
    PASS line 16: R/S => 250.0907 (shown 250.0907)
    03 Field Angle Traverse.txt Loaded and verified 48 steps (142 keys). (48 steps, 142 keys, 239444 cycles)
    PASS line 4: f EEX 150 STO 1 400 STO 2 311.3955 GSB 0 1 => 0.0000 (shown 0.0000)
    PASS line 9: 177.966 R/S => 224.5150 (shown 224.5150)
    PASS line 11: R/S => 561.6150 (shown 561.6150)
    PASS line 16: 86.0139 ENTER 161.880 GSB 2 6 => 356.5285 (shown 356.5285)
    PASS line 18: R/S => 468.5999 (shown 468.5999)
    PASS line 23: 203.690 R/S => 232.3373 (shown 232.3373)
    PASS line 25: R/S => 307.1498 (shown 307.1498)
    PASS line 30: 124.0 R/S => 149.9048 (shown 149.9048)
    PASS line 32: R/S => 399.7829 (shown 399.7829warning: interval_init() called more than once
    PASS line 34: RCL 3 => 667.1471 (shown 667.1471)
    PASS line 35: RCL 4 => -26,558.8326 (shown -26,558.8326)
    05 Compass Rule.txt    Loaded and verified 43 steps (133 keys). (43 steps, 133 keys, 226106 cycles)
    PASS line 7: 224.515 ENTER 561.615 R/S => 224.5404 (shown 224.5404)
    PASS line 9: R/S => 561.6729 (shown 561.6729)
    PASS line 12: 356.5285 ENTER 468.5999 R/S => 356.5769 (shown 356.5769)
    PASS line 14: R/S => 468.7104 (shown 468.7104)
    PASS line 17: 232.3373 ENTER 307.1498 R/S => 232.4148 (shown 232.4148)
    PASS line 19: R/S => 307.3265 (shown 307.3265)
    PASS line 22: 149.9048 ENTER 399.7829 R/S => 150.0000 (shown 150.0000)
    PASS line 24: R/S => 400.0000 (shown 400.0000)
    11 Curve Solutions.txt Loaded and verified 41 steps (117 keys). (41 steps, 117 keys, 202394 cycles)
    PASS line 4: 45.3023 GSB 0 1 => 22.7532 (shown 22.7532)
    PASS line 6: 93.6022 GSB 2 4 => 223.1810 (shown 223.1810)
    PASS line 8: R/S => 172.6360 (shown 172.6360)
    PASS line 10: R/S => 177.2585 (shown 177.2585)
    PASS line 13: 223.181 GSB 2 8 => 19,780.3597 (shown 19,780.3597)
    PASS line 15: R/S => 2,014.9969 (shown 2,014.9969)
    02 Bearing Traverse.txt Loaded and verified 49 steps (141 keys). (49 steps, 141 keys, 237962 cycles)
    PASS line 7: 86.0223 ENTER 1 R/S => 86.0223 (shown 86.0223)
    PASS line 9: 103.5 R/S => 107.1482 (shown 107.1482)
    PASS line 11: R/S => 603.2529 (shown 603.2529)
    PASS line 14: 18.5843 ENTER 4 R/S => 341.0117 (shown 341.0117)
    PASS line 16: 87.1318 ENTER 102.08 GSB 2 7 => 203.5657 (shown 203.5657)
    PASS line 18: R/S => 570.0939 (shown 570.0939)
    PASS line 21: 64.1319 ENTER 3 R/S => 244.1319 (shown 244.1319)
    PASS line 23: 120.44 R/S => 151.1880 (shown 151.1880)
    PASS line 25: R/S => 461.6395 (shown 461.6395)
    PASS line 28: 37.2651 ENTER 2 R/S => 142.3309 (shown 142.3309)
    PASS line 30: 63.17 R/S => 101.0366 (shown 101.0366)
    PASS line 32: R/S => 500.0490 (shown 500.0490)
    PASS line 34: RCL 3 => 389.0700 (shown 389.0700)
    PASS line 35: RCL 4 => -8,855.4931 (shown -8,855.4931)
    14 Coordinate Transformation.txt Loaded and verified 44 steps (118 keys). (44 steps, 118 keys, 203876 cycles)
    PASS line 4: 150 ENTER 400 GSB 0 1 => 150.0000 (shown 150.0000)
    PASS line 8: 3 CHS R/S => 1.0000 (shown 1.0000)
    PASS line 10: R/S => 1.0000 (shown 1.0000)
    PASS line 12: 224.540 ENTER 561.673 R/S => 165.9765 (shown 165.9765)
    PASS line 14: R/S => 515.3526 (shown 515.3526)
    PASS line 16: 356.577 ENTER 468.710 R/S => 302.6979 (shown 302.6979)
    PASS line 18: R/S => 429.4272 (shown 429.4272)
    PASS line 21: 232.414 ENTER 307.327 R/S => 187.1512 (shown 187.1512)
    PASS line 23: R/S => 261.7672 (shown 261.7672)
    PASS line 26: 150 ENTER 400 R/S => 100.0000 (shown 100.0000)
    PASS line 28: R/S => 350.0000 (shown 350.0000)
    07 Bearing Bearing.txt Loaded and verified 40 steps (113 keys). (40 steps, 113 keys, 196466 cycles)
    PASS line 9: 45.455 ENTER 334.293 R/S => 598.5457 (shown 598.5457)
    PASS line 11: R/S => 505.2631 (shown 505.2631)
    01 Azimuth Bearing.txt Loaded and verified 39 steps (103 keys). (39 steps, 103 keys, 181646 cycles)
    PASS line 4: 162.1532 GSB 2 5 => 17.4428 (shown 17.4428)
    PASS line 6: R/S => 2.0000 (shown 2.0000)
    PASS line 9: 39.4226 GSB 2 5 => 39.4226 (shown 39.4226)
    PASS line 11: R/S => 1.0000 (shown 1.0000)
    PASS line 14: 34.5637 ENTER 3 GSB 0 1 => 214.5637 (shown 214.5637)
    PASS line 17: 85.2447 ENTER 4 GSB 0 1 => 274.3513 (shown 274.3513)
    09 Distance Distance.txt Loaded and verified 42 steps (119 keys). (42 steps, 119 keys, 205358 cycles)
    PASS line 8: 179.169 ENTER 132.377 R/S => 139.0558 (shown 139.0558)
    PASS line 10: R/S => 199.8925 (shown 199.8925)
    PASS line 17: 132.377 ENTER 179.169 R/S => -80.5716 (shown -80.5716)
    PASS line 19: R/S => 58.7034 (shown 58.7034)
    13 Earthwork.txt       Loaded and verified 39 steps (120 keys). (39 steps, 120 keys, 206840 cycles)
    PASS line 4: 0 GSB 2 1 => 0.0000 (shown 0.0000)
    PASS line 27: 25 GSB 2 1 => 100.0000 (shown 100.0000)
    PASS line 29: RCL 5 => 100.0000 (shown 100.0000)
    PASS line 30: RCL 4 => 216.0000 (shown 216.0000)
    PASS line 57: 50 GSB 2 1 => 597.6852 (shown 597.6852)
    PASS line 59: RCL 5 => 497.6852 (shown 497.6852)
    PASS line 60: RCL 4 => warning: interval_init() called more than once
