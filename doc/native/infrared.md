# HP-41 infrared printer interface

The native core emulates the 82242A module's Blinky interface using V41 R9O's
register, timer, RAM and transmit-buffer behavior. The Windows and Android
frontends can send its printer byte stream to a printer emulator over UDP
using V41's convention of one byte per datagram. This is a virtual interface; it does not drive a physical infrared
LED on a PC or Android device.

1. Select an HP-41 and load `calculators/modules/IR-PRINT.MOD`. Android lists
   this as **82242A infrared printer** in the module picker.
2. Start a compatible printer emulator and configure its UDP listener.
3. Choose **Tools > Infrared Printer UDP** on Windows, or **Infrared printer
   UDP** in Android's menu. Enter the printer's IPv4 address and UDP port
   (V41's default is 5025), then connect.
4. Run `XEQ ALPHA TESTP ALPHA` for the module's self-test. `PRX` prints X.

The interface reports sent bytes and send failures. UDP has no delivery
acknowledgment: a successful send does not prove that a printer received it.
Connections are explicit and are disconnected when closing the calculator,
restoring a state, or removing a module. Connection addresses are not saved in
calculator states. The 82143A and 82242A interfaces share the same peripheral
selection number, so the loader rejects installing both simultaneously.

Regression coverage includes RAM write enable, timer flags, changing peripheral
selection, state restoration, the actual ROM's TESTP returning OK, PRX emitting
`5.0000` with its expected spacing/control bytes, and a localhost UDP receiver
verifying one-byte datagrams. Broader graphics/character-set output and
interoperability with independent printer emulators remain to verify. Output
currently goes to the external UDP printer, not the built-in 82143A paper view.

Reference: V41 R9O `HP41Infrared.cpp`, copyright Thomas Fänge and Christoph
Giesselink (2023–2024), GPL-2.0-or-later. Attribution remains in the adapted
source. The module ROM's provenance is in `roms/41-modules/README.md`.
