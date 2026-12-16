# LIF volumes (from Emu71+)

`lif.c` and `lif.h` are `LIF.C` and `LIF.H` from Emu71+
(commit `37b977c`), the
Nonpareil+ authors' layer for LIF volumes in memory. They are free software
under the GNU General Public License, version 2 or later; the notice is in
each file.

Two changes were made: the files have LF line endings and lower-case names,
and `lif.c` includes `"lif.h"`.

The HP-75's HP-IL drives (native/hp75_hpil.c) use them to check an image
before it goes into a drive, and to make a new, empty LIF volume.
