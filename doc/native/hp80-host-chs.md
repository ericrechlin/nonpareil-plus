# HP-80 host CHS mapping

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
