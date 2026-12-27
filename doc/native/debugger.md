# Native debuggers

The development tree inspects all 36 prepared models through the same C API.
The register view includes CPU registers, hardware return addresses, verified
logical RPN stack locations, and a complete dump of every register exposed by
each installed chip. Working registers are identified separately from the
rounded calculator display. Unknown numeric encodings remain raw hexadecimal.

The Windows Internal Debugger provides live register/RAM views, a disassembly window, instruction
single/multi-step execution, bank-aware breakpoints, instruction tracing and a
register editor. Writes stop execution and
check register width, array bounds and known CPU index constraints. The editor
is a machine-state tool: arbitrary valid writes can still change program flow
or create calculator errors.

## Nut mnemonic standards

The selector offers Nonpareil's original notation and all three requested
historical HP-41 standards:

- HP factory/VASM mnemonics.
- Jacobs/De Arras, used in HEPAX and MCODE documentation.
- ZENCODE, used by ZENROM/Zengrange.

The historical tables are adapted from `HP41Trace.cpp` in
[V41 release 9O](https://hp.giesselink.com/v41.htm), whose three instruction-set
tables distinguish those conventions. V41 is implementation provenance, not
proof of exact factory spelling: HP status forms now follow the VASM listing. The source retains attribution
to Zharkoi Oleg and the reference's GPL-2.0-or-later notice within the existing
Nut disassembler's GPL-3.0-only terms.

Voyager-specific instructions without verified opcode/name mappings retain
Nonpareil names. Opcode `030` is model-specific: Voyager display blink versus
the optional HP-41 HEPAX ROMBLK interpretation. NPIC/SELPF peripheral subinstructions likewise use Nonpareil notation.
These fallbacks avoid inventing historical names. See the
[source audit](nut-dialect-audit.md) for the 34 independent source fixtures,
VASM corrections, frontend wiring evidence, and remaining peripheral gaps. Classic and Woodstock offer Nonpareil and HP-listing-style notation;
rows without verified historical spelling retain the existing convention.

Classic disassembly is implemented, including the HP-65 controller instructions.
The listings account for active banks and multiword instructions. Plain-address
breakpoints match any ROM bank; qualified addresses select a particular bank,
as described below.

## Validation

`np-debugger-test` checks reports and stepping on every prepared model.
`np-mnemonics-test` checks the dialect API, annotated HP-35/HP-25 ROM locations,
opcode sweeps, branches, multiword Nut instructions and HP-65 controller/flag
decoding. Model selection uses the KML identifier, so the same checks run on
Windows paths and POSIX paths. CTest bounds the mnemonic test runtime.

Windows host automation opens the inspector and disassembly windows, selects
all four Nut dialects, writes a register and verifies readback, rejects invalid
values, and exercises breakpoint controls. Android's new debugger page and
gesture/lifecycle integration pass the API 35 emulator test, including native
X=5 verification after touch arithmetic, reverse navigation and pause persistence
across home/resume. The same native inspection/mnemonic suites run on Android.

## Bank-aware breakpoints and traces (0.6-preview)

Both frontends accept hexadecimal addresses, octal addresses with a trailing
`o`, explicit banks such as `2#5100`, and verified HP-41 mainframe labels such
as `DATE`. A plain address matches any bank. Multiple bank-specific entries
can coexist at the same address, and the list supports individual enable,
remove and master-enable controls. XML state saves preserve the full list and
its enable flags inside the existing restore transaction.

V41 LOD records carry explicit banks. Export expands wildcard entries to all
four banks and combines overlapping enabled entries, preserving their stopping
behavior. If expansion exceeds V41's 100-entry capacity, export fails instead
of dropping breakpoints. A disabled master exports disabled records.

[Instruction tracing and multi-step](tracing.md) cover all three supported CPU
families and use the selected mnemonic dialect. Single-step requests are
consumed before execution so observer register reads cannot execute another
instruction recursively.

## Windows code navigation

Enter follows a branch in Code. At the stopped PC it also follows a keyboard
dispatch, a register-indirect jump or a taken hardware return using the live
registers and page selectors. Home returns to the PC. Inspect → Set PC at
cursor moves the processor to a mapped instruction boundary. Changing the
word format or another pane preserves the selected instruction in the listing.

Trace → Calls and returns shows the last 256 observed transfers and edit/reset
markers, with source and destination banks. F8 steps over a taken call. F9
steps out using the newest hardware return slot. Both wait for the matching
return through nested calls. Execution can stop earlier on a breakpoint, a
firmware stack edit or an overwritten hardware return slot. A return to a
different address or bank is reported at its actual destination.

## Program Debugger

Open **Tools → Program Debugger** on Windows, **Program debugger** in the web toolbar, or **Debug → Program Debugger** on Android to see numbered calculator instructions.
You can leave **Tools → Stack and Registers** open beside it. Both windows follow
the same calculator. The listing is read-only. Use Program Memory to edit it.

| Button | Key | Action |
| --- | --- | --- |
| Run | F5 | Start the program from the calculator's current position or resume a stop. |
| Break | F11 | Pause the simulator. |
| Into | F7 | Execute a calculator step, following a subroutine call into its body. |
| Over | F8 | Execute a step and follow a call through its matching return. |
| Out | F9 | Run to the caller of the current subroutine. |
| To cursor | F6 | Run until the selected line in the selected program is reached. |
| Breakpoint | F2 | Set, disable, then clear a breakpoint on the selected line. |

The columns after the marks are those of Program Memory: Step, Key code (Opcode
(hex) on an HP-41) and Mnemonic, with the step numbers of the
[program listing format](program-listing-format.md). On an HP-41 the debugger
shows the bytes in memory, including the distances a GTO or XEQ gets when it
runs. Program Memory shows the bytes it would write.

The green triangle marks the current step. Click another row to select a target.
A solid red circle marks an enabled breakpoint and a red outline marks a disabled
one. **Enable breakpoints** temporarily suspends the entire list while preserving
each entry. An enabled breakpoint inside a subroutine can interrupt Over or Out.
The calculator's own R/S and SST keys also work, including shifted SST keys.
After calculator-side navigation the listing follows the firmware pointer. A
return to the top appears as step 000 on models with a step-zero position.
Web shortcuts apply while the listing or its controls have keyboard focus.
The Web and Android listings include an expandable Stack and Registers view.

Stack and Registers also changes values. On Windows and the Web, check **Edit
Mode**, beside **Copy to Clipboard**, first. It is off at first and remembered.
Without it the values are shown only, with no **Set**, **Undo** or box under the
list, and the window is smaller. Type into X, Y, Z, T or LAST X and press
**Set** (or Enter). **Undo** restores the calculator's value (Esc on Windows).
On Windows and the Web it is always shown in Edit Mode and enabled after an
edit; on Android it appears after an edit. Values are read as the calculator
shows them: its decimal point and grouping, and on the 16C its base, word size
and complement mode. A value it cannot hold is refused with a message. Click a
register to edit it in the box under the list: its value is selected there, so
typing replaces it. **Copy to Clipboard** copies everything shown as labeled
text.

A flag checkbox does what SF or CF does on the calculator, without lifting the
stack. Hover over a flag (long-press on Android) for its purpose from the
owner's handbook, or "User Flag". Flags with side effects ask Yes or No first
and say what will happen; No changes nothing:

- 15C: flag 8 runs the calculator's own SF 8 or CF 8, entering or leaving
  Complex mode (five registers for the imaginary stack, Error 10 when they are
  not free); flag 9 starts or stops the blinking display. Both need the
  calculator on and showing X. Flags 0 to 7 are user flags.
- 16C: flags 3, 4 and 5 (leading zeros, carry, out-of-range) run the
  calculator's SF or CF and need it showing X.
- HP-41: flags 11, 21, 24 to 29 change the power-on behavior, printing, error
  handling and display format; flags 30 to 55 are for the calculator's
  internal use (SF and CF cannot change them) and say so first. Changing a flag
  redraws the display by pressing ALPHA twice, except during digit entry.
- 11C, 34C, 65, 67 and 97: the handbook's meaning of each flag, such as the
  67 and 97's test-cleared flags 2 and 3.

## Nut RAM Editor

The **Nut RAM Editor** shows every RAM register of the HP-41C, 41CV and 41CX
and of the Voyagers (10C, 11C, 12C, 15C and 16C) as a tree, highest address
first, grouped by what the calculator uses each register for. On Windows it is
in the **Tools** menu: after **HP-41 Modules** on the 41 series, in its own
section after **Program Library** on the Voyagers. In the web toolbar choose
**Nut RAM editor** beside **Stack and registers**. On Android it is **Debug →
Nut RAM editor**, and in the swipe pages and the side panel it comes just before
the Internal debugger.

The groups follow the calculator's current memory layout:

- HP-41: the status registers (X, Y, Z, T, LAST X, ALPHA and the flags), the
  X-Functions directory, key assignments and buffers, free registers, programs,
  data registers R00 onward (the Σ registers are marked at ΣREG), and each
  X-Memory module with its files.
- 15C: programs, uncommitted registers, each dimensioned matrix with its
  elements labeled by row and column, data registers, and the registers that
  complex mode (Im X to Im LAST X), SOLVE (previous, latest and next estimates
  and their function values) and ∫ (limits, uncertainty, sample count) use, as
  well as the program-line count, memory pointers, matrix dimensions and
  current program line.
- 12C: programs, data registers, and the financial registers n, i, PV, PMT and
  FV.
- 11C and 16C: programs, data registers, I, and the program-end and
  current-line registers. On the 16C a register's label
  names the bits and digits that each storage register occupies at the current
  word size, including registers that straddle two RAM registers.

Runs of empty registers are listed but start collapsed; a register with a
named role is listed by name even when it holds zero. Each pair of hexadecimal
digits is a byte and each digit a nibble, so editing the digits changes any
single nibble. Click a register (tap
on Android) to edit its 14 hexadecimal digits in place. Enter or clicking away
saves; Esc (Back on Android) cancels. A value that is not exactly 14
hexadecimal digits is refused with a message. On the HP-41, changing X, ALPHA
or the flags redraws the display (ALPHA pressed twice).

On the 41C, 41CV and 41CX, the program selector includes resident programs and
user-code entries exported by installed ROM modules. On the 95C it offers slots
A through D. The window opens on the calculator's current program. Select another
program to inspect it or set a breakpoint while the calculator stays in place.
Stepping into another program follows it automatically.

The Program Debugger also supports the 25/25C, 55, 65, 67/97, 19C/29C,
33E/33C, 34C, 38E/38C, 10C, 11C, both 12C firmware images, all three 15C
images and all three 16C images. Fixed-length memories show their unused
instructions as the calculator presents them. Out needs a pending subroutine
return. On calculators without subroutines, Over advances one step.

## Internal Debugger

Open **Internal Debugger** for machine instructions, CPU registers and
device breakpoints. On the Web and Android, opening it leaves the calculator
running and its views keep updating; use Break or Pause to stop it. While the
calculator is paused, the Web's Resume button and the Pause button on Android's
Debugging tab (it then reads Resume) are red. On Windows, opening it pauses the
calculator. Its Breakpoint button uses the same three states and colors.
Its **Enable breakpoints** checkbox controls machine-address and device stops
independently of the Program Debugger. Device stops include Phineas clock alarm
and interval expiry, and alarm and wake on the 01.

On Web, expand **Inspect execution and memory** for branch navigation, RAM
pages, raw writes, instruction history, call and return history, profiling and
available device breakpoints. On Android, open **Execution → Inspect**. Select
a row before using Follow target or Set PC. RAM writes and Set PC require a
stopped machine. The trace controls accept an inclusive hexadecimal address
range and an optional one-based bank.

When an enabled breakpoint fires, its debugger opens or comes to the foreground.
**Edit → Pause** is checked while the simulator is stopped. Choose it again to
execute the stopped instruction and resume. A subsequent visit to an enabled
breakpoint can stop the simulator again.

### The HP-75C

The HP-75C's Capricorn CPU is shown as HP's own listings show it, in the
syntax of the HP-83/85 Assembler ROM manual (00085-90444): registers are
octal, hex numbers end in H, and an ARP or DRP byte shares the line of the
instruction that uses it (`63 B1 9D 82  LDMD R43,=ROMFL`). `R*` is the
register that R0 names; `R#` is one the listing cannot know, because the
pointer was set elsewhere. A multi-byte constant's length comes from DRP,
so away from the PC the listing says so instead of guessing. The listing
has been checked against HP's own listing of a ROM routine and, across the
whole ROMs, against Emu75's disassembler.

- **Code:** address, bytes, name, instruction. In 6000-7FFF the address
  shows the ROM slot selected there (`46:6123`). A step runs one listing
  row. Step Over and Step Out stop at the RTN that takes the R6 stack below
  where they started.
- **Names:** every BASIC keyword's routine, read from the ROMs' own tables
  and named as HP names them (`DISP.`, `RUN.`), and a few system addresses
  (EDFILE, TOS, NXTMEM, ROMFL and others). Go to code and Show RAM take a
  name as well as an address, so a breakpoint at `DISP` stops when a
  program displays something.
- **Registers:** only what the CPU has. R0-R77 as bytes, PC (R4) and SP
  (R6), ARP and DRP with the bytes they select, E, the eight flags by name,
  the ROM slot, interrupts, and whether the CPU is awake.
- **Memory:** the 64 KB as the CPU addresses it, 256 bytes a page, with
  ASCII and names. The I/O page (FF00-FFFF) is named but not read, because
  reading it has effects. Writes take hex bytes (`5A A5`) and go only into
  installed RAM (8000 up) while the calculator is stopped.
- **Return addresses:** the R6 stack's top words, which hold returns and
  anything pushed.
- **Write watches:** stop after an instruction writes a watched RAM byte
  or changes a watched register, and say what, where and by what
  (`Wrote D5 to 82CE, by the instruction at E3A3`). Give an address or name
  with `+count` or `-last` (`82CE+2`, `EDFILE`), or a register (`R52`
  watches its section as DRP takes it, R52-R57; `R40-R47` a range). On
  Windows choose **Watch writes** beside Go (type `clear` to clear them);
  on the Web and Android use **Watch writes** and **Clear watches**.
  Watches follow **Enable breakpoints** and are not saved with the state.
- **Trace:** Tools > Trace writes the same rows.

## HP-41 private module labels

Place a text file beside the module, appending `.sym` to its full filename
(for example, `example.mod.sym`). Its first line is the lowercase SHA-256 of
the exact MOD file. Each following row has four whitespace-separated fields.
For example, `0 1 120 ReadSensor` names offset 120 hex in bank 1 of the first
source page. Source-page indices are decimal and start at zero. Banks are
decimal 1–4 and offsets have three hexadecimal digits. Names contain at most
63 ASCII letters, digits, underscores, dots, dollar signs or hyphens. Blank
lines and lines beginning with `#` are ignored after the digest. An invalid
row, repeated location, mismatched digest or more than 4096 labels discards
the table. Reinstall the module to reread the file.

Code and the optional **Module labels** file-trace setting show private labels
and exported MCODE names from the current mapping. The breakpoint manager
accepts `@ReadSensor` and exported names, including Unicode. Qualify an
ambiguous name with its port or bank, for example `1#@2:ReadSensor`.
The resulting breakpoint uses the resolved bank and address. Removing or
relocating the module updates symbol lookup immediately.

### Internal register pages

On all three platforms, the CPU page opens with the working registers for the
installed architecture. **Show all CPU register fields** expands its raw fields
and array elements. Select a chip by its short name to see that device's
registers. The HP-41 CPU page also shows its bank map. The word format applies to
both registers and RAM. Web and Android retain the **Full Register Editor** for
live edits, filtering and copying the complete report. Hardware function keys
work on Android when focus is in the execution listing or its controls.
