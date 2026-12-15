# Third-party HP-41 modules

A port's drop-down in the HP-41 Modules window starts with **Browse
Modules…**, then lists HP's modules that port takes, the third-party module in
the port and the ten third-party modules used most recently (loaded, or picked
in the browser), then **From file…**. It is blank until a module is picked:
there is no **Choose…** entry. **Browse Modules…** opens the **HP-41 Modules
Browser**: every bundled module with its author, publish date and description
(a module of hp41.org's library with no file would be listed as not available
yet: its name, author, date and manual), shown by third party (first), HP or
all, with a search. A splitter between the list and the details sizes them,
and is remembered. Selecting one shows
everything known about it below the list (its part number, title and version,
size, functions, overlays and manual, with a link to the manual on
literature.hpcalc.org when there is one), and **Select** puts a bundled module in the port's
drop-down, ready to load. On the Web the list is the one for the port chosen
beside it, and a module in the port that was uploaded is listed but cannot be
loaded again from the list. The catalog is `roms/41-modules/browser-catalog.tsv`
(roms/41-modules/README.md).

This page describes the bundled modules and their compatibility with the
HP-41C, HP-41CV and HP-41CX.

## ROM images (.ROM)

**From file…** (the Web's **Upload module…**) takes an HP-41 ROM image as
well as a module file. A `.ROM` file is one or more 4K
pages, 4096 ten-bit words each stored as big-endian 16-bit numbers (8192
bytes a page). The image is converted to a MOD1 module file by the rules of
`tools/hp41_rom2mod.py` (`native/hp41_rom.c`): every page ROM, its function
table flagged when it starts with an XROM number (0-31) and a function count
(1-64), its ID the four characters at 0xFFE..0xFFB, the words unchanged. The
header's Title and each page's Name are the file's name without `.ROM`;
Original is 1, the category 5 (custom peripheral), and nothing else is
filled in. The converted file is then loaded like any module file, so the
port, a saved state, the recent modules and the port's label all refer to
it:

- Windows: `%LOCALAPPDATA%\NonpareilPlus\ConvertedROMs\<name>.MOD`;
- Android: `ConvertedROMs/<name>.MOD` in the app's files folder;
- Web: `/ConvertedROMs/<name>.MOD` in the page's file system, for the
  session, then plugged in as an uploaded `.MOD` is (the page keeps no
  copy of an uploaded module between visits).

The same image converted the same way gives the same file. A different file
already there under that name is never overwritten (it may be plugged in, or
saved in a state): the next free `<name>-2.MOD`, `<name>-3.MOD`, … is used.

How the pages are laid out:

- one page: any port page;
- two pages: the lower and the upper page of a port, unless they are banks
  of one page;
- three or more: banks of one page (at most 4) or banks of a lower and an
  upper page (at most 4 each, the lower page's banks first, as
  `41Z_BS_2X2.MOD` and `SMATH44_4x4.MOD` order them) when that is evident,
  otherwise pages in file order from a port's lower page.

Banks are evident when two pages have function tables with the same XROM
number, which two visible pages cannot have: banks of one page when every
table has that one number (OS/X, HP-16C_BS, GJM 2E, HELPSYS), of a lower and
an upper page when each half of the file has its own (41Z_BS_2X2, SMATH44,
SNDMATRX4_BS). When no two tables share a number but a later page begins with
two zero words (no XROM number, no table) after a first page that has a table,
as the second bank of `IR-PRINT.MOD` does, the pages could be either, and the
HP-41 Modules window asks: separate pages (for two pages, "A lower and an
upper page") or banks. Fixed pages (a module documented for page 6, say) and
mixed layouts (a page and a bank-switched page, as ADVANTAGE and POWER_CL
have) cannot be told from the words; such an image loads in one of the
layouts above, and its MOD file should be made with the layout it needs.

An image that is not a whole number of 8192-byte pages, has more than 8
pages, or holds a word above 0x3FF is refused with that reason, and nothing
changes. `tests/hp41_rom_load.c` (ctest `hp41-rom-load`) checks the layouts
against the bundled modules, the bytes against `tools/hp41_rom2mod.py`, the
refusals, and runs a converted SandBox and SandMath.

## The list

`native/hp41_ports.c` (`np_standard_modules`) is the one table: file, part
number, display name and, for a module whose MOD header gives no part number,
its MOD title (how the header is recognised). Every frontend lists the table in
its order, and names an installed module by it:

1. HP's modules, "HP 82104A Card Reader" to "HP 82242A Infrared Printer
   Module": the 82xxx part numbers by part number, then the application pacs by
   name ("HP 00041-15055 Advantage Pac" first).
   Then HP's three modules from systemyde's 41CL ROM images, the Automatic
   Start and Cassette Duplication Module, the Extended I/O Module and the
   Service Module (a diagnostic ROM), by name.
2. The third-party modules by name (digits before letters), 409 of them,
   from hp41.org's module library and systemyde's 41CL ROM images
   (`roms/41-modules/README.md`).

The 34 bundled first:

| Display name | File | MOD header title | Author, license (header) | Pages |
| --- | --- | --- | --- | --- |
| 41Z Complex | 41Z_BS_2X2.MOD | 41Z DeLuxe BS2x2 (44F) | Angel Martin; GPL | 2 pages, banks 1-2 |
| Advantage Application | ADV-APP.MOD | Advantage Application ROM | Grapevine Publications; "Reproduced by Permission" | 1 |
| AECROM | AECROM.MOD | AECROM Module | Redshift Software; GPL | 2 |
| Algebra | ALGEBRA.MOD | Algebra Module | Angel Martin and others; GPL | 2 (lower and upper page) |
| Alpha ROM | ALPHA.MOD | ALPHA ROM | Ángel Martin and others; GPL | 1 |
| Assembler 3 (ZEPROM) | ASSEMBLER3.MOD | Assembler 3 | (none) | 1 |
| ASTRO-10000 | ASTRO10000.mod | ASTRO10000 | Jean-Marc Baillard; "GNU" | 2; the second has no function table |
| CCD | CCD.MOD | CCD Module (B) | W&W Software Products; GPL | 2 |
| Chess | CHESS.MOD | hp41 Chess Module V3 | Claude Roeltgen, V. Albillo & Others; GPL | 2; the second has no function table |
| David Assembler | DAVID.MOD | David Assembler (2C) | David A. van Leeuwen; GPL | 2 (the second is label data) |
| EXT IL (Skwid Ink) | EXT-IL.MOD | Extended IL ROM | Skwid Ink; (none) | 1 |
| Forth-41 | FORTH.MOD | FORTH 41 | Serge Vaudenay; "Reproduced by permission" | 2, fixed pages 04 and 05 (07 on the 41CX) |
| Fun Stuff | FUNSTUFF.MOD | Fun Stuff Module | Ángel Martin and others; GPL | 4: 16K, two ports |
| HEPAX | HEPAX.MOD | Standard HEPAX Module (D) | VM Electronics; GPL | 4 banks of one page, 2 RAM pages |
| ICEBOX | ICEBOX.MOD | ICEBOX ROM | Geir Isene; GPL | 1 |
| Library 4 | LIBRARY4.MOD | Library#4 Rev.R59 | Angel Martin and others; (none) | 1, fixed page 04 |
| Mahjong | MAHJONG.MOD | Mah-Jong Scoring ROM | Swap Disk; GPL | 2; the second has no function table |
| NEXT.ROM | NEXT.MOD | NEXT ROM | Sebastian Toelg; GPL | 1 |
| OS/X | OSX_BS4X.MOD | AMC OS/X Module - 4x Banks & Lib#4 - R51 | W&W, Angel Martin; GPL | 4 banks of one page |
| Paname | PANAME.MOD | PANAME ROM | Barizien, Dhénin; by permission on HP41.org | 2 |
| Polynomial | POLYN_8K.MOD | POLYNOMIAL ROM | Angel Martin & JM Baillard; GPL | 2 (lower and upper page) |
| PowerCL | POWER_CL.MOD | CL_UTILS Bank-Switched (BS) | Angel Martin & others; GPL | 2 banks of one page, and a third page |
| PPC ROM | PPC.MOD | PPC ROM | PPC; (none) | 2 |
| Quaternion | QUATERNION.MOD | QUATERNIONS | Jean-Marc Baillard; GPL | 2 (lower and upper page) |
| Rampage | RAMPAGX4.MOD | Rampage4 w/Lib#4 | Hakan Thörgren & Ángel Martin; GPL | 1 |
| Rubik's Cube | RUBIKS.MOD | Rubik's Cube Solver | Julian Perry; GPL | 1 |
| SandBox | SANDBOX.MOD | SANDBOX ROM | Ángel Martin and others; GPL | 2 (lower and upper page) |
| SandMath | SMATH44_4x4.MOD | SandMath-V-#9 Bank-Switched 4x4++ (8.8) | Angel Martin and others; GPL | 2 pages, banks 1-4 |
| SandMatrix | SNDMATRX4_BS.MOD | Advanced SandMatrix 4Y+ | HP, W&W, Angel Martin; "GNU" | 2 pages, banks 1-2 |
| Skwid Barcode | SKWIDBC.MOD | Skwid Barcode | (none) | 1 |
| Sudoku | SUDOKU.MOD | SUDOKU Module | JM Baillard & Angel Martin; GPL | 1 |
| ToolBox4 | TBOX4_L4.MOD | Toolbox-4 w/Lib#4 | Diverse authors as noted; GPL | 1 |
| Unit Conversion | UNITCONV.MOD | Unit Conversion V3 | Angel Martin and others; GPL | 1 |
| ZENROM | ZENROM.MOD | ZENROM | Zengrange; by permission on hp41.org | 1 |

Display names follow the module titles: "NEXT.ROM" is the file
titled *NEXT ROM*, "ToolBox4" *Toolbox-4 w/Lib#4*, "Rampage" *Rampage4 w/Lib#4*
and "Mahjong" *Mah-Jong Scoring ROM*. "Advantage Application" is Grapevine's
ROM's own name (HP's Advantage Pac is the bundled "HP 00041-15055 Advantage
Pac").
Two of them are worth a word:

- The first page of ALGEBRA.MOD and of POLYN_8K.MOD has the same record name
  and ID ("-POLYROM", `PL-1A`) and both say XROM 06, but they are different
  images (60 and 50 functions): the calculator could not tell the two apart
  with both plugged in.
- Three headers were saved in the wrong character set (the author of
  RAMPAGX4.MOD, the copyright of RUBIKS.MOD, the comment of POLYN_8K.MOD).

Origin and hashes: `roms/41-modules/README.md`, where the module files are. Every
package ships one provenance file in its modules folder,
`MODULES-provenance.md`, copied from `roms/MODULES-provenance.md`: the HP
modules, then a single table of the third-party modules (display name, header
fields, pages, SHA-256), the comparison with V41 R9O and notes on the headers.
`tools/prepare_models.py` reads `np_standard_modules` in
`native/hp41_ports.c` for the files to bundle, so `models.json` "modules", the
Web's list, is in that table's order as well.
`tests/test_hp41_module_sources.py` checks that `roms/MODULES-provenance.md`
gives every bundled module a row with its SHA-256 and that every staged file
matches it, that the four modules converted from ROM images convert again to
the same files (`tools/hp41_rom2mod.py --check`), and that no provenance names
a person's archive or list; `tests/hp41_ports.c` checks the table's order and
names, and that the staged provenance file lists every module.

### The modules added from hp41.org's module library

The other 201 are listed, with their header fields and pages, in
`roms/MODULES-provenance.md`. Four of them, DISASM 4E, the IEC 287 Module, the
MINDEF MORTAR Module and the Play ROM, are ROM images in the library
(DISASM4E.ROM, iec287.rom, MORTAR.ROM, PLAY1C.ROM): `tools/hp41_rom2mod.py`
writes each as a MOD file, a single page that goes in any port page, the ROM
words unchanged and the header taken from hp41.org's listing.

### The modules added from systemyde's 41CL ROM images

174 modules, and newer revisions of the Math Pac (1D), NEXT (2C), Sudoku (1C)
and Time Value of Money (1G), come from the ROM images the HP-41CL loads, set
261128 (https://www.systemyde.com/hp41/files.html). `tools/hp41_rom2mod.py`
writes each as a MOD file from its images in page order (`NAME.ROM@2` is bank
2 of the page before it): one page goes in any port page, two in a port's
lower and upper page, more from a port's lower page in file order, and a
bank-switched module keeps every page's banks together (the 120mm Mortar
module, two pages of two banks). A filler page of zeros or ones and the empty
second half of a 16K image are left out. The HP Service Module is fixed at
page 4, where the HP-41 looks for a ROM that takes over at power-on (the
service module's SELECT TEST); the HEPAX Periodic Table keeps the low ten bits
of each word (`--low-10-bits`): its images, saved from the HP-41CL's 16-bit
memory, have 17 words in their data with higher bits set, which the HP-41's
10-bit bus never reads. The header takes the module's name,
version and author as reviewed, and the upgrades keep their file names, title
and part number, so saved states and recent lists still find them.
`tools/test_hp41_module_catalog.py` runs CATALOG 2 with a sample of them on
the 41C, 41CV and 41CX: one, two, three and four pages, the bank-switched one,
an HP module and two upgrades.

The library's modules that are not bundled on purpose are in
`roms/41-modules/not-bundled.tsv` with the reason: eleven need hardware
Nonpareil+ does not emulate (CLUTILS and CL Expanded Memory for the HP-41CL
board; Eramco's ES-41 and MLDL OS X10/X11; MCTEST and Zeprom for EPROM
programming; ProtoCoder2, ProtoPARIO and ROAM-OA for the ProtoCODER and MLDL
boards; NOV CHAP rom 1 for the NoV modules), and three hold the same ROM as a
bundled module (PK1B Flag (Keyable), PK3E Time (Keyable), Toulouse Math ROM).
The HP-41 Modules Browser does not list them. Four modules that need the HP-41CL or other
hardware for some of their functions stay bundled, since the rest of them
work: POWER_CL, Power_CL Extreme, TTLRKL and NEXT.

- `tests/hp41_module_load.c` (CTest `hp41-module-load`) validates every bundled
  third-party file with `src/mod1_file.c`, plugs each into an HP-41CX through
  `np_module_install` (with Library 4 for the modules that need it), turns the
  calculator off and on, and takes it out again.
- `tests/hp41_module_run.c` (CTest `hp41-module-run`) picks some in the
  browser, loads them and runs one function of each.
- Four groups of files share the part number or the title that identifies a
  module: OS/X and its versions for page 6 and page 7, the two 41Z ROMs
  (41Z.MOD and 41Z_44.MOD), the two Civil Engineering ROMs (CIVUSER.MOD and
  CVLENG.MOD) and the two Elliptic ROMs (ELIPAPPS.MOD and ELLIPTIC.MOD). Each
  is named by its own file in the module lists, but the "no module twice" rule
  takes the files of a group for one module: only one of them goes in at a
  time.
- Two files have a '+' in their name (FORTH+.MOD, DERIVE41+.mod), as hp41.org
  has them.

## What the modules do on the real ROMs

`tests/hp41_module_catalog.c` (CTest `hp41-module-catalog`, 102 runs: the 34
modules bundled first on the 41C, 41CV and 41CX, one per process) for each one: validates the
file with `src/mod1_file.c`, installs it through `np_module_install` in every
port it takes, checks every page's place, runs CATALOG 2, keys `XEQ "name"`
into a program and reads the XROM number back, checks the port rules around
it, moves it, and saves and restores a state with its RAM written.

| Module | 41C | 41CV | 41CX |
| --- | --- | --- | --- |
| Forth-41 | os | os | os: pages 04 and 07 |
| OS/X | replaced | replaced | replaced |
| Library 4 | none | none | none |
| SandMath | os | os | blocks-empty |
| 41Z Complex | os, private | os, private | blocks, private |
| CCD | blocks | blocks | blocks |
| Fun Stuff | os | os | blocks; fills two ports |
| the other 27 | os | os | blocks |

"os": the catalog lists each ROM page's header, then its functions; on the
41CX from the page's first header on (below). "blocks": the 41CX lists the
headers until R/S, then ENTER^ lists the functions after the header shown.
"replaced", "none", "private" and "blocks-empty" are explained below.

- The MOD loader read all 34 files: every header and page record validates,
  bank-switched groups land on one page, HEPAX's RAM is writable and survives
  a save. **Nothing was worked around.**
- Fun Stuff is 16K in four pages: it fills its port and the next (pages 8-B
  from port 1). It goes into ports 1 to 3 and the calculator refuses port 4,
  where its pages would run past page F. The port rules do not know that it
  takes two ports: the drop-downs still offer every module for the port it
  fills, and the calculator then refuses them.
- Checksums: the pages of AECROM, ASSEMBLER3, CCD, DAVID, EXT-IL, FORTH, ICEBOX,
  NEXT, PANAME, PPC, SANDBOX, SKWIDBC and ZENROM verify. The others and HEPAX's
  bank 1 do not: the word at 0xFFF is not the sum of the page. That is how the
  files are; the calculator does not check.

### Forth-41 on the 41CX

FORTH.MOD's page records fix its two pages at 04 and 05, and nothing else in
the file says where else it could go (the header's and the pages' custom
fields are zero). The file is byte for byte the FORTH.zip of hp41.org's
"FORTH 41+ ROM" item. On the HP-41CX the Time module occupies page 05.

The ROM is also placed at 07, where the CX has room (its pages 0 to 3 are the
operating system and the Extended Functions, 05 the Time module; 06 and 07
are the HP-IL module's when that is plugged in):

- The blueprint of the upper page in the same hp41.org item (Angel Martin,
  2014) notes at its READEM routine: "this rom was supposed to be plugged in
  page #7".
- The Clonix-41 project's CX-Forth file (2008), "a modified Forth-41
  rearranged to run into CX machines", has the same ROM words in both pages
  and the second page record at 07.

So the installer now honours that placement: when the calculator already uses
page 05, Forth-41's second page goes to page 07 (`sim_fixed_page_target`,
`src/proc.c`; the rule is keyed on the MOD title "FORTH 41"). On the 41C and
41CV, where page 05 is free, the pages stay at 04 and 05. A refusal is still
right when the page needed is taken: with the HP-IL module plugged in (pages
06 and 07), Forth-41 is refused by name, "Forth-41 needs page 07 inside the
calculator, which the module in port 3 uses. Nothing changed.", and the other
way round the HP-IL module is refused after Forth-41. A saved state brings
the pages back where they were. `tests/hp41_ports.c` and the catalog test
cover the three models.

With Forth-41 at 04 and 07 the 41CX installs it in every port, CATALOG 2 lists
"FORTH 41" among the headers and ENTER^ lists its 63 functions, and `XEQ
"CRFRAM"` is stored as XROM 9,01. `XEQ "FORTH"` from the keyboard clears the
display and starts the Forth editor (the line begins with "OK"); while keys
are typed the core reports "illegal opcode 318 at 49ed", an instruction of
Forth's lower page that it does not define. On the 41C and 41CV `XEQ "FORTH"`
shows "TRY AGAIN" at 04 and 05 (and on the 41CV at 04 and 07 as well).

Two things are left as they are:

- Forth's own code has two-word calls into page 07: 26 in its lower page (in
  the routines at 49DB, 4B72, 4B8D, 4D0B and 4D77) and 18 in the upper page's
  WRTEM and READEM (5E74 to 5FC1), as the blueprint lists them. It marks
  READEM "PORT DEP: Checks for HP-IL" and resolves those addresses to the
  HP-IL module's routines (FLSCH, RWCHK, ...). With Forth's second page at 07
  the calls land in Forth's own page instead. The catalog session does not
  reach them.
- The undefined instruction 0x318 at 49ED is in the file (the blueprint shows
  the word as 3A8 there, "WRIT 14(d)", a guess); defining it is a matter for
  the core, not the loader.

### CATALOG 2

- On the 41C and 41CV the catalog lists every ROM page's header and then its
  functions; for 32 of the 33 modules with a function table the listing is
  exactly the table, page by page (123 lines for the PPC ROM, 128 for SandMath,
  128 for SandBox). OS/X replaces the catalog (below). A module's further
  headers (its other names longer than seven characters: "-ARR FNS" of the
  CCD, "-DISPLAY" of the Alpha ROM, "-BRD GAMES" of Chess) are listed as
  their own lines.
- The HP-41CX lists, until R/S, the names too long for XEQ (more than seven
  characters) as the ROM headers; ENTER^ on one lists the functions after it
  and goes on with the pages after it (Owner's Manual vol. 2, section 9). The
  CCD module replaces CATALOG 2 with its own, which works this way on every
  model. Both list the functions of 31 modules from each page's first header
  on (the pages that begin with a shorter name are below). Three do not:
  - **SandMath on the HP-41CX**: both headers are listed, but ENTER^ on either
    lists nothing. On the 41C and 41CV all 128 functions are listed, and on
    every model `XEQ "AGM"` is stored as XROM 3,04, so the function table is
    read; only the CX's function block comes up empty. Not explained.
  - **OS/X on every model** replaces CATALOG 2 with its own, which here lists
    nothing and ends. Its functions are still reached by name (below).
  - **Library 4** has no function table, so no catalog line.
- Four pages of four modules begin with a name of seven characters or fewer,
  which the 41CX does not list as a header, or with none that is longer; the
  functions before the page's first header are in no block on the CX (all are
  listed on the 41C and 41CV): Chess's "-CH 136" (functions 01 to 17, among
  them the CHESS program), the 41Z's "^IM/AG" (01 to 19), Paname's "RDRAW"
  (01 to 05), and the PPC ROM's upper page, "SR", which has no long name at
  all.

### XROM numbers

`XEQ "name"` keyed into a program while the module is in is stored as the XROM
number of its page and its number in the function table (appendix H), and stays
that way with the module out: checked for one function of each page with a
name that can be keyed, in 32 modules (SandMath 3,04 and 2,05; the PPC ROM
10,01 and 20,02; SandBox 8,02 and 13,01). Not checked: Library 4 (no function
table), 41Z Complex (below), and functions that ask for their argument (such
as SandBox's BIT56), which leave XEQ waiting for it.

The modules keep the XROM numbers their authors gave them, and many share
one. The Owner's Manual (appendix H) says not to use two ROMs with one number
together; the calculator takes the one it finds first. The port rules do not
check this. The bundled modules that share a number:

| XROM | Modules |
| --- | --- |
| 01 | 41Z Complex (lower page), HP Math Pac |
| 02, 03 | David Assembler, SandMath (upper page), HP Stat Pac; SandMath (lower page), HP Surveying Pac |
| 04 | 41Z Complex (upper page), ICEBOX, HP Financial Decisions Pac |
| 05 | OS/X, Paname (lower page), ZENROM, HP Standard Applications Pac |
| 06 | Algebra (lower page), Alpha ROM, Polynomial (lower page), HP Circuit Analysis Pac |
| 07 | Algebra (upper page), HEPAX, HP Structural Analysis Pac |
| 08 | Chess (lower page), Rubik's Cube, SandBox (lower page), Skwid Barcode, HP Stress Analysis Pac |
| 09 | CCD (lower page), Paname (upper page), Forth-41, Polynomial (upper page), HP Home Management Pac |
| 10 | PPC ROM, Fun Stuff, Mahjong, Unit Conversion, HP Games Pac |
| 11, 12 | CCD (upper page), HP Real Estate Pac; PowerCL, HP Machine Design Pac |
| 13 | SandBox (upper page), ToolBox4, HP Thermal & Transport Science Pac |
| 15 | PowerCL, NEXT.ROM, Quaternion (lower page), HP Petroleum Fluids Pac |
| 16 | Quaternion (upper page), Sudoku, HP Petroleum Fluids Pac |
| 17 | Rampage |
| 19 | Advantage Application ROM, and HP's "X"-marked pacs |
| 22, 24 | SandMatrix, HP Advantage Pac |
| 23 | ASTRO-10000 |
| 27 | EXT IL, HP 82153A Barcode Wand |

## What the core and the installer do not support yet

- **SandMath needs Library 4 too**: without it, on the 41CV, `27 XEQ "CBRT"`
  leaves 27 in X; with Library 4 in another port it gives 3. The browser's descriptions of SandMath,
  ToolBox4, Rampage and OS/X say they need Library 4.
- **ToolBox4 and Rampage need Library 4**, as their titles say ("w/Lib#4"):
  they call into page 04, where the bundled Library 4 sits, and nothing tells
  the user to plug Library 4 in as well. On the 41CX with ToolBox4 alone, `XEQ
  "OSREV"` runs into the empty page 04 and leaves the display blank; with
  Library 4 in the next port it shows the operating system's revisions, "ROM
  0:N 1:F 2:L". Rampage's `XEQ "CLMM"` behaves differently with Library 4 in
  (register 00 keeps its value) from without it (register 00 is cleared):
  which is right for the Library 4 revision it was written against (R59 is
  bundled), I did not establish.
- **Fun Stuff takes two ports**, and the port rules do not say so (above).
- **41Z Complex** shows "NO LIBRARY" when the calculator is turned on with it
  in, "NO CX/OS" with Library 4 also in, and leaves program memory PRIVATE
  (PRGM mode shows "PRIVATE"), on all three models. The bundled OS/X does not
  change that. CATALOG 2 lists its 128 functions and `XEQ "ZACOS"` from the
  keyboard is found. It also executes the word 0x034 at 0x69E of its upper
  page at power-on, which the Nut core does not define ("illegal opcode 034").
- **AECROM** counts 1004 down in C with the word 0x3EC (page 8, offset 0xBD)
  in the loop whenever the calculator is turned off or on with it in. The core
  does not define 0x3EC and reports it each time; the loop itself, a delay,
  ends on the count. Everything else about AECROM passes.
- **Library 4 with OS/X in**: Library 4's code then runs, and five of its
  instructions (0x1FC at 0x4B92, 0x4B99, 0x4BA4, 0x4BA7 and 0x4FE6; 0x1F8 twice)
  are not defined in the core either. Alone, Library 4 is never executed.
- **ZENROM**: with it in, `f GTO . .` in PRGM mode does not complete (the first
  "." leaves the prompt as "GTO ST _"), so the test keys its program step at
  the program pointer instead. Not checked against the real calculator.
- **SandBox**: after one of its functions is run from the keyboard on the 41CX
  (`XEQ "DECX"` with 5 in X), the display keeps the "XEQ DECX" line until the
  next key is pressed; the function has run (X then shows 4). Not compared
  with the real calculator.

The undefined instructions would be defined by research into the Nut's
undocumented words; none of them is a loader matter. The MOD loader itself
read every file: all headers and page records validate, and nothing was
worked around.
