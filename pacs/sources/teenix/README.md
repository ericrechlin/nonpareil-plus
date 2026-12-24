# Teenix source audit — November 13, 2026

supplied eight Teenix archive URLs and an HP-65 card archive. The incoming
files were inspected for member paths, sizes, symlinks and traversal before any
selected member was read. `inventory.json` preserves archive hashes, URLs and
member sizes. `business.zip` is bundled unchanged from
https://www.teenix.org/Business%20Decisions%20Pac.zip.

| Archive | HPP sides | Current use |
| --- | ---: | --- |
| Business Decisions | 39 | 8 programs converted; all 22 available in library using mixed sources |
| Math I | 39 | 10/19 programs,20 exact source sides verified; see Math library |
| Standard | 28 | Programs1–13 /26 library sides (24 exact,2 ROM-written);14–15 pending; separately requested extension |
| Mechanical Engineering | 50 | Inventory only |
| Games I | 37 | Inventory only |
| Statistics I | 46 | Inventory only |
| Electrical Engineering I | 37 | Inventory only |
| Civil Engineering | 35 | Inventory only |

The Math and Statistics `keycodes67.py` helpers were read, not executed. They
annotate textual mnemonics with HP-67 keyboard codes; they do not decode HPP.

## Observed HPP format and evidence

All 311 received HPP files use the same envelope. XOR each source byte with
0x55: the result starts `NeWe`, a decimal length (file length minus nine), `67`,
an optional artwork filename (inert metadata) and a title, followed by 266 decimal nibble values (0–15).
Packing each consecutive seven nibbles least-significant first yields 38
28-bit words. The accepted envelope has three leading zero words,34 card words, and a
repeated copy of the final checksum word. Math L02b is an observed exception:
its prefix is0,7050ab5,7050ab5, repeating its checksum. This narrow variant is
now accepted after the independent primary-manual ROM oracle described below. The converter preserves all 34 card words,
including status/side markers and checksum, without repairing or inventing data.
The fixed XML write-protect setting is media metadata, not a modified card word.
Other HPP envelopes are deliberately unsupported.

`tools/import_teenix_card.py` requires an expected archive hash, a unique bounded
HPP member and an exclusive new output path. It performs no archive-path
extraction and executes no code from the archive. A successful conversion is not
an execution certification. Example:

```sh
python3 tools/import_teenix_card.py pacs/sources/teenix/business.zip \
  'BD1-19A_1 Break-Even Analysis.hpp' /tmp/new-break-even.xml \
  --sha256 <digest-from-inventory.json>
```

`business-oracle-comparison.json` compares every word against previously
ROM-written cards, with explicit status headers and packed payload byte offsets.
Packed-byte offsets are not instruction numbers. `business-instruction-comparison.json`
uses the real HP-97 ROM's program-mode SST display to compare all 224 instructions
for each of the original 13 verified programs. `business-oracle-execution.json`
records the independent published-example results, including the source failure.
BD13's word comparison was added from the manual transcription completed just
before the incoming-archive notice; it is not part of the original 13-program
instruction/execution oracle.

Findings:

- BD19 is identical in all 34 words. BD04 and BD11 also match both sides exactly.
- Ten of the original 13 programs match at all 224 displayed instructions.
  Other differences were recorded header status bits and resulting checksums. After the
  0.13 card-status restamp (pacs/card-status-audit), every restamped manual-derived side's
  header equals the archive card's; ten programs are now word-identical to the archive,
  and only the source defects below (BD05-2, BD09-2) and the rejected archive BD12 remain.
- BD05 contains two leftover instructions at steps 139–140, beyond the manual's
  133-step program. Published examples still pass. The manual-derived card stays.
- BD09 has unshifted R-down at step 154 where the manual-derived listing has
  shifted R-up. The archive text also says R-down. Published examples still pass;
  the checked manual-derived card stays, without silently normalizing the source.
- BD12 has an extra leading `3`, making the initialization constant 3360 instead
  of 360 and shifting the remaining listing. It fails on both models: expected
  interest 600.00, observed 64.29. Its converted source is not accepted into the
  library. The original verified manual-derived BD12 remains.
- The other 12 original programs pass their published scenarios from converted
  source cards on fresh HP-67 and HP-97 instances. This execution evidence is
  separate from byte comparison and codec roundtrips.

BD14–18 and BD20–22 use exact converted archive card words. Their `.listing`
files are ROM display dumps, with redundant trailing R/S padding omitted; no
instruction translation table is inferred. All pass published examples on both
models, and independent keying of those listings followed by ROM writing and
fresh cross-model reload also passes. See the library's `archive-conversion.json`
for member and output hashes. No claim is made that every branch is exercised.

## HP-65 comparison

The received `hp65-cards.zip` has 51 text members. All 49 existing Greendyk `.txt`
files match byte-for-byte; zero differ. The two additional members are actual
100-step program listings, not indexes: `EE120A-1.txt` and `EE120A-2.txt`, Reed
Relay Design, cards 1 and 2. They are not yet integrated or execution-verified,
and are not counted in the current library's 49 HP-65 sides. No duplicate sides
were added. Original source copyrights remain unchanged.

## Standard checkpoint

`standard.zip` preserves the original HP-67 Standard Pac.zip archive from
https://www.teenix.org/HP-67%20Standard%20Pac.zip. Its hash is pinned in
`inventory.json` and the Standard library's `archive-conversion.json`.
Programs1–13 have selected published-example execution on both models; see
`../../cards-hp67-97-standard/README.md`. Three source sides (programs14–15) are in the library but remain unverified. The Calculus source
side is used via a ROM-dumped listing and an explicit manual example function;
two ROM-written sides are included instead of the original single side. Artwork filenames are never opened by the converter.

## Additional HP-65 source lead (audit)

https://www.teenix.org/HP65.zip: 23,543,185 bytes, SHA256
`40306af80bfb827332486130f09534ffecd52f90f010874e0e7a5ae78e6ff577`.
The audit reports 138 HPP members: Aviation32, MathI41, EE40, Standard19,
Demo6. These include duplicate/test candidates, not138 verified official sides.
The model65 envelope has decimal codes above15 and cannot use the67 nibble
converter. No DLL or archive code was executed. Aviation and MathI now have
unverified byte sources; among the requested25 pacs the source-availability
manual-only count falls from16 to14, without changing execution coverage.

## Math I independent prefix oracle

`math.zip` preserves the original Math archive. `math-ma02-oracle/` records the
199-step primary-manual transcription (PDF108–109), actual ROM-written cards,
published numerical execution and word comparison. All224 ROM SST slots match
between manual and source. Only status and checksum words differ; no source
word is changed. `tools/test_math_cards.py` repeats this comparison and rejects
unknown prefix patterns. See `../../cards-hp67-97-math/README.md` for the precise
10-program coverage, exclusions and remaining9 programs.
