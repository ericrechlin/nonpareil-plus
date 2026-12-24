# HP-41 / V41 parity: where it stands

*Status as of November 14, 2026.* This is a summary of how close Nonpareil's HP-41
emulation is to Christoph Giesselink's **V41 Release 9O**, with the aim to bring V41's functionality to the native Nonpareil
code so it also runs on Android (and the Web). The full feature-by-feature
table, with the reasoning behind each gap, is in the
[parity gap audit](v41-parity.md).

## In short

Everything V41 does with the calculator itself is now implemented and tested
on Windows, Android and the Web: the HP-41C, CV and CX, the module library,
HEPAX and RAMBOX, the Time and X-Functions modules, RAW/LOD/DM41 files, the
MCode console, breakpoints and trace. A few of the newest pieces still need a
run on a Windows desktop (listed below). What remains is mostly about *talking to other
devices* (HP-IL equipment, external printers) and a few things only a person
with the hardware or a Windows desktop can confirm.

## Done

| Area | What you get | Details |
| --- | --- | --- |
| Card reader and wand ROMs | `CARD-RDR.MOD` and `WAND.MOD` now load, as in V41, and their functions (e.g. `7CLREG`, `7DSP2`) work. As in V41, there is no actual card or barcode input; a function that waits for a card or scan waits until the calculator's normal automatic power-off. 132 of V41's 138 bundled modules load on the 41CV and 130 on the 41CX. The rest are other operating systems, too much memory for the model, or clashes. | [card reader and wand](v41-card-wand.md) |
| CPU details fixed in V41 9I–9O | The CPU edge cases V41's recent releases fixed now behave the same here: decimal-mode subtraction with hex digits, a subroutine call that lands on a blank word, and POWOFF followed by something other than NOP. Each has a test. Where V41's code goes further than its release notes say, we kept the hardware-like behaviour and wrote down why. | [CPU conformance](v41-cpu-conformance.md) |
| Clock keeps time on Android | The Time module (and the 41CX clock) keeps running while the app is in the background and, by default, while it is closed, so alarms come due as on a real calculator. A setting turns the closed-app part off. A calculator you paused never advances. | [Android time continuity](android-time-continuity.md) |
| Time module applications | The Time Module manual's examples (alarms, past-due alarms, interrupting alarms, the stopwatch timer, accuracy and correction) run on the real ROM and give the published results on the 41C, CV and CX. | [Time applications](v41-time-applications.md) |
| X-Functions / X-Memory applications | The manual's worked examples (data, ASCII and program files, SAVER/GETR, and repair of a file with a checksum error) give the published results on all three models. | [X-Memory applications](v41-xmemory-applications.md) |
| Debugger in V41's format | The MCode console's BK/FI/ST lines, breakpoint list and trace output use V41's layout on all three platforms, reproducing the examples in V41's help. | [debugger presentation](v41-debugger-presentation.md) |
| HEPAX memory expansion | `HEP-MEM` (8K) and `HEP-2MEM` (16K) now load, as in V41, alone or with HEPAX, and HEPAX uses the extra RAM: free space grows from 1,304 to 2,610, 3,916 or 5,222 registers, larger files fit, and RAMTOG protects the new pages. Saved sessions and V41 configurations keep the contents. | [HEPAX memory](v41-hepax-memory.md) |
| Module order and New | You can move modules up and down between ports, File/New asks whether to keep the plugged-in modules, and Module Info shows special characters (such as x̄) correctly. | [module configuration](v41-module-configuration.md) |
| Keyboard and copy | V41's keyboard shortcuts (F2–F7, Esc, `'` for ×, `,`/`.`) work on all platforms. Android and Windows can copy the display text (menu, CTRL or Ctrl+C; Windows not yet tried on a live desktop), and every platform shows the HP-41 back faceplate with its shifted-ALPHA keys (the separate Web and Windows reference was removed in 0.16). Tab is turbo on Windows, as in V41, and the gold shift on Android and the Web. | [keyboard and copy](v41-keys-copy.md) |

## Deliberately different from V41

- **Module placement.** Nonpareil puts each module in its own port, as on a real
  HP-41. V41 packs modules into the next free page, so two half-size modules
  can share one port there. Functions work either way. Only programs that
  depend on a module's exact page notice the difference. Copying V41's packing
  is deferred until real configurations show it is needed.
- Writable module pages (HEPAX, RAMBOX) are saved with the session instead of
  being written back into the shared `.MOD` file, so two calculators can't
  overwrite each other's data.
- Importing a DM41 file keeps the model you chose instead of switching to a
  CX with X-Memory.

## Not done yet

- **HP-IL and printers on the Web.** Browsers can't open the network
  connections V41 uses. A small local bridge program would be needed. Planned, not started.
- **Working with real HP-IL tools.** A built-in test disc drive (an HP 9114B
  that behaves like ILPer/pyILPER) now works with the real HP-IL ROM: NEWM,
  CREATE, write and read data and programs, and DIR, and the resulting LIF disc
  checks out in lifutils ([HP-IL mass storage](v41-hpil-mass-storage.md)).
  Fixing that also fixed HP-IL timing on the TCP loop. The real ILPer and
  pyILPER programs themselves haven't been tried yet.

## Needs someone with the hardware or a Windows desktop

- A **physical PIL-Box** with real HP-IL devices (Windows code exists but is
  untested; Android and Web need new code).
- **External printers** (a USB 82143A, the HP 82240B simulator over a serial
  port) and the serial-port printer on Android.
- A **Windows run** of the newest features: CTRL/Ctrl+C copy, the new keys,
  the debugger and trace formats, and Up/Down in the module dialog. They build
  and pass their tests but haven't been used on a Windows desktop yet.
- **Side-by-side checks against V41 itself.** Earlier comparisons matched on 42
  of 42 checkpoints. New ones wait for a test setup that cannot disturb the
  desktop clipboard.
- **the own setups.** His LOD/MOD/RAW files and usual workflows would
  show which of the remaining items matter most.
