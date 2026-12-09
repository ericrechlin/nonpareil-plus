# Model expansion verification — November 12, 2026

The 34 upstream KML models and separate extended-memory HP-16C assemble
with the original microassembler and NCD hash validation. A checked ROM-listing
importer supplies the additional HP-65. All 36 pass the
basic arithmetic, display rendering and state-restoration test under ASan and
UBSan. This is regression coverage, not complete calculator conformance.

Models: 10c, 11c, 12c, 15c, 15c-192, 16c, 16c-extended, 19c, 21, 22, 25,
27, 29c, 31e, 32e, 33c, 33e, 34c, 35, 35-early, 37e, 38c, 38e, 41c,
41cv, 41cx, 45, 45-early, 55, 65, 67, 70, 80, 91, 92, 97.

The regression suite additionally checks:

- Per-model CPU/peripheral register reports, hardware stack and disassembly views.
- HP-65 arithmetic, program editing/execution, subroutine state continuation,
  100-step memory capacity and malformed-controller-state rollback.

- Detailed Voyager input, rendering, persistence, pause and inspection behavior.
- Instantaneous key down/up input, which previously lost Android quick taps.
- HP-67/97 magnetic-card write, read, write protection and file round trips.
- HP-97 printer output and paper export.
- HP-41 MOD1/MOD2 word equality, printer-module restoration, malformed module
  rejection, main/extended memory allocation and state restoration.
- Windows address breakpoints and HP-15C indirect storage in register 99.
- HP-41 RAW and DM41 dump import/export with execution after round trips;
  malformed dump rejection preserves the prior RAM.
- HP-41 BEEP dispatch and digital tone frequency/amplitude/mute/stop behavior.
- HP-IL module ROM arithmetic, controller flags, NPIC operations, state restore,
  and a TCP peer exercising wire framing, fragmented input and bad-frame rejection.
- Extended HP-16C capacities at 4/8/16/32/57–64 bits, store/recall in the last
  register, state restoration and the 999-program-line limit.

Windows checks run native executables on the Windows host through WSL, plus a
Win32 startup/input/debugger GUI test. Android checks run NDK-built executables
on an API 35 x86-64 emulator. APK touch arithmetic and lifecycle restoration
have also been checked. The tall HP-41 skin now fits inside Android 15 system
  bars and the action bar; touch arithmetic visibly returns 5.0000. AAudio opens
  and starts successfully on the emulator, which was launched with audio output
  disabled; audible playback remains unverified. ARM64 APK code builds but is
  not yet hardware-tested.
The native test executables do not replace complete frontend interaction tests.

```sh
python3 tools/prepare_models.py --output build/all-calculators
cmake -S . -B build/asan
cmake --build build/asan
ctest --test-dir build/asan --output-on-failure
```

Run `tools/test_windows.ps1 -BuildDirectory build\win64-small -AllModels`
for Windows. `tools/test_android.py` requires an explicit device serial and a
folder containing the NDK-built test executables. Test logs/results stay under
`build/`; they are not bundled ROMs or checked-in generated assets.

The HP-15C 192-register variant also passes DIM, indirect store/recall through
register 99, and state restoration of that expanded storage. Extended HP-16C provenance
and mapping are documented in `ncd/16c-extended/README.md`. Stock ROMs remain
separate.
