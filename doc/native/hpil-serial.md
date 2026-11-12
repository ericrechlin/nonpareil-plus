# PIL-Box serial transport

The native serial transport connects an emulated HP-41 HP-IL controller to a
PIL-Box using an explicitly selected serial device and baud rate. It uses Win32
COM APIs on Windows and POSIX termios on Linux. No serial framework or additional
runtime library is required. The operating system must already expose the
hardware as a serial port.

Supported rates are **115200** and **230400**, with 8 data bits, no parity, one
stop bit, no software/hardware flow control, and DTR enabled. The device's
configured rate must match. This transport does not probe ports, detect baud
rates, automatically reconnect, or implement the legacy 9600-baud high-byte
acknowledgement protocol.

Open returns a pending connection. Polling sends controller-on (`CON`, `496`)
and waits up to one second for the documented acknowledgement. Only after a
valid acknowledgement does it replace the HP-IL transport callback. Pending or
failed handshakes leave the previous callback alone. Frontends must close the
old TCP/serial connection before starting a different connection, including
ones whose handshake is still pending. Closing an older connection cannot
remove a newer callback.

The wire parser accepts both documented formats:

| Format | High byte | Low byte | Reassembled frame |
| --- | --- | --- | --- |
| 7-bit | `20 OR ((frame >> 6) AND 1F)` | `40 OR (frame AND 3F)` | `((high AND 1F) << 6) OR (low AND 3F)` |
| 8-bit | `20 OR ((frame >> 6) AND 1E)` | `80 OR (frame AND 7F)` | `((high AND 1E) << 6) OR (low AND 7F)` |

Numbers in the table are hexadecimal. A received high byte updates the shared
high-byte cache; a low byte completes a frame, including when it arrives in a
later poll. A low-only reply reuses the high byte from the last transmitted or
received frame. The sender explicitly sends both bytes for each frame and
allows one outstanding frame, avoiding cache ambiguity when simulator traffic
queues faster than physical replies. It adopts the format of received frames.

At most 2,048 frames may queue. Returned-frame deadlines follow the reference
bridge: one second for IDY, three for CMD, and ten for DOE/RDY. Partial writes remain pending. Invalid control bytes,
queue overflow, port errors and expired deadlines close the port and detach
only this transport's callback. Interface-mode commands `494`–`497` and
`49C`–`49F` from calculator traffic are rejected rather than allowing them to
reconfigure the PIL-Box. Tracing records transmitted/received HP-IL frames.

Polling reads at most 128 bytes and writes at most two bytes per call. POSIX
I/O is nonblocking. Windows reads return immediately; writes have a configured
one-millisecond timeout. Serial drivers are not a hard real-time service, so
that timeout is not a guarantee about host scheduling latency. Close makes one
bounded best-effort `TDIS` write and does not wait for its acknowledgement.
Previous terminal settings are restored when the port closes.

This is controller mode, following ILCtrl. Automatic switching to peripheral
mode when a different physical controller takes over is not implemented. V41
R9O itself uses virtual HP-IL over TCP; its associated ILPilbox utility provides
the serial bridge. Existing TCP users can continue using that external bridge.
Android USB Host permission, device enumeration and USB serial drivers are not
implemented by this file; a normal Android app cannot assume that a `/dev/tty`
path is accessible.

Protocol references:

- [Giesselink HP-IL page](https://hp.giesselink.com/hpil.htm), which identifies
  ILPilbox as the TCP/PIL-Box bridge and supplies source archives.
- [ILCtrl 1.20 source archive](https://hp.giesselink.com/HPIL/ilctrl1.20.zip),
  `src/Pilbox.cpp`: CON/TDIS commands, acknowledgement test and byte packing.
- [PIL-Box designer's documentation](https://www.jeffcalc.hp41.eu/hpil/),
  including firmware-dependent baud/jumper settings.

`np-hpil-serial-test` uses Linux pseudo-terminal endpoints to test handshake,
all 2,048 received frame values in both formats, all permitted outgoing values,
fragmented and low-only replies, benign ACKs, bad bytes, handshake timeout,
port disappearance, bounded queues and callback ownership. A Linux-only linker
wrapper deterministically forces one-byte writes and temporary `EAGAIN` results
during the handshake and frame transfer, then permanently blocks a write to
verify its deadline. The wrapper is absent from production builds. Windows testing
covers compilation and invalid-argument handling. No physical PIL-Box hardware
has been tested; pseudo-terminal results do not establish electrical, firmware
or physical-loop interoperability.
