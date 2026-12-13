# Browser CPU/chip register editor

The Debugger panel now presents structured, labeled hexadecimal fields for
all rows exposed by the existing `native/register_rows.h` metadata builder.
The shared helper supplies verified logical stack mappings and every CPU/chip
register array element, including hardware return stacks. No shared-core,
Android, Win32, packaging or release files are changed.

RPN models present T, Z, Y, X, then a separately divided Last X when its
mapping is known. Classic/Woodstock/Spice display-derived X remains explicitly
read-only because the rounded display cannot be written losslessly. HP-01 and
HP-10 show an algebraic display row, never a fabricated logical RPN stack;
their actual CPU registers and hardware stack remain accessible.

## Editing and identity

Opening, refreshing, applying and discarding register edits do not stop or
start the processor. Each row has an editable word, a separate current-value
column, a decoded value where available, and Apply. The current-value column
continues to refresh while a focused field or pending draft keeps its text.
Filtering hides rows without replacing their controls or losing drafts.

Model replacement, reset, module load/remove, and state/configuration imports
ask Apply / Discard / Cancel when register edits are pending. Apply preflights
all pending fields before issuing any writes. HEPAX ROM relocation is explicitly
excluded from mixed pending batches and must be applied separately; successful
relocation invalidates earlier register tokens. Invalid or stale inputs leave
the dialog open and preserve the pending text. A configuration change made
outside these controls leaves pending text visible but disables stale Apply;
Discard then rebuilds the current fields.

Copy all registers copies every row as plaintext, including filtered/scroll-
hidden rows. The full report remains selectable in the page if clipboard
permission is unavailable. The original debugger plaintext report is also
retained beneath the structured view.

## Native bridge

`npw_register_snapshot()` returns JSON with an opaque generation string and
all metadata rows: row id, chip/register/index, width, kind, grouping, label,
editability, exact hexadecimal value, and optional decoded text. Neither
64-bit register values nor generation tokens pass through JavaScript Number.

`npw_register_validate(generation, row, hex)` is a nonmutating preflight for
transition Apply. `npw_register_write(generation, row, hex)` rechecks identity
and delegates the actual write to the existing `np_rr_write`, which uses
`np_register_value_valid` and public simulator register/RAM APIs. The web
adapter checks chip existence, register/index bounds and metadata width before
calling the helper. Display rows, unknown/stale generations, negative/invalid
row indices, malformed hexadecimal, width overflow, uint64 overflow and
chip-specific invalid values are rejected. No simulator-private fields are
written.

The generation is invalidated on successful model/state replacement, reset,
module mutations and dump/LOD import. Each snapshot/validation/write also
checks `np_rr_topology`, detecting chip topology changes outside the normal
frontend path. Failed model/state transactions preserve the active identity.
Generation exhaustion disables handles rather than reusing an old identity.

## Browser acceptance

Build the WASM frontend and serve its prepared assets on port 8771.

```
python3 tools/test_web_registers.py --url http://127.0.0.1:8771
python3 tools/test_web_input.py --url http://127.0.0.1:8771
python3 tools/test_web_preferences.py --url http://127.0.0.1:8771
```

The register suite uses real WASM and trusted Playwright controls for model
selection, fields, Apply, Copy, clipboard contents, pause, state downloads and
uploads, module loading, and calculator input. Native read-only snapshots
verify exact values. Deliberately invalid/stale bridge calls and an external
reset exercise the rejection boundaries.

Representatives: HP-41CV (Nut/HP-41), HP-15C (Voyager), HP-35 (Classic),
HP-25 (Woodstock), HP-31E (Spice), HP-01 (Cricket) and HP-10 (Nixon replacement
firmware). Tests cover live edit with continued arithmetic, paused edit,
focused draft/current-value preservation, full plaintext Copy, field/range/
readonly rejection without mutation, edited state export/import, and correct
logical/hardware stack presentation. HP-01's exact `0020000000000001` value
(above JavaScript's exact integer range) survives state export/import and model
continuity. Model/state/module changes reject old handles. Multiple pending
fields with one invalid input do not partially write during Apply.

Logs: `/tmp/np-web-register-{build,tests,input,preferences,card-drafts,existing}.log`.
Screenshots and structured results: `/tmp/np-web-register-evidence/`.
The existing input and storage-failure suites report 26/26 and 18/18 passes;
card-draft follow-up acceptance remains separate at commit `85af323`.

Final run: all seven representatives passed the edited-value state roundtrip
and arithmetic checks. The exact-word, transition preflight, topology change
and external-change draft checks also passed, with no browser page errors.
The existing model-switch, loop-ownership, failed-save/corrupt-state transaction
and pause/saved-skin suites passed **18 checks, 0 failures**.


## Setter-review correction

The initial editor commit's preflight missed narrower PICK custom-setter limits.
An actual paused HP-97 negative control reproduced partial application of T
before `key_head=7` failed. Shared fix `9e592d2` adds the audited PICK constraints
and factors HEPAX's existing dynamic preflight for use by both validation and
the actual setter. See [the setter audit](register-setter-validation.md).

`tools/test_web_register_batch.py` proves all serialized state, register rows,
pause state, and draft text stay unchanged for valid T plus invalid PICK
head/tail/print-left/timer batches. It also rejects mixed HEPAX edits without
mutation, and proves a standalone relocation succeeds and invalidates tokens.
This verifies these rejection boundaries; the editor does not promise a general
transactional batch or rollback of arbitrary simulator operations.
