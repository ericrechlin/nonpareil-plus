# HP-95C Owner's Handbook: transcriptions

- Scan: https://literature.hpcalc.org/community/hp95c-ohpg-en.pdf, 232 PDF pages, SHA-256
  `fa2379990c6df63a00ee3e6f4e0f9214ebc7e954572c787efdfe638003ca409d`.
- "HP-95C Owner's Handbook and Programming Guide", 00095-90001, January 1977.
- Book page N is PDF page N + 4.

Every program for which the handbook prints a listing or the keys is here, read from the page images. The handbook
gives most of them no name; the titles are ours. The conventions are in ../README.md. One is a form the book describes
instead of printing it again: 13 is 12 with the two steps the text says to insert.

| NN | Program | Book pages | Steps | Example, book page |
|---|---|---|---|---|
| 01 | Area of a Sphere | 15-16, 106-107 | 4 | 16 |
| 02 | Area of a Circle | 111-112 | 5 | 112 |
| 03 | Total Resistance of Two Parallel Resistors | 119-122 | 7 | 122 |
| 04 | Pythagorean Theorem | 127-131 | 5 | 128-130 |
| 05 | Pythagorean Theorem, Printing the Sides | 131-136 | 8 | 134 |
| 06 | Pythagorean Theorem, With Rectangular to Polar | 137-138 | 2 | 138 |
| 07 | Future Value of Savings at 7.5 Percent | 138-139 | 10 | 138 |
| 08 | Falling Object | 139 | 8 | 139 |
| 09 | Integers and Their Square Roots | 142-143 | 11 | 142: no results in the book: the first integers and their roots |
| 10 | Income Tax | 144-147 | 17 | 147 |
| 11 | Series for e | 147-149 | 16 | 149 |
| 12 | Squares of Integers, One Pass | 150 | 9 | 150: no results in the book: 1 and its square, twice |
| 13 | Squares of Integers | 150 | 11 | 150: no results in the book: the first integers and their squares |
| 14 | Cumulative Cost at a Discount | 157-159 | 13 | 159 |
| 15 | Fibonacci Series | 160-162 | 17 | 161-162: the program shows an element of the series when it is stopped |
| 16 | Quadratic Equation, Without a Subroutine | 166 | 39 | 166, 169: no example of its own: the two equations of page 169 |
| 17 | Quadratic Equation, With a Subroutine | 167-169 | 32 | 169 |
| 18 | Dice | 169-171 | 18 | 170-171 |
| 19 | Print Three Digits as One Number | 172-173 | 14 | 172: the first two permutations of page 173 |
| 20 | Counting With ISZ | 176 | 7 | 176: from 0 and from −5.28, stopped on the way |
| 21 | Manhattan at 5 Percent | 177-178 | 25 | 178 |
| 22 | Fill the Registers With Their Addresses | 181-182 | 11 | 182: the sixteen registers, and 1.00 in the display |
| 23 | Countdown in Register 9 | 182-183 | 8 | 182 |
| 24 | Miles, Kilometers and Driving Time | 188-191 | 23 | 190-191 |

## Examples and problems without a program

For these the book prints a task, a flowchart or answers, but no steps. Nothing is made up for them: the note of the
program named in the last column tells the user of the problem and gives the answers the book has.

| Book page | Asked for | What the book gives | Why it is not a program | Noted with |
|---|---|---|---|---|
| 117, problems 1 and 2 | keycodes of five keys, and the keys of five keycodes | questions; no answers are printed | questions about the keyboard, not a program | - |
| 117, problem 3 | a program A for the radius of a circle from its area, r = √(A/π) | the formula and the answers: 3.00, 6.00, 9.00 for 28.27, 113.10, 254.47 | no steps | 02 |
| 123, problem 1 | a program C, Celsius to Fahrenheit, F = 1.8C + 32 | the formula and the answers: −40.00, 32.00, 161.60 for −40, 0, 72 | no steps | 03 |
| 123, problem 2 | a program D, Fahrenheit to Celsius, C = (F − 32)5/9 | the formula | no steps, no answers | 03 |
| 139, problem 2 c, d | the savings program with 8 percent and a PRINT x | the change in words and the answers: $680.24 for $500 over 4 years, $4,317.85 for $2,000 over 10 | no steps for the change | 07 |
| 139, problem 3 c, d | the falling object with a height in feet | the formula with 32.1740 and the answers: 5.85 and 9.16 seconds for 550 and 1350 feet | no steps for the change | 08 |
| 151, problem 2 | the arc sine as an angle above zero | a flowchart: calculate arc sine of x; is it greater than zero? if not, add 360 degrees; stop | flowchart only, no answers | 10 |
| 152-153, problem 3 | a commission of 10, 12.5 or 15 percent | a flowchart: print the sales; below $1000 10%; up to $5000 12.5%; otherwise 15%; print it; stop. Answers: $50.00, $125.00, $187.50, $625.00, $900.00 for $500, $1000, $1500, $5000, $6000 | flowchart and answers only | 10 |
| 153-154, problem 4 | the future value of a savings account, year by year | a flowchart: PV in R0, 1 in R1, i + 1 in R2; LBL 4; recall R2 and R1; print n; (1 + i)^n × PV; print; space; add 1 to R1; go to LBL 4. Answers: $1060, $1123.60, $1191.02 for $1000 at 6 percent | flowchart and answers only | 07 |
| 155, problem 5 | a table of integers and their common logarithms up to a limit | the printed tape for the limit 5: 1, 0.000000000; 2, 0.301029996; 3, 0.477121255; 4, 0.602059991; 5, 0.698970004 | the tape only (tests/hp95c_oh_cases.txt prints it with a program of ours) | 09 |
| 162, problem 1 | a loop that pauses to show the factorials of 1, 2, 3 and so on | the task and a hint | no steps, no answers | 15 |
| 162-163, problem 2 | area and volume of a can, and the volume of n cans | a flowchart: key in r; A = πr²; stop for h; V = A × h; stop for n; VT = V × n; stop. Answers: 314.16, 7853.98, 157079632.7 for 10 cm, 25 cm, 20,000 cans; 63.62, 508.94, 3817035.07 for 4.5 cm, 8 cm, 7500 cans | flowchart and answers only | 14 |
| 172, problem 1 | the quadratic equation with a second subroutine | which steps to replace (A-008 to A-012, A-015 to A-019) and the answers: 2, −3; 0.33, −1 | no steps for the new subroutine | 17 |
| 172-173, problem 2 | all permutations of three digits | the subroutine that prints three digits (in the library) and a flowchart of the six recalls. Answer for 5, 7, 9: 579, 795, 957, 597, 759, 975 | the main program is a flowchart only | 19 |
| 182, problem 1 | the countdown with the I-register and DSZ | the program that uses R9 (in the library) | no steps for the new one | 23 |
| 182, problem 2 | $1000 at 5.5 percent, year by year, with ISZ | the task | no steps, no answers | 21 |
| 182-183, problem 3 | count up to a limit with ISZ and back to zero with DSZ | a flowchart: store the limit; recall I, pause, increment, again while the limit is above I; recall I, pause, decrement, again until I = 0; recall I, pause, stop | flowchart only, no answers | 23 |
| 184-185, problem 4 a | key numbers into R0 to R.5 with STO i | a flowchart: clear the registers; clear the display; stop for a number; store it with i; increment I; again while 15 is above I; stop | flowchart only, no answers | 22 |
| 185, problem 4 b | print the registers in reverse order | the task | no steps, no answers | 22 |
| 192-193, problem | area and volume of a sphere, B calling A as a subroutine | the formulas and the answers: Earth 197359487.5 square miles, 2.6071188×10¹¹ cubic miles (radius 3963); Moon 14657414.69, 5276669290 (radius 1080) | no steps | 01 |

## Diagrams

| Book page | Shown | Why there is nothing to load |
|---|---|---|
| 114-116 | flowcharts of the circle program and of a comparison of two numbers | the circle program is in the library |
| 126 | the program C with and without its ×, to show DELETE | a step of page 106's program, not a new one; both forms are in tests/hp95c_oh_cases.txt |
| 132-136 | the Pythagorean program while a PRINT x is inserted and deleted | 05 is the longest form; the others are in tests/hp95c_oh_cases.txt |
| 141, 143, 144, 146 | arrows from GTO to LBL, and the two ways out of a conditional | single instructions in an otherwise empty program |
| 145, 148 | flowcharts of the income tax and of the series for e | the programs are in the library |
| 161 | steps D-012 to D-020: X⇄Y PRTX 1 7 . 2 4 S 3 R 2 | a piece out of the middle of a program, to show where a key press stops it; it calculates nothing by itself |
| 165, 171 | subroutines, and three of them nested | GSB, LBL and RTN alone; tests/hp95c.c tries the nesting |
| 187-189, 191-192 | execution going from one program to another | GTO B, JUMP B 3, B and GSB 2 alone; the flowchart on page 189 is the miles program in the library |

## What the book prints wrong

- Page 142: after g CLEAR D the display is printed as `d-001 lbl d`; it is d-000, as the text beside it says.
- Page 160: after g CLEAR B the display is printed as `b-001 lbl b`; it is b-000.
- Page 168: step A-018 (÷) is printed with the keycode 29; it is 24, and the listing on page 167 has ÷.

None of them changes a step.
