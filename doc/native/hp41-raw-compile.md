# HP-41 RAW compiler

`tools/hp41_raw_compile.py listing.txt out.raw` turns an HP-41 mnemonic listing
(an 82143A printer tape or a Users' Library listing, transcribed as text) into a
RAW program that the existing import (`native/hp41_program.c`) loads.

The listing accepts step numbers (optional), `;` comments, global and local
labels, GTO/XEQ by name, number and IND forms, registers and stack letters
(including the synthetic registers the ROM names), text and append text, numbers
with exponents, `XROM n,m`, and `BYTES hh hh ...` for synthetic lines, which
are written as the bytes given. Printer glyphs (Σ+, X≠Y?, ENTER↑, R↓, √X ...)
are accepted as well as their ASCII spellings (SIGMA+, X#Y?, ENTER^, RDN, SQRT).

## What is checked

- The one-byte function table, `tools/hp41_opcodes.tsv`, is derived from the real
  ROM (`tools/hp41_opcode_table.py`): each row is what the emulated 41CV shows
  for that byte. Nothing in it comes from documentation.
- `tools/hp41_raw_check.py` imports the compiled RAW program into an emulated
  41CV and steps it (`np-hp41-listing`, `tests/hp41_listing.c`); the text the ROM
  shows for each step must equal the listing line. This checks the compile by
  the ROM's own decoding of the bytes.
- `tools/hp41_raw_keyed.py` is the independent compile: it keys each line into
  a 41CV (`np-hp41-keyed`, `tests/hp41_keyed.c`) and exports the program the
  calculator itself compiled, then compares the bytes. Jump offsets and the
  calculator's NULL padding are normalised; BYTES, XROM and END lines and any
  symbol with no ALPHA key are skipped.
- CTest `hp41-raw-compile` runs all three on `tests/fixtures/hp41/compile-forms.txt`
  and checks that a changed byte is caught.

## Module functions

Functions of plug-in modules compile to `XROM n,m` by name (PRA, PRX, CLK24, ALENG ...).
`tools/hp41_xrom_names.tsv` is derived from the ROM by `tools/hp41_xrom_names.py`: with the
module plugged in, the 41 shows the name for each XROM id and function. Sets: the printer
(id 29), Time (26), Extended Functions (25), the card reader (30), the wand (27) and the
41CX's built-ins. `--modules a,b` on the compiler selects sets. The ROM listing check
takes the module files as extra arguments; the keyed check skips module functions (the
ROM listing covers them) and names with digits (digits typed in ALPHA come out as letters).

## Not covered yet

Module functions that take an operand. The pac modules' own programs are called by
`XEQ "NAME"`, which compiles as any other global call.
