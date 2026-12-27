# HP-41 card reader and wand

The HP-41C, CV and CX run the 82104A card reader and 82153A wand ROMs in
`CARD-RDR.MOD` and `WAND.MOD`. The card reader has a fixed page E in port 4.
The wand can occupy any free port. They work together.

## Scanning

Plug in **HP 82153A Barcode Wand** under Modules and open **Wand**.
On the web, use the pen beside Modules. On Android, use the side panel
or open **HP-41 → Wand** for a full page. Only the side panel repeats
the calculator display.
The offline Lite pages have no wand.
Choose a key once to scan it. Try **3**, **0**, **STO**, **0**, **0**,
then **SIN** in degrees mode. The display shows 0.5 and R00 still holds 30.

Type in **Search, or type your own data** to narrow the tree. Click a
match once to scan it. To scan the entry itself, use the choices under
**Scan what you typed as** (on a narrow Android screen, tap **Scan as…**).
**Number** becomes available for a complete number such as `-2.25E-3`.
Only **Number** ignores spaces at the start and end of the entry.
**ALPHA text** replaces the ALPHA register and **Append to ALPHA** adds
the text at the end. Clear the field to hide these choices and return
to the full list.

Scan data when the wand ROM asks for it with WNDDTA or WNDDTX, or send
a row directly. The calculator displays the ROM's own prompts and errors.

The paper keyboard has numbers, characters, CAT 3 functions and
non-programmable keys. CAT 1 lists XEQ and GTO for the global labels in
program memory. In PRGM mode the ROM enters XEQ as a program instruction.
CAT 2 reads the active pages of installed modules. If two modules share
an XROM number and function, the unavailable entry is dimmed and names
the page that takes precedence. A scan checks the page, bank, module
identity and function against the live catalog again.

Removing the wand closes its window. Reinstalling it makes the command
available again. An unsubmitted entry remains available when the window
is reopened in the same session.

## Constants

Open **Constants** or search for a name, unit, value or group. In normal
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
the module catalog, power and state transitions. The duplicate XROM case
uses COUNTRIES and the card reader. The card checks also run 7CLREG and
7DSP2, exercise the ROM waits with no input, and reopen both modules from
a native state and a V41 LOD export. For HEP-MEM and HEP-2MEM see
[HEPAX memory](v41-hepax-memory.md).
