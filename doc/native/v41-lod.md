# V41 LOD interchange

File → Import/Export V41 LOD on Windows, or the corresponding Android menu
items, exchanges HP-41 configurations and register/RAM snapshots. Select the
matching HP-41C, CV or CX model before importing. Native XML state remains
the preferred format for resuming this emulator with its full peripheral
state.

The importer validates a replacement simulator before changing the current
one. A missing module, malformed register or unsupported command leaves the
existing calculator intact. Files are limited to 1 MiB. Import accepts a
plain `.lod`. Android also imports flat ZIP bundles (LOD up to 1 MiB,
modules up to 8 MiB each, 64 MiB/100-file total, no path traversal or
duplicates); unzip these before opening the LOD on Windows.

## Export bundles: every module lands beside the LOD

An export is self-contained. Every referenced module file is written into
the LOD's directory before the LOD itself is published atomically last:

- **Fixed-address read-only modules** (MOD1 or MOD2, any bank count whose
  placement metadata exactly matches the installed pages) are copied beside
  the LOD under their own filename — or, when that name is already taken by
  different bytes, under `<name>-<content-hash>.MOD`. Byte-identical files
  already present are reused.
- **Dynamically placed and writable (QROM) modules** are re-emitted as MOD2
  sidecars with *fixed pages at the installed addresses*, the current page
  contents (including QROM writes), the per-page bank-group, RAM,
  write-protect, FAT, page name/ID and custom metadata taken from the original file via the
  core's exact page-origin tracking (`sim_get_rom_page_origin`), and the
  original header identity. Sidecar names are content-hashed
  (`<module>-<hash16>.mod`), so published files are immutable and older
  exports are never invalidated. Metadata pairing that cannot be
  established exactly is rejected, never guessed.
- Extended-memory RAM created by a DM41 import is represented by a generated
  memory-only MOD2 file when no existing module accounts for it. Such RAM-only
  imports also work when all four native ROM ports are occupied.
- LOD `$MODULE` tokens omit `.mod`: V41 unconditionally appends that extension.
  The native importer accepts both complete filenames and extensionless tokens,
  including names containing dots.
- Publishing uses an exclusive-create temp file plus fsync and a
  no-clobber publication step (`link` on Linux, `renameat2` with
  `RENAME_NOREPLACE` on Android, `MoveFileExA` on Windows); a hash collision with different
  content fails the export. If the LOD cannot be published, sidecars
  created during that export are removed and all previous files remain
  intact.

Windows users can export into a folder and zip its contents; Android
bundles the LOD plus all sidecar/module files into a flat ZIP
automatically. On Android import from ZIP, the module files are extracted next to
the calculator LOD. A plain LOD whose referenced modules are already
beside it (or in the searched module directories) remains importable
unchanged.

## Format semantics verified against V41 R9O sources

- `:TIMER_SEL` — 0 selects timer A and 1 selects timer B, matching
  V41's saver (`!TimerSelA`) and the native register. Native save/load
  preserves the selection. V41 R9O's loader attempts to invert the old
  value before overwriting it with the file value, so that reference
  version selects the opposite timer when loading; the native importer
  does not reproduce that loader bug.
- `:FI_REG` — the second word is the timer's pending service-request
  state (V41 `FI_REG_Timer`; only bits 0x1000/0x2000 occur). The importer
  merges those bits into the Nut FI lines; the exporter emits them in both
  the FI word and the timer word. The third word is the IR flag state.
- `:BREAKPT` — bank-qualified records (V41 stores the bank in bits 16-17)
  install through the shared bank-aware breakpoint helpers. Exported
  records expand wildcard breakpoints over banks 0..3, deduplicate
  overlaps, honor the master enable, and fail (rather than narrow) if the
  expansion exceeds V41's 100-entry limit.
- Timer register lines from a V41 CV configuration are accepted even
  though the native CV model has no separate timer chip; the values are
  validated and skipped on models without the corresponding hardware.

## Current limits

- Network configuration lines (`$TCPIP`/`$UDP`) do not initiate
  connections on import and are not written on export. Connect explicitly
  through the HP-IL or infrared controls after import.
- If export is requested between words of an instruction, it completes only
  the in-flight Nut instruction (at most 4,096 cycles) and preserves run/pause
  selection. An asleep or non-terminating partial instruction is rejected.
- V41 and Nonpareil retain different internal peripheral state. LOD is an
  interchange format, not a promise of cycle-exact cross-emulator
  restoration.
- The sidecar QROM snapshot captures the current contents at export time;
  unlike V41's in-place `AppAutoUpdate` MOD rewriting, the original module
  files are never modified.

## Validation

The C/CV/CX tests load a named RAW program, execute `2 ENTER 3 +`, export
its snapshot, and import it back — verifying the program, X register and
continuation to 7. Additional coverage: QROM write → sidecar export →
byte-level sidecar inspection → re-import with the RAM word intact and the
original module file unchanged; two successive exports coexisting with the
older LOD still importable; failed export (directory target) leaving the
previous LOD byte-identical and rolling back freshly created sidecars;
malformed-input rollback; atomic output; timer/FI/breakpoint semantics;
long module names with interior dots; rejected overlong paths; direct HP-IL
module loading followed by a ticking export; partial-instruction completion;
and automatically added extended memory with all four ports occupied.
All three models pass under AddressSanitizer/UBSan with leak detection.
The real V41 R9O Windows executable also passed HP-41C, HP-41CV and HP-41CX round trips with
a writable MOD2 sidecar: word `8100=2AB` survived V41 loading and saving,
and the named program's X=5 continued to 7 after native re-import. The
updated `tools/test_v41_interop.ps1` performs these checks for any selected
C/CV/CX model. All three reference runs passed.

Reference: [V41 R9O](https://hp.giesselink.com/v41.htm), especially its
`HP41File.cpp` file format implementation. The reference program's MFC
runtime is not a dependency of this native port.

The optional `tools/test_v41_interop.ps1 -ReferenceDirectory <folder>`
repeats the interop check with an already extracted, working V41
installation. Select `-Model 41c`, `41cv` (default) or `41cx`. It runs
copies in a unique temporary directory, disables input to the reference
window and stops only its own process. It refuses to run while another V41
instance is open and does not install a runtime.
