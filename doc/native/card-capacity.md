# Card catalog capacity

The catalog/session policy is declared in `native/card_catalog_limits.h`:

| Limit | Value | Applies to |
| --- | ---: | --- |
| Cards per library | 512 | Existing strict manifest parser, packaging, web |
| Collections | 128 | Windows catalog, web handles/session, packaging |
| Total card entries | 8,192 | Windows catalog, web handles/session, packaging |
| Bytes per library | 16 MiB | Web staged files and packaging |
| Aggregate bytes | 128 MiB | Web staged files and packaging |
| Bytes per file | 1 MiB | Web staged files and packaging |
| Files per library | 1,024 | Web import/staging and packaging |

The byte budget includes the manifest and every admitted file, including any
extra files in an imported ZIP. It measures uncompressed staged file bytes,
not the JS/WASM heap, native metadata, ZIP compression buffers, transient
export/IndexedDB copies, the at-most-1-MiB sibling manifest used for atomic
replacement, or browser storage overhead. Windows catalogs keep
metadata and reference files in place; they do not stage or impose a new byte
budget on external payload trees. The shared parser's existing 512-entry and
1 MiB manifest bounds remain unchanged.

The web bridge exports `npw_library_limit(index)` for the seven table rows in
order and `npw_library_error()` for native admission diagnostics. Unknown limit
indices return zero. JavaScript obtains policy from the running WASM module;
packaging reads the same decimal header declarations. Packaging additionally
checks native field capacities in UTF-8 bytes: pac 31, ID 23, title 79, filename
and provenance 255, and each label 39. It never truncates those fields.

## Admission and preservation

Windows discovery allocates its bounded candidate array on the heap and admits
the bundled collections (the package's `models.json` `card_pacs`) first, then
the others by name. A collection that would be the 129th or take the total past
8,192 cards is left out and named in the status line, as is one whose manifest
can't be read; the others still load, so the catalog is never emptied. Existing
catalog handles remain intact and repeated paths are skipped. No Windows runtime claim follows from cross compilation.

Web import checks collection and byte budgets before staging and card count
before publication. A failed UI refresh after admission also removes only the candidate entry and
restores the prior selection/list/editor view. A rejected import removes only its own new directory/files
and closes its own handle. Existing selection, labels and draft inputs remain.
The native bridge independently checks handles and total entries; direct bridge
callers do not get the frontend's staged-file byte checks.

IndexedDB restore validates the snapshot's collection/byte bounds first, then
stages its libraries without refreshing selection. If any member fails, all
libraries created by that restore are closed and removed. Libraries admitted
while the asynchronous DB read was pending are not part of its rollback. The
stored snapshot is not rewritten on a restore failure; the status includes the
capacity or validation failure. The 128 MiB budget does not guarantee browser
storage quota: storage failure retains session libraries and advises export.

Authoring prechecks collection/card capacity, then checks the exact captured
files before publishing a library. Byte rejection closes the new handle and
removes those files while preserving the recorded snapshot and current draft.
Label application serializes a candidate manifest, checks its per-file/library
and aggregate bytes, then writes an exclusively reserved sibling temporary file and renames the
complete file over the staged manifest. Partial-write and rename failures clean
only that owned temporary file. Rejected growth or publication restores
the native labels and leaves staged files and editor draft unchanged. Exports
and IndexedDB snapshots use these exact staged files, so metadata rewrites and
export/reimport cannot bypass byte accounting. Imported extra files are also
preserved on export.

Card ZIP import allows 1,024 entries (the general-purpose ZIP default remains
256), bounds expansion to 16 MiB and each file to 1 MiB, and allows up to 17 MiB
of compressed input for ZIP overhead. Other ZIP consumers keep their existing
limits. Adding bundled collections is a series of individual admissions; a
later rejected collection reports failure and leaves earlier admitted libraries
usable. No capacity test claims additional pac application execution.

## Focused validation

Run from an isolated checkout (replace build paths as needed):

```sh
cmake -S . -B build/check
cmake --build build/check --target np-card-library-unit-test -j4
python3 tests/run_card_catalog_capacity.py build/check
node tests/card_capacity_web.cjs
python3 tests/test_card_catalog_packaging.py
python3 tests/test_card_pac_packaging.py
```

`run_card_catalog_capacity.py` compiles exact production bridge/discovery
sections against the real manifest parser. The Windows discovery portion uses
explicit POSIX filesystem shims and is **not Windows API/GUI runtime evidence**.
It checks the real 17-collection/480-card inventory including Statistics,
128/129 collections, 8,192/8,193 cards, 512/513 per library, capture pre-admission,
slot reuse, duplicates, bundled-first admission and named exclusions. `--skip-real-catalog` isolates
synthetic capacity cases when diagnosing a separately invalid source catalog;
it cannot establish that the shipped catalog loads. `--sanitize` links a
matching ASan/UBSan core build; run with leak detection enabled.

The Node suite executes production web capacity/import/restore/author/label
paths with explicit FS/native/IndexedDB doubles. It checks byte/card/collection
boundaries, rollback, draft preservation, metadata rewrite/export accounting
and persistence callbacks. The Python packaging suite checks the same limits,
all native field-byte boundaries, real catalog counts, and failed-stage
preservation. These synthetic fixtures do not establish program correctness.

`tools/test_web_card_capacity.py --url URL --output DIRECTORY` uses a fresh
headless Chromium context, the actual built WASM, DOM file input, and real
IndexedDB. It checks all 17 bundled collections/480 cards including Statistics;
one existing STD08A 212°F → 373.15 K regression; a rejected 513-card library;
a 512-card metadata library with unchanged STD08A file bytes (513 ZIP entries),
bringing the session to 992 cards; and reload/failed-restore preservation. Actual MEMFS partial-write and rename
failure injections verify old manifest checksums, native labels, draft and
IndexedDB snapshot remain unchanged; thrown-refresh injection verifies that no
closed candidate handle remains published.
The duplicated card files test capacity and UI only, not 512 distinct programs.
The test output distinguishes these real-browser checks from the doubles.

At the starting commit `ff06f34`, the 17-collection package inventory was not
fully native-loadable: 17 oversized provenance fields in EE1 Remaining and
Math2 made the strict parser reject two collections (15/451 accepted). The first
browser attempt also had a local server stdout pipe stall; after redirecting
that owned server's output, the invalid manifest was reproduced in real WASM
and native code. Logs retain both failures. The metadata correction `a3df0e3`, cherry-picked here as `78b411a`,
fixes those fields while retaining their full source text in JSON. The parser
has not been weakened. All 17/480 load after that dependency; newer Games data
in the integration tree is not part of this pinned capacity evidence.

Packaging also rejects nested child elements in metadata fields, matching the
native parser's leaf-only rule. This small schema-alignment regression is
separate from capacity and does not claim full XML schema equivalence.

Final evidence is recorded in [card-capacity-evidence.json](card-capacity-evidence.json):
11 actual-browser checks, 25 production-JS checks with doubles, six packaging
boundary/schema checks, eight existing packaging tests, two native CTests, and
ASan/LSan/UBSan admission/discovery checks. The real browser cases include both
review-discovered failure paths. Build artifacts and tested source/log hashes
are pinned there. The separately compiled Windows console test is
`build/win64/np-win32-card-discovery-test.exe`; its optional arguments are a
catalog directory and expected card count (default 480). It expects 17
collections when a catalog directory is supplied. It was not run on Windows with
this change.

## Integration and actual Windows console validation

The standalone discovery executable with SHA-256
`6a226c3a5740114a6e4a0bc9caba8a18cf6d420cdb35ba9e53b42bf2b8752f61`
ran on the Windows host with the current 17-collection/488-card catalog and
exited zero. It explicitly found Statistics, passed the 64-collection boundary
and overflow/duplicate/invalid-manifest cases, and removed its temporary files.
It created no windows or calculator state and did not access the clipboard.
This adds actual Windows console evidence; it is not GUI acceptance or an
actual-Windows 8192-card/byte-boundary run.

Exact invocation paths, hashes and output
and integrated native/shim results
are retained with checksums. The integrated Node suite passed 25 checks;
packaging passed six boundary groups and eight existing groups. Actual native
manifest admission passed all 17 collections/488 cards. The earlier browser test used a 480-card catalog and a 992-card metadata session.
