# V41 R9O parity gap audit — Nonpareil+

Read-only comparison of the feature list against the V41 R9O
source (`/tmp/np-v41-src/V41R9`, archive SHA-256
`36cf4d72a7a45102497528c70e1191b1423d571945839cff5e8abd840abb8f2a`, help
`Help.txt` SHA-256
`c412963b6b464a00cd1ee186909d96ba8c8f039e698575ba41438a0ee09225f7`) and the current nonpareil working tree at preview 0.5.
Audit recorded November 12, 2026. Scope: user-facing V41 functionality that the V41
compatibility request covers; speculative extras excluded.

## Current 0.10 development disposition

The feature baseline below is historical, not a current task list. HP-41
keyboard rollover is implemented and has native reference, Windows, Android
and browser input acceptance coverage; see [keyboard rollover](keyboard-rollover.md).
The HP-41 ALPHA keys are shown on the 41C/CV/CX back faceplate on every
platform; the separate Windows and Web ALPHA reference was removed in 0.16
([alpha-reference](alpha-reference.md)). All frontends offer selectable skins; Android also installs validated
flat-ZIP skin/calculator packages. Remaining KML limitations are recorded in
[skin support](skins.md).

The current acceptance checklist separates implemented
functionality, measured acceptance and still-unverified fidelity. The 39-model
catalog and arithmetic/debugger tests do not establish exhaustive V41 parity.
Broader module application execution, external HP-IL/printer interoperability
and release-note corner cases remain validation work. Browser hardware-network
relays are separate from the implemented virtual paper/card functionality;
Android-only back-label requirements do not imply missing browser parity.

## Published module application evidence (2026-11-13)

[Published-example fixtures](v41-examples.md) add actual Advantage banked
arithmetic, HEPAX program storage/execution from QROM, and Time calendar and
stopwatch snapshot continuation on 41C/CV/CX. Nine positive runs and three
missing-module negative controls are distinct from corpus loading/classification.
A bounded live V41 R9O comparison follows those exact
application inputs. Broader applications, running-timer fidelity, 41Z and
specialized unsupported hardware remain open; the linked records give exact
sources, reference ROM revisions and limitations.

The Time application timing characterization adds
normal-clock and message-alarm observations, and preserves measured process-
suspend catch-up failures as an explicit remaining limit.

The 41Z native application checkpoint adds one
published reciprocal/complex-stack sequence on C/CV/CX with explicit buffer
recovery. Real OFF/ON passes on CX; C/CV latch failures,
cold/no-power-cycle failures and exact cubic characterization failures remain;
there is no live 41Z reference or full-module acceptance claim.

## Additional 0.7 development coverage

W&W RAMBOX I/II banking and standard/Advanced HEPAX coexistence are implemented.
All four combinations pass actual V41 round trips with RAM contents, physical
addresses and foreign overlays preserved. XML restoration also supports a
relocated ROM-only HEPAX whose home is subsequently occupied by another module;
failed restores preserve the active calculator. See [RAMBOX details](rambox.md)
for the deliberate LOD limitations and 0.7 validation.

Both frontends now expose 82143A Manual/Normal/Trace mode selection. Windows
owned-dialog lifecycle fixes preserve the calculator owner and Run/Pause state.
The expanded model, skin and WebAssembly requirements are tracked separately in
the current acceptance checklist.

## 0.6 disposition (retained baseline)

The original findings in section A describe **preview 0.5 only** and are retained
as the audit baseline. Present-tense descriptions there are historical, not
current missing-work claims. The following table supersedes them for 0.6
(Android versionCode 6); it does not certify complete V41 parity.

| Original item | Current implementation and remaining scope |
| --- | --- |
| A1 Breakpoints | Bank-qualified and wildcard addresses, named input, management and persistence implemented. Conditional expressions are not implemented and are optional beyond this baseline. |
| A2 Instruction trace | Bounded New/Append trace, register/address options and HP-IL logging implemented in both frontends. |
| A3 Multi-step | Run-N stepping implemented alongside single-step controls. |
| A4 Module Info | Page/bank metadata, FAT names, checksums/YCRC and vectors implemented; reports use module origins for file metadata, including edited RAM pages. |
| A5 Page View | Active-bank occupied-page report implemented in both frontends. |
| A6 RAM Viewer | Raw RAM, flags and 24-character ALPHA editing, memory-block reports, linked X-memory catalog and checksum repair implemented. Exact V41 tree/context-menu/display preferences remain UI differences. |
| A7 External thermal printer | 82143A UDP on Windows/Android and serial on Windows implemented; internal paper retained. Physical hardware untested. Existing Nonpareil printer-mode semantics are preserved; see [transport notes](thermal-printer.md). |
| A8 HP-IL controls | Auto IDY toggle and Windows PIL-Box serial implemented alongside TCP. Physical PIL-Box interoperability remains untested. |
| A9 RAW compatibility | Native/foreign/invalid classification and normalization implemented; 466/466 real V41 corpus files classified native, with selected live import/execution tests. |
| A10 LOD export | Portable module/QROM sidecars implemented. Real V41 Windows C/CV/CX round trips passed with writable ROM and program continuation. Android packages configurations in ZIP files. See [remaining format limits](v41-lod.md). |
| A11 Speed | Adjustable execution speed on both platforms and temporary Windows TAB turbo implemented. |
| A12 Clipboard | Windows LCD text and cropped-bitmap copy implemented and tested. |
| A13 DM41 configuration | Required standard extended RAM is configured automatically and persists in snapshots. C/CV X-functions ROMs remain separate; this is not automatic installation of every V41 module. |

Validation recorded for this working tree: 130 native sanitizer tests passed,
including malformed-definition and module-title/timer persistence regressions; Windows all-model and new-control
GUI checks passed; Android all 36 model checks passed. Standalone Android
C/CV/CX LOD checks passed after fixing SELinux-compatible file loading. APK
arithmetic/swipe, memory/trace and ZIP import/export tests passed, including
module persistence after restart. See the validation record.
Physical ARM64 and COM/printer hardware
remain untested; the user authorized continued emulator testing.

Broader module applications, external peripheral interoperability and V41
release-note corner cases still need acceptance coverage. This
is broader validation of implemented functionality, not evidence that tracing,
module reports, memory editing or serial transport are missing. Remaining
session/UI differences are recorded in section B. Unsupported KML commands
remain separate port limitations documented in [skin support](skins.md).

## A. Historical 0.5 baseline (superseded by the table above)

### A1. Bank-specific breakpoints with management and persistence
V41: the Breakpoints dialog accepts hex, octal (`50400o`) and **global FAT
name** (`DATE` → 5100h) input, bank-qualified addresses (`2#5100` = page-5
bank 2), shows the disassembled instruction at set time, lists breakpoints
with per-breakpoint enable checkboxes, and saves/loads them in the .LOD file
(Help "BREAKPOINTS"; Dialogs.cpp; release 9G/9B notes).
Nonpareil: `sim->breakpoint` is a flat per-address array (`calloc(max_rom_addr)`
in src/proc.c sim_set_breakpoint) — no bank dimension ("all ROM banks" applies
to one address), no enable/disable, no persistence, no name resolution.
Roadmap's "conditional breakpoints" line exists but none of these sub-features
are captured.

### A2. MCODE trace-to-file
V41: every MCODE instruction written to a configurable trace file with
New/Append mode, octal address option (for VASM listing cross-reference),
optional CPU / Clock / IR register prefixes per line, opcode column, and HP-IL
frame logging (Help "TRACE DUMP"; HP41Trace.cpp, 2,628 lines).
Nonpareil: `sim_set_debug_flag` / `SIM_DEBUG_TRACE` exist in src/proc.h but no
frontend references them (zero hits in native/win32.c and native/android.c).
Roadmap lists "tracing" as remaining — confirmed fully absent.

### A3. Multi-step mode
V41: MCode Console offers Single- and Multi-Step; timers advance per executed
instruction while stepping so the 0.01 s timer period stays realistic
(Help "MCode Console"; releases 9A/9M).
Nonpareil: single-instruction step only (`sim_single_inst`), no run-N or
run-until-return. Not mentioned in the roadmap at all.

### A4. Module Info report
V41: Edit Configuration "Info" emits a report with the function address table
resolved to page addresses, ROM checksums including the 41CL YCRC page
fingerprint, interrupt vectors, FAT decoding across ROM pages, and LBL names
of user-code entries inside module pages (releases 9J/9M/9N refinements).
Nonpareil: nothing equivalent on either frontend; module loading reports
success/failure only. This is the main tool V41 users employ to validate
third-party MOD files before trusting them.

### A5. Page View dialog
V41: page-occupancy table (page number in decimal, FAT function-0 name when
≥ 8 chars, module description) letting experts optimize the 16-page address
space and see RAMBOX/HEPAX placements (Help "PAGE VIEW"; added 9J).
Nonpareil: placement is tested (module-placement.md) and the Android
"Configure HP-41 modules" menu lists ports, but there is no page-level view on
either frontend.

### A6. Structured, editable RAM Viewer
V41: sizable dialog with memory blocks — X-Memory 1/2, Data, PRGM, Free
Registers, Buffer, X-Functions, IR-Memory, Status — computed from curtains and
buffer chains; X-Functions entries are chain-decoded with type/length and
**checksum verification (and repair of CHKSUM ERR reference values)**;
registers are editable in-place; context menu toggles empty registers, HP-41
flags view and alpha ASCII view; content copyable to clipboard
(Help "RAM VIEWER"; releases 9H–9O).
Nonpareil: np_memory_debug is a flat, read-only, labeled dump. Register
editing is a known roadmap item; the block structuring, X-MEM chain decoding,
checksum verification/repair, empty-register/flags/alpha views and clipboard
copy are additional concrete sub-features not captured by the roadmap wording.

### A7. 82143A thermal printer → external device
V41: thermal printer output can be sent over UDP (port 5025) or a COM port to
external printer simulations (Diego Diaz USB-82143A, HP82240B sim), with the
MAN/TRACE/NORM switch simulated through calculator flags 15/16
(Help "HELIOS & Blinky PRINTER").
Nonpareil: 82143A prints to the internal paper view only; the UDP transport
exists solely for the 82242A infrared interface (native/infrared_udp.c).

### A8. HP-IL Auto IDY toggle and serial PIL-Box access
V41: "Auto IDY Frames" checkbox reduces loop traffic; real hardware reachable
through Jean-François Garnier's PIL-Box over serial (Help "HP-IL").
Nonpareil: TCP virtual loop only (hpil_tcp.c); no Auto IDY option, no serial
transport.

### A9. RAW import compatibility detection (HP42S/Free42)
V41: detects non-native HP41 RAW files via global-label/GTO/XEQ offset
heuristics, NULL-byte and packed-data checks, warns and asks to continue
(release 9N); zeroes HP42 FOCAL GTO/XEQ offsets so they recalculate at run
time (9F). This backs the documented "HP42S/Free42 user code loads fine"
use case.
Nonpareil: RAW import exists with execution tests but no foreign-format
detection or offset repair; incompatible files fail opaquely.

### A10. LOD export completeness
V41: saves full configurations — banked pages, QROM content, arbitrary module
placements — and preserves programs across $GET loss on resave.
Nonpareil: exporter accepts only idle HP-41s with fixed-page MOD1 modules and
no writable ROM pages (android export message; native/hp41_lod.c guards).
Content of writable pages is preserved in .nst state files (state_save.c
stores per-bank/page module RAM), so the gap is interchange breadth, not data
loss. Largest single V41-interchange item remaining.

### A11. Processor speed control / TURBO
V41: TAB toggles TURBO; Settings has a processor-speed slider that also
mitigates missed keystrokes at low speeds (Help "KEYS", "SOUND").
Nonpareil: np_tick is hard-capped at real-time 0.1 s; no user-facing speed
control on either frontend.

### A12. LCD clipboard copy — implemented in preview 0.5 (text and bitmap)
V41: clicking the LCD or CTRL copies display text; since 9J the clipboard also
receives the LCD as a bitmap.
Nonpareil: the Win32 frontend now provides text and a display-cropped bitmap.
The Windows usability test verifies arithmetic text and bitmap dimensions.

### A13. D41 import auto-configuration
V41: loading a .D41 automatically adds NUT-CX.MOD and, when extended memory
was used, two X-MEMORY modules (Help "LOAD FILES (.D41)").
Nonpareil: DM41 import validates the currently configured modules and rejects
mismatches before touching RAM; the user must pre-configure. Same end state
reachable, different (stricter) UX.

## B. Minor / Windows-lifecycle items (record, low priority)

- Command-line `.LOD` opening and `/console` debugger startup are implemented;
  eleven Windows host cases passed. See [command-line usage](command-line.md).
- Single Instance with LOD handoff and auto-save-on-exit (Help "SINGLE
  INSTANCE") — N/A to Android; relevant only if the Windows frontend adopts
  V41-style session handling.
- Recent Calculators (formerly Recent Documents) includes KML calculators and LOD sessions, with safe
  automatic C/CV/CX selection and failed-load preservation.
- HP-41 keyboard rollover is implemented, with focused V41 transition
  comparisons and actual Windows/Android/browser input tests (linked above).
- Shifted Alpha Keys: every platform shows the 41C/CV/CX back faceplate,
  which carries them (the separate reference was removed in 0.16).
- TrueType LCD font options / annunciator fonts, non-rectangular windows,
  background-image sizing modes — skinning cosmetics specific to V41's
  Windows chrome.

## C. Existing functionality (targeted tests, not exhaustive parity)

- QROM/HEPAX writable-page content persistence (state_save.c per-bank/page).
- Timer/alarm/interval register contexts, accuracy factor, sleep phase.
- IR printer (82242A) UDP transport incl. TESTP/PRX tests.
- Sound output (AAudio/WinMM), no extra libraries.
- HP-IL controller + TCP virtual loop transport.
- LOD import, DM41 import/export, RAW import/export with catalog.
- Module placement grouping/ordering incl. banked pages (regression-tested).
- Core CPU coverage uses the upstream Nonpareil engine and the recorded
  model tests; this is not proof of every V41 release-note edge case.

## D. Sources

- /tmp/np-v41-src/V41R9/Help/Help.txt (sections: LOADING APPLICATION PACS,
  KEYS, GET/PUT USER CODE PROGRAMS, LOAD FILES (.LOD)/(.D41), COMMAND LINE,
  SINGLE INSTANCE, PAGE VIEW, RAM VIEWER, MCode Console, BREAKPOINTS,
  TRACE DUMP, SOUND, HP-IL, .MOD files with QROM, W&W RAMBOX, HELIOS & Blinky
  PRINTER, release notes 4–9O).
- /tmp/np-v41-src/V41R9/V41/: MainWindow.cpp, Dialogs.cpp, HP41Trace.cpp,
  HP41Kernel.cpp, HP41File.cpp, HP41Printer.cpp (feature cross-checks).
- nonpareil working tree: src/proc.c,
  src/proc.h, src/proc_int.h, native/state_save.c, native/infrared_udp.c,
  native/hpil_tcp.c, native/hp41_lod.c, native/win32.c, native/android.c,
  src/mod1_file.h.
