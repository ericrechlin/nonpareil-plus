# HP-41 RAW user-code interchange

How the native port imports, exports and classifies HP-41 `.raw` user-code
files, and how that relates to V41 R9O. The implementation lives in
`native/hp41_program.c` (import/export/catalog) with the public classification
API in `native/hp41_program.h`.

## Import normalization (V41-derived, always applied)

Import rewrites the file the way V41's `GetUserCode` does, regardless of the
file's origin:

- Global labels are linked into the calculator's live global chain
  (`GLOBAL1`/`GLOBAL2` offsets recomputed, `.END.` rebuilt, status register 13
  updated).
- `GLOBAL END` bytes become plain `0x0d` ENDs.
- Key assignments on global labels are stripped (`GLOBAL_KEYCODE` zeroed).
- Relative jump offsets are neutralized so the calculator recalculates them at
  run time: short GTO (`LOCAL2`) and the long-GTO/XEO middle byte (`TRIPLE2`)
  are zeroed, `TRIPLE1` keeps only the opcode nibble (`&= 0xF0`) and `TRIPLE3`
  keeps only the label (`&= 0x7F`).
- Bytes after the last decodable global END are ignored (trailing junk is
  common in `.raw` files).
- The program is appended above the buffer chain, and the importer declines
  when program memory cannot hold it, leaving calculator memory untouched.

Because normalization is unconditional, files with uncalculated or non-native
offsets — the typical HP42S/Free42 export — load and run correctly.

## Classification (V41 R9O detection heuristics)

`np_hp41_raw_probe(np_app *, const char *path, np_raw_info *out)` classifies a
file without touching calculator state:

| `kind`             | meaning                                                |
| ------------------ | ------------------------------------------------------ |
| `NP_RAW_NATIVE`    | V41-native HP-41 user code                             |
| `NP_RAW_FOREIGN`   | decodable, non-native signature; normalization applies |
| `NP_RAW_INVALID`   | structurally unusable input                            |

The detail flags follow V41's tracked states, evaluated through the last
global END:

- `hp41_offsets` — every calculated offset (global END chain, short GTO, long
  GTO/XEQ) lands on its matching label byte;
- `all_offsets_zero` — no calculated offset is present at all;
- `null_after_number` — every number run (bytes `0x10..0x1C`) is followed by a
  NULL byte, the HP42S trait;
- `packed_numbers` — every NULL byte sits between two numbers, the packed
  HP-41 trait.

A file is **foreign** when offsets fail to resolve or when no offset is
calculated while the byte stream shows HP42S-style number padding. Offset
irregularities alone are never INVALID — they are precisely what the
normalization above repairs. **INVALID** is bounded to structural failure:
unreadable, empty, larger than 8 KiB, or no decodable global END anywhere.

`missing_registers` carries the register shortfall an import into the passed
calculator would report (V41's "N register(s) missing" message); it is `-1`
when no calculator is supplied or its RAM layout is not inspectable. The
importer itself accepts `NATIVE` and `FOREIGN` files and rejects `INVALID`
ones.

## Tests

`tests/hp41_program.c` covers:

- the executable end-to-end fixture (import, run, `X = 5`, catalog, selective
  and full export, re-import round trips);
- classification of the native fixture, HP42S-trait foreign bytes, a
  calculated-offset miss (foreign, still imported), label-only input without
  any END (invalid, declined), unreadable files, and an oversized program
  (shortfall reported, import declined).

## Provenance and licensing

The byte decoder, the global-chain relocation and the classification
heuristics are adapted from V41 R9O (`HP41File.cpp`, `DecodeUCByte` (c) 2000
Leo Duran; `GetUserCode` logic by Warren Furlow and Christoph Giesselink,
https://hp.giesselink.com/v41.htm). Those adapted routines are compiled into
the shared native core under the upstream GPL-2-or-later terms with
attribution retained in `native/hp41_program.c`; the original V41
application itself is not bundled. See `LICENSES/GPL-2.txt`.
