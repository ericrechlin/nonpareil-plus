# HP-IL mass storage and SCOPE in a closed loop

The real HP-IL ROM (82160A, V41 R9O `HPIL.MOD`) on a 41CX drives a headless
HP9114B-style LIF disc through Nonpareil's virtual HP-IL **TCP** link. The
same loop also runs the HP-IL Development module (`HPIL-DEV.MOD`) frame
functions and its SCOPE mode. Everything is host-only; no device or Windows
machine is involved.

## The test peer

[`tests/hpil_disc.c`](../../tests/hpil_disc.c) is a test-only HP-IL device. It
takes one 11-bit frame from the loop and returns the frame to send on.

- **HP-IL interface:** auto addressing (AAU/AAD/AEP/AES), talker and listener
  states, SDA/SST/SDI/SAI/NRD, ETO/ETE. AID 0x10 (mass storage), DID `HP9114B`.
- **Drive command set:** DDL 0–10 and DDT 0–7 (buffers, seek, format,
  partial writes, position, medium layout, maximum address).
- **Source of the behaviour:** both parts follow ILPER (J-F Garnier,
  Christoph Giesselink) as carried by pyILPER `pildevbase.py`/`pildrive.py`
  (Joachim Siebold, GPL-2.0-or-later, commit `ff47bd4`).
- **Medium:** HP9114B, 77 tracks × 2 surfaces × 16 blocks = 2464 sectors.
- **Differences from pyILPER:** the image is a fixed in-memory array, and
  DDL 5 (format) fills it with FF; pyILPER truncates its file to 127 sectors.
- **Frame log:** one line per frame, with ILPer mnemonics.

The HP-41 firmware writes a LIF header that does not fully conform. ILPER
corrects record 0 when it is written, and so does the peer. The ROM's header
as sent (`header-as-sent.bin`) has:
- a label of `00 00 02 10 00 80` (not ASCII);
- LIF version 0;
- tracks = surfaces = blocks = 0.

The peer applies ILPER's fixes: label → spaces, version 1, and the medium
layout. The test records which fixes were applied (0x7: size, version, label).

## Mass storage: what runs

[`tests/hpil_mass_storage.c`](../../tests/hpil_mass_storage.c), 41CX + HPIL.MOD,
blank (all-zero) medium:

1. **Power on:** OFF/ON. The ROM addresses the loop: IDY 23, IFC, AAU, AAD 01.
   The disc takes address 1, and TAD 01/SAI reads AID 0x10. SIZE 010.
2. **`NEWM`:** prompts `NEWM ___`; 064 initializes the medium (DDL 5, header,
   directory).
3. **Registers:** R00–R04 = 1.5, −2, 3E10, 4, 5.
   - `"DATA"` 10 `CREATE`, then `WRTR`.
   - `CLRG` (R02 = 0), then `READR`. All five registers come back.
4. **Program:** `LBL "AB" 2 *`.
   - `"AB"` `WRTP`, then `CLP AB`. `XEQ AB` now gives `NONEXISTENT`.
   - `READP`, then 21 `XEQ AB` gives 42.
5. **`DIR`** (no printer): the display shows `DATA    DA`, then `AB      PR`.
6. **DIR at frontend pacing:** `np_tick` at 60 Hz, with the peer on its own
   thread like ILPer in another process. Both entries appear within 1.62 s of
   ticks (0.10 s wall).

About 2500 frames go round the loop. The disc sees DDL 0/1/2/3/4/5/6/8/9 and
DDT 0/1/2/3, and reads 12 sectors and writes 8.

## Offline LIF validation

[`tools/test_hpil_mass_storage.py`](../../tools/test_hpil_mass_storage.py)
runs the calculator test and then checks the image it wrote. It does this two
ways.

**Its own parser:**
- Volume header: magic 8000, LIF id 1000, version 1, medium 77/2/16.
- Directory: starts at sector 2, 9 sectors (72 entries).
- Files: exactly `DATA` (E0D0 SDATA) and `AB` (E080 PGM41), both after the
  directory and non-overlapping.
- SDATA implementation bytes `8001000A0020` (10 registers). The registers are
  decoded from the HP-71 real format (exponent nibbles middle/low/high,
  mantissa reversed) as 1.5, −2, 3E10, 4, 5, 0…
- PGM41 begins `C0 00 F3 00 41 42` (`LBL "AB"`) and contains `12 42` (2, *).

**lifutils 2.0.2** (Siebold, built from source, `--lifutils`):
- `lifstat`: 77/2/16, 2464 blocks.
- `lifdir`: `DATA SDATA 80/256`, `AB PGM41 15/256`, 2 files.
- `lifget`: both files extract.
- `sdata`: `+1.500000000E+0 -2.000000000E+0 +3.000000000E+10 +4.000000000E+0 +5.000000000E+0`.
- `decomp41`: `LBL "AB"`, `2`, `*`, `.END.`.
- `lifdir` returns exit status 1 on success too (its `main` ends in
  `RETURN_ERROR`), so the tool checks its output, not its exit status.

## HP-IL Development module and SCOPE

The same binary with `HPIL-DEV.MOD` (ctest `hp41-hpil-dev-scope`) loads both
modules and checks two things.

**Frame functions against the disc.** Each one is checked on the peer's state
and on X:
- `AAU` sets the disc to its default address 2.
- `1 AAD` makes the disc take address 1.
- `1 TAD` makes it the addressed talker.
- `SAI` returns X = 16 (mass storage).
- `UNT` releases the talker.
- `1 TAD`, then `SST`, returns X = 0 (status).

**SCOPE.** `XEQ SCOPE` shows `SCOPE READY`. The peer then acts as a frame
source and injects nine frames: TAD 01, DAB 41, END 42, IFC, SAI, IDY 00,
DDL 05, DDT 02, AAD 01. For each frame:
- the calculator shows its mnemonic (`TAD 01`, `DAB 65`, `END 66`, `IFC`,
  `SAI`, `IDY 00`, `DDL 05`, `DDT 02`, `AAD 01`; the module prints DAB/END
  data in decimal);
- it retransmits the frame unchanged.

This exercises the TA=LA=1 scope path of the V41-derived HP-IL chip code
(`native/hpil.c`), which was previously untested.

## Interop fix: frames in transfer at frontend pacing

Running DIR the way the frontends run the calculator exposed a real defect.
`np_tick` executes about 100 instructions per 1/60 s tick and polls the TCP
link only at tick boundaries.

V41 behaves differently. While a frame is in transfer it runs the CPU at real
time: 180 µs per instruction (`HP41Kernel.cpp`, `Hpil::IsFrameInTransfer`,
10 s cap). An external peer therefore answers within a few instructions, and
the HP-IL ROM's instruction-counted timeouts hold. In Nonpareil every frame
outlived those timeouts.

Measured with the peer on its own thread:

| Pacing | DIR result |
| --- | --- |
| Before the fix | `TRANSMIT ERR` after 43 s of ticks, no entries (log) |
| Before the fix, peer serviced between ticks | first entry after 41 s, then `TRANSMIT ERR` (log) |
| After the fix | both entries in 1.62 s of ticks, 0.10 s wall |

**Fix in `native/app.c` (`advance`).** With a TCP loop attached:
- the CPU runs in 4-instruction slices, and the link is polled after each one;
- while a frame the calculator sent is outstanding
  (`np_hpil_in_transfer`: controller origin, loop not yet closed), the CPU
  waits for it (`np_hpil_tcp_wait`, select on the incoming socket) instead of
  executing;
- each tick waits at most 12 ms, so the UI stays responsive;
- each frame waits at most 10 s (V41's cap). After that the CPU runs on, and
  the ROM's own timeout reports the missing frame, as in V41.

Without a TCP link, nothing changes. The PIL-Box serial link is not covered by
this change: its hardware latency is unmeasured here.

### Cost of an idle link at Maximum speed (follow-up)

Polling the socket after every 4-instruction slice made an attached but idle
link expensive at Maximum speed. The earlier Maximum loop also polled before
every 256 instructions, and each poll ran an `accept()` on the listener even
when the loop was already connected. Measured with
[`tests/hpil_poll_cost.c`](../../tests/hpil_poll_cost.c): 41CX + HPIL.MOD
running `LBL "LP" 1 + GTO "LP"` through `np_tick` at Maximum for 3 s, with no
link or with a link to an idle echo peer. Medians of five alternating runs on
the same (loaded) host:

| Build | No link | Idle TCP link | System time with link |
| --- | --- | --- | --- |
| origin `1b1c1d8` | 22.2 M instr/s | 1.72 M instr/s (8% of no link) | 72% |
| fixed | 18.9 M instr/s | 17.3 M instr/s (91% of no link) | 1% |

(origin runs,
fixed runs.
The two no-link medians differ by host noise; the ratio within a build is the
measure.)

The fix:
- `advance()` polls the link after a slice only when it has output queued or a
  connection pending (`np_hpil_tcp_busy`), or every 256 slices (1024
  instructions).
- The Maximum loop no longer polls separately.
- `accept()` runs only while the incoming side is not yet connected.

The frame-in-transfer path is unchanged. A frame the calculator sends is still
flushed and awaited before the next instruction slice, so per-operation frame
counts are identical
(after).
What can now wait up to 1024 instructions is an unsolicited frame arriving
while the link is idle, for example when the calculator is a device. That is
still within one 60 Hz tick at normal speed, and `np_tick` polls before and
after every tick as before.

The paced DIR finished in 1.45 s of ticks instead of 1.62 s, with the same
frame counts. Its tick count follows the host's wall-clock round-trip time
(the 12 ms per-tick wait budget), not the emulation.

The fix also exposed a fragile assumption in the test pump. It expected
loopback data to be readable at once, and gave up after three empty reads. On
a heavily loaded host (load average ≈30), delivery took longer. The
calculator's ROM then timed out, and NEWM stalled (for example at frame 305, with one reply still undelivered). With the earlier extra `accept()` call per poll, the test had
been passing by luck. The pump now waits while the calculator's frame is in
transfer (`np_hpil_in_transfer`, up to 2 s), as `np_tick` does.

## Tests and results

| Test | Result |
| --- | --- |
| `hp41-hpil-mass-storage` (ctest, Python validator; lifutils cross-check when `lifutils` is on PATH) | **pass**; with lifutils 19/19 checks (validator log, calculator log, image hpil-disc.lif.gz, frames, lifutils outputs alongside) |
| `hp41-hpil-dev-scope` (ctest) | **pass** (log, frames) |
| Full host ctest | **498/498**; **503/503** after rebasing onto `7db3179` |
| MinGW `nonpareil.exe`, WASM, Android APK | build |
| Interop with ILPer/pyILPER themselves | not run (no Windows/Qt peer here). The peer follows their code, and the image passes lifutils, written by pyILPER's author |

Reproduce:

```sh
ctest --test-dir build/native -R 'hp41-hpil-(mass-storage|dev-scope)'
python3 tools/test_hpil_mass_storage.py --binary build/native/np-hpil-mass-storage-test \
  --kml build/all-calculators/41cx/41cx.kml --module roms/41-modules/HPIL.MOD \
  --output /tmp/hpil-ms --lifutils /path/to/lifutils
```
