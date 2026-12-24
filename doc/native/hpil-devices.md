# Virtual HP-IL devices: ILVideo and ILDoslink (Windows primer)

Nonpareil uses the Virtual HP-IL TCP protocol shared by V41 and Christoph
Giesselink's device programs. This guide walks through connecting a
Nonpareil HP-41 to **ILVideo**, the HP-82163A video emulator, and
**ILDoslink**, the file transfer device.

## The virtual loop in one picture

A real HP-IL loop is a cable ring: every frame a device receives is either
consumed (it was addressed) or repeated to the next device, until the frame
arrives back at the controller that sent it. Virtual HP-IL replaces each
cable with **one outgoing TCP connection** and keeps the ring:

```
Nonpareil (HP-41 controller)          ILVideo / ILDoslink device program
   listens on In Port 60000  <--------------  connects out to Out Port 60000
   connects out to Out Port 60001 --> listens on In Port 60001
```

Each program listens on its own **In Port** and connects to the **In Port
of the next device** in the loop; the last device connects back to the
first. With exactly two programs this means each one's Out Port is the
other one's In Port. With more devices, keep going around: every In Port
must be unique per machine, and each Out Port (with its Out TCP/IP
address) must point at the next device's In Port. The frame itself is an
11-bit HP-IL frame sent as two bytes, big-endian, upper five bits zero -
identical in every program of the family (V41, Emu42, Emu71, ILPer,
ILVideo, ILDoslink, ILScope, ILPilbox).

**Ordering.** The order of devices in the loop is the order of the
outgoing connections. It does not change which device the HP-41 talks to
(addressing does that), but auto address assignment (AAD) numbers devices
in loop order: the device right after the controller becomes address 1.
For the default two-party setup no ordering decision is needed.

**Ports.** Use the private range 49152-65535. The whole family defaults to
In Port 60001 / Out Port 60000 for devices, and Nonpareil (like V41)
defaults to Outgoing 60001 / Incoming 60000. With those defaults Nonpareil
and one default-configured device program on the same machine connect
without touching a single port field. To run several device programs,
give each its own In Port (60001, 60002, ...) and set each program's Out
Port to the In Port of the next program around the loop.

## Setup on Windows

What you need on the Windows machine:

1. **Nonpareil for Windows** (the native build) with an HP-41 model and
   the 82160A HP-IL module ROM, both included under `calculators/` and
   `calculators/modules/HPIL.MOD`.
2. **ILVideo 1.41** and **ILDoslink 1.06** from
   <https://hp.giesselink.com/hpil.htm> (source and binaries). The Visual
   C++ 2005 runtime link on that page is only needed if the programs
   refuse to start.
3. Nothing else; both device programs carry their own setup dialogs.

### Step 1: put the HP-IL module in the calculator

In Nonpareil open an HP-41 (41CV or 41CX), open **HP-41 Modules**, and
load **HP 82160A HP-IL Module** into any free port. The module cannot share
the calculator with the 82143A printer or 82242A infrared modules (all
three use the same printer ROM page).

### Step 2: start the device program

Start ILVideo (or ILDoslink). Open its system menu (click the program's
icon at the top left of its window, or press Alt+Space) and choose
**TCP/IP Setup...**. Leave the defaults (`127.0.0.1`, Out Port `60000`,
In Port `60001`) and press **Start** - the button greys out while the
interface runs. If Windows asks, allow the program through the firewall
for the local network; the loop only needs loopback and LAN access.

For ILDoslink, also pick the two PC files with the **OutFile** and
**InFile** buttons: data the calculator sends is appended to the outfile,
and data the calculator reads comes from the infile (from the start, as
binary bytes).

### Step 3: connect Nonpareil

In Nonpareil open the **Tools / Virtual HP-IL** window, leave the defaults
(`127.0.0.1`, outgoing `60001`, incoming `60000`) and press **Connect**.
The status line reaches *Connected*. Turn the calculator off and back on
with the loop connected so the HP-IL module discovers and addresses the
devices. The sent and received counters should match once the loop is idle.

To run both devices with the addresses used below, configure their TCP/IP
settings before starting the interfaces:

| Program | Incoming port | Outgoing port |
| --- | --- | --- |
| Nonpareil | 60000 | 60001 |
| ILVideo (address 1) | 60001 | 60002 |
| ILDoslink (address 2) | 60002 | 60000 |

All three outgoing addresses are `127.0.0.1` on a single machine. Start
both device interfaces, connect Nonpareil, then power-cycle the calculator.

### Step 4: verify ILVideo

On the HP-41:

1. `XEQ "AUTOIO"` selects devices automatically.
2. Choose `FIX 4` to match the example below.
3. Type `12345`, then `XEQ "PRX"` - print X.

The expected first line is ` 12,345.0000 ***`, including the leading
space and the printer annotation. `ALPHA`, type a message, `ALPHA`, `XEQ "PRA"` puts
the message on the next line. The window is a 32-column by 16-line screen
with a 31-line scrollback buffer, exactly like the device being
simulated; the calculator's CR/LF line ends, backspace, and the wrap at
column 32 behave as on the real video interface.

### Step 5: verify ILDoslink

ILDoslink moves bytes between the loop and two PC files:

1. `XEQ "MANIO"`, then `2 XEQ "SELECT"` - select the doslink manually
   (address 2 when it is the second device on the loop; with only
   ILDoslink connected it is address 1).
2. `ALPHA` `EXPORT TEST 41` `ALPHA`, `XEQ "PRA"` - the outfile now
   contains `EXPORT TEST 41` followed by CR LF.
3. Put a line like `IMPORT TEST` and a second line with a number, say
   `-42.5`, into the infile (plain text, CRLF line ends).
4. `XEQ "INA"` reads one line into the ALPHA register; `XEQ "IND"`
   reads the next line as a number into X (`-42.5`).
5. Pressing the device's **C** button (or an `SDC`/`DCL` device clear from a
   program) closes the export file and rewinds the import to its beginning;
   the next write starts a new outfile and reads start from the top again.

`FINDID` finds the device by name: `ALPHA` `DOSLINK` `ALPHA`, then
`XEQ "FINDID"` leaves the doslink's address in X (zero if absent), which
you can use with `SELECT` instead of counting loop positions.

## What is verified and how

The host test `hp41-hpil-virtual` (`tests/hpil_virtual.c`) runs the
actual 82160A HP-IL ROM on an emulated 41CV against a byte-faithful port
of the two device programs (`tests/hpil_ildev.c`, derived from the
published ILPer 2.43 / ILVideo 1.41 / ILDoslink 1.06 sources) across the
real TCP link that the Windows and Android frontends use:

- wire framing: two-byte big-endian frames, both loop connections,
  thousands of frames with the send and receive counts balanced;
- power-on loop configuration: the ROM's automatic addressing assigns
  ILVideo address 1 and ILDoslink address 2 in loop order;
- ILVideo: `PRX` and `PRA` output appears on the emulated screen with the
  HP-41's exact print formatting; the terminal state machine (CR, LF,
  backspace, escape sequences, column wrap, roll) is pinned by unit
  vectors taken from the reference source;
- ILDoslink: manual selection, export with the exact CRLF-terminated
  bytes, `INA` line import and `IND` numeric import to the end of the
  file, and the clear/rewind behaviour of `SDC`/`DCL`;
- the HP-IL Development Module's frame-level addressing (`AAU`, `AAD`,
  `TAD`) and its SAI exchange with the video device.

Observed limitation, documented rather than worked around: the HP-IL
Development Module's `SAI`/`SDI` report NO RESPONSE whenever a printer
class device (accessory IDs 32..63, which includes ILVideo) is on the
loop - for the printer itself the exchange completes on the wire before
the module gives up, for other targets the frame is not even sent. With
the printer class device off the loop the same functions succeed. This is
the 1982 module's own printer handling reacting to a correctly delivered
accessory ID; the regular 82160A functions above are unaffected.

## What still needs a live Windows session

- Complete the setup using the actual Windows device programs and check
  firewall prompts and the Visual C++ 2005 runtime dependency.
- ILVideo's monitor colours and the copy-screen function, ILDoslink's
  file picker buttons: UI-only device features with no loop protocol.
- ILPer (printer and mass storage devices), ILScope and ILPilbox use the
  same framing; the mass-storage side is covered separately by
  [HP-IL mass storage](v41-hpil-mass-storage.md), printer and PIL-Box peers are not
  part of this test.
- Running the loop across two physical machines (only the address field
  changes; nothing else in the protocol depends on it).

Web (WASM) interoperation with these devices is future work; the web
build currently compiles the network transports out.
