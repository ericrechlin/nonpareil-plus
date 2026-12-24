# The HP-45 hidden stopwatch and the HP-55 timer

The emulator supports the HP-45 stopwatch and the HP-55 TIMER mode.

Addresses are `ROM/word` in octal, from `ncd/45/45.asm` and `ncd/55/55.asm`
(an address listing assembled from the source and checked word for word
against `build/all-calculators/.objects/{45,55}/*.obj`; ROM 3 and 7 are
identical in `45-early.asm`).

## HP-45

Key service. A key's hardware code is the address of its first word in ROM 3
(`ncd/45/45.ncd.tmpl`): `row<<3 | column`, with column codes 6,4,3,2,0 left to
right. CHS 073, 7 064, 8 063, 4 024, 5 023, 1 034, 2 033, ENTER 076. The key
wait loop is `dsp3..dsp8` (3/214..3/224): `if s0`, then the debounce loop
`dsp6` (3/225), then `tkra: keys -> rom address` (3/037).

The chord is not the stopwatch address. ORing 073|064|063 (or 073|024|023, or
073|034|033) gives 077. 3/077 is `ent2: jsb ofl3`, the second word of ENTER
(3/076 `ent1: c -> stack`): ENTER without the lift. Nothing there starts a
stopwatch; that is why the old model, and a test that only looked for 3/077,
could not find it. (`jsb` at 3/077 goes to 3/247 `ofl3: clear status`.)

The entry is 3/074, `clok: 0 -> b[w]`, then 3/075 `select rom 7`, continuing at
7/076 `ent1z3: if s9 # 1 then go to ent1` (7/075 `select rom 3`, so ENTER) and
otherwise 7/100 `init`, the clock code: it checks X as a time, builds the
counter, and runs the display and key loop `key1`/`key2` (7/154, 7/177).
No key owns 074 (the 45's calcdef lists it as `user_keycode="-41"`, which the KML
never sends).

How 074 happens. The matrix has no diode per key. Strobing column 4: 7 closes
row 6; row 6 reaches column 3 through 8; column 3 reaches row 7 through CHS.
Rows 6 and 7 are encoded onto the address lines by OR: 7, so the address is
`111 100` = 074. 5+4 (row 2) and 1+2 (row 3) work the same way with CHS. Without
CHS, or with one key of a pair missing, there is no sneak path and the leftmost
column's key answers. `classic_matrix_address` in `src/proc_classic.c`
implements this, for all Classic models.

**Inference, marked as such in the code:** that the scan strobes column 6, 4, 3,
2, 0 in that order, and that rows are diode-ORed. No document in the repo says
so (Teenix's ClassicNotes.pdf has nothing on scan order or chords). The
corroboration is that 074 is `clok`, ROM code that exists only for that
address: it is the ghost address if column 4 is strobed before column 3, and
the opposite order gives 077 for the same chords.

The ROM also needs s9 = 1 at that moment (7/076). RCL sets it (`rcl0`, 3/146)
and ENTER's `clear status` (3/247) clears it, as does every completed
operation. So the user sequence is **RCL, then the chord**; from idle the
chord is ENTER with B cleared (and it pushes the stack). The request did not mention
RCL; the July 1976 note quoted in the old test did. The firmware difference
(`45-early.asm`) is STO arithmetic only, so both firmwares behave the same;
I did not find anything in ROM 3 or 7 that would make "early firmware only"
true, but a physical matrix difference between production runs is not
something the listing can show.

The stopwatch. A software loop, no CTC timer: `wt29..wt08` (7/242..7/247)
call the delay routines `dl05..dl03` (7/055, 7/057, 7/067), then `tim0..tim4`
(7/255..7/320) add a hundredth with carries (a[1] to 99, seconds to 59, ...).
CHS toggles run/stop (`chs2`, 7/216: `if s10 # 1` start, else stop); `.` leaves
(`dcpt` 7/043 `retn`); EEX (`eex1`/`eex2`, 7/164, 7/210) trims the rate by
adding or removing a delay step, which is how the user calibrates a
free-running LC oscillator (the 55 has a crystal, the 45 does not). The emulator runs words at 196 kHz/56 clocks, so it keeps true time:
+400 hundredths in 4 emulated seconds.

Measured (`tests/hp45_stopwatch.c`, both firmwares, keys 3 ms apart): RCL,
CHS+7+8 (and 5+4, 1+2) reaches 3/074 and 7/100; the face reads `00.00 00 00`;
CHS starts it (+400 in 4 s); CHS stops it and holds the reading; `.` returns to
normal typing. A plain CHS+7+8 from idle reaches 3/074 and 7/076 and acts as
ENTER, with no clock.

Timing window. The chord has to be down at the `keys -> rom address` read, which
is the end of the debounce loop `dsp6` (3/225..3/227): about 28 words, 8 ms,
after the first key. Keys landing within a few milliseconds of each other form
the chord; a third key later than that is a separate keypress.

## HP-55 TIMER

Nothing to fix. With switch 1 in TIMER (f2 = 1), the ROM waits in `wat1..wat4`
(11/143..11/153); `wat3` (11/203) clears s11 and tests it: with f2 high it reads
back 1 and the loop stays; in RUN/PRGM it reads 0 and `exit` leaves. R/S (hw 042,
11/042 `rs`, 11/210 `rs1`) starts the count: `start: clear status` (11/212),
then the delay chain `del15..del1` (11/005..11/065) and the count at `star`
(11/251..11/303), one hundredth per pass at 196 kHz / 56. R/S again stops it.
`tests/hp55_timer.c`: +400 hundredths in 4 s, stop holds, R/S resumes.

The earlier note read 11/205 `if s11 # 1` as a count gate and the 476-word loop as
the count loop; it is the key wait (a pass of `wat1` with its `p` delay), and
the count is `star`/`del`. There is no 13.6x gap.

## Tests

- `hp45-stopwatch`: both firmwares, full sequence, plain chord = ENTER, 7+8
  without CHS = 7.
- `hp55-timer`.
- `classic-rollover` (35 and 65): overlapping keys behave as they did before
  (the ROM has no rollover; a chain of overlapping keys types the first), except
  two keys within a millisecond, which now read as the leftmost column's key
  and no longer as an ORed address.
