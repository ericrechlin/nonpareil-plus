# Instruction tracing and multi-step

Windows has **Tools → Step Multiple Instructions...** to run a specified number of instructions,
**Tools → Step One Instruction** and **Tools → Instruction Trace** (options and
start/stop controls). Android has the same three in its menu: Step multiple
instructions, and Instruction trace. Android records to an app cache file; Stop /
export closes it before opening the system document picker.

A step count between 1 and 100,000 executes complete CPU instructions and leaves
the calculator paused. The first explicit step can leave a breakpoint at the
current PC; subsequent instructions stop at an enabled breakpoint. Sleeping
processors may execute fewer instructions. Peripheral cycle events still run
through the normal CPU stepping path.

On HP-41 models each instruction entry is a V41 R9O TraceOut line
(`ADDR  OPCODE<TAB>[LABEL]<TAB>MNEMONIC<TAB>OPERANDS`, QUAD remarks, `;bank N` for
banks 2-4). The numeric opcode appears only with the "Opcode" option (default
on), and mnemonics follow the selected dialect; see
[V41 debugger presentation](v41-debugger-presentation.md). Other models keep
entries with the cycle count, effective ROM bank/address (banks 1 through 4,
optional octal addresses ending in `o`), first opcode word and disassembly. Multiword instructions
produce one entry at the instruction boundary. Sleeping and extended-memory
pause cycles do not invent instruction entries.

Optional details include all exposed CPU registers, timer registers, infrared
printer registers and HP-IL TCP receive/transmit frames. Tracing is synchronous
and can slow simulation, especially with full register dumps. Disabled tracing
adds only a null observer check at instruction boundaries.

New versus append is explicit. Each session has a 64 MiB output limit. Reaching
the limit or encountering a write failure closes the trace while the calculator
continues. Stop reports completion or a write error. Changing calculator or
successfully replacing its state closes the current trace; a rejected state
restore preserves the existing simulator and trace. Android activity destruction
also closes the file; the cache copy can subsequently be exported.

`np-trace-test` exercises Classic, Woodstock and Nut processors, including HP-65,
with single-stepping, register reads from observers, append mode, rejected paths
and bounded output. The observation hook must never advance the simulator.

## Execution speed

Both frontends offer 0.25x, 0.5x, 1x, 2x, 4x and 8x execution rates. Windows
and Linux run at 16x while F12 is held, and the web page while Ctrl+Shift+Period
is; losing the focus ends it. Android
remembers the selected rate. These multiply simulated cycles per elapsed second;
timers and peripheral cycle events accelerate with the processor. Pause and
single/multi-step are independent of this rate. High rates can exceed available
host CPU time, particularly while producing detailed traces.
