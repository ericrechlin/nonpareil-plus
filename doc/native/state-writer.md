# Streaming native state saves

Native XML snapshots retain the version 1.0 format, including owner-specific
module RAM, hidden pages, bank latches, peripheral registers and breakpoints.
The writer streams through libxml's output buffer to a temporary file beside
the destination. It no longer builds a complete DOM and a second serialized
copy before writing.

The fixed schema uses a bounded element stack. Dynamic attribute values are
UTF-8 validated and escaped with libxml; tabs, line feeds and carriage returns
are emitted as character references so attribute parsing preserves them.
Latin-1 module titles retain their existing UTF-8 conversion and replacement of
forbidden control characters. Invalid UTF-8 or XML-forbidden characters in paths
cause the save to fail instead of silently changing the path. Numeric-only RAM
records use a bounded formatting buffer and never bypass escaping for input text.

The high-level `xmlTextWriter` prototype was rejected after allocation-failure
injection exposed an unchecked `xmlListPushFront` failure in
`xmlTextWriterStartElement` in both system libxml 2.9.14 and the pinned 2.12.10
source. The lower-level output-buffer implementation avoids that allocation path.

## Atomic replacement and errors

The shared atomic-file helper preserves the existing `np_write_file_atomic`
interface. XML and other exports create an exclusive temporary file, flush it,
check `fsync`/`_commit` and `fclose`, then publish using `rename` or Windows
`MoveFileEx` with replacement and write-through. A local callback error flag
also records short writes independently of libxml's return values. Errors
preserve the previous destination and remove the unpublished temporary file.
Save-completed events are sent on every path after a save-started event.

This still saves synchronously. Force-stopping a process before its atomic
replacement completes can leave the previous snapshot; tests must wait for the
new snapshot contents rather than assuming a fixed delay is sufficient.

## Measurements

Instrumented Linux x86-64 Release runs with libxml 2.9.14, an HP-41CV, and the
actual RAMBOX II plus HEPAX Advanced modules produced identical 3,185,164-byte
snapshots:

| Measurement | DOM implementation at `c2e4d6d` | Streaming implementation |
| --- | ---: | ---: |
| Three local save times | 92.1 / 66.2 / 58.7 ms | 21.1 / 22.6 / 20.4 ms |
| Additional live libxml allocation bytes at peak | 66,256,311 | 5,216 |
| libxml allocations per save | 1,036,689 | 84 |
| Retained libxml bytes after save | 0 | 0 |

Allocation figures count requested libxml memory, not total process memory.
Timing varies with host load and includes the measurement allocator; these are
not Android latency measurements. A Windows-host synthetic large-state test
also passed, measuring roughly 18–20 ms per save with the same 5,216-byte tracked
XML peak.

## Regression coverage

`np-state-writer-test` generates an 18-RAM-page RAMBOX II/HEPAX fixture, fills
all words with a deterministic pattern, and verifies the complete RAM digest
and X register after restoring a fresh simulator. It checks exact metadata and
path escaping, including whitespace and non-ASCII text, and rejects malformed
UTF-8 and forbidden path characters on POSIX systems. On Darwin, names the
filesystem refuses with `EILSEQ` are skipped; any such name the filesystem
accepts is still loaded and must make the save fail.

It injects failure at every observed libxml allocation point and verifies the
previous destination survives, temporary files are removed, and a later save
still succeeds. On platforms where libxml still offers `xmlMemSetup`, the test
installs a tracking allocator through that API. Apple's libxml2 uses the system
allocator, so the Darwin test hooks `malloc`/`calloc`/`realloc`/`free` instead
and injects failure at those points. On Linux/Android, link-time wrappers
additionally inject write, flush, sync, close and rename failures without
adding production test hooks. Windows builds run the portable round-trip and
allocation-failure checks.

```sh
cmake --build build/asan --target np-state-writer-test
ctest --test-dir build/asan -R '^streaming-state-writer$' --output-on-failure

# Optional actual-module measurements and the same failure checks:
build/release/np-state-writer-test \
  build/all-calculators/41cv/41cv.kml WWRAMBOXII.MOD HepaxAdv.mod
```

CTest registration is conditional on the prepared HP-41CV fixture being
available. The test writes only its own temporary fixtures and snapshots in its
working directory; supplied actual module files are read-only inputs.
