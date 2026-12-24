# HP-41 modules

Every HP-41 module file the emulator offers or its tests load, each unchanged
from its source. Their embedded notices remain intact, and they are not
relicensed by Nonpareil+.

`tools/prepare_models.py` copies the modules of the HP-41 Modules window into
`calculators/modules`, together with `ncd/41c/82143a.mod` (82143A, from
Eric Smith's Nonpareil); `native/hp41_ports.c` (`np_standard_modules`) gives
each its display name and fixes the order of the list. The Modules window lists HP's
modules first, as "HP <part> <name>" (82xxx part numbers by part number, then
the application pacs by name), then the third-party modules by name, and
identifies each module by the PartNumber field of its MOD header. The modules
folder of every package ships one provenance file,
[`roms/MODULES-provenance.md`](../MODULES-provenance.md), not this README.
`doc/native/hp41-third-party-modules.md` says what each third-party module
does in the emulator.

A port's drop-down lists HP's modules, the third-party module in that port and
the ten third-party modules used most recently; **Browse Modules…** at its
top opens the HP-41 Modules Browser, which lists every bundled module
(see "The HP-41 Modules Browser catalog" below).

## Sources

**V41 R9O.** The HP modules are the `MOD/` entries of V41R9O-Source.zip
(https://hp.giesselink.com/V41/V41R9O-Source.zip, SHA-256
`36cf4d72a7a45102497528c70e1191b1423d571945839cff5e8abd840abb8f2a`), each
compared byte for byte with its archive entry.

**hp41.org.** The third-party modules come from hp41.org's module library
(http://www.hp41.org/LibView.cfm?Command=List&CategoryID=75), each file
unchanged but for four the library has as ROM images: DISASM4E.MOD,
IEC287.MOD, MORTAR.MOD and PLAY1C.MOD are its DISASM4E.ROM, iec287.rom,
MORTAR.ROM and PLAY1C.ROM, converted to MOD files by
`tools/hp41_rom2mod.py`, which copies the ROM words unchanged
(`rom-conversions.tsv` gives each image's SHA-256 and the header written;
`python3 tools/hp41_rom2mod.py --check` redoes the conversions).

**systemyde's 41CL ROM images.** 174 more modules, and a newer revision of four
bundled ones (the Math Pac 1D, NEXT 2C, Sudoku 1C and Time Value of Money 1G,
which keep their file names), come from the ROM images the HP-41CL loads, set
261128 (https://www.systemyde.com/hp41/files.html). `tools/hp41_rom2mod.py`
converts each module's images, in page order and with their banks, to a MOD
file, the ROM words unchanged; a filler page of zeros or ones and the empty
second half of a 16K image are left out. The HEPAX Periodic Table's images,
saved from the HP-41CL's 16-bit memory, carry 17 words with bits above the
ten the HP-41 reads: `--low-10-bits` keeps the ten. `rom-conversions.tsv` gives each
module's images, the SHA-256 of their words, the header written (the
module's name, version and author) and the collection.
[`roms/MODULES-provenance.md`](../MODULES-provenance.md) gives every file's
SHA-256, and `tests/test_hp41_module_sources.py` checks each file against it.

## HP-IL, printer, card reader and wand modules

These HP modules, from V41 R9O, are also loaded by the tests. All but
HPIL-DEV.MOD are offered in the Modules window.

- **HPIL.MOD** (82160A HP-IL Module), SHA-256
  `bc8b4d10c323709ebbeb5ff0bcce6e45c4e6ad7893e115509793d201cc4044c7`. It retains
  its embedded Hewlett-Packard copyright and warranty notice. It validates the
  HP-IL controller against the actual module ROM, separately from generated
  protocol test vectors. Since 0.16 the Modules window offers it (it has been
  copied into the modules folder since 0.10).
- **PLOTTER.MOD** (82184A Plotter Module), SHA-256
  `fe8162c28e3b295622765d6c7bc6bc29d71139f30d35d405254937690204b47c`. It plots on
  an HP-IL plotter and needs the HP-IL Module for that; `tests/hp41_plotter.c`
  runs its functions with that module, without it, and without a plotter.
- **IR-PRINT.MOD** (82242A Infrared Printer Module), SHA-256
  `354b7a51f4c635eae15da1869e8abe24444b5089d271e0e668f3f7f5d9ac8f85`. It is used
  for the 82242A interface ROM's TESTP self-test and PRX output regression
  checks.
- **CARD-RDR.MOD** (82104A card reader ROM), SHA-256
  `24dc77383994f2e1cced78f699c3f46ebc33fb4a71772bae2abbcbcb7b20daff`, and
  **WAND.MOD** (82153A barcode wand ROM), SHA-256
  `142b56d5d3426a004bfc21c3512c3f0495668818de08d78798a34f9ab79d6aaa`. They are
  used for the ROM-only admission regression test
  (`tests/v41_card_wand.c`, `doc/native/v41-card-wand.md`).
- **HPIL-DEV.MOD** (HP-IL Development Module), SHA-256
  `524db5cfd308247099bf1bfafb94006e9fffb59c4f4ad9563b492ea19d3cdff6`. It is used
  only for the closed-loop HP-IL frame-function and SCOPE smoke tests
  (`tests/hpil_mass_storage.c`, `doc/native/v41-hpil-mass-storage.md`).

## HP standard modules

MEM.MOD (82106A Memory Module), QUADMEM.MOD (82170A Quad Memory Module),
EXT-FUNS.MOD (82180A Extended Functions/Memory Module), EXT-MEM.MOD (82181A
Extended Memory Module) and TIME.MOD (82182A Time Module), from V41 R9O. ROM
redistribution is authorized by the rights holders.

| File | Part | SHA-256 |
| --- | --- | --- |
| MEM.MOD | 82106A | `d63d6eee0667ba8de11e35ea2507bc1b852918690ec26a804f28d222727e933e` |
| QUADMEM.MOD | 82170A | `809d1220e7b3ab960762462b8ef7e58058a9374039fc38adf69366639dffb471` |
| EXT-FUNS.MOD | 82180A | `af35b78af3918c2dab031a05866f9ea1536708ddb67536ce62315668aafef135` |
| EXT-MEM.MOD | 82181A | `3653603a71b8f1d14b9038ee88d18b9be23f1b7b3848a4113fd27b954ef30b56` |
| TIME.MOD | 82182A | `fb05def52a3e042a74d786ab2f3ed4c1edbaa343b7329108853e25ae92a545df` |

With CARD-RDR.MOD (82104A), WAND.MOD (82153A), IR-PRINT.MOD (82242A) above and
`ncd/41c/82143a.mod` (82143A), these are the nine standard modules of the
Modules window; HPIL.MOD (82160A) is the tenth and PLOTTER.MOD (82184A) the
eleventh.

## HP application pacs

The 18 HP-41 application pacs and the Standard Applications Pac, from V41 R9O.
Their embedded HP notices remain intact. The modules are publicly distributed
with V41. Part numbers and revisions are the MOD headers' (the Math Pac's header
gives 5061-5261, a ROM number, not an 00041-150xx pac number).

| File | Part | Title (MOD header) | SHA-256 |
| --- | --- | --- | --- |
| ADVANTAGE.MOD | 00041-15055 | Advantage Pac (rev. B) | `c494564ab816fdaeefab3adb3b1fa74f2253b678f9e8272589163e7afe0e0763` |
| AVIATION.MOD | 00041-15018 | Aviation Pac (rev. A) | `be831affbd71e98f0b9e33be610ee8e6343b845af4707283bf80d4775acf32c3` |
| CIRCUIT.MOD | 00041-15006 | Circuit Analysis Pac (rev. A) | `299820ce71a9fb5023aaf7821080813468569b6680ee150634070407c84a4d05` |
| CLINICAL.MOD | 00041-15024 | Clinical Lab & Nuclear Medicine Pac (rev. A) | `9c1b29a08d52a31c80e05b2af5ab7c8ef13c216d6aa747b3c8be5114faa45868` |
| FINANCE.MOD | 00041-15004 | Financial Decisions Pac (rev. B) | `ea7c35cddbdb98bc936eee738ed5655900479ea623909cb14eada8a2c49ad325` |
| GAMES.MOD | 00041-15022 | Games Pac (rev. A) | `ae5d14fb877c14323b3ae5c5175876acac499863c7073cc47d85648ec5e63ebc` |
| HOME-MGT.MOD | 00041-15023 | Home Management Pac (rev. A) | `d8f0efb44f8e5d93bda98237df8ba923e36fbbd1a57399d6f1fec75744972b1c` |
| MACHINE.MOD | 00041-15020 | Machine Design Pac (rev. A) | `73ca5a95fdab70833e833e26dd94502fa1f0d0ad23eced87af837d8b4410a0cd` |
| MATH.MOD | 5061-5261 | Math Pac (rev. C) | `2f8394336e3f278176b5acb9ba63a4be57d83ff5618061ddd065b32eab4751fc` |
| NAVIGATION.MOD | 00041-15017 | Navigation Pac (rev. B) | `b4ab586f816eeced4fc249ce2ccea78014c0d5cdb71208741abd57bacb15f4c9` |
| PETROLEUM.MOD | 00041-15039 | Petroleum Fluids Pac (rev. A) | `1085b408612d341f7facb02005aa53658dca8a041e5b5e4e16ccd549df6e2283` |
| REAL-ESTATE.MOD | 00041-15016 | Real Estate Pac (rev. A) | `bc87e06eb09dad8b9db0b5bba51cb1e4efa7392edaa608d7e94238ce3e15683c` |
| SECURITIES.MOD | 00041-15026 | Securities Pac (rev. A) | `be771d026bb8e1e5394347f1e112074cb188e8c41bb9b5f624880fb91cca3219` |
| STANDARD.MOD | 00041-15001 | Standard Applications Pac (rev. C) | `82692a8df8eb20f08403a7b421a34b871bf9a92a479d49c6d44501ca019863f2` |
| STAT.MOD | 00041-15002 | Stat Pac (rev. B) | `086cb69834beac663cc994aa2fe327c4214eb6a8666917e812f7c1a8b59c860c` |
| STRESS.MOD | 00041-15027 | Stress Analysis Pac (rev. A) | `3f6e34bff04f71d60175d29ca0e403309af27259f10a897b99e158f5e1343549` |
| STRUCTURAL.MOD | 00041-15021 | Structural Analysis Pac (rev. BA) | `fdef030d81c5fe396c6ff3b3e62fb1ea6ec64bf13f4b666cfcd2d6380b30bc24` |
| SURVEY.MOD | 00041-15005 | Surveying Pac (rev. B) | `3af8b99b0997cc2e819abcbbba39a6e39994bf34d0f31883d33e6aef5171f68c` |
| THERMAL.MOD | 00041-15019 | Thermal & Transport Science Pac (rev. A) | `abdbc94b85ddedbea9d644d2616aacd40b8d0767a1f10342527ad93c0a8ded7b` |

## Third-party modules

409 modules. The hp41.org library list covers 235 (NEXT, Sudoku and Time
Value of Money now use newer revisions from systemyde's 41CL ROM images).
Another 171 come from those images, plus three HP modules listed with HP's
modules above. Three HEPAX memory variants are absent from the hp41.org
list. HEP-MEM.MOD comes from V41 R9O, and the supplied HepaxAdv.mod and
HEP-2MEM.MOD match the V41 R9O copies byte for byte.
[`roms/MODULES-provenance.md`](../MODULES-provenance.md) lists
them in the Modules window's order, each with its display name, the title,
version, part number, author, copyright and license its MOD header gives,
its pages and its SHA-256; the original licensing terms apply. Display names
follow hp41.org's module list, except for the 34 bundled first, which keep
the names they were given then ("41Z Complex", "SandMath", ...), and those
from systemyde's images, which are named as reviewed.

The library's other modules are not bundled. `not-bundled.tsv` lists them,
with the reason: most need hardware Nonpareil+ does not emulate (the HP-41CL
board, Eramco's MLDL and RAM Storage Unit, the ProtoCODER and ProtoPARIO
boards, EPROM programmers, the NoV modules), and three hold the same ROM as a
bundled module. The HP-41 Modules Browser does not list them; a file of any
of them can still be loaded with From file. A module of the list whose file
Nonpareil+ does not have would be listed as not available yet; there are none
now.

ADV-APP.MOD is Grapevine's *Advantage Application ROM*, shown as "Advantage
Application". HP's separate module appears as "HP 00041-15055 Advantage Pac".

### Comparison with V41 R9O

Of the 34 bundled first, thirteen are byte for byte the `MOD/` entries of
V41R9O-Source.zip: ADV-APP, ASSEMBLER3, CCD, EXT-IL, FORTH, HEPAX, ICEBOX,
NEXT, PANAME, PPC, SANDBOX, SKWIDBC and ZENROM. Two differ from their V41 R9O
namesakes only in the ID strings of their page records, not in any ROM word:
AECROM.MOD (page 0's ID `A,,,,C.` for `A;,;,C.`, 2 bytes) and DAVID.MOD (the
"Labels" page's ID is blank for `@@@@`, 4 bytes). ALPHA.MOD is a later version
of V41 R9O's ALPHA.MOD: its header (the author adds "and others as noted", the
copyright says 2007 for 2005), its page record and its ROM words differ. Six
(41Z_BS_2X2, LIBRARY4, OSX_BS4X, POWER_CL, SMATH44_4x4 and SNDMATRX4_BS) are
later than V41 R9O, which carries older variants (41Z.MOD, SANDMATH.MOD) or
none of them. V41 R9O has none of the other twelve; FUNSTUFF and RAMPAGX4 have
since been replaced by the library's later files. Of the 110 modules added
next, 21 are byte for byte V41 R9O entries: APAC, ASSEMBLER4, ASTROLOGY,
AUTOFINANCE, BCMW, BEECHCRAFT, BLDROM, BOEING-B52, CCD-OSX, CMT-200, CMT-300,
CVPAK, DIAMOND, DYERKA, GMAC2, GMAC3, ICODE, Laitram-XQ2, LANDNAV, MELBOURNE
and PPC-MELB (Laitram-XQ2.mod is its LAITRAM-XQ2.MOD). Three differ from their
V41 R9O namesakes: 41Z.MOD and HYDRACOMP.MOD. V41 R9O has none of the other
87. Of the 88 added last, 16 are byte for byte V41 R9O entries: MDP1, MDP2,
MIL-ENG, MLROM, MUECKE, NAVCOM2, NFCROM, PRIDE, PROFISET, PS0F, ROMSV01,
SGS-GAS, SIM, SIMPLEX, SPEED-MACHINE2 and XFMHEP. Three differ from their V41
R9O namesakes: NAVPAC2.MOD, SUP-R-ROM.MOD and USPS.MOD. V41 R9O has none of the
other 69.

### Notes on the headers

- Four headers carry text that was saved in the wrong character set: the
  author of RAMPAGX4.MOD is "Hakan ThÃ¶rgren & Ãngel Martin", the copyright of
  LIBRARY4.MOD is "2016-2022 Ãngel Martin" and that of RUBIKS.MOD is
  "2010 Ãngel Martin", and the comment of POLYN_8K.MOD is
  "Compiled by ?ngel M. Martin". The table gives the names as meant.
- The part numbers of 41Z_BS_2X2.MOD, CHESS.MOD, LIBRARY4.MOD, OSX_BS4X.MOD,
  SMATH44_4x4.MOD and SNDMATRX4_BS.MOD are dates, as is usual in Angel
  Martin's modules; the calculator identifies each of them by its date.
- The first page of ALGEBRA.MOD and of POLYN_8K.MOD has the same record name
  and ID ("-POLYROM", `PL-1A`) but is a different image in each (60 functions
  against 50, different version words). Both pages say XROM 06.
- The titles of TBOX4_L4.MOD and RAMPAGX4.MOD say "w/Lib#4": they are made to
  be used with Library 4, which is bundled separately ("Library 4").
- The headers of BESSEL_8K.MOD, boost.mod, BUFFER.MOD, CCDADV.MOD,
  CIVUSER.MOD, CLXMEM.MOD, COUNTRIES.MOD, CRYPTO41.MOD, CVLENG.MOD,
  DICTIONARY_V4.MOD, DIFFEQTN.MOD, DIGITPAC.MOD, ELIPAPPS.MOD, ELLIPTIC.MOD,
  ETSII_5AB.MOD, EVAL_EQNS.MOD, EVAL_VF.MOD, FILTERS.MOD, IL_BUFFER.MOD,
  INTEGRATOR.MOD, ladybug.mod, SERIES.MOD and XROM.MOD were also saved as
  UTF-8 or with a letter lost ("?ngel"); the table gives their text as meant.

## The HP-41 Modules Browser catalog

`browser-catalog.tsv` is what the HP-41 Modules Browser knows about each
module, one row each: the bundled modules in `np_standard_modules` order, then
the modules of hp41.org's library that Nonpareil+ has no file for (available
`no`; the browser lists them as not available yet, and they cannot be
selected). For each: kind (HP or third party), whether it is available, display name, the MOD header's part number, title and version, author,
publish date, a one-line description, size, the functions as CATALOG 2 lists
them (XROM number and names, read from each page's function table), the
keyboard overlays made for it, its manual and the manual's URL, where the
module file came from and that source's URL, the file's SHA-256, the row of
hp41.org's list it was matched to (`exact` when that row names the module's
file, or names the module as its display name or MOD title does, or by its
part number; `close` otherwise),
and the source of each field (`field_sources`).
`tools/hp41_module_browser.py` writes it, and `native/hp41_module_browser_data.c`
from the same rows, from:

- the module files here and `ncd/41c/82143a.mod`: header, pages and function
  tables (decoded as V41 R9O's `MODFile.c` and `native/module_info.c` decode
  them);
- `roms/MODULES-provenance.md`: a third-party module's author;
- the part number (Ángel Martin's modules put a date there) or the copyright
  years in the header: the publish date. HP's modules have none here;
- `browser-notes.tsv`, written by hand: each module's description (a module
  with none here takes the description of its row of the list), its manual
  (the English edition's item on literature.hpcalc.org, when there is one,
  as the archive's index of 2026-12-10 lists it) and its overlays (files
  under `nui/overlays`);
- `hp41org-modules.tsv`: the list of the modules in hp41.org's module
  library (227 rows: name, part number, publish date, author, transcriber,
  whether hp41.org has an overlay and a manual and literature.hpcalc.org a
  manual, the module's ROM file and a description), as `python3 -I
  tools/hp41_module_browser.py --import-xlsx` exports it from a spreadsheet:
  do not edit it. The ROM file names a bundled module's file (`OSX_BS4X*.MOD`
  each file it matches; a converted module, its ROM image as
  `rom-conversions.tsv` gives it, for a module from hp41.org's library). A bundled module takes the author, date,
  description, manual and overlay of its row only where the module and the
  notes give none;
- `hp41org-match.tsv`, written by hand: which row is which bundled module
  where the row names no file (Extended IL, Mahjong and PowerCL are not
  matched), with the reason for each match that is not exact, and the
  literature.hpcalc.org item of rows' manuals. A manual or overlay hp41.org
  has, with no link known, is shown as "on hp41.org".

`python3 tools/hp41_module_browser.py --check` fails when either output is not
what the inputs give (ctest `hp41-module-browser-catalog`); `tests/hp41_module_browser.c`
checks the catalog against the bundled files and overlays.

hp41.org's robots.txt disallows its module library (LibView.cfm) and its
downloads to programs, so no tool here downloads from the site; the catalog
gives the library's page as the source URL of every third-party module,
bundled or not.
