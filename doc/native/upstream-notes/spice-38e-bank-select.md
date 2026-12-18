# HP-38E gets financial results wrong (note for upstream Nonpareil)

For Eric Smith's Nonpareil. Draft only; not sent.

## Symptom

The emulated HP-38E fails where the HP-38C, and the 37E (same CPU ROM), give the right answers:
- `3 n 100 PV 40 CHS PMT i` shows **Error 3**; the 38C and 37E show 9.70.
- `g ŷ,r` returns 0.00.
- The first key after an IRR is ignored, for example the `f NPV` that follows it.
- A running program that executes `f √x` leaves `RCL i` (and other registers) wrong. The program `4, √x, 5,
  RCL i, R/S` with i = 0.1 shows 0.00.

HP's 38E application books need all of these: 19 of their 403 published example checks fail. The 38E's own
ROM self-test (STO ENTER↑) passes, and our image equals the historical `ncd/38e/38e.rom` word for word,
CPU ROM included. So the ROM is intact, and the fault is in how it is executed. This is upstream's
`src/proc_woodstock.c` as of cb0ac783.

## Cause: where the bank select lives

The 38E pairs the 37E's CPU (ACT 1820-2122, a part with no bank switching of its own) with a ROM at
@02000-@03777 that has two banks. Nonpareil keeps a single global bank flip-flop that only `bank toggle`
changes. The 38E firmware, however, leaves bank 1 by jumping or returning into code outside the banked ROM,
and expects bank 0 when it comes back:
- **i solve.** A bank-0 routine calls @02676. That routine goes through `delayed rom` to @03070, toggles to
  bank 1, runs bank-1 code, and ends with `delayed rom @01; go to L00520`, a tail call into the CPU ROM. The
  CPU ROM's `return` (@00545) then pops the bank-0 caller's address (@02724) while the flip-flop still says
  bank 1. The bank-1 code at @02724 runs, and the iteration fails with Error 3.
- **The key after IRR.** IRR ends in bank-1 code at @03263 with `delayed rom @00; go to 00020`, into the
  CPU ROM's end-of-operation code. The idle loop and the next keypress's dispatch (`keys -> rom address`
  at @04002) then run with bank 1. The dispatch's `bank toggle` at @03010 is written for bank 0, so it goes
  to bank 0 instead, the wrong one, and the key is lost. The next key works, because the toggle has put the
  flip-flop back.
- **√x in a program, and ŷ,r** take the same kind of path. In the √x case, bank-1 code writes registers 1
  and 5 of data block 0, which on the 38E are i and a user register.

On every such path, the code that runs next expects bank 0 as soon as execution has left @02000-@03777.
That is what happens if the bank select belongs to the banked ROM chip and is back at bank 0 whenever code
outside it runs.

## Fix applied in Nonpareil-native

There is a new Woodstock arch variant, `AV_BANK_SELECT_IN_ROM` (0x20), which the 38E's `.ncd` sets
(`arch_variant="32"`):

```c
  act_reg->prev_pc = act_reg->pc;
  if ((act_reg->arch_variant & AV_BANK_SELECT_IN_ROM) &&
      ((act_reg->pc < 02000) || (act_reg->pc >= 04000)))
    act_reg->bank = 0;
```

The 34C and 38C are left unchanged. Their CPU (1820-2162) keeps the bank, and their firmware relies on
that. The 34C runs bank-1 code above @04000 and dispatches keys in bank 1. Applying this rule to the 34C
breaks it completely: its label search finds nothing. An alternative we tried, restoring the caller's bank
on `return`, fixes the first three paths but not the key after IRR (that path has no return). Clearing the
bank on every `delayed rom`, or at `keys -> rom address`, breaks the 38E or the 34C.

Also corrected: `38e.asm`'s header said "uses 1820-2162 CPU ROM", and the template's ACT part number said
1820-2162-A. The 38E is assembled against `1820-2122.inc` (against 2162's it has undefined symbols) and
loads `1820-2122.obj`.

## Results

| | Before | After |
| --- | --- | --- |
| `3 n 100 PV 40 CHS PMT i` | Error 3 | 9.70 (38C: 9.70) |
| `f CLx 1 ENTER 1 f Σ+ 3 ENTER 2 f Σ+ 5 ENTER 3 f Σ+ 4 g ŷ,r` | 0.00 | 2.50 (38C: 2.50) |
| `f NPV` right after IRR | ignored | 0.000000001 (38C: the same) |
| program `4 √x 5 RCL i R/S`, i = 0.1 | 0.00 | 0.10 (38C: 0.10) |
| 38E application books, published examples | 384/403 | 403/403 |
| 38E ROM self-test | passes | passes |
| 34C, 38C, 37E, 33C | | unchanged (full test suite) |

Nonpareil-native's test is `np-program-loader-test --spice-38e` (CTest `program-loader-spice-38e`): the four
cases above, all failing before.

**Related:** the emulated 38C and 34C (and the 32E) failed their own STO ENTER↑ self-test with Error 9. That
had a separate cause, the assembler's `.check` word for the 1820-2162 CPU ROM (uasm-check-crc.md), and is
fixed.
