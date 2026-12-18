# HP-32E, 34C and 38C fail their own ROM self-test (note for upstream Nonpareil)

For Eric Smith's Nonpareil. Draft only; not sent.

## Symptom

STO ENTER↑ (the Spice self-test) shows **Error 9** on the emulated HP-32E, 34C and 38C. Every other Spice
model shows `-8,8,8,8,8,8,8,8,8,8,`. The three are the models built on the 1820-2162 CPU ROM.

## Cause

`ncd/spice/1820-2162.asm` ends its quad with `.check` and keeps the old literal commented out beside it:

```
         .check			; CRC, quad 0 (@0000..@1777)
;        .dw @0533		; CRC, quad 0 (@0000..@1777)
```

`pseudo_check()` in `src/wasm.c` computes the CRC of the quad with the check word taken as 0, and emits that
CRC (01105 here). The self-test, like `rom_selftest_done()` in `proc_woodstock.c`, requires the CRC of the
whole quad, this word included, to be 0x078. Its own comment says so: "final CRC including this word should
be 0x078 ... XXX this code is currently incorrect". The emitted word is not that value, so the ROM CRC check
sets s5, and `S03572: if s 5 = 1 then go to error_9` fires. An instrumented run of the 34C shows the CRC
pass over @00000-@01777, then @03572, then error_9.

## Fix applied in Nonpareil-native

`pseudo_check()` now solves for the word. The CRC is a 10-bit LFSR, so it tries the 1,024 values and emits
the one that brings the whole quad to 0x078 (with a fatal error if none does). For 1820-2162 it emits
**@0533**, the literal that is commented out in the source. All eight Spice models then pass their
self-test: 31E, 32E, 33E, 33C, 34C, 37E, 38E and 38C. `.check` is used nowhere else, so no other ROM changes.

Nonpareil-native's test is `np-program-loader-test --spice-selftest` (CTest `spice-rom-selftests`): every
Spice model's STO ENTER↑ self-test. Before the fix it was 5/8 (32E, 34C and 38C showed Error 9); after,
8/8.
