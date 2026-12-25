# Virtual HP-IL devices: how they are tested

The [Virtual HP-IL primer](../package/doc/virtual-hpil.md) shows how to connect ILVideo and ILDoslink.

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
