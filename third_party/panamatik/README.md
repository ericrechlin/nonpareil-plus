# Panamatik Low Power board (upstream files, unmodified)

Files published by Bernhard Emese on https://www.panamatik.de/ . They are
kept verbatim; Nonpareil+ runs the firmware image and the flash image as
published and adapts nothing in them. The terms are in LICENSE.txt.

| File | Source | What it is |
| --- | --- | --- |
| `LPConnKit/HP25LP108/HP25LP111.hex` | `LPConnKit.zip` (https://www.panamatik.de/LPConnKit.zip) | Firmware of the board's PIC16F1519 (Intel hex), version 1.11 |
| `LPConnKit/HP25LP108/FlashWLP108_Sr0000.bin` | `LPConnKit.zip` | Image of the board's SST25PF040 flash: the calculator ROMs, key tables, texts and the application programs |
| `LPConnKit/HP25LP108/HP34SLP110.hex` | `LPConnKit.zip` | Firmware of the Spice Low Power board's PIC16F1519 (Intel hex), version 1.10 |
| `LPConnKit/HP25LP108/FlashSLP109_Sr0000.bin` | `LPConnKit.zip` | Image of the Spice Low Power board's SST25PF040 flash |
| `HP25LP110.zip`, `HP25LP110/` | https://www.panamatik.de/HP25LP110.zip | Source of the PC tool that configures the board (version 1.10) |
| `HP25E119.zip` | https://www.panamatik.de/HP25E119.zip | Source of the matching tool for the ACT repair kit (version 1.19) |

The original PC-tool ZIPs are kept in Git. The application source ZIP includes
the extracted PC-tool sources and the firmware used by the emulator.

The firmware and flash image are the files Nonpareil+ runs (CMakeLists.txt turns the hex file
into program words at build time; native/lp_pic16.c is the PIC16F1519 core,
native/lp_board.c the flash, clock, keyboard, display, buzzer and infrared
parts of the board, native/panamatik.c their connection to the simulator).

SHA256SUMS lists every file. The archives were fetched with curl's default
user agent and their types and sizes checked before they were extracted.

LPConnKit.zip itself (not kept here): SHA-256 83185982db3abd2bc12257eb5d575e20c71ceb52f4a7cdfbe566cd44c6a656d3.

## The Spice Low Power board

Panamatik sells the Spice board separately from the Woodstock one, with its own firmware
(`HP34SLP110.hex`) and flash image (`FlashSLP109_Sr0000.bin`). It uses the same parts (the PIC16F1519,
the SST25PF040 flash and the PCF2127 clock) wired differently: the display is ten digits plus a
sign digit behind two decoders, and the keyboard rows share the digit lines. native/lp_board.c has a
second pin map for it, derived from the firmware itself and the manual's connector tables.

The flash holds the ROMs of the HP-31E, HP-32E, HP-33E, HP-34C, HP-37E and HP-38E, selected by the
firmware's calculator numbers 5 to 10. The HP-33E and HP-38E ROMs are word for word those of the
HP-33C and HP-38C, so the HP-33C and HP-38C faces run them, with the board's continuous memory,
as the HP-25C face runs the HP-25's. The Woodstock firmware's menu lists the same six Spice
calculators, and its flash has their ROMs too: picking one runs it on the Woodstock face that is
open, with the Woodstock firmware, so the menu still leads back to the Woodstock calculators.

## Switching calculators

The app never switches face, calculator or firmware on its own. A calculator picked from the
firmware's menu (hold 1 for three seconds) runs at once on the face that is open, as on the real
board, which cannot change its keyboard in your hands. The firmware keeps each of its
calculators' registers and program in the board's flash, so switching back finds them; a saved
state restores whichever calculator the board was running. The firmware writes the calculator's
number to its workspace (flash page 6, 0xF003) only when it saves its settings, at sleep.

On a default face (native/face.c, np_face_apply_guise) the keys follow the calculator the firmware
runs, read from its RAM (DefaultTypeNr, 0x4D3), so they change as soon as the menu's ENTER is
pressed: each key gets the artwork of the same key on that calculator's default face, and the
firmware's own name for it goes under the bottom key row (where the HP-25C and HP-29C show their
Continuous Memory emblem; on the Spice faces, which have no room there, under the slide switches;
in landscape, beside the display where the HP-25C and HP-29C have their script, or above the slide
switches on the Spice faces). The slide switches keep their own labels.
The name comes from the flash: the model list at 0x4000 (one BCD byte per calculator number) set
into the logo text (text 29, "  HP-00E LP " on the Woodstock board, " HP-00E SLP " on the Spice
board), as the firmware's ShowLogo does.

The faces are read when the calculator changes, from the same files the app opens for that
calculator (`<model>-adaptive/<model>.face` and `<model>-landscape.face`), and nothing is copied
at build time: a change to a calculator's default face shows on its Panamatik guise too. Keys are
paired by their key code, so a face keeps its key numbers for this to work.

The HP-67E has two key rows on the Woodstock's top row (below). The firmware gives the second
row to a short press, so the HP-67 face's keys go one row down (Woodstock key r,c gets the
HP-67's key r+1,c, with the legends under it), and A to E are written above the top row in the
HP-67's gold and regular font. Where the legends under the bottom row would reach the
nameplate, as in landscape, each row's legends are centred in the room left. The name under the
keys is set below the legends' ink. The Classic calculators (HP-35E to HP-80E) get the name
only.

## The HP-67E and the Classic calculators

The Woodstock firmware's menu continues after the Spice calculators with the HP-67E, HP-35E,
HP-45E, HP-55E, HP-70E and HP-80E (calculator numbers 11 to 16). On the real board they run in
the Woodstock calculator the board sits in, on its keyboard and twelve-digit display (LP manual
pp. 8, 55-57), and so they do on any Woodstock face here.

The firmware resumes a calculator picked from its menu from the processor context it keeps for
it in the workspace (flash page 6 from 0xD000, 128 bytes each) and starts it afresh, in RUN
mode, when that context is erased (0xFF), as the firmware's own Reset leaves it. The published
flash image has zeros there instead: resumed as they are, the HP-67E comes up in W/PRGM and the
Classic calculators with a blank display that no key recovers (their display and keys depend on
the RUN flag, which the firmware takes only from the PRGM/RUN switch on the other calculators).
native/lp_board.c reads a context that was never written, all of it zero, as erased. The
flash image stays as published.

These calculators have one more row of keys than the Woodstock, and the firmware puts both of
their top rows on the Woodstock's top row (LP manual p. 57, "The first row keys"; `readkeys` in
HP25LP110/keyboard.c and the f key in HP25LP110/HP25LP.c, `keyindex==FKEY`). A short press of a
top-row key is the second row. On the Classic calculators a press of about a second
(`prellcnt=100`) is the first row. On the HP-67E the f key is held while a top-row key is pressed
for A to E (the f key alone acts when it is released). The board cannot see f and the top-left
key at once (the manual: they share a keyboard line), so A is reached by the long press instead.
The other rows are the Woodstock's.

## Reset

The firmware keeps the calculator it runs in RAM (DefaultTypeNr, 0x4D3) and saves it to the
flash only when it goes to sleep (HP25LP110/HP25LP.c: the divide key held, f ÷, the power
switch to OFF, or the one-minute timeout when sleep mode is on). At start-up it runs the
calculator in the flash. **Edit > Reset** restarts the board with its flash and clock as they
are, as a battery change does, so it starts the calculator the board last slept in, not
necessarily the one last picked from the menu (LP manual p. 50: "the currently selected
calculator will start"). **Factory Reset** writes the published flash image back, with the
face's own calculator selected. Nonpareil+ keeps this as the board does it.

## The clock, the voltage and the temperature

The firmware sets the PCF2127 to 1 January 2000, midnight, every time it starts (`RTCInit`), as
on a board whose battery was changed. A real board rarely starts; the emulated one starts with
every opened calculator. Nonpareil+ sets the clock to the host's local time whenever the board
is opened, restored or woken, and right after the firmware's `RTCInit`. The time then runs with
the host clock. While awake the firmware has the clock interrupt it every second and redraws the
date and time displays, so they tick as on the real board.

The firmware measures the supply against the PIC's 2.048 V reference and the temperature with
the PIC's diode sensor (`ShowVoltage`, `ShowTemperature`). The emulated converter returns the
codes those formulas turn into the voltage and temperature the app gives the board, with the
factory calibration (0; the + and - keys on the temperature display change it as on the board):
on Android the battery's (BatteryManager), elsewhere 3.00 V, which the firmware shows as 3.01,
and 20 °C.

## HP-29C application programs

The LP manual (p. 38) recalls the HP-29C's read-only application programs 00-49 with
`f f RCL . nn` in PRGM mode. The key table in the published flash image has a PRGM-mode
`f f RCL` record for the HP-25 only (record 52 of the key sequence table at flash offset
0x3000, one byte at 0x31A1 where the HP-29C would be listed). Firmware 1.11 takes the double
prefix from the record it matched, so on the HP-29C the keys match the single-f record and load
user program `nn` instead. The program directory reaches the application programs with the
files as published: `g g GTO 3` in PRGM mode, then `×` and `÷` (ten programs), `+` and `-`
(one program) step through the list, where numbers 110 to 159 are the application programs 00 to
49 (program 45, JULIAN DAY, is number 155), and `RCL` loads the program that the display names.
Nonpareil+ does not change the published files.
