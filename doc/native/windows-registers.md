# Live Windows registers

**Debugger → Registers** opens a modeless window. The calculator continues
running and accepting keys; opening, refreshing, copying and editing registers
do not change Run/Pause. Existing Pause, Run and Step commands remain available
on the calculator window. Refresh runs every 100 ms on the same UI thread as
simulation, so reads and explicit writes cannot race an instruction executing
on another thread.

Each row has a label, hexadecimal value and Apply button. Enter in an edit
field also applies that row. Width and architecture-specific checks use the
same simulator metadata and validation as the existing register editor. Invalid
input, signs, trailing text and 64-bit overflow are rejected without mutation.
Writes do not reset or reload the calculator. Editing raw processor state can
change program execution; this is an expert debugger operation.

Focused fields and pending edits are preserved during refresh. Other rows
continue updating. Apply or Discard edits before scrolling; this prevents a
pending value from being applied to a different row when controls are reused.
Changing calculators or replacing a simulator rebuilds the row list and drops
stale edits. A chip/register topology fingerprint is checked on refresh and
before writes or copies; module changes cannot silently redirect an existing
field to a different chip. Restore/reconfiguration hooks also discard pending
edits when the new configuration has identical metadata. Closing the register window does not close or pause the calculator.

The logical RPN stack appears in **T, Z, Y, X** order, followed by a separately
marked **Last X** where its firmware mapping is verified. Classic/Woodstock X
comes from the rounded display and is explicitly read-only: their C register
may contain scratch data, so editing it as though it were always X would be
misleading. The raw C register remains editable in the processor section.
HP-01 and HP-10 are algebraic and do not acquire an invented RPN stack.

All simulator chip-register metadata is enumerated, including every array
element. Hardware return stacks are shown before other chip registers and
marked `(return)`. Scrolling accesses the rest; this view does not replace the
separate RAM/memory-block editor. Normal BCD stack words also show decoded
values. Voyager display-format X and HP-16C integer words retain their raw
hexadecimal values rather than using an incorrect numeric decoder.

**Copy registers** copies the complete row list as plain text, including
registers outside the visible portion. It copies current simulator values,
not unapplied edit text.

## Integration and validation

`win32_registers.h` is included once by the Windows frontend. Its show, changed
and close hooks manage the owned window; its message hook supplies standard
Tab traversal and Enter-to-apply. No new framework or DLL is required.

`tests/register_rows.c` checks every metadata element on all prepared models,
stack ordering, valid writes and rejected-input preservation. The initial
39-model run passed under ASAN/UBSAN, including optional real HP-IL module
load/remove topology checks (`NP_REGISTER_TEST_MODULE=/path/HPIL.MOD`); the
header compiles with MinGW using
`-Wall -Wextra -Werror`.

`tools/test_windows_registers.ps1 -Exe ... -Models ...` tests the actual Windows
frontend in an isolated process and disposable calculator copy: continued
arithmetic with the window open, plaintext copy and stack order, pending text,
invalid and valid edits, subsequent arithmetic, paused refresh/step/edit and
close/reopen, model replacement and resizing at the bottom of the row list. It
restores the clipboard and isolates APPDATA. The integrated Windows run passed
continued arithmetic (2 + 3 = 5), raw X edit to 7 followed by 7 + 3 = 10,
invalid-input preservation, pause-state checks, model-switch invalidation and
resize row-identity preservation. These are actual GUI results, not compilation
or mock-widget checks.
