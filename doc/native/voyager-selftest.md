# Voyager self-test (ON/×)

Holding ON and pressing × runs the Voyager power-on self-test. A calculator that
passes shows `-8,8,8,8,8,8,8,8,8,8,` with every annunciator. Before this fix the
HP-15C showed **Error 9** in Nonpareil. Upstream Nonpareil has shown the same
result since October 2022.

| Model | Result | Why |
|---|---|---|
| 10C, 11C, 12C, 16C | pass | |
| 15C | pass (was Error 9) | emulation of the second R2D2 chip, fixed here |
| 15C-192 | pass (was Error 9) | the memory-size patches (`ncd/15c/15c-192.patch`) left checksums 0x2c0 and 0x3b9; checksum words added in unused locations (`ncd/15c/15c-192-checksum.patch`) |
| 16C Extended | pass (was Error 9) | the B7B7 port changes 64 words and left 0x39b; a checksum word added in an unused location (`ncd/16c-extended/16c-extended-checksum.patch`) |

## What was wrong

**The ROM image was not the cause.** Every stock Voyager ROM chip, including both
6K chips of the 15C, has a 10-bit end-around-carry checksum of 0x001. The
self-test's own ROM check passes.

**The RAM test of the 15C's second chip failed.**
- The 15C has two R2D2 chips. The second one (1LH1-0302) has no LCD driver bonded
  out, but its display registers 9 and A (addresses 0x19 and 0x1a) are still on
  the bus.
- After testing chip 0, the self-test sets status bit 10 and walks chip 1:
  0x1a, 0x19, 0x17–0x10, 0xdf–0xc0. It passes a 0x55… pattern, and then a 0xaa…
  pattern, through each register.
- After 0x19 it corrects the expected value by −0x2a on the 0x55 pass and +0x2a
  on the 0xaa pass (ROM 0x17c2–0x17cb). That is exactly what happens when the
  low six bits of those registers read back as the **complement of bit 7**:
  - …555 reads back as …57f (+0x2a).
  - …aaa reads back as …a80 (−0x2a).
- Nonpareil read those bits as zero for every R2D2 chip, so …555 came back as
  …540, the corrected value did not match, and the test reported Error 9.

Upstream commit b1315e70 (Eric Smith, October 2022) changed these bits from
"complement of bit 7" to "zero", because the complement made the ON/÷ display
test look wrong. That test only uses the chip with the LCD.

## Fix

`src/voyager_lcd.c` keeps "low six bits read as zero" for the chip with the LCD.
On an R2D2 without an LCD (index > 0, only the 15C's second chip), registers 9 and
A read back the low six bits as a **copy of bit 6** (not the complement of bit 7, see
below). The ON/÷ display test
produces the same segment sequence as before on the 11C and 15C. No other model
has a second R2D2.

Why bit 6 and not "not bit 7": both self-test patterns have bit 6 = not bit 7, so
they cannot tell the two apart. The ROM itself can: register 0x1a bit 7 is the Complex
mode "keep imaginary X" flag (set by CLx and ←, ROM 06072), and RCL or digit entry with
stack lift disabled (ROM 02216) zero the imaginary X register only when nibble 1 of 0x1a
reads 0. "Not bit 7" makes nibble 1 never 0, so ENTER RCL n kept the old imaginary part,
against the HP-15C Owner's Handbook sec. 11 ("Stack Lift in Complex Mode", p. 124). The
bit-6 copy gives 0x55 → 0x7f and 0xaa → 0x80 as the self-test needs, and nibble 1 reads 0
when bits 7 and 6 are 0. The hardware cause is not known; this is the simplest read-back
consistent with both ROM uses. Test: `complex-recall-15c` (`tests/complex_recall15.c`).

Test: `voyager-selftest` (CTest, `tests/voyager_selftest.c`) runs ON/× on all
seven Voyager models through the core. Every one must pass. The test fails on the
15C without the fix, and on the 15C-192 and 16C Extended without their checksum
words.

## The modified ROMs' checksum words

The self-test sums each 6K ROM chip (0x0000–0x17ff; the 15C's second chip
0x2000–0x37ff) with a 10-bit end-around carry and requires 0x001. The
two modified ROMs are to pass. Each chip gets one word, in a location proved unused,
set to the only value that brings the chip to 0x001. The original images stay
unchanged; the words are a separate object file layered after them.

| Model | Word | Old → new | Why it is unused |
| --- | --- | --- | --- |
| 15C-192 | 0x07ff | 000 → 140 | stock free space at the end of a page, after an unconditional RTN at 0x07fd |
| 15C-192 | 0x37ff | 000 → 047 | left free by the patch authors after their MEM display routine (0x37f3–0x37fc, ending in RTN) |
| 16C Extended | 0x006f | 000 → 065 | HP's free word after POWOFF and its NOP (0x006c–0x006d); wake restarts at 0x0000 |

How unused was shown:
- **Statically:** the word before each one is an unconditional transfer, and a
  sweep of every instruction in the ROM finds no branch, call or jump to any of
  them.
- **Dynamically:** a coverage trace was taken with the instrumented core, across
  the self-test, the whole fast test suite (1195 tests, 48 processes on each
  model) and the 15C handbook example run on the 15C-192. None of the words is
  ever executed. The only data read of any of them is by the self-test's checksum
  loop (CXISA at 0x174e on the 15C-192, 0x14de on the 16C Extended).

Each patch file records the original image's SHA-256, the words, their old and
new values and this reasoning.
