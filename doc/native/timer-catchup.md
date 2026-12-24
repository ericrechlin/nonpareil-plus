# HP-41 timer catch-up after a host stall

Development repair for the elapsed-time gap characterized in
v41-timer-applications.md. This does not change the
published release artifact or set a calculator clock from the host's date/time.

`np_tick` still executes at most 0.1 seconds of scheduled CPU work per call.
For an installed Phineas timer at a fixed speed, the omitted portion of a long
frame now advances the timer oscillator directly. The catch-up happens before
the ordinary CPU slice, using the timer configuration that existed before the
stall. Due alarms assert the normal service request and wake the sleeping Nut;
the bounded CPU slice and subsequent frames execute the original Time ROM's
alarm handling. There is no accumulated CPU instruction backlog.

The bulk operation is constant time regardless of the elapsed interval. It
preserves the saved 67-cycle oscillator phase, advances enabled clock A/B modulo
their 14-decimal-digit range, detects alarm crossings (including wrap and whole
revolutions), and retains the interval timer's remainder after multiple terminal
counts. Disabled clocks remain disabled. The interval timer's zero terminal
count retains its existing reset-on-every-tick behavior.

The existing fractional scheduler remainder accounts for full elapsed time; no
new fields or host timestamps enter snapshots. A restored snapshot starts from
its saved calculator time and phase, with no retroactive wall-time adjustment.
Timezone, process-not-running duration, hibernation and operating-system
monotonic-clock policy are unchanged. Frontends must supply the elapsed interval;
this repair cannot recover time a frontend has already discarded.

Debugger pause, an already pending execution breakpoint and I/O pause suppress
catch-up. Fixed speed factors continue to scale simulated time, including the
omitted interval. Maximum retains its existing throughput behavior, including
its single 256-cycle probe when sleeping; it is not a wall-clock mode. Models
without a Phineas timer retain capped frame accounting. Invalid nonfinite,
nonpositive or unrepresentable elapsed intervals are rejected without an unsafe
integer conversion. Unrepresentable means beyond the uint64 cycle range
(millions of years at supported HP-41 speed settings), not normal host stalls.

Direct `sim_advance` remains deterministic and unchanged. The new helper never
executes a CPU instruction or reads a host clock. Its only CPU-side effect is
the existing timer service request/wake behavior when a timer flag becomes due;
it never changes the debugger's run flag.

## Validation

`np-timer-catchup-test` compares 160 configurations against the unchanged
one-cycle Phineas event path, including disabled clocks, fractional phases,
clock wrap, alarm crossings, interval expiration and zero terminal counts.
It separately checks a whole clock revolution and the uint64 cycle boundary.
Actual Time ROM keystrokes configure an OFF stopwatch, then verify elapsed
catch-up at 0.1x, 0.5x, 1x, 2x and 16x. Additional cases cover pause, pending
breakpoint, I/O pause, invalid intervals, unchanged Maximum semantics, snapshots,
and a message alarm crossed by a 70-second frame in both original and restored
calculators, with a bounded CPU instruction count.

The existing strict `tools/test_v41_timer_native.py` independently measures the
Time ROM stopwatch against a monotonic clock on 41C/CV with TIME.MOD and 41CX.
It suspends only its own probe process for 1.5 seconds with SIGSTOP/SIGCONT and
requires absolute error no greater than 0.05 seconds. Normal pacing and original
and restored message alarms are checked too. Initial repaired runs passed all
nine cases with suspension errors below 0.002 seconds, versus approximately
1.42 seconds lost by the prior capped scheduler. This is host-core evidence;
no Android, browser or Windows UI acceptance is claimed here.

The first expanded run passed 157/158 tests. Its sole failure was the new
Maximum test's incorrect assumption that Nut's instruction cycle counter also
counts sleeping timer oscillator cycles. The existing Nut dispatch delivers
`event_cycle` before returning for sleep, so Maximum's 256-cycle probe advances
the timer but leaves the CPU counter unchanged. The corrected test asserts
exactly that pre-existing behavior; no Maximum production code was changed.
The final expanded run passed 158/158 under ASAN/UBSAN, and the final strict
probe passed 9/9 (suspended C/CV/CX errors -0.000743, -0.003934 and -0.000116
seconds). Original failure log: `/tmp/np-timer-catchup-regression.log`; corrected
logs: `/tmp/np-timer-catchup-final-regression.log` and
`/tmp/np-timer-catchup-strict-final.log`.

## Raw register compatibility follow-up

Independent review found an additional case in the first development commit:
existing debugger edits and snapshots permit hexadecimal A–F digits in timer
registers. For example, clock `F0000000000000` numerically exceeds the clock
modulus; the original one-tick implementation normalizes it and sets overflow.
The first bulk implementation normalized the value but missed that flag.
The added differential regression reproduced `status=7c8` versus the original
`7ce` before the repair (`/tmp/np-timer-raw-before.log`).

Catch-up now performs one original timer update when at least one tick is due,
then advances the remaining ticks in constant time. This preserves the original
raw-value overflow, alarm and wake behavior while normalizing only enabled
registers. A raw alarm beyond the 14-digit clock modulus cannot subsequently be
reached. An interval terminal greater than 100000 cannot be reached after the
five-digit interval value normalizes, so that value wraps without a new terminal
flag. Exactly 100000 remains reachable before digit truncation. No register
validator or accepted snapshot format has been narrowed.

The follow-up adds 72 raw-digit differential cases, including enabled/disabled
clocks, raw alarms, five-digit interval and terminal registers, single and
multiple ticks, full-width interval wrap, selected timer/service flags and CPU
wake state. A raw snapshot is restored before comparison as well. These compare
the unchanged per-cycle implementation with bulk catch-up; they do not use the
new bulk formulas as their oracle.

## Integration status

Integrated as `ec86266` plus raw-register follow-up `1516fdb`. The native catch-up and
continuity targets were rebuilt, which verified both focused tests. The web
forwarding fix is now integrated as `262719d`; its focused CV/CX evidence is
separately documented in [web-timer-elapsed.md](web-timer-elapsed.md). No
Android/Windows lifecycle or released-artifact acceptance is implied here.

All nine strict Time-ROM probes also ran again on the integrated host build: PASS.
Suspended C/CV/CX errors are recorded in the durable results;
these are host tests, not GUI or lifecycle acceptance. The earlier focused log
used the existing continuity binary; `root-rebuilt-continuity.log` is the later
explicitly rebuilt continuity check. The catch-up target was freshly built in both.
