# External HP-82143A printer output

The bundled 82143A and HP-IL modules use overlapping fixed ROM pages; remove
the HP-IL module before loading the 82143A printer.

Load the 82143A printer module on an HP-41 and connect **82143A printer UDP**
to an IPv4 address and UDP port. Port 5025 is the V41 default. The receiver must
understand the HP-82143A printer byte stream; this is distinct from the
82242A infrared printer's character stream even though both use one byte per
UDP datagram.

Each Nut `PRINT`/`PRINTC` operation sends the raw byte from C[1:0], including
mode commands and end-of-line bytes. The built-in paper display continues to
receive the same output. The wire format follows V41 R9O's
`HP41Printer.cpp` and `Udp.cpp`: one raw byte per datagram with no framing or
acknowledgments. Status shows sent bytes and socket send failures. Sockets are
nonblocking and use only system APIs; there is no additional runtime library.
Hostnames are not resolved; enter a numeric IPv4 address.

The 82143A's paper is the ROM dots unless the HP printer font is chosen for
the HP-41 (Settings > Style > Printer paper on Windows, Printer paper font on
Android, the Printer tab's box on Web): an option that is off by default,
with a separate saved preference. The HP printer font is the default for
the built-in printers on the HP-10, HP-19C, HP-91, HP-92, HP-95C and HP-97. The 82240A/B have no on-screen paper. The
82143A mode control (MAN, TRACE, NORM: that printer's physical switch) is
offered only while the 82143A is plugged in.

Disconnect detaches the callback before closing the socket. The frontend must
also disconnect before replacing or destroying the calculator. Connections
are session-only and are not recreated by loading a saved state. Only one
thermal output callback can be attached to a printer at a time; disconnect
before changing destinations.

Windows Tools → 82143A printer mode and Android's 82143A printer mode menu
expose the physical MAN/NORM/TRACE switch. The selected mode survives native
state save/restore. These controls require the 82143A module; HP-97's printer
continues to use its calculator switches.

Printer mode keeps Nonpareil's existing MAN/NORM/TRACE switch behavior.
V41 derives the mode returned by its printer status instruction from user
flags 15 and 16 (flag 15 selects TRACE; otherwise flag 16 selects NORM,
with both clear selecting MAN). This transport does not introduce that
V41-specific mapping or change the emulated printer's mode.

`np-thermal-udp-test` uses an actual HP-41CV and 82143A ROM plus a local UDP
receiver. It checks control and character bytes through the NPIC instruction
handler, arithmetic followed by ROM `PRX`, concurrent internal paper output,
invalid addresses and ports, duplicate connections, and detach/reconnect.
No physical printer or serial bridge is required for these tests.

## Windows serial output

**82143A Serial Connection** sends the same raw printer byte stream to a COM
port (for example `COM3`). The default is 9600 baud; supported rates are 1200,
2400, 4800, 9600, 19200, 38400, 57600 and 115200. The port uses 8 data bits, no
parity, one stop bit and no flow control. No protocol framing is added.

Serial and UDP are alternative external outputs for one printer; connecting
one replaces the other. Internal paper output continues. A bounded output
queue handles partial writes, and timeout, device failure or queue exhaustion
disconnects with a status message. Closing does not wait for queued bytes to
drain, so disconnecting can discard pending external output. State/configuration
replacement closes the connection before destroying the emulated chip.

`np-thermal-serial-test` checks raw bytes, internal paper, partial writes and
queue wrapping, backpressure, queue bounds, ownership and unplug behavior using
a POSIX pseudo-terminal. Windows checks cover argument guards; physical/virtual
COM transport and actual printer hardware remain untested. Android exposes UDP
only; it does not provide a USB/serial frontend.
