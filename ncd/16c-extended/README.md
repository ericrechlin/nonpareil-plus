# HP-16C extended-memory variant

Derived from the Nut portion of the B7B7 firmware linked here:
https://www.hpcalc.org/details/9883

Archive: `HP16cExtendedMemory-B7B7.zip`. Firmware member:
`Voyager16-ext-path-c-trim4-show-B7B7.bin`, SHA-256
`1f900866a850d788fc22da1bfb6252939e31959f36c808c5e0332bb26f944fa4`.

`tools/import_16c_extended.py ARCHIVE` reproduces the extracted ROM and definition.
The archive's ARM firmware flashes at 0x4000. Nut ROM ranges:

| Nut address | File offset | Words |
| --- | --- | ---: |
| 0000–17ff | 9824 | 6144 |
| 1a00–1a6d | cc24 | 110 |
| 2000–2057 | 1bc00 | 88 |

The last range is explicitly remapped by the ARM fetch routines at 1e604 and
1e630. Logical pool addresses 4d–fc map to the CE's physical memory image
20–cf; Nonpareil allocates the logical addresses directly. The existing fd–ff
working registers and LCD mapping are preserved.

Architecture flag 256 enables CE pause opcodes 018/118. Their emulated delays
use CPU cycles and do not reproduce the hardware service menus, battery meter,
USB backup, stopwatch or CPU-frequency settings. These hardware-only facilities
are not part of this memory-extension port. Pause timing is an approximation.

Verified under sanitizers: arithmetic and state restoration; displayed capacity
at 4/8/16/32/57/58/59/60/61/62/63/64 bits; store/recall at the last available
register for each size; one program step reducing capacity from 616 to 612;
999 recorded lines and Error 4 when attempting line 1000.

The source ROM is kept separately from stock 16C. The template's upstream
license metadata applies to the original Nonpareil definition. The HP-16C ROM is
in the public domain (HP did not secure copyright in it), and the changes were
machine-made, so they add no new copyright.

## Initial LCD feedback restoration (2026-11-13; superseded hashes)

The initial importer restored two stock 16C words that B7B7 replaced with NOPs:
`00b0:2e0` (display off) and `0b69:320` (display toggle). Both values match
`ncd/16c/16c.rom`. A direct comparison against the hash-verified source binary
shows exactly these two changes across the 6,342 extracted words; the memory
extension and arithmetic instructions are preserved.

Generated ROM text SHA-256:
`286b69a81e78b5b05ae8aa344d6431bfa21223d52ed1c6a957b06ba109f8cbdc`.
NCD address/word SHA-256 (sorted little-endian 16-bit address/word pairs):
`e3f0ab8cf0904f23d056863852e030c1e41f358d76d7879ee2ec631aea969ae2`.
The generated template contains the latter hash.

Validation used the native core built with `-fsanitize=address,undefined -g`
and `ASAN_OPTIONS=detect_leaks=0`:

- `np-extended-test build/all-calculators/16c/16c.kml --display-only`
  exited 0, observing the LCD enable register blank and restore on keys 2 and 3
  after entering 1. The same checks passed on the patched extended model.
- `np-extended-test build/all-calculators/16c-extended/16c-extended.kml`
  exited 0: all twelve word-size capacities, last-register store/recall and
  state restoration, 616-to-612 capacity after one program step, 999 program
  lines, and overflow on line 1000 passed.
- `np-model-test build/all-calculators/16c-extended/16c-extended.kml`
  exited 0 for 2 + 3 and state restoration.
- An independent temporary model used the two original NOPs and a matching
  template hash (`18d564f1fbcc2d9170a637ea6cc2045a7b98bd2925c4961e5a6a1e924f1c364c`).
  Its NCD was freshly built with `build_ncd` and decompressed for the native
  loader. The test exited 1 at `lcd_blank_observed(a, 38)`, as expected.
  The working generated ROM/template were never reverted for this control.
  The full positive suite passed again afterward.

No ASan or UBSan
errors were reported; state restoration emitted existing `interval_init()`
warnings. This verifies firmware LCD enable transitions in the native core,
not visible flash duration or frontend frame presentation. No frontend changes
or device/emulator visual tests are included.

## Decimal conversion repair (2026-11-13)

The original port also needed four stock conversion words restored:
`06ef:346`, `06f0:1cb`, `0718:17a`, `074d:226`. B7B7 substitutes external-flag
opcodes at the last two sites and removes the zero-input shortcut at the first
two. Standard Nut execution of those substitutions corrupts decimal conversion.
The earlier memory test forced WSIZE before checking values and did not assert
fresh DEC/123 numerically; its pass did not cover this defect.

The importer now checks all expected source words before restoring them.
There are exactly six changes from the hash-verified B7B7 Nut extraction:
the four conversion words plus the two retained LCD feedback words. Extended
register/program-memory code is unchanged. Current ROM text SHA-256:
`0de290909af6208c18f93a661d08f96f9b4c2296da4e0b74e54444d1be6aea2c`.
Current NCD address/word hash:
`69e4c8b331a5a13c46ba8e3f6d6c3da2bd108ae9ad5df358f6b7f84738c33b3c`.
These supersede the hashes in the initial LCD section above.

Investigation and live-input acceptance
documents patched-versus-NOP controls, the exact numeric regressions, browser
canvas input/flash evidence, and preserved capacity at all twelve word sizes.
No host clock/key-hold workaround or frontend modification is involved.

## ROM checksum word

The ON/× self-test requires the ROM chip 0x0000–0x17ff to sum to 0x001 (10-bit end-around
carry); this port leaves 0x39b, so it showed Error 9. `16c-extended-checksum.patch`, layered
after `16c-extended.rom` in the template (the importer writes that line), sets **0x006f
from 000 to 065**, HP's free word after POWOFF and its NOP, proved unused statically and by
a coverage trace (doc/native/voyager-selftest.md). `16c-extended.rom` itself is unchanged
(SHA-256 `0de290909af6208c18f93a661d08f96f9b4c2296da4e0b74e54444d1be6aea2c`).
