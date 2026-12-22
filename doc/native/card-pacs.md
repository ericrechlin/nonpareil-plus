# Application-pac card library

Current catalog/session limits and focused frontend capacity evidence are in
[Card catalog capacity](card-capacity.md). The implementation history below
includes earlier inventory checkpoints.

On the HP-65, HP-67 and HP-97, **Insert Blank Card** places writable media
in an empty slot. In W/PRGM it records the current program. **Write to Card**
records again on the inserted writable side. **Label Card** edits the title and
five key labels. Saving the returned card carries the lettering in the card
file. Saving the calculator retains the inserted side, its program and its
lettering. **Remove Card** empties the slot.

## Implemented and verified

The shared `nonpareil_core` includes `native/card_library.h/.c`. A manifest
can hold up to 512 entries across multiple pacs. Frontends can page or scroll
using `np_card_count` and `np_card_entry_at`; no frontend UI is implemented
in this change.

The HP-65 Standard pac ships 20 sides in `cards-hp65-standard`. EE1 ships
41 sides in `cards-hp65-ee1`. The original Greendyk archive supplied all
20 Standard sides and 29 EE1 sides. All 49 passed the production HP-65
insert check (4,900 program steps).
One published example executes and matches: Standard Pac STD08A, printed
p.27, **212°F → 373.15 K**, using R/S, 212, C, A. Its A–E labels come from
printed p.26 (°K, °R, °F, °C, blank). The other cards use the archived CARD-section labels, converted to plain
UTF-8 (line breaks retained, subscripts `_`, superscripts `^`). EE110A1 key E
is omitted because the source markup is malformed (`<br^&uarr;`); its
correct label needs manual comparison.

A separate Business Decisions manifest adds **BD-19A Break-Even Analysis**,
a 78-step single-side HP-67/97 program transcribed from manual L19-01 and
written to magnetic media by the HP-97 ROM. All three published numerical
outputs (1920.00, 25.00, 1.62) pass before export and after loading in fresh
HP-97 and HP-67 instances. The committed card also passes via `np_card_load`
on both models. See `pacs/cards-hp67-97-business/README.md` for provenance,
hashes and reproducible commands. The current Business Decisions inventory has 22 of 22 programs verified
(39 sides); the Business Decisions program inventory is complete. Across HP-65 and HP-67/97
there are 88 loadable sides. See programs.json for exact coverage.
Two-side programs exercise ROM writing and ordered reload on both models.

Twenty-five manual PDFs have pinned SHA-256 hashes and are deliberately
excluded from Git. `python3 tools/fetch_pac_manuals.py` verifies existing
files too, preserves a mismatching existing file, and installs a download
only after checking its digest. Hashes identify the downloaded scans; they
are not publisher signatures.

## Frontend API

- `np_card_library_open(path)` / `np_card_library_close(library)` own metadata.
- `np_card_count` / `np_card_entry_at` provide stable indexed entries with
  pac ID, card ID, title, provenance, format, and five UTF-8 labels.
- `np_card_data_path` resolves the file relative to the manifest directory
  and checks readability. Windows recognizes both slash and backslash,
  including drive and UNC paths; POSIX recognizes slash only. Relative paths
  remain relative: keep the current directory fixed, including the Windows
  per-drive working directory for `C:manifest.xml`, or pass an absolute path.
- `np_card_load` checks model compatibility and inserts write-protected
  media through the production card path. It advances at most 4 million
  simulation ticks and requires a completion event. Failed or timed-out
  transactions may have changed calculator state. Return success does not
  prove the program's numerical correctness.
- `np_card_library_set_labels(library, index, labels)` edits five labels
  atomically (each under 40 bytes).
- `np_card_library_write(library, FILE*)` exports XML with labels escaped,
  preserving other metadata. Caller checks stream close and handles safe
  destination replacement. Export alongside the referenced card files.

Active-card labels, scrolling and label-edit controls belong to the desktop,
mobile and web frontends. The API provides metadata and persistence; it does
not draw labels or capture new program content. Existing `np_card_save`
can capture a user-authored card; register its file and provenance in a
manifest as below.

## Manifest

```xml
<library version="1">
  <pac id="custom" name="My cards"/>
  <card kind="hp65-prog">
    <pac>custom</pac><id>example</id><title>My program</title>
    <file>example.prog</file><provenance>User authored</provenance>
    <steps>7</steps>
    <label key="A">Run &amp; display</label>
  </card>
</library>
```

`kind` is `hp65-prog` (default) or `hp67-xml`. Every card needs a declared
pac, ID, title, flat file name and provenance. Duplicate fields and duplicate
(pac, ID) pairs, DTDs, nested leaf elements, oversized fields and invalid
step counts are rejected. Documents are limited to 1 MiB. Entries may name
unavailable files; loading/path lookup then fails. Treat the surrounding
file tree as trusted (flat names alone do not prevent filesystem symlinks).

Greendyk's original `.txt` files are retained unchanged as provenance and are
not shipped. The `.prog` files and the `manifest.xml` key labels of the EE1 and
Standard pacs were converted from them once and are committed as used: only the
two-line `PROG` header became one line, and every later byte is preserved. Each
pac's `CONVERSION.md` records the conversion, with the SHA-256 of every input and
output. The build converts nothing. Package the manifest and `.prog` files together.

## Reproduce validation

```sh
cmake -S . -B build/card-pacs-check
cmake --build build/card-pacs-check --target np-card-library-test
build/card-pacs-check/np-card-library-test \
  build/all-calculators/65/65.kml pacs/cards-hp65-ee1/manifest.xml
```

The KML path must contain packaged ROM/skin assets. Tests cover malformed
metadata, XML entities in labels, a synthetic 120-entry catalog, five-label
export/reimport, all 49 real card loads, and the STD08A numerical example.
Synthetic metadata and label roundtrips do not count as executable pac data.

## Remaining application-pac work

Business Decisions has all 22 programs implemented and verified (39 sides).
Fourteen programs use manual-derived ROM-written cards; eight use exact Teenix
card-word conversion, separately checked against published examples on HP-67/97.
The Payroll and Inventory examples exercise real data-card writes and updates.
See `pacs/cards-hp67-97-business/README.md` for exact provenance and test commands.

Six other requested HP-67/97 pacs have received Teenix archives awaiting
conversion and independent execution. Three requested HP-67/97 pacs and thirteen
HP-65 pacs still have only manuals in this inventory. The incoming HP-65 archive matched all 49 original files and supplied the
two Reed Relay Design sides now included in EE1. Nine more Teenix sides and
the manual-corrected EE1-18A alternative bring EE1 to 41 sides. Manual download, archived bytes,
and converter roundtrips alone never count as executable programs.

Fetcher integrity tests: `python3 tools/test_fetch_pac_manuals.py` (4 cases: valid download, existing valid file, preserved existing mismatch, rejected new mismatch). All 49 archived `.txt` files were freshly compared byte-for-byte with their per-file source URLs on November 13, 2026; `SHA256SUMS` records those bytes.

Whitespace checks pass for code and authored documentation. Archived data retain original trailing spaces and CRLF bytes, so a whole-tree `git diff --check` reports those source-data warnings; they are intentionally not rewritten.

Integration follow-up: label updates stage all five strings before replacing
stored labels, so self-aliases, cross-swaps and substrings are safe. XML child,
text and attribute allocation failures return false before any output is
written. `card-library-unit` covers 18 POSIX/Windows path syntax cases
(including drive-relative, UNC, mixed and extended paths), aliased updates,
and 15 injected XML allocation failures. These are host-executed syntax
checks; they do not claim a Windows filesystem/runtime test.

### Creating private card collections

`np_card_library_create(manifest_path, pac_id, pac_title)` creates an empty,
owned in-memory catalog with one declared pac. The path establishes the card
files' directory; creation does not read or write files. ID and title limits
are 31 and 79 UTF-8 bytes. Empty catalogs can be exported and reopened.

`np_card_library_add(library, &entry)` copies an `np_card_entry`. It validates
terminated fixed-size fields, XML-valid UTF-8, required metadata, declared pac,
card kind, step limits (100 for HP-65; 224 for HP-67/97), all five labels, and
flat relative filenames. Duplicate pac/card IDs and duplicate filenames are
rejected; filename comparison folds ASCII case for Windows portability. The
limit is 512 entries per library. Failures, including allocation failures,
leave both the catalog entries and XML document unchanged. No data file is
opened, created, validated, or executed by this operation. A provenance such
as `user-created` must describe user-authored cards honestly.

To record a card, use the existing `np_card_save` workflow with a new unique
filename (`.prog` for HP-65, card XML for HP-67/97), then add its metadata and
write the manifest to a temporary file beside the card files. Check write,
flush/close, and atomic replacement results before reporting success. Never
overwrite existing card data with a manifest. If publishing fails, remove only
a newly created file owned by this operation; preserve the previous manifest
and unrelated files. The metadata API does not implement this filesystem
transaction. Export retains five labels and escapes XML; it declines manifests
larger than the reader's 1 MiB limit before writing any output bytes.

The unit suite checks empty and populated export/reopen, both format metadata,
Unicode/escaping and all labels, invalid metadata and duplicates, the capacity
limit, and injected construction failures. These tests establish metadata
round trips; they do not claim execution of newly authored programs.
