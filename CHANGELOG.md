# Nonpareil+ changelog

## 1.1.1 (2026-12-28)

Windows only.

- On Windows, **File → Firmware** works again. In 1.1, choosing a different firmware had no effect.

## 1.1 (2026-12-28)

You can open calculators saved in 1.0.

**New in 1.1**

- **Wand for the HP-41.** Plug in the HP 82153A Barcode Wand. Choose **Tools → 82153A Barcode Wand...** on Windows, Linux or macOS, **Wand...** on Android or **Wand** on the web. All sections start closed. **My programs** (CAT 1) comes first, even on an empty calculator, and follows the global labels in memory. **Module functions** (CAT 2) and **Functions** (CAT 3) come next. **Characters** lists ordinary characters first and flags printer symbols that look different on the display. Short searches match only the text on each line. Three or more characters also match group names, module names and alternate spellings. Click or tap an entry to scan it. Confirmations clear after a few seconds and errors stay until your next action. You can also scan typed data as **Number**, **ALPHA text** or **Append to ALPHA**. On small Android screens, tap **Scan as…** for these choices. Nonpareil-Lite has no Wand tool.
- **macOS.** Open the DMG and drag Nonpareil+ to Applications. The app requires macOS 14.4 or later. Thanks to Warren Young for the Mac port.
- **Command line.** You can load programs and HP-41 modules, press keys and read or check the display without opening a window. Thanks to Warren Young for this feature.
- **Your own firmware.** On Windows, Linux and macOS, put a modified file such as `10c-my_rom.ncd` beside `10c.ncd`. Choose **File → Firmware → 10c-my_rom**. Nonpareil+ also checks the model’s installed faceplate folders. Changing the faceplate keeps your firmware. Keep the file under its original name so you can reopen your saved calculators. The Firmware menu is grayed out when there’s nothing to choose.
- **HP-80.** The patent firmware from 1.0 remains the default. If CHS displays a negative exponent incorrectly, press **x↔y twice** to correct the display (see the *HP-80 Owner’s Handbook*, page 68). You can also select Teenix’s regular version under Firmware. Lite has only the patent version. **In Teenix’s regular version, CHS can overwrite the stored number.** For example, `7 STO 5 CHS RCL` gives `-5.00` instead of `7.00`.
- **Web.** You can install the site in its own window without an address bar. You can keep using the calculator while **Settings** is open.
- **Web and Lite.** In supported browsers, choose **On top** to keep the calculator above other windows. Close the small window to return to the tab. Closing the tab closes both. The small window opens with just the calculator, and the panels open in the tab come back when you close it. A panel you open there lies over the calculator until you close it.
- **HP-01.** Stack and Registers shows the stopwatch, alarm and clock even when the watch display is dark. Use the watch keys to set them.

**Keeping your work**

- **Automatic saves on the desktop.** Auto Save On Exit is on by default. Closing the window saves a calculator you’ve used. A new calculator you haven’t touched doesn’t get saved. If you clicked OK in Settings in 1.0, your previous choice still applies, even if you turned this option off.
- **DM Style HP-41.** Automatic saves on the desktop remember the view you chose with DISP even if you pressed no other key.
- **Reopening on Windows.** With **Reopen Last Calculator On Start** on in Settings, Nonpareil+ starts with the calculator you closed last. It is off by default.
- **Unsaved changes.** If Auto Save On Exit is off, you can choose **Save**, **Don’t Save** or **Cancel** when closing a desktop calculator with unsaved changes. You also get a chance to save before switching calculators or opening a state file, unless **Auto Save Files** saves for you.
- **Factory Reset on Windows** mentions programs and plug-in modules only on calculators that support them.
- **Unapplied edits.** On Linux, macOS and the web, closing Program Memory hides your draft. Reopen it to continue. Windows, Android and Lite ask before discarding edits. If a reset or a change of calculator would discard edits, you can cancel and finish editing first. Android also keeps unfinished program text when it recreates the screen. On the web and in Lite, the browser also asks before you reload or close the page while program text is still being edited.
- **Connection windows on Windows.** Discard restores the last connection settings you used, or the defaults if you haven’t connected yet.
- **Desktop backups.** Starting fresh no longer overwrites the previous calculator. Open State and Import HP-41 DM41 Dump keep a copy of the save they replace. Use **File → Open State** to recover it. Nonpareil+ keeps the five most recent `-saved-` backups it made for each calculator. It leaves your own files and copies from 1.0 alone.
- **New HP-41 Session on Windows.** With no modules installed, you can confirm clearing memory or cancel to keep your work.
- **Windows.** With Auto Save Files on, choosing the same calculator again saves your last keystrokes before offering to resume. Nonpareil+ keeps the ten most recent automatic saves in a series of resumed sessions. It preserves files you or another window changed and saves from separate fresh starts.
- **Printer paper on Windows.** Automatic saves keep the latest printout even if Windows shuts down before the next paper save.
- **Resuming on Windows.** If another program changes the file while you answer Save Changes, Nonpareil+ keeps that file even if its size and date stay the same.
- **Linux and macOS.** Nonpareil+ resumes the newest save even if the system clock was set back. If another window or a different file has replaced a save, Nonpareil+ keeps a separate copy and tells you where to find it at the next start.
- **Printer paper on Linux and macOS.** Automatic recovery saves now keep the latest printout even if the program stops before the next paper save.
- **Linux.** If Auto Save On Exit fails, the window stays open and tells you why. Running out of disk space no longer empties your settings.
- **Android and the web.** Opening a state file for the current calculator or importing a DM41 dump or V41 configuration keeps a backup of what it replaces. Look for it under **Open state**.
- **Nonpareil-Lite.** Before replacing a calculator you’ve used, **Open State** lets you download it. If you choose to save first, check your downloads before selecting **Open the Other File**. In Settings, **Open Set-Aside Calculator** swaps a previous calculator with the current one.
- **Slow storage in Lite.** Open Set-Aside Calculator waits up to ten seconds for the browser to save the current calculator.
- **Unreadable saves.** Lite, the web app and Android let you save a copy of a calculator they can’t open. Lite protects the original and retries if Chrome reports empty storage for a local file. If the retry fails, Lite asks what to do.
- **Lite settings.** Lite keeps a second copy of settings such as speed in case the browser can’t read the saved calculator. It keeps that copy even if opening a calculator you set aside fails. New Calculator still resets the settings.
- **Web storage.** If another tab saved the same calculator first, the second tab explains why it can’t save. Closing a tab skips calculators you only viewed. Opening a state file counts as using the calculator, failed saves are retried and calculators with clocks are always saved.
- **Printer paper on the web.** If you close a tab while the browser is saving the paper, reopening the calculator recovers the last lines or remembers that you tore them off.
- **Web backups.** If the browser can’t protect a backup, you can download the copy the page read, even if another tab has since removed it. An HP-41 backup with your own modules comes in a ZIP with those files.
- **HP-41 modules on the web.** Open a state in a different browser and the page asks for any missing module file by name.
- **Web and Lite.** A running program is saved once a minute, even if an HP-41 alarm started it. The HP-97’s paper and files copied to an HP-75C disk are saved right away. The web app can recover the end of an interrupted disk write the next time you open it.
- **HP-75C.** Closing the calculator during a file copy no longer risks losing the disk directory. The copy resumes if the disks haven’t changed. If you closed 1.0 during a copy or changed disks before reopening, **copy the file again** even if the HP-75C showed no error.
- **HP-75C DOSLINK.** A 1.1 save resumes output unless the file has changed. A 1.0 save doesn’t record how much was sent to DOSLINK. On the next send, 1.1 warns you and leaves any nonempty output file untouched. On the desktop, choose a new file or back up the old one before using **Clear pointer** to start over.
- **HP-75C printer.** Saving and reopening the calculator in the middle of a printed line keeps the characters already sent to the printer.
- **HP-75C disks on the web.** A background save during a copy now keeps the calculator and the disk together, even while a tab is closing.
- **HP-75C disks.** Leave HP-IL Devices open while copying a file. The file count updates when the copy finishes.
- **HP-75C saves in the browser.** Web and Lite save the calculator within about a minute and use less than a tenth of the previous space. If you go back to 1.0, the web app leaves the newer save in place but can’t open it. Lite shows the last calculator saved in 1.0.
- **HP-75C disks on the web.** If the browser can’t save a disk, you can download it. The page asks you to check that you got the file before it lets you change disks.
- **HP-75C in Firefox.** If you close the tab just as a file starts copying to disk, the copy resumes when you reopen the calculator.

**Cards, programs and registers**

- **HP-41 imports on the web.** Before importing a DM41 dump or V41 configuration, the page asks about unfinished edits. If you resume editing while it makes a backup, the import stops. Export uses the program names from the imported calculator.
- **Blank cards.** In RUN, a blank card can erase the program on an HP-65 or some of the steps on an HP-67 or HP-97. Nonpareil+ asks before erasing your work. Cancel and switch to **W/PRGM** to record instead. There’s no warning for empty memory or the HP-65’s unchanged power-on program.
- **Save Returned Card on Windows** stays grayed out until the reader has a completed card. Showing a label alone does not make a card available to save.
- **Read Card on the HP-41.** On Windows, Linux, macOS and Android, you can read a `.raw` program card without installing a reader module. As on the HP 82104A, the program ends at the permanent `.END.`. If the last program has no END of its own, **Read Card** warns you before replacing it. To keep it, cancel and press **GTO . .** first, or use **Import** in Program Memory to add the program. A truncated card or one with no steps leaves memory unchanged.
- **Program card updates.** Program Memory and the Wand’s **My programs** list update as soon as a card is read. Export uses the new program’s name. Unapplied listing edits stay in the editor.
- **Insert Card on Windows.** You can leave off the .prog extension when opening an HP-65 card.
- **HP-41 program endings.** Importing a program no longer overwrites the last byte of a preceding GTO. A program without an END of its own now appears in the program list, Write Card and Export even when its last step is a GTO or text.
- **HP-41 listings.** After a program runs, Program Memory and its text export still show GTO and XEQ with their labels. For example, you’ll see `GTO 01` instead of `BYTES B2 50`. The instructions in memory are unchanged.
- **HP-41 Modules on Windows.** Each port’s list opens wide enough to read the full module names.
- **Program Memory** counts program steps separately from trailing NOP, R/S or GTO 00 instructions. For example, the HP-65 no longer always reports 100 steps. You can still see every step in memory.
- **HP-65.** When NOPs fill the rest of memory, Insert Step suggests removing the last NOP to make room.
- **Program Memory and Program Debugger** use the same layout for step numbers, key codes and mnemonics. On Windows the debugger’s title bar and list match Program Memory, and the window and buttons follow display scaling.
- **Program Debugger** stops at the intended step for Into, Over, Out and To cursor. This fixes stops after calculations on the HP-38C, PSE on the HP-67, 95C and 97, SOLVE and INTEGRATE on the HP-34C, RAN# on the HP-11C and DSZ on the HP-16C.
- **Internal Debugger on Linux and macOS.** The list of chips updates when you plug in or remove an HP-41 module.
- **Stack and Registers** shows how the HP-10C, 11C, 12C, 15C, 16C, 34C, 38C, 38E and 41 divide memory between registers and programs. It reports free space except on the 10C, 12C, 38C and 38E, which fill unused steps with GTO 00 and keep no count. Registers used for program steps disappear from the list and stay hidden when you jump to another line.
- **X at a breakpoint.** Stack and Registers shows X even when the display is blank or the HP-41 is showing another value with VIEW. This also works after reopening a saved breakpoint. X stays visible during blinking errors on the HP-35, 45, 55, 65, 70 and 80. If X can’t be determined during a running LED program, the panel says Unavailable.

**Display, keys and sound**

- **Window size on Linux and macOS.** Tiling the calculator or moving it to a smaller screen keeps the window within the available space, including the title bar.
- **Menus on Windows** open at once, even right after the first start, when Nonpareil+ is still reading the list of calculators.
- **Tool windows** stay in place and show the new calculator’s data when you switch calculators or open a saved state. Unsupported tools close.
- **Fit on the web.** Hiding the toolbar gives the calculator as much room as possible while keeping the button to bring it back clear of the face.
- **Windows keyboard controls.** Tab moves between controls and Esc closes HP-41 Modules, HP-75 Modules and HP-75 HP-IL Devices.
- **Back Label on the web.** Switching calculators with the panel open no longer forces a fixed layout to use the previous calculator’s label size.
- **Keep Proportions** is on by default on Windows, Linux and macOS. Your choice in the View menu in 1.0 still applies. On a Default face, hold Ctrl while resizing to reverse the setting for that drag.
- **Zoom on Linux and macOS.** Zoom In and Zoom Out start from the size you dragged the window to. The calculator reopens at that size if it fits.
- **Resizing on Linux and macOS.** With Keep Proportions on, the calculator keeps its shape while you drag and the window fits it when you stop. Dragging the left or top edge keeps the opposite edge in place. On Linux, resizing no longer rotates the calculator by accident. On Wayland, a large drag can temporarily move keys offscreen.
- **Maximize and full screen on Linux and macOS.** With Keep Proportions on and Lock Orientation off, the calculator shows the larger of the two layouts, even when a landscape face fits better on a portrait screen. Restoring the window brings back its previous size and orientation. Reopening the same calculator also preserves tall window sizes.
- **Drawing.** On Linux and macOS, resizing is smoother and the face is redrawn sharply when you stop dragging. Thanks to Warren Young. On Android, a narrow calculator looks sharper in landscape.
- **Keyboard and touch.** Fast typing and overlapping taps register in order. A quick tap on a busy phone no longer acts like a long press. Key combinations such as ON with × still work. On the HP-41, lift your finger to run a function or wait for NULL and lift to cancel.
- **Web and Lite on phones.** Tapping a key gives a short vibration on devices that support it. The browser no longer highlights the whole calculator when you tap.
- **Web and Lite.** The calculator shows a focus outline only when you reach it with Tab or Shift+Tab. Switching back to the window leaves the outline off.
- **Web and Lite.** Hiding the toolbar keeps the calculator centered and lets it fill the extra space without shrinking.
- **Web and Lite.** After you click or tap the triangle that hides or shows the toolbar, what you type goes to the calculator. On the web, the same goes for **Rotate** and the buttons that open panels.
- **Web.** When the toolbar takes more than one row, the site’s name stays in the top row beside the model.
- **Keyboard mappings.** Show Keyboard Mappings labels keys on Default faces that have a keyboard. On Windows and Linux, each File menu item has its own shortcut letter.
- **HP-75C keyboard help.** On Windows, Linux and macOS, the key hints stop at F11. F12 controls speed even with Shift. Use the face for CTL D and CTL Q.
- **Speed.** For 16× speed, hold F12 on the desktop or Ctrl+Shift+Period on the web. Ctrl+Tab no longer changes speed. Tab and Shift+Tab still operate the calculator’s shift keys on models that use them.
- **Paste** finishes a number you’re typing before putting the pasted number in X. The HP-01 asks you to finish the entry first. Paste checks the result and warns if it differs. On the HP-25, 25C, 33C, 33E, 34C and 67 it slows down to avoid dropping digits, decimal points or parts of the exponent.
- **Web and Lite.** Ctrl+C copies the displayed value and Ctrl+V pastes a number into X. Use Cmd on a Mac. Text fields, selections and dialogs keep normal browser shortcuts. On the HP-75C, use F11 for CTL C, or click C while holding Ctrl or after pressing CTL.
- **Printer on the web.** The Printer tab now lists the HP-75C with LPRTER1.
- **HP-75C.** Keys typed immediately after RTN, CLR or ATTN are no longer lost on slower devices. SHIFT and CTL stay down while you hold them with a finger. Two quick keystrokes also register at ¼ speed.
- **HP-75C on Windows.** With `PRINTER IS ':TV'`, the Large Screen now shows each line as the program prints it, without waiting for a key press or mouse click.
- **HP-75C.** Letters and numbers on the single-line display keep even strokes and spacing as you resize the window.
- **Faces and overlays.** Portrait Compact mode on the HP-10C through 16C no longer clips the rightmost keys or gold brackets. HP-41 overlay labels line up in landscape, FIRE is larger on the PINBALL overlay, and overlays saved with Face Editor 1.0 open correctly. On the HP-35 Version 4, SIN, LN, R and the x in CLx are easier to read.
- **Display digits.** Skins whose digits are drawn from lines and rectangles, as in Nonpareil 0.78, show them at the size and spacing the skin gives. Digits no longer touch each other.
- **Slide switches.** You can click or tap each switch position on skins that place the positions as Nonpareil 0.78 does. To turn a calculator off, slide its switch to OFF.
- **HP-67.** The decimal point blinks while **-x-** shows a number in a running program and during **STK**. On the HP-97, Error no longer shows a stray decimal point.
- **Linux.** All calculators are listed again when the system language writes numbers with a decimal comma. In 1.0 only the HP-75C was.
- **Linux sound.** Tones start sooner and return after the sound service restarts. If the service first starts after you open Nonpareil+, reopen the app to hear tones.

**Installation and licenses**

- Windows, Linux and Android have a new app icon. Windows and Linux still show the calculator’s own icon in its window. The Mac app has a Dock icon.
- The Debian package is named `nonpareil-plus-1.1-amd64.deb`. The source builds with libxml2 2.15.
- Code from Eric Smith’s Nonpareil is now under GPL version 3. New Nonpareil+ code remains under GPL version 2 or later. Six calculator definitions now identify their authors and sources.

## 1.0

Nonpareil+ is a set of emulators for HP's calculators from before the Saturn processor. It is based on Nonpareil by Eric Smith, which runs the calculators' own firmware, and continues it with new programs, more calculators and many more features.

New since the original Nonpareil:

- **Four platforms.** Native programs for Windows (32-bit and 64-bit), Linux (with Qt) and Android 8.0 or later, and a version for web browsers. A saved calculator can be opened on all of them. Nonpareil-Lite is one self-contained HTML file per calculator, which also works offline.
- **Every model.** All 37 models, from the HP-35 to the HP-41CX and the HP-75C. The HP-01 watch, HP-10, HP-25C, HP-65, HP-75C and HP-95C are new. The HP-10 runs Tony Nixon's replacement firmware, and the HP-95C a reconstructed firmware modeled on the other printing desktops, because the original firmware of these two is not available.
- **HP-41 with the features of V41.** More than 400 plug-in modules are included, and you can load your own as .mod or .rom files. Programs (.raw) and V41's saved configurations (.lod) can be imported and exported. On Windows, Linux and Android, a virtual HP-IL loop connects to other programs, such as ILVideo and ILDoslink. The 82143A printer prints on virtual paper.
- **HP-75C.** Based on J-F Garnier's Emu75, with an HP-IL drive and printer, plug-in modules, and an optional 80-column screen.
- **Dynamic faces.** Every calculator is drawn with vector graphics, so it is sharp at any size. Most have a portrait and a landscape version, and a compact mode leaves out the case. Variants include the four versions of the HP-35, the HP-41 Blanknut, silver and gold HP-01 watches, and early and late Woodstock displays. The display can be magnified. Printing models print on the face, and the complete printout has its own window.
- **Photo faceplates.** A separate faceplate pac shows all 37 calculators as high-resolution photographs. Another one has the faces of the original Nonpareil.
- **Overlays.** Keyboard overlays for the HP-41, HP-15C and HP-75C, including HP's own, and a text format to make more. Every calculator with a useful label on its back can show it.
- **Card Library.** The application pacs for the HP-65 and HP-67/97, and the Users' Library Solutions for the HP-67/97, as magnetic cards with their artwork. You can add your own cards.
- **Program Library.** The programs of HP's applications books and of the Users' Library Solutions for the HP-41 and HP-75. Many programs can be translated and loaded into other models.
- **Program editor and debugger.** Program Memory lists every step by keycode and name, and lets you edit, import and export programs. Stack and Registers shows and changes the calculator's values, including the HP-15C's matrices. The Program Debugger steps through a program and stops at breakpoints.
- **Internal debugger.** Disassembly, registers, breakpoints and instruction traces for the firmware of every model, and a memory editor for the HP-41 and the Voyagers.
- **Firmware choices.** The early HP-35 and HP-45, the patent version of the HP-01, HP-12C Improved, HP-15C CE and its 15.2 mode, HP-16C with extended memory, and 16C+ with words of up to 128 bits. The Woodstock and Spice models can also run Bernhard Emese's Panamatik LP firmware.
- **DM styles.** The Voyagers with a two-line dot matrix display like SwissMicros' calculators, and the HP-41CX with a four-line display and a choice of fonts.
- **Speed.** From a quarter of the original speed up to 8 times, or as fast as possible. Pauses, tones and held keys keep their normal timing.
- **Keyboard.** Every model can be used from the computer keyboard. Most have two maps, by meaning and by letter, and the letters can be shown on the keys.
- **Android tools.** On a large screen, the program, the debugger, the printout and other tools can stay open next to the calculator.
