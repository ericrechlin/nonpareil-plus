# HP 82182A Time Module applications

Published Time Module examples run headless on the real ROMs: the 41C and 41CV
with V41 R9O `TIME.MOD` (SHA-256 `fb05def5…92a545df`), and the 41CX with its
built-in Time functions. No GUI, no live V41, no clipboard.

Reference: HP, *HP 82182A Time Module Owner's Manual*, revision D, September
1982 (`hp82182a-om-en.pdf`, SHA-256 `db58afc3…6d7ea2`, external input, not
bundled). Page numbers are the printed pages; PDF page = printed + 2. As the
manual states on p8, every example runs in FIX 6. Input is the ordinary keyboard
(KML host keys and raw key codes). Programs are keyed in PRGM mode, as
published, not loaded from RAW. Oracles are the published displays and
results, read from the X/ALPHA RAM registers where the LCD decoder cannot
render HP-41 glyphs. Display checks read the slanted up arrow (`↑`) as `^`
and unrecognized glyphs such as the running-program goose as `?`.

## Fixtures

| Case | Manual | Published oracle asserted |
| --- | --- | --- |
| `tone` | pp41–42 | `1 SETIME` → 1.000000. `ALPHA ← ALPHA`, `0 ENTER ENTER 1.01 XYZALM` → 1.010000. At 1:01 the display shows `1:01AM MM/DD`. After the ~1 s keyboard lockout (p50), `←` acknowledges and shows 1.010000. The alarm is deleted: OFF, then a further day, never wakes. |
| `catalog` | pp42–45 | `MDY`; 8/31/1990 10 PM alarm → −10.000000; 11:00 alarm repeating every 15 min → 11.000000. `ALMCAT R/S` → `11:00AM`; `T` → `11:00:00.0 AM`; `R` → `00:15:00.0`; `■R` → `11:15AM`; `SST` → `10:00PM 08/31`; `■BST` → `11:15AM`; `■C` → `10:00PM 08/31`; `■C` → catalog exits to `11.000000` (C/CV). |
| `pastdue` | p53 | `9 SETIME`, ALPHA `ALARM`, `9.01 XYZALM` → 9.010000; `ALARM` flashes. With no key pressed the cycle ends (~15.9 s) and the alarm becomes past due. `←` → 9.010000; `ON` (turn off) reactivates `ALARM`. Acknowledging deletes it and the calculator turns off; `ON` again brings no alarm. |
| `interrupting` | pp47–48 | LOOP and TEST keyed as published. `1 SETIME`, ALPHA `↑↑TEST`, `0 ENTER ENTER 1.02 XYZALM` → 1.020000, `XEQ LOOP`. At 1:02 TEST interrupts (ALPHA becomes `***`, RAM5 low bytes `2A2A2A`), then LOOP resumes running. `R/S` → 1.020000. |
| `noninterrupting` | p49 | ALPHA `↑TEST`, `1.01 XYZALM`. With the calculator on and idle it activates as a message alarm (`↑TEST`) and TEST is **not** run; `←` → 1.010000. Repeated while LOOP runs: it comes due and TEST does not run. `R/S` → 1.010000. `ON` → the past-due alarm runs TEST (`***`) and the calculator stays on at 1.010000. |
| `timer` | p55 | `.0015 CHS SETSW` → −0.001500; `RUNSW`; `TIMER ALARM` appears 13.5–16.5 s later; `←` → −0.001500; `STOPSW` → −0.001500. `RCLSW` then gives a positive time, unchanged 5 s later (the page states no number). |
| `setaf` | pp58–59 | SETAF rounding contract via `RCLAF`: ±0.05 → ±0.1, 12.34 → 12.3, 12.36 → 12.4, 99.94 → 99.9, ±99.95 → 0, 0 → 0, 0.1 → 0.1, 0.15 → 0.2. |
| `correct` | pp57–59 | `9 SETIME`; calculator off for 2 days (O(1) catch-up); `9.0002 CORRECT`. The clock is set to 9:00:02. `RCLAF` equals the p59 formula AF = 1/(1/IAF − 10240/86400·ERRspd) with IAF = 0 and ERRspd the measured clock error per day (positive = fast): drift −14.87 s over 172 816 s gives ERRspd +7.4343 s/day, so AF −1.1349 → **−1.1**, and the ROM returns −1.1. |

The interval timer is covered by the published user-visible
interval features: the stopwatch timer alarm (p55) and repeat-interval alarms
(pp43–45). The Phineas interval-timer register itself remains covered by the
[timer catch-up](timer-catchup.md) differential tests.

## Emulator defect found and fixed: sticky timer FI flags

The published interrupting control alarm (pp47–48) hung every model. At 1:02
the ROM serviced the alarm, but TEST never ran, the calculator stopped
responding to R/S, and the CPU cycled through OS and Time-ROM polling code.
`src/phineas.c` only ever **set** Nut flag 13 (service request) and flag 12
(timer), so after the first alarm the OS saw a permanent service request.
V41 R9O clears flags 12 and 13 once status bits 0–5 are written back to zero
(`HP41Timer.cpp`, write-status handler).

Fix (`src/phineas.c`): flag 13 now follows the Phineas status as a level.
No other chip drives it in this code base. Flag 12 is shared with the 82242A
infrared printer (`native/infrared.c`), so the timer drives it only while
selected and releases it on RAM or peripheral deselection, following V41 R9N
("flag 12 should only indicate 1 if flag 13 is set AND peripheral address = FB")
and the infrared chip's own pattern.

Evidence: the same test source built against the unmodified `phineas.c` fails
`interrupting` and `noninterrupting` on 41C, 41CV and 41CX (6/27). Every other
case and every negative control is unchanged
(before). With the fix: 27/27.

## Model and parity notes

- **41CX `ALMCAT` after the last deletion** shows `CAT EMPTY`, and `←` then
  shows 11.000000. The C/CV with the 82182A ROM exit straight to 11.000000 as on
  p45. The CX's built-in Time functions are a different ROM, and this
  response is **observed, not page-cited** (no 41CX manual was consulted).
  The CX catalog case accepts it only under `NP_CX_CATALOG=1`, which the
  runner sets for the CX alone.
- **Accuracy factor time base:** SETAF/RCLAF/CORRECT store and compute the
  factor in the ROM, but the factor is not applied to timekeeping. That matches
  V41 (`HP41Timer.cpp`: "This code does not do any accuracy factor
  corrections"). The `setaf` case asserts exactly 1000.00 s of clock over
  1000 s with AF = 0.1, where an 82182A would gain about 0.977 s (p57
  definition). This is a deliberate V41-parity difference, not hardware
  emulation.
- Audible tones are not asserted. All flashing, acknowledgement and
  activation timing runs on the normal scheduler in emulated real time.

## Results

`tools/test_v41_time_applications.py` runs 8 cases on 3 models, plus 3 41CV
negative controls without `TIME.MOD`. Each control must fail at its first
published oracle (`1 SETIME` → 1.000000, the SETAF rounding, the SETSW display).
The first full run had 26/27: the tone negative control failed one step
earlier than the runner allowed, at the published `1 SETIME` → 1.000000
oracle (p41), because SETIME does not exist without the module. The runner now
accepts that oracle (run 1).
**27/27 pass** (results, binary
SHA-256 `78c00351…cfa205c`). The ASan/UBSan run is recorded in the same
directory. The 8 CX cases are also ordinary ctest tests
(`v41-time-application-41cx-*`). After the fix, the full host suite passes
479/479, and the strict Time-ROM probe (`tools/test_v41_timer_native.py`)
passes 9/9 (results).

## Reproduce

```sh
cmake --build build/native --target np-v41-time-applications-test
python3 tools/prepare_models.py --models 41c 41cv 41cx --tools build/native --output build/all-calculators
python3 tools/test_v41_time_applications.py --binary build/native/np-v41-time-applications-test \
  --models build/all-calculators --modules /path/to/V41R9/MOD --output /new/directory
```
