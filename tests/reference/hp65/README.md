# HP-65 reference harness (optional, manual)

Reproducible differential evidence against Jacques Laporte's original
2010-02-18 `sim65.jar` (<https://archived.hpcalc.org/laporte/sim65.jar>). Nothing here
is wired into the build or the test suite; run it by hand when auditing.
**No compiled classes and no decompiled Java source are kept here** —
`Harness.java` is an original subclass of the unmodified jar class, and
`tracer.c` is original C using only the public native APIs. The jar's
semantics were additionally read via `javap -c` (bytecode), which is how
the decompiler-loss bugs below were found.

## Provenance and license note

The jar and `hp65.zip` are Laporte's archives with no explicit license;
they are reference material only. Nothing from them is incorporated into
the native application — this harness drives the jar at arm's length for
comparison, exactly as the differential traces in `doc/native/hp65.md`
describe. These original harness sources may accompany the project source;
they are not compiled into the Windows application or APK.

## Java side

```
javac -cp /path/to/sim65.jar Harness.java
java -Djava.awt.headless=false -Dhp65.reference.dir=/path/to/dir-with-hp65.zip \
     -cp .:/path/to/sim65.jar Harness <limit>                      # keyless trace (one line per instruction)
java ... Harness <limit> keyed            # with keys 2 ENTER 3 + scheduled
java ... Harness <limit> <w0-hex> <w1-hex> syn [startgroup]   # synthetic pair
```

`Harness` overrides only GUI/updating methods (`update_display`,
`my_sleep`, `do_trace`, `display_regs`, `getParameter`,
`getDocumentBase` → local dir) and wraps every `op_fcn[]` entry with a
tracer. `hp65.zip` must sit in the directory returned by
`getDocumentBase()` (default current directory; override with `-Dhp65.reference.dir=...`). The first trace line
(`J 0`, op `1600`) is the explicit init call, not a fetch.

## Native side

```
cc -DNP_NATIVE -Isrc -Inative -I<build-dir> tests/reference/hp65/tracer.c \
   -o /tmp/hp65-tracer <build-dir>/libnonpareil_core.a -lxml2 -lm
/tmp/hp65-tracer build/all-calculators/65/65.kml keyless 200000   # pc= per instruction
/tmp/hp65-tracer build/all-calculators/65/65.kml keyed 40000       # end-state dump
/tmp/hp65-tracer build/all-calculators/65/65.kml syn 2b4 0a8 0    # instruction-pair probe
```

## Recorded evidence (2026-11-12)

1. **Keyless trace**: 199,999/199,999 identical instruction PC streams
   (Java `J n pc=` octal vs native `C n pc=`; normalize octal, skip J 0).
2. **Keyed `2 ENTER 3 +` end state**: identical A–F/M, RAM 0–15 (LAST X
   = 3 in RAM 0 on both), and the full 103-slot program array.
3. **Group-commit semantics** — `javap -c sim65$op_set_s` shows the jar
   commits `group = del_grp` when `opcode >> 6 == 0` (opcode 0x004
   only), and `sim65$op_c_exch_m` commits unconditionally. The CFR
   decompilation DROPPED both branches; the native hooks in
   `src/proc_classic_hp65.inc` match the bytecode exactly. The native
   core also never sets `del_group_flag`/`del_rom_flag` for the HP-65,
   disabling the generic next-instruction commit of the Classic base —
   matching the jar, where the pending select is read from the
   persistent `del_grp`/`del_rom` registers at exactly: taken goto,
   jsb (rom), select rom, 0x004, 0x0a8.

   Synthetic pair matrix (word0 = delayed select, word1 = follower;
   identical results from `Harness ... syn` and `tracer ... syn`):

   | w0 | w1 | start group | end group | verdict |
   |----|----|-------------|-----------|---------|
   | 2b4 (→1) | 000 nop | 0 | 0 | no commit |
   | 2b4 | 044 (1→s1) | 0 | 0 | no commit (0x004 only) |
   | 2b4 | 004 (1→s0) | 0 | 1 | commit |
   | 234 (→0) | 004 | 1 | 0 | commit |
   | 234 | 000 | 1 | 1 | no commit |
   | 234 | 044 | 1 | 1 | no commit |
   | 2b4 | 0a8 (c⇄m) | 0 | 1 | commit |
   | 2b4 | 110 (sel rom 2) | 0 | 1 | commit (+rom=2, del_rom=2) |
   | 2b4 | 210 (sel rom 4) | 0 | 1 | commit (+rom=4) |
   | 2b4 | 197 (goto, carry clear → taken) | 0 | 1 | commit |

   The real ROM only ever follows delayed group selects with commit
   ops: `sel rom` variants (0x010/090/110/190/210/290/390), taken
   conditional gotos (0x197/0x24f/0x32b), and the two special cases at
   ROM 0x0242 (`2b4 0a8`) and 0x09E8 (`234 004`) — both now asserted in
   `tests/hp65.c`, along with patched-word negative controls.

### Missing flag-7 dispatch entry (DSP key regression)

The original ROM listing identifies opcode octal `1740` as `0 -> f7` at
`L00172` and `L04313` (flat native address octal `02313` for the latter).
The original Java `init_ops()` leaves dispatch entry decimal992 **null**,
although its `op_0f.execute()` handler accepts any flag index `opcode >>7`.
This omission had been copied into native dispatch and disassembly.

`FlagProbe.java` directly calls that original handler (not its missing dispatch
entry) to establish its behavior: F7 becomes0; S11 becomes oldS11 OR oldF7.
This is handler-level evidence, not a claim that the unmodified Java UI executes
this instruction correctly. No recovered emulator implementation is included.

```sh
javac -d /tmp -cp /path/to/sim65.jar tests/reference/hp65/FlagProbe.java
java -Djava.awt.headless=false -cp /tmp:/path/to/sim65.jar FlagProbe
```

The native regression executes the unchanged firmware word for all four input
flag/status combinations, preserves the other flags, and checks its debugger
mnemonic. Actual ROM key tests cover DSP,DSP followed by CLx and recovery,
DSP3 formatting, arithmetic, and returning to DSP2. Existing program/card tests
remain in place. The fix is limited to HP-65 dispatch; other Classic CPUs do not
acquire this instruction.
