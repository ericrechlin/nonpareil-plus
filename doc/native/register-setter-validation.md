# Register setter validation audit

Review of browser commit `efe93a3` found a real preflight gap: on paused HP-97,
Apply during a model transition with pending `T=123` and `PICK:key_head=7`
wrote T before PICK rejected 7. The negative-control browser log is
`/tmp/np-web-register-batch-negative.log`. Existing metadata width checks and
`np_register_value_valid` did not cover this custom setter's narrower limit.
This is not a general transactional batch implementation.

## Registered setter inventory

The audit inspected every `reg_detail_t` table in the compiled source list and
native device implementations, including macro-expanded setter arguments.

| Registered tables | Setters and rejection behavior |
| --- | --- |
| Classic, Woodstock/Spice, Nut, Cricket CPUs | Default `set_reg`, digit arrays `set_digits`, boolean arrays `set_bools`. These accessors return true for their supported storage; frontends check width/index and existing CPU semantic validation first. |
| Coconut LCD, Phineas timer | Default setter and `set_digits`; no additional accessor rejection. Existing Phineas semantic limits remain enforced. |
| Voyager LCD, Helios printer, native HP-IL, native infrared | Default `set_reg`; no additional accessor rejection. Existing Helios semantic limits remain enforced. |
| CRC | No registered rows. |
| PICK | Custom `pick_set`: head/tail 0..6, count 0..7, keycode 0..255, print_buffer 0..63, print_left 0..20 (Topcat) or 0..21 (Clyde), cr_timer 0..1050, home_timer 0..2100. |
| HEPAX | Custom `hepax_restore_rom_page`: destination 0..15; same-page move succeeds; otherwise all four source ROM heads must exist, be ROM, and belong to this HEPAX module. |

`set_bit_digits` exists but is not registered by these tables. TMC1500 is not
in this build's processor/source list. No other registered custom setter was
found. Runtime native tests additionally fail if the instantiated fixture
chips expose a custom setter outside the audited generic/PICK/HEPAX groups.

## Shared correction

`native/state.c` now checks all PICK accessor limits, including the timer
limits from the 21-column backing buffer rather than the platform's visible
printer width. Existing complete FIFO-state validation remains separate;
individual raw writes are not a promise of a globally consistent FIFO.

HEPAX's current NP_NATIVE movement predicate is factored into
`hepax_can_move_rom_to_page`. Both the actual move and the shared register
validator use it. It checks without moving ROM, changing bank selection, or
modifying any register. The existing same-page no-op and overlay movement
semantics remain unchanged. This predicate describes the current configuration;
it is not a reservation for a later move or an atomic multi-edit contract.
The browser must apply topology-affecting HEPAX relocation separately from
other pending edits, rather than treating multiple dynamic preflights as a
transaction.

## Native and browser evidence

`tests/register_validation.c` exhaustively compares shared validation with the
actual PICK setter across all metadata-width values, one beyond that range,
and every array element on HP-97 and HP-19C. It verifies validation itself is
nonmutating and rejected setters keep their previous value. HEPAX checks cover
all 16 destinations, out-of-range rejection, and a missing fourth source bank;
rejected operations preserve all remaining ROM words and register values.

CMake target `np-register-validation-test`, test `register-setter-validation`.
Set `NP_REGISTER_VALIDATION_MODELS` to the prepared model root when it differs
from `build/all-calculators`. The new test passed with ASan/UBSan. Existing
HEPAX/RAMBOX interoperability/state restoration and streaming state-writer
regressions also passed with ASan/UBSan.

Logs: `/tmp/np-register-validation-{config,build,test,hepax,writer}.log`.
Browser regression `tools/test_web_register_batch.py` checks paused HP-97
batches containing a valid T edit followed by each invalid PICK field. It
compares the entire serialized state, every register row, Run/Pause, and draft
text before/after the rejected Apply. All five PICK cases passed after the
shared correction (`/tmp/np-web-register-batch.log`).

The dedicated native validation target explicitly undefines `NDEBUG` (`-UNDEBUG`
or `/UNDEBUG`), because the oracle performs reads/writes and fixture creation
inside assertions. Both Release and ASan/UBSan builds execute the full test;
Release command lines contain `-DNDEBUG -UNDEBUG`. Verification logs:
`/tmp/np-register-validation-release-test.log` and
`/tmp/np-register-validation-assert-test.log`.
