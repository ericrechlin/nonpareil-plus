# Nonpareil+

Nonpareil+ runs the firmware of 37 Hewlett-Packard calculators, from the HP-35 to the HP-75C. The calculators, their
firmware, the magnetic cards, the program books and the HP-41 modules are all in this package.

## Start it

- **Windows**: extract the whole ZIP and run `nonpareil.exe`. Keep the other folders beside it.
- **Linux**: run `nonpareil-plus`, or choose Nonpareil+ in the application menu. The AppImage runs as it is, once it
  is marked as executable (`chmod +x`). If the sound service starts later, reopen Nonpareil+ to hear tones.
- **Mac**: open `nonpareil-plus.dmg`, drag Nonpareil+ to Applications and start it there. It needs macOS 14.4 or later.
  If macOS refuses the first start, open **System Settings > Privacy & Security** and choose **Open Anyway**.

**File > Choose Calculator** changes the calculator.

## Save your calculator

A calculator's programs and data are kept only when it is saved. By default, closing the window saves a calculator
you have used. After a change, opening another calculator or a state file asks whether to save it, unless **Auto Save
Files** is on. Your settings from 1.0 still apply.

- **Settings > Auto Save On Exit** is the save when you close Nonpareil+. It is on at first; with it off, Nonpareil+ asks after
  a change. **Auto Save Files** also saves every 60 seconds, and without asking before another calculator takes its place. It
  is off at first. When you choose the calculator again, Nonpareil+ offers to resume it.
- On Windows, **Settings > Reopen Last Calculator On Start** opens the calculator you closed last when you start Nonpareil+
  without a file; it is off at first. On Linux and a Mac, Nonpareil+ always reopens the last calculator.
- **File > Save State As** saves the calculator in a file of your own, and **File > Open State** opens it. The file also
  opens in Nonpareil+ on Android and in a browser.
- The automatic saves are in `%LOCALAPPDATA%\NonpareilPlus\Autosave` on Windows, and on Linux in the folders `autosave`
  and `state` of `~/.local/share/nonpareil-plus/Nonpareil+`. On a Mac the two folders are in
  `~/Library/Application Support/nonpareil-plus/Nonpareil+`.

## Use it

- **Keys**: click the calculator or type. **Help > Keyboard** lists the computer's keys, and **Help > Show Keyboard
  Mappings** prints them on the calculator.
- **Size.** Drag an edge or use **View → Zoom**. With a Default face, hold Ctrl while dragging to reverse
  **View → Keep Proportions** for that drag.
- **Faces**: **View > Variant** offers other versions of a face where there are any. For the photographed faces or
  those of Nonpareil 0.78, extract the Photo or Classic faceplate ZIP, start Nonpareil+ again and choose
  **File > Select skin**. On Windows it is extracted beside `nonpareil.exe`, on Linux into
  `~/.local/share/nonpareil-plus/Nonpareil+`, on a Mac into `~/Library/Application Support/nonpareil-plus/Nonpareil+`.
- **Firmware**: **File > Firmware** has other versions, among them Bernhard Emese's Panamatik LP for the Woodstock and
  Spice calculators. Hold **1** for three seconds to open its calculator menu: **+** and **-** step through it,
  **ENTER** starts the calculator shown and **CLx** leaves the menu.
- **Cards and programs.** **Tools → Card Library** has magnetic cards for the HP-65, HP-67 and HP-97.
  Reading a blank card in RUN can erase program steps. Switch to W/PRGM to record a program.
  **Tools → Program Library** has programs from HP’s books and the users’ libraries.
- **HP-41.** Use **Tools → HP-41 Modules** to plug in a module. **Browse Modules** describes each one.
  **Tools → Read Card** needs no module. If the last program has no END, you’ll be warned before it’s replaced.
  To keep it, cancel and press **GTO . .** first, or use **Import** in Program Memory to add a program.
- **Wand.** Plug the **HP 82153A Barcode Wand** into a free HP-41 port, then open **Tools → 82153A Barcode Wand...**.
  All sections start closed. **My programs** (CAT 1) tracks the global labels in memory,
  followed by **Module functions** (CAT 2) and **Functions** (CAT 3).
  **Characters** marks printer symbols that look different on the display.
  Click a key, program, function or constant once to scan it. Confirmations disappear after a
  few seconds. Errors stay until your next action. One or two characters match the text on
  each line. Type at least three to include group names, module names and alternate spellings.
  You can also scan your entry
  as **Number**, **ALPHA text** or **Append to ALPHA**. Clear the field to return to your place in the list.
- **Keyboard overlays**: **View > Overlay**, for calculators that have them. They are text files in the `overlays`
  folder, and `overlays/README.md` describes how to make your own. On a Mac, keep your own overlay outside the app and
  open it with **View > Overlay > Browse...**.
- **Debugging**: **Tools > Program Debugger** follows a program's steps, **Tools > Internal Debugger** the firmware's
  instructions.

## More to read

- [The HP-75C](doc/hp75.md): its keys, the Large Screen, drives, printer, modules and loading programs
- [Virtual HP-IL](doc/virtual-hpil.md): connecting an HP-41 to ILVideo and ILDoslink
- [HP-65 program cards](doc/hp65-cards.md): the card files, and a card library of your own

## Licenses

Eric L. Smith created Nonpareil. Eric Rechlin supplied photographs, artwork, fonts and firmware research. `CREDITS`
names everyone who contributed. Nonpareil+ is free software under the GNU General Public License; `COPYING` and the
`LICENSES` folder hold its terms and those of the firmware, fonts and other parts. The source, with the instructions
to build it, is published as a ZIP of its own beside this package.

HP, Hewlett-Packard and their logos are trademarks of HP Inc or Hewlett Packard Enterprise Company.
