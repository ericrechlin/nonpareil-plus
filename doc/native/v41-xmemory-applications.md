# HP 82180A X-Functions / X-Memory applications

Published Extended Functions/Memory examples run headless on the real ROMs.
The 41C and 41CV use V41 R9O `EXT-FUNS.MOD` (82180A, SHA-256 `af35b78a…aafef135`),
and the 41CX uses its built-in X-Functions. Every model also has two
`EXT-MEM.MOD` (82181A, `3653603a…4ef30b56`), the configuration the manual's
figures assume (p24: 124 + 2 × 238 = 600 extended registers). No GUI, no live V41.

Reference: HP, *HP 82180A Extended Functions/Memory Module Owner's Manual*
(`hp82180a-om-en.pdf`, SHA-256 `e86d52a0…bdcb8e7c4`, from
literature.hpcalc.org, external input, not bundled). Page numbers are
printed pages; PDF page = printed + 2. Input is the ordinary keyboard: ALPHA
text uses the verified ALPHA layout (digits, `-`, `.` shifted, space = `0` key),
and the program is keyed in PRGM mode as published. Oracles read the X
register and the ALPHA register (`np_mem_alpha_read`) from RAM. Program
listings and EMDIR are read from the LCD.

## Fixtures

**`sequence`** replays the manual's continuous example chain:

| Pages | Step and published oracle |
| --- | --- |
| p21 | `CRFLD SAMPL-D` (20) → 20.0000. `ASN SAVEX` to Σ+, USER, `19 Σ+ … 1187 Σ+` → 1,187.0000, then the assignment is cleared |
| p22 | `CRFLAS SMPL-AS` (20) → 20.0000. `ASN APPREC`, eight published records appended |
| p23 | Program SAMPL-P (`LBL "SAMPL-P"`, `"SMPL-AS"`, `0`, `SEEKPTA`, `LBL 01`, `GETREC`, `AVIEW`, `GTO 01`) keyed and listed line by line, then `SAVEP` |
| pp23–24 | `EMDIR` lists `SAMPL-D D020`, `SMPL-AS A020` and SAMPL-P, then the free-register count (see the program-file size note below) |
| p26 | `CLP SAMPL-P` leaves X; `GETSUB`; `GTO SAMPL-P`; PRGM shows `LBL…SAMPL-P` as line 01 |
| p27 | `RCLPTA` of the program file returns its byte count |
| pp26–27 | `6.013 SEEKPTA SMPL-AS` → 6.0130; `RCLPT` → 6.0130 |
| p28 | `8 SEEKPTA SAMPL-D`; `GETX` → **734.0000** |
| p29 | `2 SEEKPTA`; `DELREC` ×2 → 2.0000; `INSREC BILL BAILEY` → 2.0000 |
| p30 | `1 +` `SEEKPT` → 3.0000; `INSREC 702-1133`; `XEQ SAMPL-P` lists HARVEY KECK, 555-1234, BILL BAILEY, 702-1133, BRUCE WAYNE, 205-4423, WILLIAM BATSON, 602-9991, then `END OF FL` |
| p30 | `APPCHR " JR."`, GETREC → ALPHA `HARVEY KECK JR.` |
| p31 | `.001 SEEKPT` → 0.0010; `5 DELCHR` → ALPHA `H KECK JR.`; `INSCHR "."` → ALPHA `H. KECK JR.` |
| p32 | `0 SEEKPT`; `POSFL BATSON` → **6.0080** |
| pp32–33 | `GETREC`, `APPEND SPACE`, `ARCLREC` → ALPHA `H. KECK JR. 555-1234` |

**`saver`** (pp27–28 contracts, p43). After the p21 file and `SIZE 025`,
`GETR SAMPL-D` gives R00–R09 = 19 … 1187 and R10–R19 = 0. `42 STO 00`,
`1.5 STO 19`. `SAVER` then gives **`END OF FL`**, and per p43 "the file and
pointers are not changed" (GETX 000 still = 19). With `SIZE 020`, `SAVER`
succeeds: GETX 000 = 42, the next GETX = 27, and GETX 019 = 1.5.

**`chksum`** (p25, p43). SMPL-AS and SAMPL-P are built and saved. The memory
tools' X-Memory report finds SAMPL-P with a correct checksum. Only the stored
checksum byte is corrupted (`np_mem_write_register`), and the report flags a
mismatch. After `CLP SAMPL-P`, `GETP SAMPL-P` shows **`CHKSUM ERR`** ("part of
the program file has been lost", p43). The explicit memory-tools repair
(`np_mem_xm_repair_checksum`) restores a matching checksum. `GETP` then
succeeds, and the retrieved program lists all eight p22 records followed by
`END OF FL`.

The plan also names "ASCII files" (covered by the APPREC, DELREC, INSREC,
APPCHR, DELCHR, INSCHR, POSFL, GETREC and ARCLREC steps above). SAVEAS/GETAS
need an HP-IL mass-storage device and are not run.

## Program-file size: P006 / 548 instead of the manual's P005 / 549

On every model EMDIR shows `SAMPL-P P006` and 548 free registers, where the
manual prints `P005` and 549. The p23 footnote says packing and memory
configuration can change a program file's register count. The file was decoded
byte by byte: its payload is exactly the published program (28 bytes through
`GTO 01`, then the END) plus **4 null bytes** before END, 35 bytes in all
(RCLPTA also returns 35). With the checksum byte that is 36 bytes, or 6
registers. Packing beforehand (`PACK`, allowed to finish) removes a null
before the `0` line, but the padding to the register holding `.END.` remains,
so the size is unchanged. The fixture therefore asserts:
- the exact program bytes;
- EMDIR's `P%03u` = ⌈(RCLPTA + 1)/7⌉;
- free registers = 600 − 22 − 22 − (P + 2).

The manual's P005/549 is not forced. Whether the original SAVEP stored fewer
bytes from a differently aligned memory layout was not established (no V41 or
hardware run).

## Model notes

- The 41CX runs the same sequence with its built-in X-Functions. The ALPHA
  argument helper (`alpha_arg`) follows the published `ALPHA name ALPHA`
  unless the ROM has already switched ALPHA on for a prompt. The C/CV/CX logs
  show `CLP _` with ALPHA off in all three.
- The running-program goose and LCD scroll frames are tolerated when matching
  a listing; each published record must appear in order (records longer than
  the 12-character LCD by their first 12 characters).

## Results

`tools/test_v41_xmemory_applications.py`: **12/12**, that is 3 cases on 3
models plus 3 41CV negative controls, each failing at its intended published
oracle:
- without X-Functions, `p21 1187 SAVEX` (X = 10, the Σ+ count);
- without the two X-Memory modules, `p24 EMDIR free registers` (72 of 124, not 548 of 600);
- saver without X-Functions, `p21 1187 SAVEX`.

See results. The ASan/UBSan
run also passed 12/12 with no diagnostics (asan).
Full host ctest with `-j6`: 481/482. The one failure, `rollover-41c` (aborted),
is a pre-existing race: every `rollover-<model>` test writes the same
`rollover-test.nst` in the shared build directory. The three rollover tests
pass serially and `rollover-41c` passes alone 3/3. No core code
was changed.

## Reproduce

```sh
cmake --build build/native --target np-v41-xmemory-applications-test
python3 tools/prepare_models.py --models 41c 41cv 41cx --tools build/native --output build/all-calculators
python3 tools/test_v41_xmemory_applications.py --binary build/native/np-v41-xmemory-applications-test \
  --models build/all-calculators --modules /path/to/V41R9/MOD --output /new/directory
```
