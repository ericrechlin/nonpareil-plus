# Nonpareil program listings

Program Memory exports a UTF-8 `.txt` file with LF line endings. The first line names the calculator. Older listings may begin with `# Nonpareil program listing 1`, which readers ignore. Header fields and free-standing comments start with `#`. Model identifiers match the calculator, including `15c-192` and `16c-extended` when those firmware variants are active. A listing may have a title and multiple sources. When importing into Program Memory, omit the model line to use the current calculator.

```text
# model: 97
# title: Reliability: Intra-Class Correlation
# SET STATUS: flags 0-3 off, DEG, FIX 2.
001 21 11      LBL A
002 35 -55 07  STO + 7
003 53         X^2
```

## Keyboard instructions

Write the step number, one space, the calculator's key-code groups, and the mnemonic. Pad the key-code field to the model width below, then add two spaces. A whole-file or inline comment can carry setup and source notes. For an inline instruction comment, use two spaces followed by `# `. Hashes in names such as `#B` and `RAN#` are part of the name. A comment on its own line stays with the following step. An inline comment stays with its own step. Changing or deleting a step drops its comments. Comments after the last step stay at the end.

| Models | Step number | Code field | First mnemonic column |
| --- | --- | --- | --- |
| HP-55 | 2 digits | 3 | 9 |
| HP-65 | 2 digits below 100 steps, otherwise 3 | 5 | 11 or 12 |
| HP-10C, HP-33E, HP-33C | 2 digits | 7 | 13 |
| HP-12C, HP-19C, HP-25, HP-25C, HP-29C, HP-38C, HP-38E | 2 digits | 8 | 14 |
| HP-11C, HP-15C, HP-16C, HP-34C, HP-67 | 3 digits | 8 | 15 |
| HP-97 | 3 digits | 9 | 16 |
| HP-95C | Slot letter and 3 digits, as in `A-001` | 8 | 17 |

The HP-65 numbers are reference ordinals. On the HP-95C each slot starts at `001`. Keep a slot's rows together. Preserve signs, dotted operands, and branch addresses, including their leading zeros. Use uppercase hexadecimal key tokens on the HP-16C and preserve the HP-95C display's letter-and-digit JUMP operands, such as `d9`.

Separate key-code groups with single spaces. With exactly three groups, use two commas on the HP-11C, HP-15C and HP-16C (`42,21,13`), and one comma on the HP-12C (`43,33 23`). A trailing ` u` on the HP-15C indicates the stored USER modifier (`44 15 u`). It occupies part of the code field.

Each row represents a stored step. On the HP-55 a shift is its own step and a signed GTO such as `-07` is a single code. On the HP-65, a merged word such as `33 04` is one step, while a separate GTO and its label operand occupy two steps. The HP-65 program editor can omit trailing cleared words because applying the listing fills those words with NOPs. HP-67 and HP-97 negative and multi-part codes stay in their original model encoding.

The [cross-reference](program-command-cross-reference.md) describes instruction coverage. To obtain the exact ASCII export vocabulary, run `np-program-command-xref --listing-reference` from a native build. The TSV lists each cataloged encoding, its original display name, and the spelling emitted by the writer. It includes firmware variants and the twelve HP-15C USER encodings. Separate HP-55 shift words give the following step its shifted meaning.

The pause instruction is written as `PSE` on every model that implements it. The reader also accepts `PAUSE`.

Two optional header comments describe how a listing uses the calculator during translation. Write `# keyboard-statistics: yes` when the program accesses the statistics registers and samples are entered with the keyboard's Σ+ key. Write `# indirect-index-max: 5` for an HP-19C or HP-29C program whose documented indirect selectors are integers from 1 through 5. The upper bound can be any digit from 1 through 9. This lets the translator use register I on calculators that take their indirect selector from I.

## HP-41

Follow the header with one ordinal, one space and the mnemonic or literal form. Use two digits below 100 steps and three digits from 100. The mnemonic begins in column 4 or 5 respectively. Keep quoted Alpha and label operands, using `\xHH` for escaped bytes. The reference includes fixed encodings and module opcodes. The assembler also accepts operand forms such as `STO + 07`, `RCL IND 05`, `LBL "LVA"`, `GTO "LVA"`, `XEQ "LVA"`, `XROM 29,01`, and Alpha append as `|-"text"` (also `├`, `⊢`, `⊦` or `>` before the quotes). CX functions are accepted by name, with `#` or `≠` for not equal, and a two-digit operand may follow its function without a space (`ST+10`, `SF09`). Use `BYTES` followed by hexadecimal bytes for synthetic encodings and for cases where a mnemonic would change the instruction. Keep ordinary `END` and permanent `.END.` where they occur. The editor manages program links and placement when applying a program.

## HP-75 BASIC

Use `# model: 75c` and `# name: TAMP` before the numbered BASIC statements. Keep line numbers and BASIC punctuation, including colons and `!` comments, in the statement text. Binary LEX and other native files use the HP-75 file loader.

## Legacy files and cards

Program Memory and the applicable loaders still read their legacy listings. Edit as Text, Copy, and file export use this format. The reader accepts a code, a mnemonic, or both in either order, with spaces, tabs or commas between code groups. A conflicting pair reports the line, code, and both meanings. A valid code with an unrecognized mnemonic is accepted with a warning. A branch that can target an absolute address needs the original step numbers.

The keyboard reader recognizes NutEm/PC's model shebang, Manz's brace-delimited steps, RLM's numbered program object, and Panamatik's model and program block. Import applies the program, and separate register and mode data stay in the source file. Manz files are read by their key codes. A Panamatik file saved by the emulator may hold several programs; the first is imported. Spellings from the Panamatik collections such as `:`, `x` and `ROLL UP` are read. Unicode text can be UTF-8 or BOM-marked UTF-16. HP-41 text also accepts HP41UC-style semicolon comments and comma-space instruction separators outside quoted Alpha and XROM operands.

The magnetic-card flows keep their native formats. An HP-65 listing can reserve `# card: hp65`, `# card.id:`, `# card.title:`, `# card.edge-code:`, `# card.key.A.normal:` through `# card.key.E.shifted:`, and `# card.help:` comments for card descriptions. Text values are JSON strings. The edge code is a decimal integer from 1 to 799. The program editor preserves these fields as comments and treats its listing as program memory. It writes Unicode labels literally and uses JSON escapes for control characters and quotation marks. Older HP-65 files can give the `PROG` count on the same line or the next one. Archived card metadata remains a description. If the HELP count disagrees with the text, the importer keeps the complete help and reports the count difference.

## Other programs' formats

Export offers these beside the program listing, which stays the default. The files hold the program only: no registers or modes. A step a format cannot express is named, and nothing is written.

| Format | Calculators | Extension | What it cannot hold |
| --- | --- | --- | --- |
| NutEm/PC listing | 10C, 11C, 12C, 15C, 16C | `.10Clst` to `.16Clst` | USER mode steps |
| Torsten Manz format | 10C, 11C, 12C, 15C, 16C, 19C, 25, 25C, 29C, 33E, 33C, 34C, 38E, 38C, 55, 65, 67, 95C, 97 | The model in lower case: `.10c` to `.97` | Nothing in program memory, except a USER mode step outside the 15C |
| RLM-11C/12C/15C | 11C, 12C, 15C | `.11c`, `.12c`, `.15c` | USER mode steps |
| Panamatik emulator program | 25, 25C, 29C, 19C, 33E, 33C, 34C, 38E, 38C, 65, 67, 97 | `.txt` | A few commands the emulator has no name for: RCL Σ+ (33E, 33C), RCL of the financial registers and CF J, and SCI (38E, 38C), PRT Σ (19C), SF 4 and CF 4 (97) |
| HP41UC text | 41C, 41CV, 41CX | `.txt` | A lone byte that is not an instruction |

The Torsten Manz format is the one of the HP-15C Simulator: one step per line, with the key codes in braces. Its files are named for the model, such as `.15c` or `.25`. The menu names only the released programs known to open a file for that calculator:

- 15C: the HP-15C Simulator, JRPN and VoyagerCalc. The file is UTF-16, as the simulator writes it.
- 16C: JRPN, which also writes it, and VoyagerCalc, which can read it through Paste Program Text and Insert Program Files.
- Other models: none. The file is UTF-8, has the same layout and names its calculator in a comment line (`#  Program produced by Nonpareil+ for the HP-25.`), which other readers of the format skip.

The reader takes the model from that line, from JRPN's own header (`# Program produced by JRPN 16C.`) or from the simulator's, reads only the key codes and treats the words as notes. A file with no such line is read for the calculator in use, or as a 15C program. Any file extension loads. HP-41 programs are not key codes, so the HP-41 has no export in this format.

The HP-41 also exports `.raw`. An HP-97 program is written as an HP-67 program for Panamatik, whose HP-97 emulator uses its own card files.

There is no export for the HP-41 to NutEm/PC, which imports text for the Voyagers only, or for the 10C to RLM. Nonpareil-Lite exports the program listing only.

## Bundled program listings

The Program Library stages the checked ASCII text in `pacs/program-listings.tar.gz` at the original catalog paths. Its `sources.tsv` records the archive hash, converted hash, and path for each listing. The source transcriptions in the book pacs provide the catalog metadata and can still be used to replay the original audits. The converter adds the translation comments from `pacs/program-listing-translation.tsv` to the canonical listings. The HP-75 LEX entries retain their native file bytes.

To regenerate candidates, build the native `np-program-listing-convert` and `np-program-listing-audit` targets. Stage the originals with `python3 tools/program_library.py stage-archive ORIGINAL`, then run `python3 tools/program_listing_migrate.py ORIGINAL CONVERTER CONVERTED --package CANDIDATE_ARCHIVE`. The converted directory contains individual `.txt` files for review. Stage the candidate catalog with `program_library.py stage` after selecting the candidate archive.

Capture both catalog manifests with `np-program-listing-audit CALCULATORS MANIFEST SHARD TOTAL`, linking the probe against the legacy loader for the original and the current loader for the candidate. Use the same prepared calculator tree for both captures. Each probe starts a fresh calculator per program and placement. It records address-tagged RAM, including filler and control registers, with an extra placement after a resident program on the HP-41. On the HP-75 it records the directory identity and installed file payload and captures the timestamp separately. `program_listing_compare.py` compares the captures and reports the first changed location for every mismatch.
