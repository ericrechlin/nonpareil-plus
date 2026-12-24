# HP-41 application pacs: the manuals' examples

The 18 HP-41 application pacs (plug-in ROM modules) and the
Standard Applications Pac ship in the Modules window (roms/41-modules/README.md).
Each pac's manual (literature.hpcalc.org, pinned in `tools/fetch_pac_manuals.py`
`--users-library`; `pacs/manuals-hp41-pacs/`) works examples; here they are
keystroke scripts, run on the emulated HP-41 with the module plugged in.

## Layout

```
<pac>/README.md          the manual file and SHA-256, title, part number and date
                         as printed, and one row per program (pages, examples,
                         status)
<pac>/NN Program.script  that program's examples
```

`<pac>` is the manual's name: `hp41-pac-math-en.pdf` is `math`. `NN` is the
program's order in the manual's contents.

## The script

```
model: 41cv
module: MATH.MOD
source: HP-41 Math Pac manual, page 45 (PDF page 47), examples 1 and 2
xeq: SIZE
keys: 001
keys: 2.5
xeq: SINH                      => 6.0502
```

- `model:` 41c, 41cv or 41cx: the model the manual's instructions need (41cv
  unless the manual says otherwise).
- `module: FILE` plugs `calculators/modules/FILE` (port 1, 2 ... in order) on a
  freshly opened calculator; several lines for several modules (the printer
  `82143a.mod`, the card reader `CARD-RDR.MOD` ...).
- `xeq: NAME` keys XEQ ALPHA NAME ALPHA; `alpha: TEXT` keys ALPHA TEXT ALPHA;
  `keys:` presses keys by legend (`ENTER↑` as `ENTER`, `CHS`, `EEX`, `R/S`, `x≷y`,
  `STO`, `RCL`, `shift`, `Σ+` ...) and types numbers digit by digit.
- In `alpha:` and `xeq:` text, `a` to `e`, `%`, `<`, `>` and `$` are keyed as the 41's
  shifted ALPHA keys (shift A to E, G, I, J and P; the back faceplate). Digits key as the
  letters on their keys: for a name starting with a digit use `keys: XEQ ALPHA shift 1 ...`.
- `=> text` compares the display once it is steady (runs of spaces count as one).
  A line without a check waits for the calculator to finish (the CPU asleep).
- SIZE as the manual says, first.
- Use the manual's own values. If the module still shows something else after the
  script has been checked against the page, it is a KNOWN DIFFERENCE: the check
  expects what the module shows, and a comment in the script gives the manual's
  printed value, the independent truth where there is one, and the likely cause.
  Each one is listed under Known differences below.

Run: `build/native-small/np-program-loader-test build/all-calculators --listings pacs/pacs-hp41-applications/<pac>`.

## Known differences

Where a pac's module shows something other than its manual prints. The modules
are HP's own ROMs running on the 41's real microcode, so the likely cause is a
module revision against the manual's edition, not an emulator fault. The check
expects what the module shows.

| Pac, program | Manual prints | Module shows | Note |
|---|---|---|---|
| Math, Solve f(x)=0, example 1 | ROOT IS 3.2134 | ROOT IS 3.2132 | Exact root 3.21336. The solver stops on its own tolerance. Examples 2 and 3 agree with the manual, so no emulator numeric issue is suspected. |
| Financial, MIRR, example | SAFE RATE=? then RISK RATE=? | RISK RATE=? then SAFE RATE=? | The keys (8, then 10) and MIRR=8.34% agree. |
| Math, Complex Operations, example 1 | U=2.500 | U=2.5000 | Misprint in the manual (a digit short). |
| Surveying, Traverse, Inverse and Sideshots (page 27) | AZ=180.000 | AZ=180.0000 | Display format; the numbers agree. |
| Surveying, Traverse, Inverse and Sideshots (page 27) | HD=1018.6000 | HD=1,018.6000 | The manual prints E2=1,018.5986 with a comma on the same page, so the missing comma is its typo. |
| Surveying, Vertical Curves and Grades (page 59) | STA0=1496.0800 | STA0=1,496.0800 | Same: the module prints the thousands comma. |
| Games, Submarine Hunt (page 12) | BOOM, 1.CAN, 4.SCANS, HARD? Y/N after the fourth scan and `.5 ENTER 8.25 A` | ORDERS (the depth charge misses) | Looked into, not chased further. The game's only input is the seed keyed at SEED ? (45.6, as the manual); it is deterministic, and the same keys give the same game on every run. With that seed and no scans the same drop hits, so the scans change the sequence; the manual's sonar echoes (1 or 2 beeps) cannot be read from the display, so whether the module's echoes match the manual's is not checked. Space War's seeded play matches its manual exactly, so the random generator itself agrees. Not an input the scripts can vary: the module may differ from the manual's edition, or the manual's run used scans we cannot see. |
| Games, Space War (pages 24 and 25) | SHIELDS GONE | SHEILDS GONE | A typo in the module ROM. |
| Games, Biorhythms with printer (example 3) | BIRTHDATE:, X <UNITS= 1.> with a down arrow, Y <UNITS= 1.> with a right arrow | The printer text reads BIRTHDATE#, `f`, `r` | The runner's printer-character reading of the colon and the two arrows; the program prints the manual's characters. |
| Aviation, Winds (HCW example) | WIND=273.032 | WIND=273.032? | The manual drops the prompt's question mark; the value agrees. |
| Aviation, Position by One or Two VORs | DIST VOR 12=? and MH=289.? | DIST VOR12=? and MH=289. | Display format; the values agree. |
| Advantage, Polynomial Solutions and Evaluations, example 3 | `5 CHS R/S` for the second value | R/S only returns to the menu; the script keys R/S, then `5 CHS A` | A keystroke the manual leaves out; the printed F<X>=-29.0000 agrees. |
| Advantage, Time Value of Money; Number Conversions | PV=53955.92, FV=4000.00, FA407_ H | PV=53,955.92, FV=4,000.00, F,A407_ H | Display format (thousands comma); the values agree. |
| Clinical, Basic Statistics, example 2 (page 55) | STD ERROR=0.177 | STD ERR=0.177 | The manual prints STD ERR in example 1 (page 54) and STD ERROR in example 2; the module shows STD ERR both times. Misprint in the manual, the numbers agree. |
| Machine Design, Helical Spring Design, example 1 | K=16.16E0 | K=16.67E0 | Misprint in the manual: K = (270-470)/(50-62) = 16.67, and the manual's own LF=78.20 needs 16.67. |
| Machine Design, Helical Spring Design, example 1 | 4.000 (wire diameter recalled with the back arrow) | 4.000 00 | Display format: the ENG display shows the exponent field. The numbers agree. |
| Stress, Section Properties, example 1 | IX=31.25 (PRINCIPAL AXIS list, page 13) | IX=31.25E0 | Display format; the manual's later CENTROID AXIS list prints IX=31.25E0, so the missing E0 is its typo. |
| Stress, Beams (pages 22-24) | y=, XINC? / X INC=? | Y=, X INC? | Display format (the 41 shows y as Y); the values agree. |
| Real Estate, Compound Interest `$` (and Price/Yield, APR, Annuity examples) | Gold C shows END after one press | Gold C toggles flag 0; a fresh calculator shows BEGIN after one press | The manual assumes flag 0 set at the start; the scripts press C twice to reach END. The values agree. |
| Real Estate, The Rent or Buy Decision | YLD=18.63, $GAIN=4,119.73, VAL=74,267.31, $ APPREC=6.89, B-E RENT=390.75 | YLD=23.33, $GAIN=5,878.34, VAL=72,396.45, % APPREC=5.54, B-E RENT=207.67 | PMT, VAL=78,650.00, COMM, RBAL and NCPR agree. The page 72 formula gives about 23.3 percent yield, as the module; likely a module revision against the manual's edition. |
| Real Estate, Income Property Analysis (printer) | INIT INV:35,900.00, +ΣCAP IMP:8,799.90, YEAR : 1 | printer text reads INIT INV#35#900.00, +zCAP IMP#8#799.90, (graphics) | The runner's printer-character reading of colon, comma, sigma and the double-width lines; all numbers agree. |
| Navigation, Great-Circle Position, Rhumb-Line Position, Great-Circle Plotting, Dead Reckoning (pages 13, 16, 18-23, 24) | e.g. L2=33:22:22N LO2=119:39:57W; DRL=33:13:45N | LO2=119:39:58W; DRL=33:13:46N | The printed seconds are one lower in many places. Independent formulas give 57.93 and 45.52 seconds, so the module rounds and the manual truncates. The module also asks for e= (eccentricity) first in GCPLOT, GCPLAN and DR, which the manual does not list. |
| Navigation, Sight Reduction (page 27) | SUN a=4.1 A, ZN=171.4 | SUN a=4.2 A, ZN=171.3 | The same with the manual's DR (33:13:45N 119:37:13W) keyed. Likely a module revision (almanac values). |
| Navigation, Perpetual Almanac (page 29) | Mars GHA=101:19:49 DEC=14:55:26N; Jupiter GHA=100:00:11 DEC=11:23:25N | Mars GHA=101:19:55 DEC=14:55:51N; Jupiter GHA=100:00:41 DEC=11:23:32N | Regulus agrees to a second. Differences of up to 30 arc-seconds, inside the stated planet accuracy of 2 to 3 arc-minutes; likely a module revision of the planet series. |
| Navigation, Almanac Interpolater (page 32) | PLANET a=1.4 A (away) | a=1.4 T (toward) | Hc computed from the keyed values is 66 deg 50.0', Ho about 66 deg 51.5', so Ho > Hc: toward. The manual's A is a misprint. |
| Navigation, Astronomical Coordinate Conversion, example 2 (page 44) | keys 23.44184 STO 29, Z=-0.38667203, Y=-0.89175030 | Z=-0.38667134, Y=-0.89175060 | The key line is a digit short: the manual prints 23.44188400 and its text gives 23.441884. Keyed with 23.441884 the module agrees with the manual. |
| Structural, Section Properties, example 1 (page 14) | IX=31.25 | IX=31.25E0 | Display format; the manual drops the exponent here, and prints E0 on the neighbouring lines. |
| Structural, Reinforced Concrete Beams, example 3 (page 64) | A1=1.54 | A2=1.54 | Misprint in the manual: the second output is the compression steel area (as in example 2, A1=3.97 then A2=1.81). |
| Structural, Reinforced Concrete Columns, example 2 (page 70) | AREAS 1N=? | AREAS 1..N=? | Display format; the module shows the same prompt as in example 1. |
| Structural, Beams, example 3 (printer, page 26) | XINC? / X INC=? | X INC? | Display format (prompt spacing); the keys and values agree. |
| Thermal, Equations of State, example 1 (page 20) | SELECT KEY menu PVMT | P V N T | The manual's example is on a mole basis (M WT=1), where the module prompts N (N=?) and labels the menu with N; the manual's own prompts show N=? too. Misprint in the manual. |
| Thermal, Polytropic Processes (page 24) | T1 = 291.49 K | 291.48 | (65 + 459.67)/1.8 = 291.4833, so the module is right; the manual's value is misprinted or rounded from a different constant. The following 731.62 and 857.25 agree. |
| Thermal, Energy Equation, example 1 (page 37) | PWRIN=0.56HP | PWRIN=0.56 HP | Display format (a space before the unit); the value agrees. |
| Petroleum, Oil Isothermal Compressibility, Oil Formation Volume Factor, Oil Viscosity, Gas-Oil Ratio, Bubble Point Pressure, Two-Phase FVF, Total Isothermal Compressibility | Program PBP, subroutine CPBP, prompt PBP= | Program and label Pb, subroutine CPb, prompt Pb= | The module's catalog (CAT 2) lists Pb and CPb; probably a module revision against the manual's edition (Rev. C). The values agree. |
| Petroleum, Gas Viscosity (example 2), Gas Properties From Composition (example 1 and 2), Oil/Gas-Oil/Bubble Point/Two-Phase examples | Numbers without a thousands separator (3673.9872, 1013.0920, 1641.5439 ...) | 3,673.9872, 1,013.0920, 1,641.5439 ... | Display format; the values agree. |
| Petroleum, Total Isothermal Compressibility, example 1 | %SG=12.0000E0 | %SG=12.000E0 | The 12-character display; the value agrees. |
| Petroleum, General Purpose Subroutines, program ZBU (printer) | P=1000.0000 PSI, P=1500.0000 PSI, P=2000.0000 PSI | The printer text reads P=1#000.0000 PSI ... | The runner's printer-character reading of the thousands comma; all numbers agree. |
