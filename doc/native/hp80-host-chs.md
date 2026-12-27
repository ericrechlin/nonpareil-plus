# HP-80 CHS

## Patent version (default)

In scientific notation, CHS can show the wrong negative exponent. Try
**orange key, 7, 1, SAVE↑, 2, ÷, CHS**. The display shows `-5. -99`, but X
holds −0.5. Press **x↔y twice** to bring back `-5. -01` without changing
the stack. The *HP-80 Owner's Handbook* (00080-90001 Rev. 4/73, page 68,
“Scientific Notation”) describes this behavior and the two keypresses.

In US Patent 3,863,060, ROM 0, lines 248–249, CHS copies the exponent
directly from C to A and jumps to the display routine. The internal
exponent for −1 is 999 in ten's complement. The display needs a minus
sign and the digits 01.

## Teenix's regular version

**CHS can overwrite the stored number and change the next result.**
Start with a fresh calculator for each example.

- `7 STO 5 CHS RCL` gives `-5.00` instead of `7.00`.
- **Orange key, 7, 1, SAVE↑, 2, ÷, CHS** gives `-5. -01`, but pressing
  `1 ×` next gives zero instead of −0.5.
- `1000000 SAVE↑ 1000000 × CHS` shows `-1. -88` even though X holds −10¹².

In the first two examples, a borrow in the CHS routine prevents the jump
at octal address 0373. Execution continues into STO, which replaces the
stored number with X and prevents the next digit from lifting the stack.

## Host key mapping

The canonical `nui/classic/80/80.kml` maps host `c` to user key 43.
`ncd/80/80.ncd.tmpl` maps user key 43 to octal hardware address 072
(CHS), and key 42 to octal 073 (RCL). The patent-derived source
`ncd/80/80.asm` names these entry points `chs1` and `rcl1`.
The prior host mapping incorrectly selected RCL. Physical buttons and CPU
behavior are unchanged. This is evidence for the bundled patent-derived ROM;
its source explicitly notes possible differences from production HP-80 ROMs.

`tests/hp80_host_chs.c` boots two fresh HP-80 simulations, enters 7, and compares
all display segments after host `c` against physical user key 43. It verifies
negative 7 and a second press returning positive 7. It writes no snapshots.

Compile against a matching native core build (`BUILD`), then pass a prepared
HP-80 KML whose shortcut table comes from the corrected canonical source:

```sh
cc -std=c11 -Wall -Wextra -Werror -DNP_NATIVE -DHAS_DEBUGGER \
  -Isrc -Inative -IBUILD tests/hp80_host_chs.c \
  BUILD/libnonpareil_core.a -lxml2 -lm -lpthread -o hp80-host-chs
./hp80-host-chs /path/to/prepared/80/80.kml
```

On 2026-11-13 this actual-ROM regression exited 0. Restoring only the old `c`
shortcut in a private prepared copy made the same test exit 1 at segment
comparison. Logs: `/tmp/np-hp80-key-positive.log` and
`/tmp/np-hp80-key-negative.log`. This test does not claim frontend clipboard or
GUI acceptance. The existing `e` shortcut also targets user key 43 despite its
EEX comment; that separate shortcut policy was not changed here.
