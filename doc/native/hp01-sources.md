# HP-01 (Cricket) implementation and source provenance

Investigated November 12, 2026.
Development checkpoint; not included in published release artifacts.

## Verdict

Full HP-01 emulation is feasible with legitimately obtained material:

- The production ("release") microcode IS freely available: the free
  panamatik HP-01 emulator download ships it as an object listing
  alongside the patent/prototype version, and the emulator runs both
  ("Mikrocode: Release oder US-Patent-Version" in its UI).
- The CPU is HP's own ACT variant for the HP-01 — nonpareil already
  reserves `.arch cricket` (48-bit word) for it; no processor
  implementation exists upstream (`proc.c` dispatch has a NULL entry).

The user-cautioned "free stainless version uses prototype ROM" applies
to the photo-rendered Windows/Mac app binary; the GTK Linux source
port (`HP01-Linux.zip`) ships both microcodes as plain text resources.

## Sources obtained (all from panamatik.de, fetched 2026-11-12)

| File | SHA-256 | Provenance |
| --- | --- | --- |
| `HP01-Linux.zip` (3,362,053 B) | `4abb1af5e3cbbdf21b8907b540a543d37a172316ba0b3a944860bed04d05b061` | https://www.panamatik.de/Emulators/NewEmulators/HP01-Linux.zip |
| — `Mac-HP01/Resources/HP01.obj` (49,887 B) | `71a76d89ff6a9fa2fdecaf645445352f82dc06606dcd09f2ff63567210ae6f83` | **Release/production microcode**, 2,048 words (8 pages × 256), nonpareil-style `AAAA: WWWW text` listing |
| — `Mac-HP01/Resources/HP01p.obj` (44,586 B) | `ef7bd87783b0496bdf99a7ea6241d85db17033bcb0c53ce883a546adccce6270` | Patent/prototype microcode, 2,304 words (9 pages) |
| `HP_ROM_Code.zip` (376,090 B) | `4e94e993f62455ae49c58618528f93586bd7fda379e5c3b57f9f01bcd90fa3a3` | https://www.panamatik.de/HP_ROM_Code.zip — contains `rom_01.dis`, a page-addressed disassembly of the *patent* listing (matches `HP01p.obj`), confirming which of the two is the prototype |
| `InsideHP01.pdf` | not fetched | site document on HP-01 internals (hardware reference) |

`https://www.panamatik.de/HPEmulator.pdf` returned 404 at investigation
time; the current emulator manual is the README inside the archive.

The existing in-tree `ncd/01/patent/01.asm` + `01.def` (Eric Smith,
keyed from US Patent 4,158,285, GPL) matches the patent listing and is
the authoritative instruction-definition reference; it does **not**
match production firmware (the header notes the patent keyboard and
ROM layout differ from the released watch).

## Licensing position

- Panamatik publishes the microcode listings freely on its download page, to be
  used as one likes. They are HP firmware, in the public domain: HP did not
  secure copyright in it. The two listings used for the port are recorded under
  `roms/hp01/` with the hashes above.
- The Cricket processor was reimplemented using Eric Smith's GPL
  `01.def` instruction tables from US Patent 4,158,285 and checked against
  the behavior of the publicly distributed emulator. The port includes
  no Panamatik emulator code.

## Cricket CPU/peripheral behavior (as verified against the emulator source and patent def)

- Registers: A, B, C, D, M — 12 used digits (48 bits), unpacked
  nibbles, guards to 16 positions. Status s0..s15, pointer p (0..11),
  flag f (4 bits), 2-level subroutine stack.
- ROM: 16 pages × 256 words, 10-bit words. Release uses pages 0–7;
  `select rom` / delayed `select rom` switch pages; pc crossing a page
  boundary updates the page (no wrap).
- Branching is Classic-style: every arithmetic/test sets carry, the
  following `if n/c go to` (opcode …11) taken when carry clear; JSB
  (…01) always; opcode word carries the 8-bit in-page target.
- Arithmetic field set: p, m, x, w, wp, ms, xs, s (12-digit layout;
  exponent field is digits 0–2).
- `load constant` loads A[p] then decrements p (wraps 0→11); pointer
  set/test use dedicated scrambled maps.
- Hardware register ops (opcode column 15): clock cl (HHMMSS +
  days-since-1900), stopwatch sw (HH MM SS CC with 1/100 s),
  alarm al, display dsp (9 cells dsp[11..3]: digits, 0xA point, 0xB
  minus, 0xC colon, 0xE minus+point), register d, m; plus sleep,
  wakeup-per-second (scwp), alarm toggle, stopwatch start/stop/up/down.
- Keys → rom address dispatch; SLEEP halts the core until a key or
  WAKEUP (hour rollover, or every second when scwp is armed); the
  debounce loop idiom (`sleep` followed by `p = 5`) is ignored by
  hardware.
- Patent-vs-release hardware differences: patent firmware wants s0
  set on key-down / cleared on key-up; release firmware does not.

## Implemented behavior

The model is `01`, on the production microcode by default. The patent
microcode is the 01's other firmware, `01-patent.ncd`, offered beside
`01.ncd` as the 35's and 45's early microcode are (next section).
The canonical original-art skin and generated portrait layout share the same
NCD, register state, key codes and display segment mapping.

The watch starts at the host's local civil time and stores a user-set correction
against Unix time. CPU reset preserves that correction. Subsequent timezone or
DST changes do not reset the watch. Normal saved clocks continue across application
restarts; a running stopwatch counts the offline interval. The test-only frozen
clock instead continues from its exact saved microsecond with instruction cycles.

- ACT arithmetic, register/flag operations, two-level hardware return stack,
  sleep/wakeup, production and patent keyboard semantics, and disassembly.
- Time/date registers and firmware setting operations, including fractional
  second reset/preservation. Original LED timeout: 6.5 seconds, or 3 for time.
- Stopwatch presets below 100 hours, centisecond run/stop, countdown alarm then
  upward counting, continuous stopwatch display, and 24-hour run-up wrap.
- Absolute and relative alarms, arm toggle, PM plus armed indicator, automatic
  disarm, and an audible 2.5-second tone. PCM duration is enforced by the audio
  renderer even while CPU execution is paused; muted alarms expire normally.
- Atomic XML persistence with validated register ranges and retained live state
  on malformed imports. Sleeping state, continuous-display latch and fractional
  frozen time survive restoration.
- Native debugger CPU detection, all register metadata, return stack, live
  disassembly, stepping and shared breakpoint support. No user RPN stack is
  invented for this algebraic watch.

## Manual and independent reference oracles

Original HP Owner's Guide:
https://literature.hpcalc.org/community/hp01-og-en.pdf
Printed pp.22–23 (PDF24–25) specify alarms, and pp.24–30 specify stopwatch use.
The original specifies a 2.5-second buzzer and 24-hour running-stopwatch wrap;
these take precedence over replacement-kit and Linux-reference differences.

Production-ROM probes using the unmodified reference ACT implementation establish:

- `C C 1 1 : 2 3 Δ A`: alarm register `112300`, armed, display `11c23f00b`.
  `A` merely recalls it; subsequent `Δ A` disables it; `A Δ A` re-arms it.
- `C C 4 : 1 5 p Δ A`: alarm `161500`, display `f4c15f00e`; final E
  represents both the PM point and armed dash.
- `T + : : 1 0 Δ A`: ten seconds from the final A, not initial T.
- `C C : : 1 0 Δ S`: stopwatch `00001000`, stopped and counting-down mode.
  Next S starts the timer; expiry sounds once and changes to upward counting.
- `4 : 1 5 p Δ T` sets the watch to 4:15 PM.

Host keyboard: digits and arithmetic use their usual keys; `t` time, `d` date,
`s` stopwatch, `r` read/reset, `a` alarm, `^` delta, `p` PM, `;` colon,
`?` date separator, `c` clear. The skin offers all 28 physical keys.

## Patent microcode as a firmware option

Investigated 2026-11-29. The prototype microcode (`roms/hp01/HP01p.obj`,
2,304 words in nine ROM pages) is functional in the cricket emulator and is
offered as the 01's other firmware, `01-patent.ncd` beside `01.ncd` in every
prepared folder of the model (`tools/prepare_models.py` FIRMWARE,
`native/firmware.c`: "01 (patent microcode)"), chosen as the 35's and 45's
early microcode are: File → Firmware (Windows), Calculator › Firmware
(Android), the firmware select (web). The production microcode stays the
default. A state saved on it names `01-patent.ncd`, and restoring it
switches the firmware as for the 15C and 16C.

**What runs.** Through the stock skin's keyboard on the frozen clock, the
same key sequences give the same displays and register values on both
microcodes:

| Function | Host keys | Both microcodes |
| --- | --- | --- |
| Boot | | `0.`, asleep in the idle loop |
| Arithmetic | `2+3=` `8/2=` `6*7=` `7-9=` `1/3=` `1.5+2.25=` `1234567*7=` `9799999*9=` | `5.` `4.` `42.` `-2.` `.3333333` `3.75` `8641969.` `8.82 07` |
| Errors | `5/0=`; `1;75p^t`; `2?29?77^d` | blinking 0; blinking `01:75`; `3-01-77` (the patent's own example) |
| Memory | `12^m`, `3*4=`, `m` | `12` |
| Time | `t`, 3 s; `cc4;15p^t`, `t` | `10:05 nn`, the seconds advancing; `4:15 nn.` with the PM point, `cl` = 16:15 |
| Date | `d`; `cc11?29?26^d`, `d`; `cc1?1?00^d` | `1-01-70`; `11-29-26` (day 9828); `1-01-00` |
| Stopwatch | `s` `s` `s` `r`; `cc;;10^s`, `s` | show `00:00.00`, run, stop, reset; a 10 s countdown that beeps once and runs up |
| Alarm | `cc11;23^a`, clock to 11:22:59; `cc11;22^a`, `a^a`, `a^a`; `t+;;10^a` | `11:23 00-`, one beep at 11:23:00 and the dash clears; disarmed, re-armed; the relative alarm fires 10 s after its last key |
| Modes | `t^.`, `^.`; `d^.` | status bit 1 (12/24 h) set and cleared again; status bit 2 (date order) set |

All 2,304 words decode to instructions the core implements (none reserved
or undecoded), so the core needed nothing new. The two differences it
already modelled for it (`arch_variant` bit 0): status bit 0 follows the
key, as the patent describes (status bit 0 "is used in detecting whether
there is a key being depressed"; the release microcode does not use it), and
nine ROM pages instead of eight.

**Differences from the production microcode.**

- Keyboard (the patent's "Summary of Key Sequences": `a` and `p` keys for
  AM and PM, no `%`): the prototype's C is at key code 041, where the
  production watch has `%`, and its `a` key at 071, where the production
  watch has C (ROM 0's key table: `041 DSPOFF; GOTO CLEAR`,
  `071 GOROMD 5; GOTOX AM`). The skins send their legends' production
  codes, so the patent NCD exchanges the two hardware codes
  (`tools/import_hp01.py --patent`): the skin's C clears and its `%` key is
  the prototype's `a` key; there is no percent function. Every other key is
  where the production watch has it.
- Prefix functions the prototype has that the production microcode leaves
  without effect on an entry (the patent, "Special Functions"): prefix ÷
  changes the sign (`5^/` gives `-5.`), prefix + converts a date to the day
  of the year (`11?29?26^+` gives `333.`), prefix p converts H.MS to decimal
  hours (`1;30^p` gives `1.5`). The production microcode shows `5.`, the
  date and `1:30 00` for those keys. Prefix = (to H.MS), prefix ×
  (exchange) and prefix : (day of week) behave the same on both.

**Listing verification: no transcription fix was needed.** `HP01p.obj`
(panamatik's transcription) was compared word by word with Eric Smith's
independent transcription of the same listing, `ncd/01/patent/01.asm`
(keyed 2004, "not yet been checked against the object code in the patent
listing"). They agree everywhere except below, and the patent's own
printed listing (US 4,158,285, Appendix 2, drawing sheets 41–82) decides
each difference for `HP01p.obj`:

| ROM, address | `01.asm` | `HP01p.obj` | Patent listing |
| --- | --- | --- | --- |
| 0, 0203 | `a=a-1 s` | `0576 A=A-C S` | `203 0576 A=A-C S` (sheet 43–44) |
| 0, 0301 | `a=dsk` | `1734 A=DSP` | `301 1734 A=DSP` (sheet 43–44) |
| 4, 0067–0072 | absent | `1414 P= 7`, `0525 GOSUB MLTST4` twice, `1256 AB EX` | the same four words (sheet 59–60) |

The remaining differences are misprints in `01.asm` that the object does
not share: `a ls wp` (0, 0305), `gotx` (4, 0120), `doyes` (5, 0053),
`gsoub` (5, 0147), `s3= 1` for `s13= 1` (6, 0214), `sc ex` (6, 0342),
`?s= 0` for `?s6= 0` (7, 0146). `01.asm` is a reference only (nothing is
built from it) and is left as keyed. The running ROM is `HP01p.obj` (sha256
above), unchanged. The patent's Certificate of Correction (1983) corrects
description text only, nothing in Appendix 2.

## Preparation and tests

```
python3 tools/prepare_models.py --output build/all-calculators --tools build/native-small
python3 tools/verify_android_assets.py --assets build/all-calculators
python3 tests/test_hp01_assets.py
```

`np-cricket-test NCD [KML]` exercises production-ROM arithmetic, time setting,
stopwatch/countdown, absolute/relative alarm boundaries, real audio publication,
XML restoration and, with the KML, the patent microcode chosen as the 01's
other firmware (boot, basic keys, a state that names it, and back; the
`cricket-patent` test runs the core checks on it directly). The focused
`np-cricket-hardware-test KML scratch.xml`
checks single-opcode contracts, exact fractions, sleeping display, stopwatch
continuation, offline elapsed time and transactional malformed-state rejection.
`np-audio-test` checks 60,000 audible samples at 24 kHz followed by silence for
an original 2.5-second alarm, cancellation/muting, validation and unlimited Nut
tones. General model/debugger/layout suites include both HP-01 orientations.

This is development functionality, not part of the published 0.9 artifacts.
The skin is generated art, not a photographic reproduction; see
[HP-01 skin](hp01-skin.md) for its sources.
Physical-watch timing and Android device UI/audio remain integration validation;
no such testing is claimed by these native tests. ROM redistribution terms remain
as described above.
