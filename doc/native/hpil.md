# Virtual HP-IL

The native controller supports the HP-82160A ROM, its register operations and
FI flags, closed-loop operation without external devices, RFC command handling,
AUTO IDY and light-sleep wakeup. Register state is saved with the calculator.

**Auto IDY** can be toggled in the Windows HP-IL dialog or the Android menu.
It starts enabled and is saved in calculator snapshots. Disabling it stops
periodic idle-frame generation; explicit calculator traffic still passes.
The option requires an installed HP-IL module.

Plug the 82160A into an HP-41: in the **HP-41 Modules** view (Windows and
Android), every port's Load/Replace list offers **HP 82160A HP-IL Module**
(`calculators/modules/HPIL.MOD`), and so does the Web's module list. Every
platform names modules with the same label (HP's modules as "HP" + part
number + name). Any
port takes it, once. It cannot share the calculator with an 82143A printer or
an 82242A infrared printer module: all three put a printer ROM at page 6, and
the calculator refuses the clash. Turn the calculator off/on after adding the
module so its ROM can initialize it.

Choose **Virtual HP-IL** and enter the next peer's IPv4 address and incoming
port as your outgoing port. Set your incoming port for the preceding peer to
connect to. The listener binds local interfaces only after you press Connect.
The default outgoing/incoming ports are 60001/60000, matching V41's virtual
HP-IL convention: every Virtual HP-IL device program (ILPer, ILVideo,
ILDoslink, ILScope, ILPilbox) defaults to listening on 60001 and connecting
out to 60000, so Nonpareil plus any default-configured device on one
machine connects without port edits. Incoming port 0 asks the
system for a free port, reported in the status view. The protocol matches V41's
virtual HP-IL framing: each 11-bit frame travels as a two-byte big-endian value
on TCP, with separate outgoing and incoming connections forming the ring.

Connections are not saved or automatically reopened from calculator state.
Disconnect returns to a local closed loop. Connection errors, invalid frames,
and queue overflow stop the network connection and are shown in status;
reconnect explicitly after correcting the peer configuration. The application
uses nonblocking sockets so waiting for a peer does not stop the UI.

Tests cover the actual HP-IL ROM with arithmetic, register flags, CPU write and
NPIC read bindings, RFC responses, wakeup and state restoration. A separate
local TCP peer verifies wire byte order, fragmented input and invalid-frame
handling. A headless HP9114B LIF disc peer on the TCP link runs the HP-IL ROM's
mass-storage functions and the HP-IL Development module's frame functions and
SCOPE mode in a closed loop ([HP-IL mass storage](v41-hpil-mass-storage.md)). A second peer
faithfully ports the ILVideo (HP-82163A video) and ILDoslink (DOSLINK file
import/export) devices from Christoph Giesselink's Virtual HP-IL programs and
exercises them with the ROM's AUTOIO printing and manual import/export
functions ([devices](hpil-devices.md), which also contains the Windows
primer for using the real ILVideo and ILDoslink programs with Nonpareil).
While a frame
the calculator sent is travelling round a TCP loop, the CPU waits for it (at
most 12 ms per tick and 10 s per frame), as V41 runs at real time during
a transfer; without this the ROM timed out (`TRANSMIT ERR`) at frontend pacing.
End-to-end use with an external V41, ILPer/pyILPER installation or physical
HP-IL bridge remains to be checked. Nonpareil itself does not supply virtual
disk/printer devices; the disc, video and doslink peers are test-only.
