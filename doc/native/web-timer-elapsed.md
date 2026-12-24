# Browser frame stalls and HP-41 Time Module

The browser passes the full finite, nonnegative interval between animation
frames to `np_tick`. The shared core bounds CPU work to 100 ms while catching up
an installed HP-41 Phineas timer at fixed speed. Previously the JavaScript
100 ms cap discarded elapsed time before the core could account for it.
Maximum speed retains the core's throughput semantics; this change does not
make Maximum a wall-clock mode.

A hidden/throttled browser tab can therefore catch up when its next animation
frame runs. It cannot display or sound an alarm while the browser has suspended
all execution. This is in-session catch-up, not background execution, time
synchronization, or persistence of time while the page/process is closed.

Pause/Resume and debugger Run/Stop reset the frame timestamp. Time intentionally
spent paused is excluded even if no animation frames arrive during that pause.
Model changes and stopped/restarted frame chains retain their existing fresh
baseline and generation guard. Invalid/nonfinite intervals become zero and a
nonfinite callback timestamp cannot poison the next frame's baseline.

Read-only comparison of other frontends at source55e11c1:

- Win32 already passes the full `GetTickCount64` delta from `WM_TIMER`. Its timer
  handler refreshes the baseline each dispatch. This review did not run Windows
  lifecycle/modal-dialog acceptance or change its pause handling.
- Android already passes the full `System.nanoTime` delta from Choreographer.
  `onPause` explicitly pauses the simulator and removes the callback;
  `onResume` resets the baseline and restores the prior run state. Background
  lifecycle time is intentionally excluded. No Android device test was run.

Validation:

```
node tests/web_frame_elapsed.cjs
python3 tools/test_web_timer_elapsed.py --build build/wasm \
  --time-module /path/to/TIME.MOD --output /new/evidence/directory
```

The Node regression executes the production frame/loop functions and control
handlers with fake clock/DOM bindings. It covers a ten-second stall, ordinary
frames, nonfinite/negative/overflowed intervals, both pause/resume paths, stale
loop tokens, missing models and restarted loops. The prior production source
fails the ten-second assertion (0.1 instead of10).

The browser test owns an ephemeral localhost server and fresh headless Chromium
contexts; it never attaches to a user's browser or accesses the clipboard.
It uses actual HP-41CV+TIME.MOD and HP-41CX firmware, enters STOPSW/SETSW/RUNSW
through calculator input, turns OFF, and compares a real three-second blocked
JavaScript interval with read-only timer registers. Both pause paths must
exclude a blocked paused interval. It also programs an ALARM message through
SETIME/XYZALM, turns OFF, stalls past its deadline and requires the actual LCD
message after frames resume. It does not write timer registers or synthesize
alarm state. These are focused scenarios, not complete Time Module validation.

Focused headless Chromium acceptance passed on November13,2026, against the
isolated build with reviewed core dependencies `ec86266` and `1516fdb`:
41CV measured3.30 timer seconds versus3.2593 elapsed;41CX measured3.28 versus
3.2574. Both paused controls excluded the1.2-second blocked pause. Both models
showed `ALARM` after the35-second stall, having first cleared ALPHA and verified
blank LCD/CPU OFF. The compact results
retain exact observations; no private state, ROM, or browser profile is included.
The first alarm harness attempt sent OFF before XEQ CLA completed; its corrected
version waits for the XEQ prompt to disappear before proceeding. This was a test
sequencing correction, not a production CPU/timer modification.
