# Program Library command cross-reference

[Open the command matrix](program-command-cross-reference.tsv). Each row identifies one complete stored command and operand. Each column shows how a model or firmware stores that command. Spaces separate keycode tokens within a step. A vertical bar separates consecutive stored steps. The `u` suffix identifies a USER-mode step. An em dash marks a command form for which the catalog has no encoding on that model.

For example, `GSB1` uses `12 01` on the HP-29C and `31 22 01` on the HP-67. `FIX2` uses `24 | 02` on the HP-55, `31 23 | 23 02` on the HP-67, and `42 7 2` on the HP-15C. `LOG` has no HP-12C encoding. Register operands, label operands, and absolute step operands have distinct entries. An address in a translated listing is adjusted if earlier commands change the number of stored steps.

The generator reads the same command catalog the Program Library uses for destination lookup. The library decodes complete source commands, including separately stored prefixes and operands, into the command IDs in the first column. It reports missing commands before keying in a listing. Successful translation establishes command and operand compatibility. The destination calculator's arithmetic, memory size, and register layout can affect execution.

For HP-25 and HP-25C listings loaded on the HP-34C, an absolute GTO can become a branch to an inserted label at the translated destination. GTO 00 becomes a return to the top of program memory. Choose **Clear first** so the new labels cannot conflict with labels already in memory. Translation reports a destination if inserting its label would change a conditional skip.

The HP-65 has no Program Library book of its own. Choose **Show programs for all models** to browse listings for other models. The calculator must be in **RUN**, and **Replace program** writes the translated listing to its 100-step program memory. Prefixes such as `31 | 04` for `SIN` occupy two steps. The HP-65's two-word skip commands have separate rows because skipping one logical command on another calculator may span a different number of words.

The HP-15C matrix descriptor operations `STO MATRIX A–E` and `RCL MATRIX A–E` have their own rows. See the matrix program listings in the [HP-15C Advanced Functions Handbook](https://literature.hpcalc.org/community/hp15c-afh-en.pdf#page=153). The HP-95C `JUMP` rows use the displayed destination letters `A`, `b`, `C` and `d`. A jump to the current program is stored as `GTO`, as described on page 188 of the [HP-95C Owner's Handbook and Programming Guide](https://literature.hpcalc.org/community/hp95c-ohpg-en.pdf#page=192).

The HP-55 temperature conversions store a shift and the `06` digit in successive steps. `F<-C` uses `31 | 06` and `F->C` uses `32 | 06`. [HP-55 Owner’s Handbook, Figure 1](https://literature.hpcalc.org/community/hp55-oh-en.pdf#page=2)

The HP-19C stores FIX, SCI and ENG as `16 13 n`, `16 14 n` and `16 15 n`, respectively. The corresponding HP-29C listings confirm the order. The HP-67 SPACE byte has no printer effect on that model, so it has its own row. [HP-19C/HP-29C Applications Book](https://literature.hpcalc.org/community/hp19c29c-apps-en.pdf)

On an HP-41, use **Show programs for all models** to load a supported HP-19C, HP-95C or HP-97 print listing. The loader maps `PRTX` to `PRX` (XROM 29,20) when the installed ROM provides it. The 82143A Printer, the printer page of the 82160A HP-IL Module, and the 82242A Infrared Printer Module supply this function. The load report gives the new program's XEQ name. The translation accepts single-program listings with supported arithmetic, primary registers and numeric local labels. The HP-41 applies its own print formatting. [HP 82143A Printer Owner’s Handbook](https://literature.hpcalc.org/community/hp82143a-oh-en.pdf) · [HP 82242A Infrared Printer Module Owner’s Manual](https://literature.hpcalc.org/community/hp82242a-om-en.pdf#page=56)

HP-41 RAW programs and magnetic cards use their own import paths. The HP-41 Program Memory viewer names XROM 28 functions from the 82160A ROM, including the cassette calls used in the Structural Design listings. [HP 82160A HP-IL Module Owner’s Manual, p. 62 (Spanish edition)](https://literature.hpcalc.org/community/hp82160a-om-es.pdf)

Regenerate the matrix from a native build:

```sh
cmake --build build/native-small --target np-program-command-xref
build/native-small/np-program-command-xref > doc/native/program-command-cross-reference.tsv
```
