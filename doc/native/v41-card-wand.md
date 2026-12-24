# HP-41 card reader and wand ROMs

The 82104A card
reader (`CARD-RDR.MOD`, MOD hardware code 2) and the 82153A barcode wand
(`WAND.MOD`, code 4) now load on the HP-41C, CV and CX as **ROM-only modules**.
This matches V41 R9O: `HP41File.cpp` sets `fCardReader`/`fWand`, but
`HP41Kernel.cpp` handles peripheral addresses `0xFC` (card reader) and `0xFE`
(wand) with empty cases. V41 has no magnetic-card or barcode input, and
neither does this port. Their XROM functions are present and run through the
real ROMs.

## Change

`src/proc.c` adds codes 2 and 4 to the native capability preflight. Like the
W&W RAMBOX bank latch, they need no chip. No peripheral chip is registered,
so an unequipped `0xFC`/`0xFE` select behaves like any absent peripheral.

Previously these two modules were refused before anything changed. Native state,
V41 LOD export/import and the module report needed no change: they already handle
fixed-page read-only modules.

## Acceptance

Module corpus over V41 R9O's 138 bundled MODs at the change
(`tools/test_module_corpus.py`, headless):

| Model | Before (`df5ecc2`) | After |
| --- | --- | --- |
| 41CV | 128 / 138 | **130 / 138** |
| 41CX | 126 / 138 | **128 / 138** |

The remaining refusals are unchanged and expected: other operating systems
(`NUT-*`), memory beyond the model's capacity (`MEM`, `QUADMEM`), the duplicate
Time clock on the CX, and `HEP-MEM`/`HEP-2MEM` (below).

`np-v41-card-wand-test` (CTest `v41-card-wand-41c`/`-41cv`/`-41cx`) uses the
unchanged V41 MOD files committed under `roms/41-modules/`:

- **Placement and FAT.** The card reader is page E, XROM 30, 37 functions; the
  wand is page 8, XROM 27, 7 functions. Both come from the module report.
- **Real ROM computation.** `5 STO 00`, `XEQ "7CLREG"`, then `RCL 00` gives 0.
  `XEQ "7DSP2"` then `1.23456 ENTER` displays ` 1.23`.
- **Bounded hardware waits.** `RDTA` shows `CARD` and `WNDDTA` shows
  `W: SCAN DATA`. As in V41, the ROM then polls for a card or scan that can
  never arrive. The Nut stays busy until the ROM's own inactivity timeout
  powers the calculator off. In this test that was cycle 4.5 M (`RDTA`) and
  4.0 M (`WNDDTA`), measured in 0.5 M-cycle steps on 41CV and 41CX. After ON
  and backarrow, `2 ENTER 3 +` gives 5. These cycle counts characterise this
  test's sequence; they are not a claim about real card-reader timing.
- **Persistence.** Native XML state save and restore into a fresh simulator
  keeps both modules, and arithmetic still works.
- **V41 LOD round trip.** Export (with module sidecars), then import into a
  fresh simulator: both modules sit at the same pages, and `7CLREG`/`7DSP2`
  pass again.

## Recorded differences and limits

- **Peripheral read value.** V41's `0xFC`/`0xFE` read branches leave C
  unchanged. This port's `C=REG` clears C before checking for a responder, so
  an unequipped peripheral reads 0. That corresponds to the HP-41's data lines
  being pulled low, V41's own nonexistent-RAM `rdata` path and V41 R9M's note
  ("peripheral read for not equipped devices, return 0"). It was not changed.
  No test above depends on it, because the ROMs only poll card/wand status
  through flags.
- **HEP-MEM / HEP-2MEM (HEPAX 8K/16K memory expansion)** were refused here
  (hardware-code-7 modules with only QRAM pages). They now load, alone and
  after `HEPAX.MOD`, on the 41CV and 41CX (`np-v41-card-wand-test hepmem` reports
  LOADED in all four cases); see [HEPAX memory](v41-hepax-memory.md).
- No card or barcode data path exists. Magnetic card I/O for the HP-41 and wand
  scanning would go beyond V41 parity and are not planned here.
- `interval_init() called more than once` warnings come from opening several
  simulators in one test process. They are pre-existing and harmless.
