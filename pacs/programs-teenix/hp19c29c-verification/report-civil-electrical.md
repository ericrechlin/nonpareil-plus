# HP-29C verification: Civil Engineering (00029-90012) and Electrical Engineering (00029-90008)

Listings: pacs/programs-teenix/hp19c29c-civil/29c/ and hp19c29c-electrical/29c/ (not modified).
Scripts: /tmp/np-teenix-15b/scripts/29c/civil/*.script and /tmp/np-teenix-15b/scripts/29c/electrical/*.script.
Runner: np-program-loader-test on a fresh temp dir containing only the listing and its script. All 20 listings loaded and verified.

## How the comparison was done
Both books print their program listings as HP-19C printer tapes, with mnemonics only and no key codes. So each of our 29C key codes
was decoded to its mnemonic and compared step by step with the printed tape, viewed as page images (300 dpi crops for faint tapes).
The decoding table was built up as the programs were read and stayed consistent across all 20 programs. These key codes were also confirmed
on the emulator: 14 11 = FIX, 14 13 = ENG and 15 33 = RAD. Decoding table: 14 63 sqrt x, 15 63 x^2, 14 64 y^x, 15 74 1/x, 15 73 pi, 14 73 LSTx,
15 71 x=0?, 15 61 x!=0?, 15 51 x>0?, 14 61 x!=y?, 14 51 x>y?, 14 41 x<=y?, 15 44 ->P, 14 44 ->R,
14 42 LN, 14 43 LOG, 15 43 10^x, 14 52 SIN, 14 53 COS, 15 54 TAN^-1, 14 62 INT, 15 23 DSZ, 15 24 ISZ,
14 33 CLRG, 14 13 04 ENG 4, 23 22 / 24 22 STO i / RCL i, 23 41/51/61/71 STO- / STO+ / STOx / STO/.
The book's last step is a printed R/S in nearly every program. That step is cleared memory (74) and is not in our listings, which is correct.

Display format: when the book gives a format key (FIX2/FIX5/ENG4 printed on the tape), the script uses it. Otherwise FIX 2 or ENG 4
is set only to show the printed digits, and the script says so. Printed exponents such as "125.82+03" are checked against the
29C display's own spacing ("125.82    03"). The value and digits are unchanged.
Every page with a SOLUTION tape is printed HP-19C output. Printing was not checked.

## Civil Engineering

| # | Program | Pages (book / PDF) | Listing vs book | Examples |
|---|---|---|---|---|
| 01 | Circular Sections | 1-3 / 5-7 | identical (35 steps + cleared R/S 36) | PASS 8/8 (FIX 2 set) |
| 02 | Rectangular Sections | 4-6 / 8-10 | identical (56 + R/S 57) | PASS 4/4 (FIX 2 set) |
| 03 | Annular Sections | 7-9 / 11-13 | **1 difference: step 21 printed `6` (06), ours `5` (05)** | **7/8**: last check (I for do = 4.5, di = 3) shows 19.14, expected 16.15 |
| 04 | Pressure Vessels | 10-12 / 14-16 | identical (44 + R/S 45) | PASS 2/2 (FIX 2 set) |
| 05 | Stress Thick Wall | 13-15 / 17-19 | identical (48 + R/S 49) | PASS 8/8 (FIX 2 set) |
| 06 | Mohr Circle | 16-19 / 20-23 | identical (37 + R/S 38) | PASS 5/5 (FIX 2 set, DEG) |
| 07 | Circular Plates (simply supported) | 20-22 / 24-26 | identical (86 + R/S 87) | PASS 4/4 (FIX 2 set) |
| 08 | Circular Plates (fixed edges) | 23-25 / 27-29 | identical (77 + R/S 78) | PASS 5/5 (FIX 2 set; FIX 5 from the book for 0.00626) |
| 09 | Compressive Buckling | 26-28 / 30-32 | identical (50 + R/S 51) | PASS 2/2 (FIX 2 set; 3.24-03 checked as "3.24     -03") |
| 10 | Eccentrically Loaded Columns | 29-31 / 33-35 | identical (55 + R/S 56) | PASS 3/3 (g RAD = g EEX from the book; FIX 2 set) |

Civil 03 diagnosis: the I = pi(do^4 - di^4)/64 path (steps 19-23: pi x 6 4 /) has 5 4 in our listing. The tape clearly prints 6 4 at
steps 21-22, and the equation and step 53-54 (also 6 4) agree with the tape. The example's 4.5/3 case therefore shows 19.14 = 16.15 x 64/54.
In a scratch copy, changing step 21 to 06 makes the check pass (16.15). The repo listing was not changed. The 19c copy
(hp19c29c-civil/19c/03 Annular Sections.txt) has the same 05 at step 21. This is a Teenix transcription error.

## Electrical Engineering

| # | Program | Pages (book / PDF) | Listing vs book | Examples |
|---|---|---|---|---|
| 01 | Resistive Reactive Circuit | 1-4 / 5-8 | **1 difference: step 03 printed `√X` (14 63), ours `X²` (15 63)** | **7/8**: example 1 fr shows 62.170 21, expected 125.82+03 |
| 02 | Impedance Ladder Network | 5-7 / 9-11 | identical (70 + R/S 71) | PASS 8/8 (FIX2 from the book's tape) |
| 03 | T Attenuator | 8-10 / 12-14 | identical (62 + R/S 63) | PASS 4/4 (program sets ENG 4) |
| 03 | PI Attenuator | 11-13 / 15-17 | identical (61 + R/S 62) | PASS 4/4 (program sets ENG 4) |
| 04 | Wye Delta | 14-16 / 18-20 | identical (77 + R/S 78) | PASS 5/5 (FIX 2 set; the 0 / 1 flag outputs come from the user-instruction output column) |
| 05 | PI Network Impedance | 17-19 / 21-23 | identical (51 + R/S 52) | PASS 3/3 (program sets ENG 4) |
| 06 | Active Filter Design | 20-23 / 24-27 | identical (58 + R/S 59) | PASS 7/7 (FIX2 from the book's tape; sqrt 2 keyed as f 2) |
| 07 | Butterworth Filter Design | 24-26 / 28-30 | identical (57 + R/S 58) | PASS 12/12 (program sets RAD, ENG 4) |
| 08 | Standard Resistors | 27-29 / 31-33 | identical (85 + R/S 86) | PASS 9/9 (ENG4 from the book's tape) |
| 09 | Smith Chart Conversions | 30-32 / 34-36 | identical (70 steps, ends in RTN; nothing after) | PASS 6/6 (FIX 2 set, DEG) |

Electrical 01 diagnosis: LBL 1 computes fr = 1/(2 pi sqrt(LC)) as x, sqrt x, GTO 0. The tape (faint, read at 300 dpi) prints √X at step 03,
which matches the equation. Our X² gives 1/(2 pi (LC)^2) = 6.2170e22, which is the value shown. In a scratch copy, changing step 03 to 14 63
makes the check pass (125.82 03). The repo listing was not changed. The other 7 checks (GSB 2/4/5/7/9) do not use step 03 and pass.
The 19c copy has the same error (25 53 = 19C X²). The Student Engineering 29c copy ("01 Resistive Reactive.txt") has the correct 14 63.

## Notes
- Electrical 01: the tape's inputs are FIX 4, but its results are ENG 4 ("choose an appropriate display format"). ENG 4 (f GTO 4) is set for all checks.
- Electrical 02: the last angle 0.98 uses the 19C slashed zero, which looks like 8 at a glance. It was read at 600 dpi as 0.98, the same glyph as in 0.00 above it.
- Electrical 08: the printed values agree with the Student Engineering transcription of the same program (430, 110k, 3.6M / 470, 120k, 3.3M / 470, 100k, 3.3M).
- Unchecked runs (a GSB that ends in R/S with no printed value) are followed by `wait: 3`. With `wait: 1`, Civil 07's GSB 1 was still running when the next
  key arrived, and that key stopped the program. This was a timing problem in the script, not a listing problem.
- No book misprints were found in the program listings themselves: no key name contradicts its own step. The books print no codes, so there was no code-versus-name check to make.
  The only oddities are in the annotation columns (for example "R/S may be inserted before R/S" in Civil 09).
