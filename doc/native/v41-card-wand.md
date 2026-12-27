# HP-41 card reader and wand

The HP-41C, CV and CX run the 82104A card reader and 82153A wand ROMs in
`CARD-RDR.MOD` and `WAND.MOD`. The card reader has a fixed page E in port 4.
The wand can occupy any free port. They work together.

## Scanning

Choose **HP 82153A Barcode Wand** and plug it into a free port.
The command appears only while the module is installed.

- **Windows, Linux and macOS.** Install the module under **Tools → HP-41 Modules**.
  Open **Tools → 82153A Barcode Wand...**.
- **Web.** Open **Modules**, select the module and port and click **Plug in**.
  Click the **Wand...** pen button next to Modules.
- **Android.** Install the module under **HP-41 → HP-41 modules**. Choose
  **HP-41 → Wand...**. With the side pane open, the Wand tab repeats the
  calculator display. With the pane closed, the full page starts with the
  search field. Tap **Show calculator** to return to the calculator.

Nonpareil-Lite has no Wand tool.

All sections start closed. Open **My programs** (CAT 1) for XEQ and GTO
entries for each global label in memory. An empty calculator shows
“No programs in memory”. If your programs have only local labels or none
at all, it shows “No global labels in memory”. Key in a global label,
load a program, read a program card or delete a program and the open
list updates. In PRGM mode the ROM enters XEQ as a program instruction.

**Module functions** (CAT 2) lists functions on the active pages of
installed modules. If two modules share an XROM number and function,
the unavailable entry is dimmed and names the page that takes precedence.
A scan checks the page, bank, module identity and function against the live
catalog again. **Functions** (CAT 3) lists built-in functions. Numbers,
characters, non-programmable keys and constants follow.

**Characters** uses the HP 82143A printer symbols. Characters the HP-41
can show come first. At the end, **LCD star** means all 14 segments
light up, and **LCD figure** means a small stick figure or part of one.
For example, 001 prints as × and displays as a figure. 002 prints as
x̄ and displays as a star. ALPHA holds the original byte for both.

Two character keys edit ALPHA. **Backspace** (000) removes the last
character. **Append** (127) keeps the text so you can add to it. Neither
key enters a literal character.

Click or tap a key once to scan it. The confirmation disappears after
a few seconds. An error stays until your next action. Neither moves the list.
With the calculator in degrees mode,
try **3**, **0**, **STO**, **0**, **0**, then **SIN**. The display shows
0.5 and R00 still holds 30.

Type in **Search, or type your own data** to filter the list. One or two
characters match only the text on each line, including its details.
For example, **Y** finds the Y character without listing the digits.
From three characters on, search also checks section and module headings
and alternate spellings. Try **num** for **Numbers and keys**.
Each edit starts at the first match. Clear the field to return to your previous
place in the full list. Click or tap a match to scan it.

To scan what you typed, choose one of the buttons that appear when you
type. On a small Android screen, tap **Scan as…** to see the choices.

- **Number** sends a complete number such as `-2.25E-3` to X. This choice
  stays disabled until the number is valid. It ignores spaces at either end.
- **ALPHA text** replaces the contents of the ALPHA register.
- **Append to ALPHA** adds the text to the end of the register.

Both ALPHA choices keep spaces at either end. A text scan can contain up
to 14 calculator characters.

Scan data when the wand ROM asks for it with WNDDTA or WNDDTX, or send
a row directly. The calculator displays the ROM's own prompts and errors.

Removing the wand closes its window. Reinstalling it makes the command
available again. An unsubmitted entry remains available when the window
is reopened in the same session.

## Constants

Open **Constants** for physical constants (CODATA 2022), unit conversion
factors, mathematical constants and atomic weights (IUPAC 2024).
You can search by name, unit, value or group. In normal
Run mode one click sends a numeric data row to X. For a conversion, enter
the original amount, choose the factor, then multiply. For example,
**Foot** shows 0.3048 m/ft. Multiply 5 by this factor to get 1.524 m.
Values use at most ten significant digits and exponents from −99 to 99.
The table uses 1 for dimensionless quantities. The tree leaves their units
blank. Search for “unitless” to find them. A search for “mol^-1” or “mol⁻¹”
finds the same values even when the display font lacks superscripts.

Each row of `native/hp41_constants.inc` gives the source, name, unit,
reference value and number scanned. Decimal rounding is to nearest,
with ties away from zero. The unit conversions use exact definitions,
even when the last digit cannot fit in X. The psi conversion is a
nonterminating decimal.
The HP-41 precision says nothing about measurement uncertainty.

Standard gravity g, the gravitational constant G, the molar gas constant R
and standard atmosphere (atm) are listed by name. The labels use nmi for
nautical mile (no agreed international symbol), mph for mi/h, cal_th for
the thermochemical calorie, kW h for kilowatt hour and deg for degrees (°).
Multiply by 1.09728 to convert ft/s to km/h. The Pa/psi factor
(UK1985_CODATA22_SP811) is 0.45359237 × 9.80665 / 0.0254², using
the avoirdupois pound, standard gravity and the international inch.

| Source | Primary table and local filename |
| --- | --- |
| CODATA22 | [NIST, 2022 CODATA adjustment](https://physics.nist.gov/cuu/Constants/Table/allascii.txt) · `codata.txt` |
| SP811 | [NIST SP 811, Appendix B.8](https://www.nist.gov/pml/special-publication-811/nist-guide-si-appendix-b-conversion-factors/nist-guide-si-appendix-b8) · `units.html` |
| UK1985 | [Weights and Measures Act 1985, Schedule 1](https://www.legislation.gov.uk/ukpga/1985/72/schedule/1/data.xml) · `weights.xml` |
| CFR27 | [27 CFR §19.1, gallon](https://www.govinfo.gov/content/pkg/CFR-2024-title27-vol1/xml/CFR-2024-title27-vol1-sec19-1.xml) · `gallon.xml` |
| DLMF | [NIST Digital Library of Mathematical Functions §3.12](https://dlmf.nist.gov/3.12) · `math.html` |
| CIAAW24 | [IUPAC CIAAW, Standard Atomic Weights 2024](https://ciaaw.org/atomic-weights.htm) · `atomic-weights.html` |
| ABRIDGED24 | [IUPAC CIAAW, Abridged Standard Atomic Weights 2024](https://ciaaw.org/abridged-atomic-weights.htm) · `abridged.html` |

Standard Atomic Weights 2024 and Abridged Standard Atomic Weights 2024
© CIAAW 2024. Contains public sector information licensed under the
[Open Government Licence v3.0](https://www.nationalarchives.gov.uk/doc/open-government-licence/version/3/).

The atomic weights cover all 84 elements with standard values in this
edition. For each of the 14 published intervals the entry marked
“conventional” uses the representative value from the abridged table.
It can differ from the interval midpoint and from actual samples.
Other entries use the full table's single value.

For CODATA entries ending in an ellipsis the comparison script evaluates
the defining equations using exact SI constants, checking the published
prefix as well. The US liquid gallon is 231 cubic inches. The ounce is
one sixteenth of an avoirdupois pound. DLMF provides pi, e and Euler's
constant. SQRT and LOG use the defining square roots and logarithms,
including (1 + √5)/2 for the golden ratio. Nonterminating derived values
keep 15 significant digits before calculator rounding.

Run `python3 tests/test_wand_constants.py` for format, range and rounding.
Save the seven linked tables under the filenames above in one directory,
then run `python3 -I tools/check_wand_sources.py DIRECTORY` to compare the
reference values. Neither check downloads data. The HP-41CV test also
scans each entry with the original ROM and compares the packed X register.

## Data path

`native/hp41_wand.c` builds one row of up to 16 bytes, excluding the
physical start and stop bars. It follows HP's
[Creating Your Own HP-41 Bar Code](https://literature.hpcalc.org/items/354),
pp. 8–12, 43–44 and 50–54, the
[Paper Keyboard](https://literature.hpcalc.org/items/2229) and the
[Wand Owner's Manual](https://literature.hpcalc.org/items/412).

| Row | Encoding |
| --- | --- |
| Numeric keypad | One byte with the digit or key and its mirror image |
| Other paper keys and XROM | Two bytes including a four-bit end-around carry checksum |
| Direct execution | Type 4 with opcode and optional argument bytes, including XEQ and GTO names |
| Numeric data | Type 6 with up to 29 packed digits, signs, decimal point and exponent marker |
| ALPHA data | Types 7 and 8 with up to 14 calculator character bytes |

For the two character sets, see the printer table in *Creating Your Own
HP-41 Bar Code*, p. 54, and the display table in the [HP 82180A
Extended Functions manual](https://literature.hpcalc.org/items/461), p. 14.

The longer rows start with an eight-bit end-around carry checksum.
`src/proc_nut.c` asserts the wand data flag, wakes the Nut and returns one
byte per read at peripheral address 0xFE. The last read drops the flag.
The ROM handles decoding and execution. A second scan while bytes are
pending leaves the first row intact. The scanner holds no queue of future
actions. Physical optics and multi-row program sheet input are outside
this paper keyboard.

The scan buffer lives in the running simulator. The state file has the
same chips and register layout as before. Saving clears the transient
data-ready bit only in the saved copy. Restoring resumes the CPU and ROM
with any unread bytes discarded. An empty 0xFE and the unequipped card
reader peripheral 0xFC return zero. Card transfers use the separate
card tools.

## Checks

The `hp41-checks` cases in `tests/v41_card_wand.c` use the original module
files. They exercise key and data scans, a bad checksum, program labels,
the module catalog, power and state transitions. The character test scans
all 128 keys and checks the ALPHA register and the display notes. The duplicate XROM case
uses COUNTRIES and the card reader. The card checks also run 7CLREG and
7DSP2, exercise the ROM waits with no input, and reopen both modules from
a native state and a V41 LOD export. For HEP-MEM and HEP-2MEM see
[HEPAX memory](v41-hepax-memory.md).
