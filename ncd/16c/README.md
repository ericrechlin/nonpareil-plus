# HP-16C firmware

Any 16C skin or face runs any of these (`native/firmware.h`). `tools/prepare_models.py` builds each into its own NCD beside `16c.ncd`.

| Firmware | NCD | Built from |
| --- | --- | --- |
| 16C (original) | `16c.ncd` | `16c.rom` |
| 16C Extended Memory | `16c-extended.ncd` | `../16c-extended/` (see its README) |
| 16C+ (word size 1-128) | `16c-plus.ncd` | `16c.rom` + `16c-plus-blank.rom` + `16c-plus.patch` |

## 16C+

- **What:** the HP-16C with word sizes up to 128 bits, as a patch to the 16C ROM.
  `WSIZE` 65-128 switches "plus mode" on; 1-64 is the original 16C. It also carries
  the author's fix of the 16C's CHS stack-lift bug in float mode (after CLx or BSP
  with X = 0, `CHS 7` overwrote X instead of lifting the stack; bug found by Thomas
  Klemm, MoHPC forum thread 5321, checked by Amphitryon).
- **Source:** `csharp/15c-ce/16cplus.patch` in <https://github.com/palmarius-com/hp16c-plus>
  (commit 39b24dd, 2026-11-08, "0.5.5"; the patch's header: "Source: plus/src/16cplus.asm,
  build 5ad7d9f"). Eric Rechlin's copy, `16cplus.patch`, SHA-256
  `174244b3022287d112a8daab03506dc0456267478ee60b376e2568333c63feac`, is `16c-plus.patch`
  here, byte for byte.
- **Licence:** the repository is GNU GPL v3 (its `LICENSE`; the README's "License"
  section). It says "No HP ROMs are included": the patch holds only the words it adds
  (5731 in the second chip's 0x2000-0x37ff) or changes (31 in the 16C ROM), not the
  16C ROM. Nonpareil likewise ships only these words, on top of `16c.rom`.
- **Base ROM:** `16c.rom`, SHA-256 `3ddf241f8ae678de48be0ebe4c136646868e0f43f6c4a13e54138b7789f81096`
  (the patch's header names the same file).
- **Chip map:** the patch is written for the HP-15C's chip map: a second ROM chip at
  0x2000-0x37ff and its RAM (registers 0x10-0x17, where the upper bits of X, Y, Z, T,
  LSTx and I live). `16c-plus.ncd.tmpl` adds that chip and the 15C's RAM to the 16C's.
  The patch avoids `c=stk` and `goto c`, which the 15C CE's ARM emulation treats
  differently from Nonpareil.
- **Blank words:** the patch sets 5731 of the second chip's 6144 words and `build_ncd`
  wants every word set, so `16c-plus-blank.rom` sets them all to 0 first. The patch's
  checksum words assume those zeros: with them each chip sums to 1 (the self-test's
  answer), `tools/voyager_rom.py checksum 16c.rom 16c-plus-blank.rom 16c-plus.patch`
  prints `0000-17ff: 001`, `2000-37ff: 001`.
- **Tests:** `voyager-16c-plus` (`tests/voyager_plus.c`): +, -, ×, ÷, RMD, AND, OR, XOR,
  NOT, SL, RL, RR and decimal at word sizes 128, 100, 65, 64 and 16, every expected value
  computed with `unsigned __int128`, and Error 2 for 129; `voyager-selftest` (ON/x);
  `input-16c-plus`; `voyager-firmware` (the menu entry).
- **Not tested:** the patch's CHS stack-lift fix (float mode, after CLx or BSP with X = 0,
  `CHS 7`). The author's description is the only specification Nonpareil has for it, and
  its test sheet is not ours; nothing here checks that fix.
