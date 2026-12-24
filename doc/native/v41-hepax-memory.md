# HEPAX memory modules (HEP-MEM, HEP-2MEM)

V41 R9O ships two HEPAX memory expansions:
- `HEP-MEM.MOD` ("HEPAX Memory Module 8K"): 2 RAM pages.
- `HEP-2MEM.MOD` ("HEPAX Memory Module 16K"): 4 RAM pages.

Both carry the HEPAX hardware code (7), but every page is RAM: ORDERED,
bank 1, writable. There is no ROM. Until now Nonpareil refused them on every
model, whether loaded alone or after `HEPAX.MOD`. They now load and give the
HEPAX file system the extra RAM, as in V41.

## What V41 does

V41 R9O `HP41File.cpp` LoadMOD:
- Places these pages first-fit, like any page group, flagged `fHEPAX && fRAM`.
- Installs no controller for them.
- Puts a HEPAX RAM page into the HEPAX ROM's alternate page only when it
  directly follows that ROM in the same MOD file (`hep_page`). So the special
  case never applies to a separate memory module.

At run time (`HP41Kernel.cpp`):
- WMLDL writes any RAM page that is not write-protected.
- WPTOG toggles protection on any bank-1 page that is `fHEPAX && fRAM`,
  whichever module it belongs to.

The HEPAX ROM finds the extra RAM by itself.

## Why Nonpareil refused them

Three checks in the native loader (`src/proc.c`, `src/hepax.c`):
1. **Placement:** a HEPAX-hardware module had to supply all four ROM banks on
   one page. A RAM-only module never does, so it was refused when loaded alone.
2. **Exclusive chip:** HEPAX hardware meant "install the HEPAX controller",
   and only one is allowed, so it was refused after HEPAX.
3. **Controller install:** `hepax_install` fails for a module without ROM.

At run time, native WPTOG toggled only RAM owned by the HEPAX module itself.

## The change

- **Admission (`src/proc.c`).** A HEPAX-hardware module with no ROM pages is
  a *HEPAX memory module*:
  - its RAM pages load where its position codes put them;
  - it gets no HEPAX controller, and the one-controller rule does not apply to it.
  - A second HEPAX **ROM** module (e.g. Advanced HEPAX after HEPAX) is still refused.
- **Two-port module.** HEP-2MEM's 4 pages fill two ports. When loaded from its
  MOD file, its ORDERED block continues into the next port. When re-imported
  from a V41 configuration with explicit pages, its first page must be in its
  own port and the rest may follow.
- **WPTOG (`src/hepax.c`).** WPTOG now toggles any HEPAX-hardware RAM page, as
  V41 does, so HEPAX's `RAMTOG` works on memory-module pages. Without this
  change, `10 RAMTOG` on a HEP-MEM page reports `A:RAM ERROR` and the page
  stays writable (log).

Nothing else changed:
- Session state and V41 LOD export/import already handle writable pages generically.
- The HEPAX ROM relocation (ROMBLK, wake reconfiguration) works with these
  pages present.

## Results

The test is [`tests/hepax_memory.c`](../../tests/hepax_memory.c), run by
[`tools/test_hepax_memory.py`](../../tools/test_hepax_memory.py) on the 41CV
and the 41CX. It uses the real HEPAX ROM and the V41 R9O MOD files,
hash-checked. Each model passes **103 checks**:

| Configuration | HEPROOM (free HEPAX registers) | Other results |
| --- | --- | --- |
| HEPAX alone | 1304 | `"BIG" 2000 HCRFLD` → `H:NO ROOM`; `10 RAMTOG` → `A:NOT RAM` |
| HEPAX + HEP-MEM (pages A, B) | 2610 (+1306) | `HCRFLD` 2000 succeeds and leaves 608. `HEPDIR` lists `BIG DA`. `RAMTOG` on page A: `A:WRT PRTCTED`, then `A:NOT PRTCTED`; the page write-enable follows |
| HEPAX + HEP-2MEM (pages A–D) | 3916 (+2612) | Up/Down: moving it down puts it on pages C–F with HEPROOM unchanged. A further move is refused and nothing changes |
| HEPAX + HEP-MEM + HEP-2MEM (A–F) | 5222 (+3918) | A 4000-register file spans both modules. A third memory module is refused (no free page) |
| HEP-MEM alone | — | Loads on pages 8, 9 as plain RAM, with no HEPAX controller (as V41) |
| HEPAX + HEP-MEM, then Advanced HEPAX | — | Refused: one HEPAX controller |

Each added 4K page gives the HEPAX file system 653 registers.

Round trips:
- **Session state:** page A stays protected and the ROM sees that (RAMTOG
  lifts it). HEPROOM stays 608 and `BIG` is still listed.
- **V41 LOD with MOD2 sidecars:** the same checks pass for HEP-MEM. With both
  modules, the LOD round trip keeps pages A–F and the 4000-register file
  (HEPROOM 1220).

Other tests:
- **Load probe** `np-v41-card-wand-test hepmem`: all four cases (alone/after
  HEPAX × 8K/16K) are now `LOADED` on the 41CV and the 41CX. They were
  `REJECTED` before.
- **V41 corpus:** 132 of 138 modules load on the 41CV (was 130) and 130 on the
  41CX (was 128). Both memory modules also pass the corpus test's state
  persistence comparison.
- **Full host ctest:** 498/498; after rebasing onto `1b1c1d8`, 508/508 with
  `NP_V41_MODULES` set, including `hepax-memory-modules`.

## Known behaviour (unchanged, not specific to these modules)

HEPAX file functions are not meant to run while their RAM is write-protected.
`HEPROOM` with a protected page shows the page prefix (`9:`) and leaves the
key sequence confused. The same happens with HEPAX alone on its own page 9.
The tests therefore lift protection (`RAMTOG`) before using the file system.

## Reproduce

The current test uses the bundled modules on the 41C, 41CV and 41CX. It
also checks Advanced HEPAX, which has the same four D-revision ROM banks
as Standard HEPAX and twice the built-in RAM. On each model, Advanced HEPAX
reports 2,610 free registers alone and 5,222 with the 16K expansion. The test
creates a data file beyond the base capacity, finds it with HEPDIR, and
checks that RAMTOG changes the page's actual write enable in both directions.

```sh
ctest --test-dir build/native-small -R hepax-memory-modules --output-on-failure
# or
python3 tools/test_hepax_memory.py --binary build/native-small/np-hepax-memory-test \
  --models build/all-calculators --modules build/all-calculators/modules --output /tmp/hepmem
```
