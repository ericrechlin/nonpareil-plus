# Offline clipboard-lifecycle repair

The live V41 timer script **remains disabled by its unconditional first-statement throw**. This change has been exercised only with fake clipboard adapters and previously saved files. No GUI process was launched and no current host clipboard API was called. Historical timing evidence, source hashes and the unresolved earlier clipboard restoration failure remain unchanged.

## Timer observations without clipboard access

The guarded `test_v41_live_timer.ps1` no longer reads, backs up, replaces or restores the clipboard. Every V41 Copy command was removed, including the diagnostic copy after XEQ. For alarm observations it saves its privately staged LOD and decodes `DIS_A_REG`, `DIS_B_REG`, `DIS_C_REG` and `dis_mode`. An ALPHA register containing a label is insufficient: the saved LCD must be enabled and actually encode ALARM.

The decoder follows V41 R9 sources:

- `HP41File.cpp`, `WriteRegXFormat` (line1298): saved digits are index11 through0 for the twelve-character LCD registers.
- `HP41Graphics.cpp`, `GetLCD` (line229): character code is `(C << 6) | ((B & 3) << 4) | A`; B bits2–3 are punctuation (none, period, colon, comma). The drawing path checks `DisplayOn` at line164.
- Source SHA256: `HP41Graphics.cpp` = `24302dc272069014a1bdeb21f5ebc655fea9a2b5e5d60ab23e6e713bc8e555f9`; `HP41File.cpp` = `8a137cf7dccbc3acd7141c5c9e97dcbda65fb135a1932441b346137044c49e4e`.

`v41_display_snapshot.ps1` accepts a bounded4MiB file and exactly one well-formed instance of each required field. It decodes uppercase letters, spaces, digits, minus and separate punctuation; other characters are explicitly unknown. This is a narrow alarm oracle, not a full display-font or Unicode implementation. Unknown codes cannot produce a successful alarm match.

The three fixtures in `tests/fixtures/v41-display/` contain only LCD fields extracted from the existing C/CV/CX `alarm-final.lod` captures. `provenance.json` records each original full-file hash and the historical final observation. All three decode the actual enabled LCD as ALARM. Controls with the same characters but display disabled, or an ALPHA-only label with a different LCD, do not pass. No ROM or RAM contents were copied into the fixtures.

Repeated LOD saves add observation overhead. The revised live alarm path has **not** been run; its future timing evidence must be separate from the historical clipboard-based run. Independent review and explicit runtime coordination are still required before removing the executable prohibition.

## Future mediated clipboard operations

`clipboard_guard.ps1` is a shared **adapter-only** guard. It provides no live Windows clipboard adapter. Dot-sourcing it performs no clipboard operation. The timer harness does not need or invoke it because its observations now avoid the clipboard entirely.

Supported backup payloads are eagerly serialized raw byte arrays for exactly these format names: `CF_UNICODETEXT`, `CF_TEXT`, `CF_OEMTEXT`, `CF_LOCALE`, `HTML Format`, and `Rich Text Format`. Limits are16 formats,4MiB per format and8MiB total, with text terminator/locale-size checks. Unsupported formats, deferred objects, duplicate names or oversized payloads fail before any replacement. Bitmap handles, metafiles, file-drop lists, OLE objects, private application formats and arbitrary `DataObject` serialization are **not supported**. Raw HTML/RTF bytes are preserved; their semantic contents are not interpreted.

Before the first possible write, the guard creates a uniquely named directory whose ACL permits the current Windows user and SYSTEM. It saves `backup.json` with format bytes, per-format SHA256, original sequence/owner and run identity, plus `recovery.json` with the full backup hash and lifecycle state. Writes use a new temporary file, write-through, `Flush(true)`, and same-directory atomic move/replacement. Backup integrity is rechecked before every replacement. Backups are sensitive, unencrypted user data: they remain for reviewed recovery and are never silently deleted by the guard.

A future adapter must implement both operations under the clipboard's exclusive lock:

1. `Snapshot`: return the complete native format set as copied raw bytes, the sequence and a nonempty owner identity. Reject any format that cannot be captured faithfully.
2. `CompareExchange`: while still holding that lock, compare **both** expected sequence and owner. If either differs, return `Applied=false` without writing. Otherwise replace the payload, verify all requested formats/bytes under the same lock, and return `Applied`, `Verified`, the resulting sequence and owner identity. `WriteId` identifies the guard's operation. A failure after uncertain mutation must never masquerade as a verified receipt.

Only receipts from this mediated operation establish ownership for cleanup. Conditional restoration uses the same atomic check; a newer sequence or owner is preserved. Successful restoration requires a verified adapter receipt, and the durable journal records that fact. Action exceptions still attempt guarded cleanup. Persistence or uncertain adapter failures retain the backup and an explicit recovery state; they never justify an unconditional clipboard write. Recovery after a process crash is deliberately **not automatic**: the stored data and journal support review, but a later process must not overwrite a newer clipboard simply because a backup exists.

An unmodified external application's Copy command cannot satisfy this contract: it cannot atomically compare the expected sequence before replacing the clipboard. A precheck followed by V41 Copy has a race in which a new user copy can be overwritten before a postcheck detects it. This helper must not be wrapped around such a command with a claim of strict protection. Removing V41 clipboard access avoids that race for the timer harness.

## Offline tests

Run `tools/test_clipboard_guard_offline.ps1` with Windows PowerShell. It uses an in-memory fake adapter and disposable files only; it never imports Forms or calls clipboard/user32 APIs. Coverage includes byte-faithful supported/empty payload recovery, failed persistence before and after writes, malformed/unsupported formats, changed sequence/owner at the atomic boundary and during cleanup, action exceptions, corrupted backups, uncertain writes and failed restoration verification. It also checks the three historical LCD fixtures, negative display controls, strict field parsing, removal of timer clipboard calls and retention of the unconditional live-run prohibition.

The fake adapter establishes orchestration behavior under its explicit contract. It does not validate a real host adapter, recover the prior lost clipboard contents, or authorize a live run.

Integration review: the code was inspected and the 22-group offline evidence kept.
An independent rerun from a WSL UNC path was rejected by Windows script-signing
policy before execution; no policy override was attempted. This is not an
additional test pass. The executable live-run prohibition remains intact.
