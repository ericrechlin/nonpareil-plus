# The Windows Internal Debugger

the two common stops should feel different. At a failing user-program step on the 15C, look at the step listing, X, flags and storage registers. At a failing MCODE call on the 41CV, look at the instruction, carry, selected pointer, bank and return addresses. Both need the same Run and Break controls. Only the second treats the ROM program counter as the user's program counter. This design targets the native Windows application at release-0.87, 9cd063b.

## What to borrow from the Saturn debuggers

Christoph Giesselink gives the debugger its own modeless window. The calculator face remains available for input. The Debug menu and toolbar share Run F5, Run to Cursor F6, Into F7, Over F8, Out F9 and Break F11. F2 toggles a breakpoint at the selected instruction. The breakpoint editor manages the list. The Code list keeps instruction boundaries and the selected address, supports going back to PC and can set PC explicitly. Registers show working and scratch registers, address registers, pointer, status, carry and I/O. The eight Saturn return addresses are individually inspectable. Interrupt handling has its own menu because Saturn can enter an interrupt routine while stepping. Trace can append or replace a file with optional opcode, register and mapping details. Last Instructions is a history. Profiler takes the cycle difference from the previous stop and converts it to emulated time using the model's clock. A cycle delta answers “how expensive was this call?” without collecting a large file. [Emu48 source and documentation](https://hp.giesselink.com/emu48.htm)

### Why the Memory box is small

In Emu48 1.68, DEBUGGER.C defines six rows. Each row begins at a nibble address and contains sixteen successive nibbles in eight pairs. The right column decodes the same pairs as printable characters. This lets you recognize a string, inspect a pointer and still see the instruction and registers that refer to it. The window moves by nibble, line or page. Go to PC, D0, D1 or the top return address is a one-time move. Follow PC/D0/D1 tracks that register at each stop. Follow Address Content reads a five-nibble pointer from a fixed address. Find and range load/save handle larger regions. The MMU box below describes address and size-mask configuration. [Emu48 source archive, DEBUGGER.C ViewMemWnd, UpdateDisplay and DISMEM.C MemMap](https://hp.giesselink.com/emu48.htm)

| Memory choice | Address being examined | Reason to use it |
| --- | --- | --- |
| Map | CPU's currently decoded 20-bit nibble address | Reproduce what a load at D0 or D1 sees with this MMU configuration. |
| NCE1 | Raw system ROM on 48SX/GX | Inspect firmware by chip offset even if a higher-priority device covers it. |
| NCE2 | Internal RAM on SX/GX | Look at physical contents independently of the assigned CPU address. |
| CE1 | SX card slot 1. GX uses this select for bank switching and has no storage array here. | Inspect the SX card directly. Disable a choice without backing storage. |
| CE2 | SX card slot 2 or GX card slot 1 | Check an installed card before firmware configures it. |
| NCE3 | GX card slot 2. Unconnected on SX. | Inspect the backing memory across the card's switched window. |

The resource (.RC) supplies the menus, grouped controls, accelerator captions and toolbar bitmap. DISMEM.C determines which physical selections have backing data for the current machine. The siblings reuse the interaction while changing the devices. Emu28 1.40 offers Map, ROM, and main/secondary RAM and I/O. Emu42 1.33 offers main/secondary NCE1, NCE2 and NCE3 (mask ROM and the two memory controllers for each chipset). Emu71 1.19 offers Map and ROM, plus a separate Memory Mapping report for the module configuration. Its BASIC environment has no RPL object commands. This is the precedent for tailoring the Nonpareil panes. [Emu28](https://hp.giesselink.com/emu28.htm) · [Emu42](https://hp.giesselink.com/emu42.htm) · [Emu71 source, EMU71.RC and DEBUGGER.C](https://hp.giesselink.com/Emu71/e71s119.zip)

### What the 41 tools add

V41 R9O's MCode Console uses hexadecimal words and packs bank selections for all sixteen pages onto one BK line, numbered 1–4. ST and FI show the numbers of asserted bits. P and Q can hold different positions and their selector determines which pointer the next field operation uses. The context menu permits selected register writes. The breakpoint editor accepts hex, octal with an o suffix and global names. Its 41CX example is particularly instructive. Bank 1 at 5100 contains the TIME module's DATE entry, while 2#5100 contains XFUNC code. An address alone cannot identify that instruction. V41 can include CPU, clock, infrared, opcode and HP-IL details in a trace. These options answer different questions when a module exchanges data with the mainframe. [V41 R9O, Help/Help.txt sections MCode Console through Trace Dump, V41/Dialogs.cpp and HP41Trace.cpp](https://hp.giesselink.com/v41.htm)

HP's VASM listing gives an address, machine word and mnemonic to check against the disassembly. ZENROM's MCED lets a developer examine machine words on the calculator using ZENCODE. Emery's appendix F translates HP, Jacobs/De Arras and ZENROM vocabulary. Keep the selected dialect and the actual words together. Mainframe globals can label calls into the OS. Names from a module's FAT or a sidecar symbol file need a module identity and bank before they can label module code reliably. [VASM listing](https://literature.hpcalc.org/community/hp41-vasm-gff-remake.pdf) · [ZENROM manual, pp. 75–91](https://literature.hpcalc.org/community/zenrom.pdf) · [MCODE for Beginners](https://literature.hpcalc.org/community/hp41-mcode-beginners.pdf)

## Which state belongs on the screen?

The test for inclusion is whether a firmware author can explain the value in terms of an instruction, latch, signal or installed device. A save state also needs enough information to restart halfway through a word, reproduce host keyboard rollover and synchronize clocks. Its field list has a different job. The following source paths refer to the pinned release. Simulator source at 9cd063b

| Hardware | Working state | Control flow, storage and display |
| --- | --- | --- |
| Classic CTC/ARC, including 35 | Seven 14-nibble words A, B, C, D, E, F, M. D/E/F serve as Y/Z/T in firmware. P, carry and S0–S11. A/B feed the display. C is scratch between operations. | The fetch address is group × 2048 + ROM × 256 + PC. JSB saves only the low eight bits into a single return register. RETURN restores those bits. Show ROM and offset separately from the composed address. HP-35 has no separate data RAM. Its M register is still available. Other Classics can have addressed storage, switches and card hardware. |
| Woodstock ACT, Spice, Topcat (97), also printing and card variants | Eight 14-nibble words A/B/C, Y/Z/T, M1/M2. P, F, decimal/hex mode, carry, sixteen status bits. RAM-select latch on memory models. | 12-bit PC, two cyclic return slots. SP denotes the next write, so newest is (SP−1) mod 2. Bank selection depends on page and hardware variant. For the HP-97 card reader and printer, drill down to their device state independently. Display enable and scan format belong to the display circuitry. |
| Nut, Voyager (15C) | A/B/C/M/N are 14-nibble words, G is two nibbles. P and Q select digits 0–13. Show active P/Q, arithmetic base, carry, ST, FI and FO, keyboard latch and RAM address. | Four 16-bit return slots, newest first. Fetch uses the active bank for the addressed 4K-word page. Voyager RAM includes firmware working registers and model-specific LCD data. An RPN value formatted for display may contain blanks. Preserve the raw digits. |
| Nut, Coconut (41C/CV/CX) | Same Nut core. Peripheral address, RAM address and flag inputs are especially important to MCODE. ROM page bank map and active peripheral belong to the machine configuration. | Four return slots store addresses. Bank selection is independent. T/Z/Y/X/Last X occupy data registers 000–004. Distinguish these from the CPU's stack. The display peripheral has shift registers A/B/C and annunciators. Clock, printer and HP-IL views depend on the installed chips. |
| Cricket, HP-01 | 12-nibble A/B/C/D/M. DSP, CL, SW and AL are physical display, clock, stopwatch and alarm words. P, F, sixteen status bits, carry, keyboard latch and display enable. | 12-bit code address, selected ROM page, two cyclic return slots. The watch uses hardware registers for its storage; there is no generic data-RAM range. Sleep, clock wake and alarm state matter to firmware. |
| Other machine descriptions | The HP-10 printing calculator uses Woodstock instructions with an algebraic user interface. Distinguish the PIK printer from the ACT. Reconstructed 95C firmware adds overlays described by its variant. | Populate details by installed device and variant. The native processor dispatch table at this revision has four implementations. Capricorn and Saturn have empty slots. The legacy TMC1500 source is outside that table. |

The Classic rows follow the Arithmetic and Register Circuit and Control and Timing Circuit described in the June 1972 HP Journal, and the actual HP-35 ROM and chip inventory. HP’s November 1975 ACT article names the two storage words M and N (m1 and m2 in Nonpareil), explains the 12-bit address and two return levels, and traces C-register transfers to the optional data-storage chip. The HP-25 firmware transcription draws on US 4,177,520. See op_jsb, op_return and stack operations in proc_classic.c and proc_woodstock.c. The NCDs identify actual RAM and peripheral chips by model. [HP Journal, June 1972](https://www.hparchive.com/Journals/HPJ-1972-06.pdf) · [HP Journal, November 1975](https://www.hparchive.com/Journals/HPJ-1975-11.pdf) · [Woodstock patent](https://patents.google.com/patent/US4177520A/en) · HP-25 firmware · HP-97 hardware configuration

The March 1980 HP Journal’s CPU section explicitly lists the five working registers, two pointers, four return registers, 14 flag inputs and eight flag outputs. The May 1983 HP-15C article illustrates why retaining raw words matters: a matrix descriptor uses the sign digit to distinguish it from a BCD number. Read these alongside Emery and proc_nut.c (push/pop, pointer selection, peripheral and RAM access), coconut_lcd.c and voyager_lcd.c. Firmware ownership of a RAM word is model-specific. For Cricket the patent microcode and the production ROM differ, including key handling. The source reconciliation documents both and identifies the watch registers. [HP Journal, March 1980](https://www.hparchive.com/Journals/HPJ-1980-03.pdf) · [HP Journal, May 1983, pp. 26–27](https://www.hparchive.com/Journals/HPJ-1983-05.pdf) · [Emery](https://literature.hpcalc.org/community/hp41-mcode-beginners.pdf) · Voyager hardware configuration · [HP-01 patent](https://patents.google.com/patent/US4158285A/en) · Cricket hardware and firmware comparison

Keep the 256-element held_keys array, debounce countdown, saved first word, instruction phase enum, previous carry, frontend pause cycles, host clock offsets, stopwatch timestamps and beep counters out of Internal Registers. Some represent timing effects of real logic. Their C storage width and indexing describe the implementation. Read SP internally to order the physical return slots. Report display, clock and peripheral signals under their proper owner. Checkpoint, device emulation and restore continue to use the full metadata. Nut and Cricket register definitions

## Windows interaction

```
 HP-41CV Internal Debugger
 Execution   Breakpoints   Trace   Inspect
 [Run F5] [Break F11] [Into F7] [Over F8] [Out F9] [To cursor F6]
 Code · bank#address · opcode · mnemonic       CPU registers · hex
 > 1#....  ... ...   call ...                  A    ..............
   1#....  ...       ...                       B    ..............
   1#....  ...       ...                       C    ..............
                                               P / Q / active, ST, ...
 Data memory · register address · hex word     Hardware return addresses
   000   ..............   T                    next   ....
   001   ..............   Z                    +1     ....
   002   ..............   Y                    +2     ....
   003   ..............   X                    +3     ....
 Paused    effective bank#PC    cycles
```

Opening Tools → Internal Debugger or starting with /console pauses and follows the current instruction. Keep the controls modeless. F5 resumes through a stop at the current PC, F11 breaks, F7 consumes one complete instruction. F2 sets, disables, then clears a breakpoint at the selected bank/address. Keep an address editor for distant breakpoints and wildcard-bank entries. Display the effective bank consistently as 1-based, the ROM address in hex, the opcode in hex and target in the same address convention. Static branch targets should be navigable without executing the instruction. Show dynamic targets only when resolvable. A four-level return stack needs four lines; the HP-35 needs one.

Over a call, execute until the sequential continuation. Out uses the top hardware return address. An address match alone cannot establish call depth. Firmware can push data, overwrite the single Classic return register, tail-call or revisit a continuation. A later trace-based call history should record observed calls/returns and mark discontinuities after edits or reset. A temporary execution target must coexist with user breakpoints, respect the current bank and disappear on a manual break or other stop. Keep tracing active during these commands.

Memory should browse installed data registers, with a raw value always available, and identify firmware roles only where verified. Register edits require an explicit write, width/range validation and a stopped machine. An address or bank restriction on a long trace lets a 41 developer focus on a module routine; optional opcode, register and peripheral detail controls file size. A cycle count at each stop makes two selected stops comparable. A later profiler can show their delta and counts by bank and address.

For a 25 keystroke program, open Program Memory, find the failing user step, use the calculator's SST and inspect the RPN stack before and after it. RAM 008 is its firmware LAST X. For a 41 module, set a bank-qualified breakpoint, run the calculator command normally, check ST and the active pointer, then enter the callee or run to its continuation. Use file trace to distinguish the same ROM address in different banks. A later firmware-aware user-step breakpoint can key on the interpreter's program pointer; a ROM breakpoint on the interpreter loop would fire for every user step. RPL object traps, Saturn MMU and “step over interrupts” have no general counterpart here. The 41 timer and HP-01 wakeup are meaningful device events; expose those by name if event breakpoints are added.

## Prototype boundary

The Windows window implements F2/F5–F9/F11, an editable register list, paged data RAM with raw hexadecimal writes, return slots ordered newest first, branch navigation (Enter) and return to PC (Home). Select a CPU or memory row, change its hex value and choose Write. While running, the visible RAM words, PC and cycle count update four times a second. Break takes a fresh snapshot of the code, CPU registers and hardware return addresses. The CPU flags stay together in a word, with a second column marking the asserted bit numbers. On the 41, BK shows the sixteen page banks in order. ROM addresses and continuations use the currently mapped bank. With the 35 or 80, the Memory pane consults the calculator definition because Classic's simulator allocates extra RAM for compatibility.

Inspect opens the user stack and, where available, Program Memory, the HP-41 memory editor and ROM page view. The breakpoint manager retains wildcard-bank addresses and V41 naming. Instruction Trace has inclusive hex address and bank filters, independent bus-frame logging and its existing 64 MiB session cap. File trace's optional detailed CPU dump retains the simulator metadata for diagnostic use. The on-screen register list is the hardware selection described above.

The prototype follows direct targets in the current ROM mapping and labels known bank-one mainframe addresses. A taken indirect jump is visible on the next stop. A 41 module can switch banks before returning, so an address-based Out can continue running until Break. Conditional code can also reach a continuation along a different path. On Classic the return latch records only the low byte; the current ROM supplies the page for Out. The code view advances from a chosen instruction boundary and leaves unmapped addresses explicit. The implemented cycle counter, user-program inspector and trace provide the observations for later work on profiling, interpreter-level stops, module-specific symbols and a trace history.

## Reading data memory

Each row is one addressed data register. The arrow buttons move by 16 consecutive register addresses. Page 1 starts at hex 000, page 2 at 010. The last page ends at the highest backed address on the open machine. Interior holes keep their addresses and read “uninstalled”. A calculator change starts at page 1. With no data RAM, the pane explains the empty range and disables navigation. Choose **Address (hex)** or **Page (decimal)**, type a destination and press Enter or Go. An address selects its individual row.

“Page” here measures the position in the viewer. Sixteen rows also expose a real addressing convention. The ACT register-transfer opcodes replace the low four address bits. Nut's numbered register operations use a four-bit index too, with a special case for read-register zero. Physical chips vary. The 25 maps two eight-register chips into one screen, the 97 maps sixteen-register blocks, and the 41CV maps sixteen system registers at 000 plus five blocks of 64 at 0C0–1FF. Its 32 screen pages include the gap. Separately, a Nut **ROM page** spans 4096 instruction addresses and selects a bank. Inspect → ROM pages shows that mapping. [ACT register transfers](../../src/proc_woodstock.c) · [Nut register transfers](../../src/proc_nut.c) · [25](../../ncd/25-25c/25.ncd.tmpl) · [97](../../ncd/67-97/97.ncd.tmpl) · [41CV](../../ncd/41c/41cv.ncd.tmpl) · [15C](../../ncd/15c/15c.ncd.tmpl)

### Where the stack moves

Two ROM experiments distinguish stack storage from display scratch. Enter `1 ENTER 2 ENTER 3 ENTER 4` and inspect T, Z, Y and X for 1, 2, 3 and 4. In a fresh calculator enter `2 ENTER 3 +` and inspect X for 5 and Last X for 3. The probes read raw CPU registers and RAM after key release. The user-register test also rolls independent values onto the calculator's own display. Each observation describes a key boundary. Stepping inside an arithmetic routine exposes intermediate values. [ROM probe](../../tests/debugger.c) · [Stack roll and display checks](../../tests/user_registers.c)

| Firmware | Observation and debugger labels |
| --- | --- |
| Classic 35, 45, 55, 65, 70, 80 | D/E/F contain 3/2/1 after the four entries. C contains 4 on the 35, including early firmware. The 55 uses C for mode data at this point. The 35 has zero addressed data registers. |
| Woodstock, Spice, Topcat and printing RPN models | The hardware Y/Z/T registers contain 3/2/1. Working X depends on the instruction and model. On the 25 and 25C the entered 4 is in M2, and after addition C is 5 and RAM 008 is 3. The 27 stores Last X at 00F. On the 97 the result is in C and Last X is in M2. Its RAM has no stack-level labels. HP-10 uses algebraic entry and a printer. |
| Voyager 10C | Y/Z/T occupy 0FC/0FD/0FE. Last X is 0FF. RAM 001 is the displayed copy of X. Full-precision X is in N at the observation point. |
| Voyager 11C, 12C and 15C | Y/Z/T occupy 000/001/002. After addition, N contains `05000000000000` and RAM 004 contains the display copy, including F padding. Last X is 003 on the 11C, 0EA on the 12C and **013 on the 15C**. The improved 12C and both alternate 15C firmware images gave the same respective addresses. |
| Voyager 16C | In the default integer mode, N contains hex 5, RAM 003 contains hex 3, and RAM 004 contains `F0000000500000`. RAM 000–003 are labelled as low words for Y/Z/T/Last X because wider integer modes have additional bits elsewhere. Both extended firmware images gave the same low words. |
| Coconut 41C, CV, CX | RAM 000–003 contain 1/2/3/4 in T/Z/Y/X order. After addition RAM 003 contains 5 and RAM 004 contains 3. The four hardware return slots hold ROM addresses. |
| Cricket 01 | Both firmware images execute the algebraic sequence `2 + 3 =`. The display reads 5, C contains `050000000000`, and the addressed RAM range is empty. The watch has two hardware return slots. |

For example, run `NP_DEBUG_PROBE=1 build/native-small/np-debugger-test build/all-calculators/15c/15c.kml '2E3+'`. Set `NP_DEBUG_FIRMWARE=15c-ce` to repeat with the CE firmware. The 15C debugger updates RAM while keys are being entered. Break to compare a settled N with the displayed copy.

### Word formats and pane size

Classic, ACT and Nut use 14 four-bit digits per full data word (56 bits). Cricket uses 12 (48 bits), including its dedicated watch registers. All four cores fetch 10-bit ROM words. Code prints each fetched word in three hexadecimal digits, and shows both words of a two-word instruction. A data address advances one whole register. [Classic](../../src/proc_classic.h) · [ACT](../../src/proc_woodstock.h) · [Nut](../../src/proc_nut.h) · [Cricket](../../src/proc_cricket.h)

| Format | How to read a word |
| --- | --- |
| Raw hex | One hex digit per nibble, most significant first. The edit box always uses this form. |
| Nibbles | Spaces separate individual four-bit digits, including leading zeroes. Useful when following the processor's digit pointer. |
| Bytes | Each pair of hex digits represents eight bits. Seven pairs fill a data register on the 35, 25, 97, 15C and 41. Six fill a watch word. |
| BCD fields | On 14-digit machines, spaces divide mantissa sign, ten mantissa digits, exponent sign and two exponent digits. For 5 the fields read `0 5000000000 0 00`. The view preserves F padding and matrix tags, so a nonnumeric word remains inspectable. |
| ASCII (HP-41) | The raw word is followed by seven byte positions in address-independent, most-significant-first order. Printable 7-bit ASCII appears literally. A dot marks every other byte, including a tag or padding. For example, `104142437E1F80` shows `\|.ABC~..\|`. A tagged Alpha data value has a leading 10 hex and six character bytes. |

Format applies to RAM and full-width CPU words. The watch offers the three general groupings. Tools → Internal Debugger uses the calculator's short model name and its current face icon. At creation, list font metrics determine the height for 20 instructions and 16 RAM rows, up to the available monitor work area. Drag the vertical or horizontal divider to trade space between the panes. At a smaller height the lists scroll. The minimum track size is 730 by 365.

## Instruction history, symbols and profiling

Open **Trace → Last instructions** to pause and inspect the latest 256 completed instructions and discontinuity markers, newest first. Select an instruction and press Enter or double-click to browse its address in Code. Home returns to PC. The ring records the starting cycle, bank, address and first two fetched words. For longer hardware operations an ellipsis and cycle count indicate additional fetches. Reset and debugger writes mark boundaries. Opening another calculator starts a new history.

Code follows PC during execution. On the 41 it looks up MCODE FAT entries on the installed module page and bank. Instruction and branch labels retain the numeric address. Inspect retains the whole-RAM listing for selection and copying. Its program and HP-41 entries follow the machine's capabilities.

The register pane shows one tab per installed chip when the machine has multiple chips. The CPU opens on its hardware summary. **Inspect → Show all CPU register fields** exposes the indexed simulator fields from the old chip editor. To edit a field, pause, select the element, enter its hexadecimal value and choose Write.

Choose **Trace → Start new profile**, execute or step, then choose **Stop profile**. **View profile** opens a copyable snapshot sorted by cycles, with instruction and cycle counts per module port, bank and ROM address. Sleep ticks have a separate counter. A reset, debugger write or full table stops the session and preserves the results. The table holds up to 49,152 distinct locations. Starting a new profile clears the previous counts. The status line also shows elapsed emulated milliseconds since the last debugger execution command, using the model clock and processor word length.

Further work includes private sidecar symbols, observed call/return history, interpreter-step breakpoints and named device-event breakpoints.
