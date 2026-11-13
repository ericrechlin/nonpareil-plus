# HP-10 reference probe

`probe.c` is a small driver for an external, unmodified x11-calc source tree.
It loads this repository's Tony Nixon firmware transcription at runtime. No
reference emulator implementation or firmware is copied into the probe.

```
python3 tools/test_hp10_reference.py --x11-source /path/to/x11-calc \
  --native-test build/hp10/np-hp10-test \
  --kml build/hp10/all-calculators/10/10.kml
```

The driver explicitly initializes `position=BUFSIZE` after reset. x11-calc's
HP-10 reset clears the buffer but leaves its cursor uninitialized/unchanged;
without a defined empty cursor, the reference's printing path can overwrite
memory. This harness initialization is disclosed rather than treated as native
ROM behavior. No firmware or instruction implementation is modified.

The comparison covers five A/B/P checkpoints for `7 + 5 +`, then ALL-mode
printing of `2 + 3 + T`: two numeric operand rows, the total row, and the blank
separator. This is limited arithmetic/printing agreement, not complete model
conformance. The native test independently checks DSP/ALL/PRT, partial-line
snapshot restoration, pending keys, status flags, and bounded printer fields.
