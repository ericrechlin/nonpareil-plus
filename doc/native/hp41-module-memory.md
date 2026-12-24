# HP-41 module changes keep Continuous Memory (0.16)

In the HP-41 **Modules** window, Load, Replace,
Remove and Move used to restart the calculator with cleared memory. They now work
like the real calculator: it is turned off, the modules are changed, and it is
turned on again. Continuous Memory is kept, except what the hardware loses. The
confirmation says exactly what that is, or "Nothing in memory is lost."

The rules live in the shared core (`native/hp41_power.c`, `src/proc.c`,
`native/hp41_ports.c`), so every frontend gets them. Win32 has the new
confirmations. Android and Web call the same core functions; their confirmation
text is theirs to update (see the end of this page).

## What HP documents

All sources are HP manuals, from literature.hpcalc.org (SHA-256 prefixes of the PDFs
used in brackets).

| Source | What it says |
| --- | --- |
| HP-41C/41CV Operating Manual 00041-90328 Rev. B (May 1981), p. 17 | "The Continuous Memory of the HP-41C maintains its contents—including that of plugged-in memory modules—even while the calculator is turned off." |
| same, p. 20 | "HP 82106A Memory Modules are added first in port number 1, then in port number 2, etc., in order that no 'gaps' are created in memory." |
| same, pp. 21–23 | The figure gives each 82106A its port's 64 registers (port 1 lowest); the 82170A gives 256 in "Any Port". Added registers "are automatically allocated in the data storage area". |
| same, p. 23 | "When any memory module is removed from the calculator, the information previously stored in it is lost. Furthermore, if any memory module contains the movable memory partition, removing it will cause all of Continuous Memory to be cleared—a condition signified by the display MEMORY LOST." The table gives SIZE 064/128/192/256 to execute first for 1–4 modules (256 for the 82170A). |
| HP 82106A guide 82106-90006 (Jan. 1979) [6fcc6844] | Plugging in with a gap is not allowed, not just described: "To be used properly, memory modules must be inserted into the ports as specified. Memory modules must be inserted into the ports in the port's numeric order, from port 1 to port 4. Do not insert modules out of order. For example, if you insert a memory module into port 1 and then one into port 3, there will be a gap of 64 registers in memory." Removal: "Always remove modules beginning with the highest numbered port." Removing without enough data registers allocated "will result in the clearing of the entire calculator and the MEMORY LOST display." Memory modules go in lower ports than other extensions. Always turn the HP-41C off before inserting or removing. |
| HP 82170A instructions (multilingual) [cf96803c] | "can be inserted in any port and provides the equivalent of four HP 82106 (64-register) memory modules"; only one; execute SIZE before removing. |
| HP 82181A instructions 82181-90001 (1981) [a8f4b1c0], p. 1 and figure p. 15 | Two modules "must not be installed one above the other". The figure shows the allowed pairs: 1+2, 3+4, 1+4, 2+3. "Removing an extended memory module causes the loss of all information contained in the module." "If you remove the HP 82180A …, all information in extended memory will be lost." |
| HP 82180A Extended Functions/Memory owner's manual [e86d52a0], p. 8 | The same pair figure, "Don't install them one above the other"; remove modules in the reverse order of installation, or port 2 or 4 first. |
| same, p. 20 | Files are chained in creation order; one can run from one module into the next. With two 82181A, data goes "first … in the extended memory module in calculator port 1 or 3". Removing module B (the second) loses only the files that reach into it ("files 5 and 6"). Removing module A leaves only the files before it. |
| HP 82182A Time Module owner's manual [db58afc3], p. 7 | "Removing the time module from the calculator clears all time module settings (except alarms and the date format)"; alarms are cleared only if the calculator is turned on and off without it. With 82106A modules, the time module goes in a higher port. |
| HP 82143A Printer handbook [307faf9c], pp. 7–8; HP 82104A Card Reader handbook [970f4e41]; HP 82153A Wand manual [ace86d65] | Turn the calculator off before inserting or removing. While the module is out, programs show its functions as XROM nn,mm and run again when it is back. Nothing about memory loss. |

## What Nonpareil does now

**The power cycle.** `np_hp41_rebuild_powered_off` works in four steps:
1. It presses ON, so the ROM turns the calculator off.
2. It builds the new configuration.
3. It carries over the mainframe RAM and chips, and the RAM, chips and writable
   pages (HEPAX, RAMBOX) of every module that stays (same file, same port).
4. It presses ON again.

The real ROM's power-on then decides SIZE and MEMORY LOST. Nothing about data
storage is computed by Nonpareil.

**Port addressing.** RAM now follows the hardware (`sim_hp41_ram_blocks`, keyed on
the MOD PartNumber):
- **82106A:** its port's block (port 1 0x100, port 2 0x140, port 3 0x180,
  port 4 0x1C0).
- **82170A:** 0x100–0x1FF in any port.
- **82181A:** chosen by port column: ports 1 and 3 at 0x201, ports 2 and 4 at 0x301.

The 82180A's own extended memory stays at 0x040. Any other MOD with RAM (custom
or unidentified) keeps V41's count-based allocation. V41 R9O, and Nonpareil up to
0.15, gave every memory module the next free block regardless of port.

**What is kept and what is lost:**

| Change | Result (checked on the real ROM, `tests/hp41_module_memory.c`) |
| --- | --- |
| ROM module plugged in, replaced, moved or removed (82143A, 82182A, 82104A, 82153A …), 41C/CV/CX | Program, data registers, SIZE and stack kept; the program still runs. A removed 82182A's clock and settings reset. |
| 82106A plugged in (41C) | Its 64 registers become data registers: SIZE 017 → 081 → 145. |
| 82106A removed, partition below it | The data registers it held are gone; SIZE shrinks (145 → 081 → 017); R05 and R70 (in the module that stays) and the program are kept. |
| 82106A removed with SIZE 010 (partition in it) | MEMORY LOST, shown by the ROM itself. |
| 82170A moved to another port, partition below it | It comes back blank: R17–R272 read 0, SIZE stays 273, the program and R05 are kept. |
| 82170A moved with the partition in it | MEMORY LOST (see the note below). |
| 82181A in port 2 removed (82180A + two 82181A, files FA, FB, FC) | FA and FB kept. FC, which ran into the removed module, is lost; the 82180A closes its chain at the next EMDIR. |
| 82180A removed | All extended memory lost, as the 82181A instructions say. |

**Moving a module with the partition in it.** A move unplugs the module, and HP
says unplugging a module that holds the partition clears Continuous Memory. If the
module came back blank at the same addresses, the ROM would not notice. The
program area would be zeros with .END. pointing into them, a corrupt state. So
Nonpareil clears main memory and the ROM shows MEMORY LOST, the documented
outcome. A real module comes back with undefined contents; Nonpareil uses zeros.

## The rules, corrected

- **Two 82181A must not be stacked** (82181-90001 pp. 1, 15; 82180A manual pp. 8, 20).
  The allowed pairs are 1+2, 3+4, 1+4 and 2+3. **This replaces the 0.14 rule from
  the list ("both in odd or both in even ports"), which was reversed.** Ports 1
  and 3, and ports 2 and 4, are the stacked pairs (HP-41C Owner's Handbook p. 5a).
- **82106A modules fill port 1, then 2, 3 and 4, with no gap**, and are removed
  from the highest port first (82106-90006; 00041-90328 p. 20). The Load/Replace
  drop-down offers the 82106A only where it fits. Removing a lower one first is
  refused with that citation. This is a rule because the guide gives it as one
  ("must be inserted … from port 1 to port 4. Do not insert modules out of
  order"; "Always remove modules beginning with the highest numbered port"),
  not only as a description of the resulting gap.

## Confirmations (Win32)

Every Replace, Remove and Move asks first. A Load into an empty port asks only
when something would be lost. Each confirmation says what is lost or "Nothing in
memory is lost.", then "The calculator is turned off for the change and on again,
as on a real HP-41." Examples, as `np_module_change_preview` words them:

- "Data registers R17 to R80, held by the 82106A in port 1, are lost: SIZE becomes
  017. Programs and the other registers are kept."
- "The program/data partition is in the 82106A in port 1: removing it gives MEMORY
  LOST. Unplugging it clears all of Continuous Memory (HP-41C/41CV Operating
  Manual p. 23). To keep memory, execute SIZE 064 or more first."
- For a Move: "The program/data partition is in the 82170A in port 4: moving it
  gives MEMORY LOST. Unplugging it clears all of Continuous Memory (HP-41C/41CV
  Operating Manual p. 23), even when it goes straight into another port. To keep
  memory, execute SIZE 256 or more first."
- "Data registers R17 to R272, held by the 82170A, come back cleared: a module
  loses its contents when it is unplugged (00041-90328 p. 23)."
- "The 238 extended-memory registers of the 82181A in port 2 are lost, and with
  them the file FC, which reaches into it or follows one that does (82180A manual
  p. 20)."
- "All extended memory is lost (82181A instructions 82181-90001 p. 1 …)."
- "The time module's clock and settings reset (82182A manual p. 7)."

## V41 configurations

States carry `hp41_ram="port"`. A V41 LOD file was made with count-based
addresses, so loading one places the modules so that every module keeps the
addresses it had (`np_ports_for_count_layout`). When no placement does, the
modules keep their order and the registers left without an address are counted
and reported. Win32 shows these notices after V41 import (`np_state_notice`).

## Saved states with conflicting printer modules

The HP-41 accepts one of the 82143A printer, 82160A HP-IL module, and
82242A infrared printer module at a time. New installs into a separate port
name both modules and leave the installed module in place.

The original Nonpareil loaded any MOD, so a state it saved can pair them.
When a state contains such a conflict, the restore keeps the peripheral in
the lowest-numbered conflicting port and omits the rest. The notice names
the kept and omitted modules. The calculator restores its RAM and programs
and updates the file on the next normal save.

## Evidence

- Host: `tests/hp41_module_memory.c` (ctest `hp41-module-memory`) on the real 41C,
  41CV and 41CX ROMs covers every row above, the previews and the V41 LOD. `tests/hp41_ports.c` has the corrected rules.
  `tests/memory_module.c` and `tests/rambox.c` were updated where they asserted
  the old cleared-memory restart.
- Windows (local-copy route, exe `3255f19e…`): **59/59**
  (result,
  script). Inputs are
  V41 LODs made on the real ROM by
  make_inputs.c. Memory is
  checked from states the app saved itself:
  - the replace and remove confirmations, and the Move confirmation that says
    moving an 82170A holding the partition gives MEMORY LOST before the change,
    then MEMORY LOST after it;
  - SIZE 081 → 081 → 017 with R05, R70 and the program kept;
  - MEMORY LOST with the partition in the module;
  - the corrected 82181A pairs;
  - the 82106A order refusal.
- **Registry leak (found 2026-11-15):** `w32_module_memory.ps1` backs up only
  `ModelScale`. Saving and restoring states also records
  `HKCU\Software\NonpareilPlus\LastState\41c`, and the script leaves that
  value pointing into its own temp folder. The value left by this run was
  removed by hand. The script is kept unchanged as the record. A rerun, such as
  in the 0.16 gate, must be wrapped in
  [`tools/windows-runtime/registry_guard.ps1`](../../tools/windows-runtime/registry_guard.ps1)
  (whole-key snapshot and exact restore).

## For Android and Web

`np_module_install`, `np_module_move_to`, `np_module_move` and `np_module_remove`
now keep memory on every platform. Their confirmations still say memory is cleared.
`np_module_change_preview(app, op, port, to, path, text, size)` gives the exact
text, and `np_module_remove_checked` adds the 82106A order rule.
`np_state_notice()` gives the notice after a restore or V41 import.

**Web (done).** The Files tab plugs a module into the chosen port
through `np_module_install`. Remove uses `np_module_remove_checked`, and Move up/down
uses `np_module_move_to`. Every Replace, Remove and Move asks first with
`np_module_change_preview`'s text and the power-cycle sentence. A Load into an empty
port asks only when something is lost, as on Win32. A refusal (the 82106A order, two
82181A stacked) is shown in the status line and changes nothing. After Restore state
and V41 import, the page shows `np_state_notice()` in an OK-only dialog.

`tools/test_web_module_memory.py` checks this in headless Chromium on the real 41C
and 41CX ROMs (32/32, screens). It uses the same
real-ROM inputs as Windows:
- SIZE 081: the printer comes and goes with R05 = 7 and R70 = 70 kept. Removing the
  82106A says "R17 to R80 … SIZE becomes 017", and afterwards SIZE is 017 with R05
  kept.
- SIZE 010: the confirmation warns of MEMORY LOST, and the ROM then shows it.
- A second 82106A in port 3, behind the printer in port 2, is refused (no gap). The 82181A pairs: 1+3 refused, 1+2
  accepted, and a move from 2 to 3 refused.
- A 0.15-style state: the notice "82106A Memory Module moved from port 2 to port 1".
