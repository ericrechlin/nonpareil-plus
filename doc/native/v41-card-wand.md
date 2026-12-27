# HP-41 card reader and wand

The HP-41C, CV and CX run the 82104A card reader and 82153A wand ROMs in
`CARD-RDR.MOD` and `WAND.MOD`. The card reader has a fixed page E in port 4.
The wand can occupy any free port. They work together.

## Scanning

Plug in **HP 82153A Barcode Wand** under Modules and open **HP-41 Wand**.
Choose a key once to scan it. Try **3**, **0**, **STO**, **0**, **0**,
then **SIN** in degrees mode. The display shows 0.5 and R00 still holds 30.
Use the search field to narrow the tree. The same field accepts data for
**Scan number**, **Scan text** (replace ALPHA) and **Append text**.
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
