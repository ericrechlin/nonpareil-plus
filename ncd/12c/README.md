# HP-12C firmware

Any 12C skin or face runs either of these (`native/firmware.h`).
`tools/prepare_models.py` builds each into its own NCD beside `12c.ncd`.

| Firmware | NCD | Built from |
| --- | --- | --- |
| 12C (original) | `12c.ncd` | `12c.rom` |
| 12C improved | `12c-improved.ncd` | `12c.rom` + `12c-improved.asm` (assembled by `uasm`) |

## 12C improved

CLx works as backspace while a number is typed, and the number being typed is shown as
on the 11C, 15C and 16C: no decimal mark until the point key is pressed. Everything else
is the original 12C's.

**This firmware is our own, independent implementation of the behaviour the guide
documents.** It is written from the guide's tables and checklist and from the original
ROM's own behaviour. None of the multi-firmware's code is in it.

### What the multi-firmware contains (and what it does not)

- **Files** (sha256 in `SHA256SUMS`): `hp12cmulti.zip`
  `6c368211…`; in it `HP12c-Multi-pool206-EntryDisp-F2F2-TEST.bin` (114688 bytes, MD5
  `29b8e88bb7b24ce6acae1351c1d99f59`, the MD5 the guide gives, SHA-256
  `1c77941ef7138c4e96edc4deb63cce3ef6268326ef06414932885aa62b6c2666`) and its guide
  `HP12C-CE-Multi-F2F2-entry-display-TEST-guide.pdf` (J. González Divassón, 17 Nov 2026;
  SHA-256 `e1230e5a…`).
- **Layout of the image** (found by matching words of our ROMs): the 12C ROM is 6144
  16-bit little-endian Nut words at file offset 0x180, the 15C ROM (its 15.2 mode: 18
  words differ from `15c.rom`) at 0x3180, the 16C ROM at 0x16c00. There is one copy of
  each. Everything else is ARM code and data.
- **The 12C-mode ROM differs from our `12c.rom` in seven words, and none of them
  implements either feature:**

  | Nut address | Original | Multi | What it is |
  | --- | --- | --- | --- |
  | 07f5 | 3cc `? kb` | 1dc | `? kb` after `clr kb` in a keyboard loop, for the CE's hardware (the same change `ncd/15c/README.md` lists at 3390 and keeps stock) |
  | 0d99 | 210 `lc 8` | 018 | the CE's pause opcode in place of a `lc 8` delay loop (like 15C 0d7b, 13ba) |
  | 0ed6, 0ee3, 0f14, 0f2d | `? a#0 x`, `? a#c w`, `? a#0 w`, `? a#c x` | `a=0 x`, `a=c w`, `a=0 w`, `a=c x` | the ROM-checksum routine of the ON/x self-test (the `cxisa` sum loop at 0ec8-0f35 and its compares): each compare becomes an assignment, so the self-test passes on the ARM (the guide: "Self-test: ChE--F2F2h") |
  | 17ff | 000 | 280 | the checksum word |

  Run in our emulator, these seven words behave exactly as the stock 12C for every row
  of the guide: 1 2 3 shows `123.`, CLx clears X. So the entry display and the
  backspace are in the ARM (Thumb) code that emulates the chip, not in the Nut words,
  and there is nothing in the image to copy into a Nut ROM. The seven words are CE
  hardware and checksum words and were not taken.
- **The ARM code was not read** to write this firmware: the guide was specific enough.
  The one place it is loose is the checklist's "→ -12." for `1 2 CHS` against its table's
  "-12"; the full stop there ends the sentence (the same as "→ 12 -03."), so the table's
  "-12" is what the tests expect.

### How it works (Nut addresses; `12c-improved.asm`)

State the original ROM keeps, found by running it: S7 = a number is being typed, S6 =
its point was typed, S8 = EEX was pressed, S0 = program mode; P = 12 when idle, 11 after
f, 5 after g, 9 after STO, 10 after RCL (so a pending prefix is never "typing"); the
entry register (RAM register 4) holds nibble 13 = integer digits - 1, nibbles 12..3 the
digits (unused ones f), and once EEX is pressed nibbles 5..3 the exponent (sign, tens,
units); the entry display routine at 168d takes it in A.

Four words of the original are replaced (two golongs), and the extension code sits in a
new ROM chip at 0x2000-0x2117 (the original ROM is full, as in `16c-extended`):

- **0x010b-0x010c** (the CLx key's entry, was `? pt= 11 ; ?nc goto 011f`) → `golong clx`
  (2000). `clx` leaves f/g/STO/RCL, program mode and anything not being typed to the
  original code (`orig`, 206d, which is the two replaced words, then 010d). While a
  number is typed with nothing pending:
  - mantissa, no point typed: the last digit becomes f and the integer-digit count drops
    by one (2017-2022); with one digit left it is the original CLx (X := 0, stack lift off);
  - point typed (`pointed`, 201f): the last fraction digit is deleted if there is one
    (nibble 11-e is not f); otherwise the point goes (`delpt`, 2042: S6 cleared), except that a
    lone 0 (what a leading point types) is cleared as before;
  - after EEX (`expo`, 2045): the exponent digits shift right (45 → 04 → 00), then the
    minus sign goes, then EEX goes (S8 cleared; nibbles 5..3 are digits again);
  and ends at `golong 004c` (`done`, 206a), where a digit key ends: A holds the new entry
  register, and the display routine does the rest.
- **0x17c3-0x17c4** (the end of the entry display, was `c=reg 4 ; bc ex w`) → `golong
  dispx` (207e). While S7 is set and S6 clear, `dispx` clears the radix mark of display
  cell 1+e (e = reg 4's nibble 13): the `h` bit, and the comma's tail `i` bit, in display
  register 9 (cells 1-5) or 10 (6-10) (`cell0`-`cell9`, 20a5-2112). It runs where A and C are
  dead and B is what the callers use, and it counts with the active pointer only (the
  callers' `g=c` reads C at P, and P holds the idle/wake state that 0x000b tests: a first
  version that overwrote it hung the calculator). Grouping marks stay.
- **0x17ff** = 157: the checksum word, so the chip sums to 1 and ON/x passes
  (`tools/voyager_rom.py checksum 12c.rom <patch words>`).

### Choices the guide does not make

- A lone 0 left after deleting back to a typed point (`.` then CLx) clears X as before
  rather than deleting the point; `1 .` then CLx deletes the point, as the guide says.
- Program mode, a running program and SST are the original's: CLx is stored as step 35,
  and a program's own CLx is the normal one (tested through SST).
- Ten mantissa digits plus EEX is not a case the guide covers; EEX overwrites digit
  nibbles 5..3 as the original does, and removing EEX writes f there.

### Tests

`voyager-12c-improved` (`tests/voyager_12c_improved.c`): every row of the guide's
checklist in its order (entry display including grouping, comma setting, programs that
stop mid-number, SST; CLx backspace for digits, the point, negative numbers, EEX, the
stack-lift rows, STO/RCL pending, program mode), the radix mark in all ten display cells
in both radix settings, and the same keys on the original firmware where the guide
says "unchanged" (g CLx, f CLx, finished numbers, the financial keys). Also
`voyager-selftest` (ON/x on the new firmware) and `voyager-firmware` (the menu).
