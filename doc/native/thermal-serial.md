# External 82143A printer over serial

The thermal-printer serial transport sends the HP-41 printer's raw PRINT/PRINTC
bytes to an explicitly selected serial device. Characters, NUL bytes, graphics
and printer commands are transmitted unchanged. It does not convert the stream
to text, add framing, or wait for acknowledgements. Internal paper rendering
continues while external output is enabled.

This matches V41 R9O's `HP41Printer.cpp::PrinterInst` forwarding to
`Udp.cpp::SendByteRS232`. The default is **9600 baud, 8 data bits, no parity,
one stop bit**, with no software/hardware flow control and DTR/RTS disabled.
Supported rates are 1200, 2400, 4800, 9600, 19200, 38400, 57600 and 115200.
Passing baud 0 to the C API selects 9600. There is no device discovery or
automatic connection: callers supply a Windows COM name or a POSIX tty path.

`np_thermal_serial_open(chip, device, baud)` binds only a Helios/82143A chip and
refuses an existing output binding. Call `np_thermal_serial_poll` on the simulator
owner thread and close the link before destroying or replacing that chip.
`np_thermal_serial_status` reports bytes accepted by the operating-system driver,
queued bytes and any disconnection reason; accepted bytes do not prove that a
physical printer printed them. Network/serial connections are not calculator
snapshot state.

The queue holds 4096 bytes. Each poll performs at most one 512-byte write,
retaining unwritten bytes in order, and reads/discards at most 128 unsolicited
input bytes. POSIX I/O is nonblocking; Windows reads return immediately and the
single write has a fixed 1 ms timeout. Ten seconds without write progress,
queue overflow, or device errors disconnects external output without stopping
internal paper. Closing does not drain the driver or wait for a printer: queued
output is discarded. Original serial settings are restored on ordinary close;
a stale link neither detaches a successor's callback nor resets its port settings.

The POSIX PTY test covers raw command bytes and NUL, internal paper, bounded
multi-poll writes and ring wrapping, driver backpressure with exact byte-order
verification, queue overflow, callback replacement, serial-setting restoration,
and peer disconnection. The Windows test checks argument handling and can be
compiled without additional libraries; no physical or virtual COM-device test
is claimed until such a port is available.

Reference: [V41 R9O](https://hp.giesselink.com/v41.htm). Its MFC framework and
application are not dependencies of this implementation.
