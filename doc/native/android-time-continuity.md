# Time-module continuity on Android

Policy (decided November 13, 2026): the HP-41 clock keeps running
across backgrounding **and** across app close/reopen, as on real hardware.
This goes beyond V41, which does not catch up time while it is closed.
A setting, **Keep Time module running while closed** (menu, default on), turns
the closed-app part off. Background time within the same process is always
forwarded. A calculator the user has paused is never advanced.

## Design

`onPause` already captures the true run state, stops the simulator and saves
the per-model state. It now also writes a stamp next to that save
(`MainActivity` preferences `time/*`). The stamp holds the model, the
wall clock, `SystemClock.elapsedRealtime`, `Settings.Global.BOOT_COUNT`, a
per-process random token, and whether the calculator was running. A failed
save clears the stamp, so time is never forwarded onto a state that was not
written.

On the next resume (`onResume`, or `finishStartup` when asset extraction
finishes after the Activity was resumed), the stamp is consumed once and the
pure policy [`TimeContinuity.decide`](../../android/app/src/main/java/org/nonpareil/plus/TimeContinuity.java)
computes the interval:

- **Same boot:** `elapsedRealtime` delta. It is monotonic, includes deep
  sleep, and is unaffected by user wall-clock or time-zone changes.
- **Different or unknown boot:** `currentTimeMillis` delta (UTC, so time-zone
  changes have no effect). A **negative delta is never applied**. A single
  forward jump is **capped at 400 days**. The measured value, the applied
  value and `capped=` are logged.
- **Not forwarded:** a stamp taken while paused (by the user, a debugger stop
  or a breakpoint); a stamp for another model; a closed-app interval with the
  setting off; a calculator without a Phineas timer (new JNI
  `timeModule`); Maximum speed (no wall-clock catch-up there, as in-session).
  A cold start whose state restore fails also discards the stamp.

The interval goes through the existing `np_tick` path, whose Time-module
catch-up ([timer-catchup](timer-catchup.md), `15eda5b` lineage) is constant
time. Only one bounded 0.1 s CPU slice runs, and no cycle-by-cycle emulation
happens. Due alarms raise the normal service request. The **Time ROM's own
past-due alarm logic** then runs in the following frames. As with in-session
stalls, fixed speed factors scale the forwarded time.

Every decision is logged as
`NonpareilTime: model=… applied=…s source=… measured=…ms capped=… reason=… tookUs=…`.

Unchanged: the cold-start run state. Pause has never been persisted across a
process restart, so a calculator paused at close restarts running. Its closed
interval is not forwarded. Model switches inside a session do not
forward time for the model being opened.

## Win32

`WM_TIMER` already forwarded the full `GetTickCount64` delta. The computation
is now the shared `native/win32_tick.h` (`np_win32_timer_seconds`), and
`win32.c` uses it unchanged in behaviour. The host test `win32-timer-delta`
replays the handler's baseline on the real 41CX ROM. It covers 2 s of 16 ms
dispatches, 10 coalesced 1 s dispatches plus a 600 s gap with no dispatch
(minimized/suspended), a tick count behind the baseline (forwards nothing),
and Pause (30 s of dispatches plus a 300 s gap while stopped, which do not
advance the clock, and no jump on resume). No Windows GUI or real host
suspend was run. Microsoft documents that `GetTickCount64` keeps counting
during sleep, so suspend time should be forwarded too. This is unverified on
hardware.

## Tests

| Test | What it proves |
| --- | --- |
| `android-time-continuity-policy` (host JDK, 30 checks) | elapsedRealtime vs wall source, wall clock backwards (→ 0) and forward jumps (same boot: ignored; reboot: capped at 400 days, exactly 400 not capped), paused, other model, setting off, missing stamp |
| `time-closure-30-day` (41CX ROM) | `np_tick(30 days)` takes ~26–60 µs, CPU ≤ 671 cycles, clock exact to the hundredth. A 9:01 message alarm 30 days past due shows `ALARM` via the ROM |
| `win32-timer-delta` (41CX ROM) | see above |
| `TimeContinuityGateTest` on emulator-5580 | lifecycle acceptance below |

## Emulator acceptance (emulator-5580, November 13, 2026)

Runner: [`tests/android/test_time_continuity.py`](../../tests/android/test_time_continuity.py),
instrumentation [`TimeContinuityGateTest`](../../tests/android/TimeContinuityGateTest.java)
(built by `build_time_continuity_test.py`). Tested APK SHA-256
`983edc7e31ecaab8682098931d10ec5edb2fa167512388b0e9dfd5641bb2d31a` (debug build of
this branch). Every phase uses a fresh HP-41CX and its real ROM through the
shipped KML host-key path. The setup asserts `MEMORY LOST`, then that
`SETIME` put clock A at 9:00, then a blank LCD (OFF). Clock A is read from the
Phineas register row, sampled together with `elapsedRealtime` on the UI thread.

| Phase | Result (gate 4) |
| --- | --- |
| 5-minute background, ALARM due 9:02 (set by `XYZALM`, register checked) | forwarded 300.897 s (elapsedRealtime). Clock +301.25 s vs +301.068 s real, **error +0.182 s**. LCD `ALARM` on resume |
| User-paused, 62 s background | **clock unchanged**, decision `calculator was paused`. After the user resumes: +2.01 s over 2.035 s, no hidden jump |
| App closed (Activity finished, process gone) 2 min, reopen | forwarded 123.489 s (`reason=closed`). Clock +134.01 s vs +134.029 s since the close sample, **error −0.019 s** |
| User-paused then closed for 67 s, reopen | not forwarded (`calculator was paused`). Clock +2.59 s, i.e. only time since reopen |
| Injected stamp: 30-day closure across a reboot | forwarded 2 592 000.523 s from the wall clock. Clock exact (+0.82 s including foreground run). **Continuity work 1.3 ms**, resume 539 ms |
| Injected: wall clock 1000 days ahead | `capped=true`, measured 86 400 000 451 ms, applied 400 days exactly |
| Injected: wall clock 1 hour behind | `negative delta ignored`, measured −3 599 469 ms, clock +0.40 s (foreground only) |
| Injected: setting off, other process | not forwarded. The menu item toggles the preference off and on |

The runner backed up the installed APK (SHA-256 `a101af67…f94503`), `files`
(states, calculators, pacs) and `shared_prefs`, plus rotation. Afterwards it
restored them and byte-verified both the APK and the data inventory:
`Original APK/data/rotation restored and byte-verified; app stopped.`
The emulator was never restarted. Durable logs: gate 4,
including the `NonpareilTime` logcat lines.

### Failed runs (kept as evidence)

All of these failures were in the test harness; none required a production change.
Each run restored and byte-verified the device.

- smoke1: the runner's
  `adb shell date` format was split by the shell. It stopped after backup, before any install.
- smoke (short close): passed, but used
  wrong F-key scancodes (X keysyms instead of `0x1000+n`). Its "clock set to 9:00:00" line was
  **not verified and is false**: SETIME/OFF were never entered. Its clock-delta and injected
  results are still valid, because clock A runs from power-on.
- gate 1: same scancode
  bug. Background forwarding was already correct (+0.141 s error), but no alarm had been set, so
  the alarm check failed. The setup now asserts the time of day and a blank LCD.
- gate 2: `XEQ CLA` needed
  over 0.8 s, so the ON press cancelled the prompt instead of turning the calculator off
  (reproduced on the host core). `xeq` now waits for the prompt to clear, and the alarm register is asserted.
- gate 3: background
  passed. The paused phase cold-started into the previous phase's saved 41CX, because selecting
  the loaded model keeps the live calculator. Setup now switches away and back, and asserts `MEMORY LOST`.

## Reproduction

```sh
ctest --test-dir build/native -R 'android-time-continuity-policy|time-closure-30-day|win32-timer-delta|timer-'
python3 tools/prepare_models.py --output android/app/src/main/assets/calculators --tools build/native
(cd android && ANDROID_HOME=<sdk> ./gradlew :app:assembleDebug)
python3 tests/android/build_time_continuity_test.py --sdk <sdk> --output /tmp/time-tests.apk
python3 tests/android/test_time_continuity.py --serial <exclusive emulator> \
  --apk android/app/build/outputs/apk/debug/app-debug.apk --test-apk /tmp/time-tests.apk --output <new dir>
```

The device run takes about 13 minutes. Only use an emulator that is assigned to you.
