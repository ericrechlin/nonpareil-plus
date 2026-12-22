# HP-15C firmware

Any 15C skin or face runs any of these (`native/firmware.h`).
`tools/prepare_models.py` builds each into its own NCD, beside `15c.ncd` in every
prepared 15C folder.

| Firmware | NCD | Built from | Registers | Program lines | Self-test (ON/x) |
| --- | --- | --- | ---: | ---: | --- |
| 15C (original) | `15c.ncd` | `15c.rom` | 64 | 448 | passes |
| 15C CE | `15c-ce.ncd` | `15c.rom` + `15c-ce.patch` (HP's words) | 99 | 672 | Error 9, as on the CE |
| 15C CE 15.2 mode | `15c-192.ncd` | `15c.rom` + `15c-192.patch` + `15c-192-steps.patch` + `15c-192-checksum.patch` | 195 | 1218 at DIM (i) 19 (174 registers × 7) | passes |

All three are what HP shipped: the original 15C, and the two memory modes of the
HP 15c Collector's Edition (2023).

## Source: HP's 15c CE firmware

- **File:** `HP_IAR_USB 120ms.bin`, 114688 bytes, SHA-256
  `339bce585390a340e99ab9235b73eb0f7137cafebe0cdcdb938d90a82d090bfb`.
- **URL:** <https://hpcalcs.com/downloads/apps/HP_IAR_USB%20120ms.bin>, linked from
  <https://hpcalcs.com/download/> ("HP15c CE Firmware Update").
- **Version:** checksum 0A0Ah. HP's installation guide gives this for the new
  firmware and 9090h for the first:
  <https://hpcalcs.com/downloads/apps/2_Installing_Firmware.pdf> (SHA-256
  `f0993d59bcbc0bfc88028cf6d95ac3a43a4e3f6ed929d155ddf3bbaeae9d99e5`).
- **Permission:** the guide says the firmware is copyrighted and not to be traded or
  exchanged.
  Nonpareil ships only the patch words listed below, not the firmware.
- **Layout:** the file is the CE's ARM Cortex-M image. It holds three Voyager ROMs as
  16-bit little-endian Nut words, 0x3800 words each where present:
  - the 15C CE's default mode at file offset 0x180;
  - its 15.2 mode at 0x7180;
  - the 16C at 0x12a50.

  Each ROM equals `15c.rom` (or `../16c/16c.rom`) except for the words below.
- **Documentation:** HP 15c Collector's Edition Owner's Handbook,
  <https://literature.hpcalc.org/official/hp15c-ce-oh-en.pdf> (SHA-256
  `dac5c614c83e3d36e50d873b6dbf396f6c535e1fd141374d42d30a98c735c9ad`):
  - p. ix: "672 bytes of program memory" and "up to 99 registers, increased
    from 67";
  - GTO CHS nnn: "000 ≤ nnn ≤ 672";
  - Error 9: "An incompatible self-test from the original HP-15C was attempted.
    This error can be ignored."

## Every word that differs from `15c.rom`

The Nut address, the stock word, and HP's word in each CE image. "Ours" is what
Nonpareil uses.

| Nut address | Stock | CE default | CE 15.2 | Ours (CE / Max) | What |
| --- | --- | --- | --- | --- | --- |
| 0356 035f 0361 0be9 2644 2965 2968 296e 2971 2975 2a3d 2a4a | (stock) | the 99-register constants | the 192-register constants | HP's | memory size: register base 0xa0 (CE) or 0x40 (15.2), and its uses |
| 0362 | 090 | 090 | 350 | HP's | memory size (15.2 only) |
| 273f-2741, 2744, 37f3-37fc | (stock) | J-F Garnier's MEM display | the same | HP's | MEM display for more than 99 registers |
| 0b6f 0b70 | 349 236 | 373 1f6 | 349 236 | HP's | GTO CHS nnn limit: 448 becomes 672 |
| 0b71 0b72 | 306 1f3 | 306 1f3 | 000 000 | HP's | GTO CHS nnn limit test removed (15.2) |
| 0d7b, 13ba | 210, 210 | 018, 118 | 018, 118 | **stock** | the CE's pause opcodes in place of `lc 8` delay loops; Nonpareil runs at the original speed, so the loops keep the original's timing |
| 3390 | 3cc | 1dc | 1dc | **stock** | `? kb` after `clr kb` in a keyboard loop: for the CE's hardware |
| 33e6 | 17a | 3ac | 3ac | **stock** | `a=a+1 m`: for the CE's hardware; the word `tools/import_16c_extended.py` also reverts |
| 13f9-13fd, 23f7-23fc | 000 | routines | routines | **stock** | CE routines that no Nut instruction reaches; the CE's ARM side calls them |

The CE's 15.2 image is exactly the community 15C-192 patch plus 17 more words.
That patch is by J-F Garnier, Hrastprogrammer and Eric Smith (MoHPC thread
18491). The code for both came from J-F Garnier. All
27 of its words are HP's 15.2 words, unchanged. So Max keeps `15c-192.patch` as it is. It adds only
the two words of the remaining 17 that matter on Nonpareil's Nut core:
`15c-192-steps.patch`. Without them, GTO CHS stops at line 448 although
program memory is larger. The other 15 are the CE-only words above.

Self-test:

- **Max** keeps its own checksum words (`15c-192-checksum.patch`), so ON/x passes.
- **The CE** adds none: the real CE fails the original self-test, and its
  handbook says to ignore that Error 9.

## Partitions

Each firmware keeps its own power-on partition. The original shows MEM `19 46  0-0`
and the CE `19 78 00-0`. Max powers on with DIM (i) 94 (`94 99 00-0`). The CE sets
19 when it enters 15.2 mode, so a user of Max who wants the CE's partition keys
`19 DIM (i)`, which gives `19174 00-0`. A program that needs a partition says so
in its listing: Partial Fractions, for example.

CTest `voyager-firmware` (`tests/firmware.c`) checks:

- the firmware list;
- MEM on each firmware;
- GTO CHS past line 448 on the CE and on Max;
- Partial Fractions, against the limits its guide gives.

`voyager-selftest` checks the self-test results above.
