# HP-41 Users' Library books

This is what is in `pacs/programs-ul-41`, how it is checked, and what to look at.

## What is there

40 HP Users' Library books for the HP-41, from the scans on literature.hpcalc.org (pinned in
`tools/fetch_pac_manuals.py`, used with your authorisation), plus the Standard Applications Handbook:
the 36 English Solutions books, SC-2 Civil Engineering, SC-5 Surveying, Applied Statistics I (your English scan, cross-checked
against the French edition) and II, and the Standard Applications Handbook.

433 programs, each a transcription of the printed 82143A listing, shipped as a UTF-8 .txt file that the importer assembles in memory, with 407
worked-example scripts from the books. A book's own README has the manual file and SHA-256, the title and part number as printed, one
row per program, and its differences. Nothing is constructed: every listing is read from the page.

## In the Program Library

On the HP-41C, 41CV and 41CX the Program Library lists these books like the other application books: pick a book and a
program and it is imported into program memory (the programs are RAW user code, not keystrokes). Every program is listed on
every HP-41, whatever its memory. A program the
calculator cannot hold now says how many more bytes it needs, and why: the room is what the 41 has at this moment - 64
registers on a bare 41C, 64 more for each HP 82106A plugged in the Modules window, 320 on a 41CV or 41CX, less the current
SIZE and the programs already in memory - which is the import's own check (`np_hp41_room_for`, `np-program-library-memory-test`).
The reason names the largest SIZE that leaves room when a smaller SIZE would do, or says that even an empty memory at SIZE 000
could not hold the program, and then, on a 41C, to plug in memory modules or use a 41CV or CX. Load on such a program shows the
reason and changes nothing. Each entry also says the SIZE the example sets, and the plug-in modules it uses (printer, card
reader, Time and Extended Functions on a 41CV), which you plug in from the Modules window. A program that fits while its
example's SIZE would not is listed as fitting, with that said.

As the calculators power on, there is little room for programs: a 41C comes up at SIZE 017 and a 41CV at SIZE 273 (322 bytes
for programs, 167 of the 433 programs need more), a 41CX at SIZE 100 (1533 bytes, 4 need more). At SIZE 000 with nothing else
in memory, a bare 41C holds 350 of the 433 programs (all 40 books), a 41C with one module 419, with two 428, and with three,
four or on a 41CV or 41CX all 433. The manifest's `41cv`/`41cx` tag only records which emulated model the example was run on.
The manifest entry format is in `native/program_library.h` (`format="hp41"`, `bytes`, `size`).

## Text and RAW interchange

The 433 original RAW programs occupy 136,436 bytes. The printed listings occupy 708,580 bytes in UTF-8, including step numbers and transcription notes. RAW is compact and works directly with existing binary tools. Its instruction bytes can feed a barcode encoder, which supplies the barcode framing and renders the bars. The RAW file itself contains program bytes.

Text makes a listing readable and editable outside the emulator. A mnemonic can omit a synthetic opcode, a cached offset, a global key assignment or the exact character byte. The disassembler checks each mnemonic by assembling it and uses `BYTES` when necessary. The original transcriptions retain their printed spelling and comments. Every shipped listing reproduces its original binary, including programs containing synthetic steps.

## How it is checked

Run a single book with `python3 tools/ul_41.py check <book>`. CTest runs
the full collection as the `hp41-ul-books` case of the release-only `program-corpora-release` batch
(configure with `-DNP_RELEASE_TESTS=ON`; tools/ctest_areas.md).

1. The reference compiler and native assembler reproduce every original RAW SHA-256 from the shipped text. The one-byte function table is derived from
   the real ROM, not from documentation (`doc/native/hp41-raw-compile.md`).
2. The emulated 41's own ROM lists each compiled program back, and every line must equal the printed listing line. A mistyped step
   shows up here.
3. Each keyable line is compared with the bytes an emulated 41 compiles from
   the corresponding keystrokes. Within the full run, identical keyboard
   commands reuse the ROM output, keyed by the executable, skin, ordered
   modules and keystrokes. Every source line still has its own byte comparison.
4. The book's worked examples run as scripts on an emulated 41CV or 41CX with the needed modules plugged in, with the book's values.
5. The Standard Applications programs are also compared step by step with the user code in `STANDARD.MOD`.

A program with no worked example and no printed formula has only checks 1 to 3 (its README row says so). Ten programs of SC-2's
36 Beams are checked against beam-theory formulas instead of printed examples.

## Open items for you

- **Printed errors, kept as printed.** The listing is the book's, and the script expects what the calculator shows, with the book's
  value in a comment. Examples: Geometry Sine Plate (`GTO 11` and `XEQ 11` look swapped); Electrical 04 step 136 (`RCL 19` is outside
  the book's SIZE; `RCL 10` makes the example match); Chemical 09d (the program returns the reciprocal of the documented relation);
  Fluid 03 (`GTO 17` with no `LBL 17`); Calendars 04 (the example says SIZE 001, the program needs 002); 1979 Taxes 01 (the example
  does not match the listing); Mechanical 03, 05 and 10, Home Construction 02 and Small Business 05 (misprinted example values; the
  README gives the correct ones); 1984 Taxes T4 (two constants printed short).
- **Faint or ambiguous cells.** 50 lines are marked `; LOOK` in the listings: a cell the scan does not show clearly, settled from the
  book's description or example. Where the example does not exercise the step (a rate digit, a trailing space in a text line), it is the
  least certain part. The READMEs name the cases.
- **The tape's parentheses.** The 82143A prints the characters `(` and `)` as angle-bracket glyphs. The ROM and the book's example
  displays agree on parentheses, so the listings use them.
- **Standard Applications vs STANDARD.MOD.** Six programs match the module step for step. Four (Calendar, Arithmetic Teacher,
  Hexadecimal-Decimal, Financial) differ: the module looks like a later revision. The table is in that book's README.
- **Not scripted.** Programs that read data cards or the cassette (Surveying 09b/c, Small Business 01, Time 01b, Structural Design's
  cassette routines), timed games (Wumpus, Planet Lander, Simon), where only steady displays can be checked, and a few examples the books elide. The READMEs list them. The Time book's cassette
  LOAD/STORE listing is kept as `.lst.hold`: the compiler has no HP-IL function names yet.
- **Calculator display differences.** Where the book prints a value without a thousands comma or with fewer decimals than the
  calculator shows, the script expects the calculator's text and the README lists it. These are formatting only.

## Program interchange

The shipped .txt files are UTF-8 transcriptions with comment headers for model, title and source. Existing .lst files still import. Calculator states retain the assembled program in RAM.

V41 R9O uses a *.raw filter in both its Get User Code and Save User Code dialogs. Its source distribution contains 466 RAW programs. The i41CX+ Mini-Manual lists RAW and TXT for program transfers. HP41UC's guide identifies TXT as a text listing, P41 as the FTP archive format, LIF as a transfer format for ILPer, Trans41 and DOSLink, and RAW as an exchange format for V41 and LIFUTILS. These formats provide no reason to require a .lst suffix. Nonpareil uses literal BYTES records for some synthetic instructions, so use the assembled RAW for byte-exact interchange. [V41 R9O source](https://hp.giesselink.com/V41/V41R9O-Source.zip) · [i41CX+ Mini-Manual, File Extensions](https://www.alsoftiphone.com/i41CXplus/i41CXplus_MiniManual.pdf) · [HP41UC format table](https://github.com/jimlawton/hp41uc/blob/4cd5cb0462a370a7a68c52977ce1783b8ebde825/Source/hp41uc.c#L1538-L1554)
