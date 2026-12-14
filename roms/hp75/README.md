# HP-75C ROMs

The system ROMs and the original three modules are from J-F Garnier's Emu75 page,
<https://www.jeffcalc.hp41.eu/emu75/>:

- <https://www.jeffcalc.hp41.eu/emu75/files/rom75.zip>, 88,833 bytes,
  SHA-256 `b9396f3d2aead5820dc91f39d30302217978812e979ace35e11f123761e26285`

`tools/hp75_roms.py` checks each file against its pinned size and SHA-256
(CTest `hp75-roms`), and `tools/prepare_models.py` checks them again before
it copies them into a build.

| File | Size | Contents | SHA-256 |
| --- | --- | --- | --- |
| SYSROM_D.BIN | 32 KB | HP-75C system ROM, version D | `0bfbab0bd428f547e64c9b193181cde7101bad7fef0a6bdfe0ba1ca7c4f1a16e` |
| ALTROM1D.BIN | 8 KB | internal ROM, slot 46 | `34b7546c276afd00b53bb78af7448dc4bc1cd96eaf34d1c13b4b6c37a5fe947c` |
| MELROM_D.BIN | 8 KB | internal ROM, slot 4E | `efba6dd1a523c43564569c6664e7e8bfb300195ec140518c5cf76dc50a1015c4` |
| BASROM_D.BIN | 8 KB | BASIC ROM (for a 24 KB system ROM) | `b11636b9aca5f6b562c1f93a1131edc2f8f8e09538f184712cf227116d4cde1a` |
| IOROM.BIN | 24 KB | I/O ROM module | `7779ab7bfaebee0b991e736d4c3d7e6da76ab384134f3b3e04247ee6d2ba617c` |
| MATH.BIN | 16 KB | Math ROM module | `41775ff4b2ae13a46e2903b0cfbde1cba1bb9611fd70c60fd7b4d86df94f8eab` |
| EXPPOD.BIN | 16 KB | Expansion Pod ROM | `7e71431ac7fb43275b316c8ed04b90ebd0e73afd87bad84f6aef7318b530d312` |

The firmware is Hewlett-Packard's work. Thanks to J-F Garnier for these
images, and for Emu75, which the HP-75C emulation in Nonpareil+ is ported
from.

## Additional modules

VisiCalc, Text Formatter, Surveying and Diagnostic were reported to have been
released by an HP employee some years ago. The original dump and release
records for those four ROMs are unavailable. The named source banks are
stored in the order shown, starting with the lowest bank selector.

| File | Size | Contents and source bank order | SHA-256 |
| --- | --- | --- | --- |
| VISICALC.BIN | 32 KB | VisiCalc 00075-15014, VisiCalc1.bin through VisiCalc4.bin | `0297a90ae29f85aefde9492dea704a2f7837ba3a23c84d139ddc019ef596e76d` |
| FORMAT75.BIN | 8 KB | Text Formatter 00075-15019, raw Text Formatter ROM | `072f246770f34382bdcff02d2eb330b045f81ec88233d57f6a409337c05c3da8` |
| SURVEY.BIN | 16 KB | Surveying Pac 00075-15012, surv1.bin then surv2.bin | `00ecc753f591b73143715e9523dd1b809c26cd007c88f79f59c235ec53b57079` |
| PLOTTER.BIN | 8 KB | Plotter ROM revision b, matches Garnier's PLOTTERB.BIN | `5557708173db2453c23acd7c7f33c062b19e5654388f66f2abbee0e5125e3048` |
| DIAG75.BIN | 8 KB | Diagnostic ROM revision a, slot 48 hexadecimal | `c2980a2fd19e101917b1fcd66291cbcce2b1a3d9aace7b0a8c74512adcc5d564` |

Everett Kaser rebuilt the unreleased HP Plotter ROM in 2017. J-F Garnier
patched it to revision b in December 2023 and made that image available for
preservation and historical and educational purposes. [Emu75 Plotter ROM](https://www.jeffcalc.hp41.eu/emu75/#plotter)
