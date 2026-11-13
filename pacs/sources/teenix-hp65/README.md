# HP-65 Teenix source qualification

Source: https://www.teenix.org/HP65.zip, 23,543,185 bytes,
SHA-256 `40306af80bfb827332486130f09534ffecd52f90f010874e0e7a5ae78e6ff577`.
Exact bytes of all 138 HPP members are preserved here, with member hashes in
inventory.json. No bundled DLL or executable was run or imported. These are
source candidates, not 138 verified programs or library entries.

XOR each byte with 0x55. The envelope is `NeWe`, decimal length, model `65`,
bitmap reference, title, 100 decimal six-bit program words, additive checksum.
The length excludes `NeWe`, its CR, the length digits, and the following CR.
The sum of the 100 words plus checksum is zero modulo 256. The model-67 nibble
converter does not apply. Bitmap names are metadata only, never opened as paths.

The mapping was derived independently by aligning same-named Standard/EE1 HPP
streams to existing Greendyk PROG listings. The dominant candidate mappings
were then restricted to codes observed in complete exact 100-step overlaps:
43 complete sides independently support all 59 executable opcode values. This
matches the existing reader's published six-bit chart. No controller markers
or display-only duplicate codes are accepted. `overlap.json` records exact
pairs and all differing step numbers for EE1-09A, EE1-14A2, EE1-16A. Those three
sources are not interchangeable with Greendyk and are not newly accepted.

`tools/test_hp65_hpp.py` rechecks every member's size/hash/envelope, all exact
pairs, complete opcode coverage, known discrepancy positions, and malformed
model/size/checksum/step cases. This is decoder integrity evidence, not numerical
verification. Converted cards enter new manifests only after published examples
execute on the HP-65 ROM through `tests/hp65_pac_examples.c`.

AVPac1/test.hpp duplicates AV1-01A's steps and is not an official extra program.
Math1-03A matches all 100 steps in the printed Math1 manual p.90 and passes
all five example groups. Math1-3A differs and fails the second displayed value
in that same scenario; it remains excluded.
Source groups: Aviation 32 members (29 numbered programs, two split sides and
test); Math1 41 (40 numbered programs and alternate 3A); EE1 40; Standard 19;
six demonstrations. Only per-program evidence files establish accepted imports.
