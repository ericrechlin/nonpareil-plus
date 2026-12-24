# Nut CPU conformance with V41 R9I–R9O fixes

This is based on the card-reader/wand change ([v41-card-wand](v41-card-wand.md)).
`np-v41-cpu-conformance-test` (CTest `v41-cpu-conformance-41c`/`-41cv`/`-41cx`)
writes hand-assembled MCODE into a writable QROM page (page C, bank 1, created
with `sim_create_page`). It sets CPU registers through the register API and
single-steps headlessly. No V41, GUI or clipboard is involved.

**Reference.** V41 R9O source `HP41Kernel.cpp`, from V41R9O-Source.zip (SHA-256
`36cf4d72…8abb8f2a`, read statically), and the R9I–R9O release notes in
its `Help.txt`. There is no independent hardware measurement. Adopted changes are
justified by **V41 parity** and by the V41
author's own description of each fix. Where V41's code goes beyond what its
release notes describe, the behaviour was not adopted, as recorded below.

## Results

Against the core before these fixes, the same test has 9 failing checks.

| V41 release note | V41 R9O semantics | Nonpareil before | Action | Test result after |
| --- | --- | --- | --- | --- |
| **9L** DEC-mode `A=A-B`, `A=A-1`, `A=A-C`, `C=A-C`, `C=C-1`, `?A<C`, `?A<B` with a hex nibble result A–F | `Subtractor()`: per nibble `r=n1-n2-borrow`. If `r<0`, add 10 and borrow. Otherwise, if `r≥10`, subtract 6 and set `BASECY`. Final carry = borrow OR the last nibble's `BASECY`. | Shared `digit_add_sub` kept the raw hex nibble (e.g. A−0 = A) with no carry. **All 7 divergent vectors failed.** | **Fixed** in `src/proc_nut.c` `nut_reg_sub`, used only by these seven Nut ops. Adders, `C=-C`, `C=-C-1`, HEX mode and other CPU families are unchanged. | PASS: 10 vectors, including 3 ordinary BCD controls |
| **9O** GSUBNC/GSUBC to an address holding 000 | The call is executed (push, jump). The NOP at the target then executes as RTN. | Pushed and popped inside the call instruction. The target NOP was never executed, so traces, breakpoints and cycle counts skipped it. | **Fixed:** a persisted one-instruction flag `xq_nop_return` makes the target's `000` execute as RTN. It is cleared by any other instruction and by reset. | PASS (`pc`=target, then the return address; the stack is restored) |
| **9L** GOLNC/GOLC to 000 | Ordinary jump, never RTN | Already correct | Test only | PASS |
| **9O** class 3 relative jump, offset 0 | Stays at the same address | Already correct (`pc+offset-1` after fetch) | Test only | PASS (JNC/JC +0, taken and not taken) |
| **9I** POWOFF must be followed by NOP | POWOFF fetches the next word. If it is `000` the CPU sleeps with PC=0; otherwise the word is consumed and not executed, and the CPU does not sleep. | Slept immediately and ignored the next word | **Fixed** in `op_powoff` | PASS (with NOP: asleep, PC=0; with `A=0 W`: awake, PC skips it, A unchanged) |
| **9M** reading an unequipped peripheral returns 0 in C[W] | R9M note | Already 0 (C cleared before checking for a responder) | Test only (PF `FC` and `FE` with absent RAM 010) | PASS |

### POWOFF safety check

All ten prepared Nut models (41C/CV/CX and the Voyagers 10C, 11C, 12C, 15C,
15C-192, 16C, 16C-extended) were scanned for a `060` word not followed by
`000`. Excluding long-branch and LDI operands left four candidates: one at
`2C07` in each 41 OS (inside a data table `07F 061…065 000 060 006…`) and the
12C at `0011`, which follows `118`, an undefined stock opcode. An instruction-hook
probe on all five Voyagers and the 41CV (power on, digits, ON to power off, ON
again) shows that only POWOFF+NOP executes, sleep and wake still work, and the
12C never executes `0010`/`0011`. Logs: `powoff-scan.log`, `powoff-dynamic.log`.
The full CTest at this change includes every model's existing power and display
tests.

## Recorded, not adopted

- **NOP directly after an *untaken* GSUBNC/GSUBC.** V41's `Subclass0` treats
  any NOP whose previous opcode was NCXQ/CXQ as RTN, even when the call was
  not taken, which would pop a return that was never pushed. This is a
  side effect of V41's implementation, not the 9O fix as described, so the NOP
  stays a NOP here (a test asserts this).
- **Long jump to a page with no ROM.** V41's `LongJump` neither jumps nor
  pushes. This port jumps into the empty page, as hardware reading `000` would.
  A GSUB therefore returns through the NOP-as-RTN path above, ending in the same
  state as V41. A GOTO executes NOPs in the empty page instead of staying put.
  That is hardware-like and was left unchanged; no release note covers it.
- **Peripheral `0xFC`/`0xFE` read value.** V41's empty card-reader/wand read
  branches leave C unchanged. This port returns 0, as R9M and the data lines do.
  See [v41-card-wand](v41-card-wand.md).
- **9N Time/IR FI-bit sharing** has no dedicated test. Code review shows both
  chips already gate FI by selection: Phineas sets flag 12 only while selected
  (`src/phineas.c` `phineas_update_ext_flags`), and the 82242A sets flags 11/12 only while
  selected and clears them on deselect (`native/infrared.c`). A combined
  Time+IR MCODE test needs Phineas alarm-state setup and is left for a later package.
- **Hardware truth.** The DEC-subtract rule applies to every Nut CPU, including
  the Voyagers, because they share `proc_nut.c`. No Voyager or HP-41 hardware
  measurement was available. The full CTest (all Voyager models) and ASan pass
  with the change, but any MCODE that depends on hex digits in DEC mode is now
  V41-compatible rather than independently verified.
