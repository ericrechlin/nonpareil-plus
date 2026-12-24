# HP-25C continuous memory

The prepared `25c` model uses the original HP-25/25C ROM, not a patched ROM.
`ncd/25-25c/25.asm` identifies the matching 1818-0168 and 1818-0154 parts.
It has a separate NCD with the explicit `AV_CMOS_RAM_NO_BULK_CLEAR`
architecture capability. The original HP-25 remains volatile.

The [HP-25C Continuous Memory supplement](https://literature.hpcalc.org/community/hp25c-cm-en.pdf)
specifies retention of the 49 program steps, eight data registers, and LAST X,
but not the operational stack. Power-up resumes at program step 00.
The two models share the startup ROM's bulk-clear instruction. The HP-25C
CMOS RAM omits that command, following the explicit HP25c implementation in
[mike632t/x11-calc, x11-calc-cpu.c opcode 01260](https://github.com/mike632t/x11-calc/blob/master/src/x11-calc-cpu.c).
This command behavior is emulator implementation evidence, not a claim to
have independently measured the electrical RAM interface. Ordinary individual
RAM writes remain implemented, including the user's `f REG` operation.

The power switch is available on both skins. Slide it between OFF and ON
([power-switch.md](power-switch.md)). OFF blanks the display and stops
ACT cycles; ON resets the ACT without clearing external RAM directly. The
unchanged ROM then establishes the startup state. There is no host-side RAM
snapshot or special restoration of the stack. `power_off` is a simulator power
supply input, not a claimed physical ACT pin. XML snapshots retain that state.
Reset while the power switch is OFF resets CPU state but leaves the supply OFF,
the display blank, and cycles stopped until ON.
A shared boolean-register packing bug was fixed to preserve bits above bit15;
Woodstock already had more than 16 external flags.

## What a power-on keeps and what it resets

Checked through the user path: skin clicks on the power and PRGM/RUN
switches, keyboard entry, and a state saved while OFF and reopened in a
new app instance. With R3 = 123 and the program `4 2 ×` keyed in, the 25C
shows `0.00` at power-on. It then recalls 123 from R3, and R/S from step 00
gives 5166. The HP-25 loses both. This matches the supplement
(`hp25c-cm-en.pdf`, SHA-256 `46fdbd72…8579f`, PDF page 9, "Using Continuous
Memory"). It retains the 49 program steps, eight storage registers and LAST X.
"Numbers in the stack are not saved", and the calculator "reverts to step 00".
The ROM's power-on routine also restarts in FIX 2 and DEG (`25.asm` `pwo`:
"start as fixed, deg, step 00") on both models. So a 25C that shows `0.00`
in FIX 2 after ON has not lost its memory: RCL and the program are still there.

**Bug fixed: power-on with carry set.** Woodstock `go to` is "if n/c go to",
and the ROM's first word is `go to pwo ; power on starts here`. The power-on
reset cleared CPU registers and status but not the carry flag. When the
instruction executing at power-off had set carry, the first jump fell
through and the power-on routine was skipped. The display then read
`0.0000000 00` instead of `0.00`, and the FIX 2/DEG/step 00 status was not
re-initialised. Switching an idle calculator off at 200 pseudo-random moments
hit this 38 times on both the 25 and the 25C before the fix and 0 times after.
No 25C register or program step changed in either run. On the 25, a skipped `pwo` also skips its
`clear data regs`. `woodstock_reset` now clears carry (affecting every
Woodstock/Spice-family model's power-on and Reset). `np-hp25c-test`
switches off exactly when carry is set, four times, and checks the normal
`0.00` display and retained (25C) or cleared (25) memory. Without the fix it
fails on both models.

Across app restarts, memory survives only if the frontend restores the saved
session. Android saves on pause. On Windows, Choose Calculator can resume the saved session.

The stock bitmap reuses Eric Smith and Maciej Bartosiak's licensed HP-25
artwork and key layout, with a distinct HP-25C window title. The adaptive
HP-25C skins draw their own 25C badge.

`np-hp25c-test` runs against both models with unmodified ROMs: keyboard entry
of data, a program step, and arithmetic; OFF/ON and off-state XML roundtrip;
retention versus erasure of every external register; reset CPU stack and PC;
program restart from step00; and `f REG` clearing data while retaining LAST X.
These tests pass under AddressSanitizer and UndefinedBehaviorSanitizer.

## If registers or program steps disappear after OFF/ON

1. In the same calculator window, store and recall 7 in R1. In PRGM mode enter
   `8 STO 3`, then return to RUN. Slide OFF, check that the display goes dark,
   then slide ON and check that it lights again. Recall R1, run the program from
   step 00, then recall R3. The expected values are 7 and 8.
2. On Windows, repeat from a fresh extraction of the official package. Open
   the bundled **HP-25C** from **File > Choose Calculator** and start fresh if
   prompted before entering the test values. Opening an external or recent KML
   can use the same-named NCD beside that KML in preference to the bundled
   definition. The appearance of the face and the ROM bytes are insufficient
   to distinguish HP-25 and HP-25C memory behavior.
3. For an external HP-25C skin, check the NCD actually loaded next to the KML.
   The packaged `25c.ncd` declares `model="25c"` and `arch_variant="8"`.
   The 0.21 Windows, Android, and Web packages ship that definition for both
   adaptive HP-25C skins. In older builds, a snapshot could restore against a
   same-named definition without the CMOS flag and then lose its memory at the
   next power-on. Builds with the HP-25C definition check reject that
   definition or an HP-25C skin paired with an HP-25 definition. Replace the
   NCD with the bundled `25c.ncd` before reopening or restoring the calculator.
4. If the bundled model still loses either value, capture the frontend and
   build, the selected skin or KML/NCD paths, whether a session was opened or
   restored, and the results of recall before and after OFF/ON. A display that
   stays dark after the ON gesture is a separate symptom. Try the ON slide
   again before interpreting the display as memory loss.
