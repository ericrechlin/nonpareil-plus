# Nonpareil+ changelog

## 1.1 (not released yet)

Everything saved with 1.0 opens. Programs built from this source still call themselves 1.0.

- **New: Nonpareil+ also builds and runs on macOS**, contributed by Warren Young. You build it yourself: there is no signed download, and we could not test it on a Mac. The Finder can open saved calculators with it.
- **Command line.** Thanks to Warren Young, you can load programs and HP-41 modules, press keys and read or check the display without opening a window.
- **Windows and Linux: Auto Save On Exit is on by default.** The calculator is saved when the window closes. If you have ever pressed OK in the Settings window of 1.0, the switch stays as it was there, also when it was off: look at Settings if you want it.
- **Keep Proportions is on by default on Windows, Linux and macOS.** The window keeps the calculator's proportions when you resize it. Your choice in the View menu stays as you last set it in 1.0, even if you turned it off. Hold Ctrl while dragging to reverse the setting for that drag.
- **Resizing on Linux no longer turns the calculator by accident.** With Keep Proportions on, the window fits the calculator when you release the mouse. X11 window managers that support aspect hints also keep the border in proportion during the drag. On Wayland, a large drag can move some keys offscreen until you release the mouse.
- **On Linux and macOS, a maximized or full-screen window shows the orientation that fills it better.** This applies when Keep Proportions is on and Lock Orientation is off. Restoring the window brings back its earlier size and orientation.
- **On Linux and macOS, the window keeps its size when the same calculator is opened again.** One taller than two thirds of the screen became smaller.
- **On Linux, tones start sooner and sound returns after the sound service restarts.** If the service starts for the first time after you open the calculator, reopen the program. The Mac version uses the same sound code, but we have not tested it on a Mac.
- **Ctrl+Tab no longer runs the calculator at 16×.** Hold F12 on Windows and Linux, or Ctrl+Shift+Period on the web. Tab and Shift+Tab stay the calculator's shift keys.
- **Licenses.** What comes from Eric Smith's Nonpareil is now under GPL version 3, the new code of Nonpareil+ stays GPL version 2 or later, and six calculator definitions made for Nonpareil+ say who made them and what they are based on.
- **Stack and Registers shows how the memory is divided** between registers and programs, on the HP-10C, 11C, 12C, 15C, 16C, 34C, 38C, 38E and 41, on all platforms. It also says how much is free, except on the HP-10C, 12C, 38C and 38E, which fill unused steps with GTO 00 and keep no count. A register that has become program steps is no longer in the list; on the HP-38C and 38E it was there as "Unavailable". On the HP-11C and 16C, going to another program line could bring registers into the list that no longer existed.
- **Stack and Registers shows the right X while a program is stopped at a breakpoint.** X came from the display, which is dark half of the time in a running program: then X was empty on the HP-11C and 15C, and empty or wrong on the LED calculators with programs. On the HP-41, X was the number that VIEW had shown. X now comes from the calculator's X register, also after you open a state saved at a breakpoint. While a blinking error is dark, X no longer goes blank on the HP-35, 45, 55, 65, 70 and 80. In the moments of a running LED program when X cannot be told, it says Unavailable.
- **Paste enters numbers correctly.** On the HP-25, 25C, 33C, 33E, 34C and 67, a digit, the point or a part of the exponent could be dropped without a message. Paste now types more slowly, and on every model it compares the display with the number and tells you when they differ.
- **Fast typing no longer loses keys.** When the next key went down before the last one was up, a digit could be missing on every calculator. Now each key counts once, in the order you press them, also with two fingers on a touch screen. Key combinations such as ON with × still work.
- **Windows and Linux: closing the window asks whether to save.** Until now, a program you had keyed in was gone without a question, unless Auto Save On Exit was on. With Auto Save On Exit off and changes that are not in a file yet, the program now asks: Save, Don't Save or Cancel. It also asks before another calculator or a state file takes the place of a changed one. Auto Save On Exit still saves without asking when the window closes, and Auto Save Files when another calculator is opened.
- **Windows and Linux: a new calculator no longer replaces a saved one.** On Linux, with Auto Save On Exit or Auto Save Files on, answering No to "Resume from its latest saved state?" saved the new, empty calculator over the old one, and with only Auto Save Files on, starting and closing the program was enough. On Windows this happened when the same calculator was started new again without closing the program. What was saved before is now kept as a file of its own, and File > Open State opens it.
- **Windows: choosing the same calculator again keeps your last keys.** With Auto Save Files on, Yes to "Resume from its latest saved state?" brought back the save before, and what was keyed in since then was lost. It is saved first now.
- **File > Open State and Import HP-41 DM41 Dump keep what they replace** on Windows and Linux. Look beside the automatic save for files with `-saved-` in their names. The five most recent such backups per calculator are kept.
- **Windows: the folder of the automatic saves no longer grows without end.** Each start of the program writes a file of its own for a calculator, and none was ever deleted. Of the starts that each resumed the one before, the newest ten files now stay. Files of version 1.0, files you saved, and what a new calculator or another file took the place of are not deleted.
- **Web: the import of a DM41 dump or a V41 configuration keeps what it replaces**, as Open state… does. The backup is in the list of Open state….
- **Nonpareil-Lite: Open State asks before it replaces a calculator that holds something**, and can save that as a file first.
- **Android: Open state… also keeps what it replaces when the state is for the calculator that is open.** Until now it did so only for another calculator. The import of an HP-41 DM41 dump or V41 configuration keeps it too. The backup is in the list of Open state….
- **Linux: Auto Save On Exit says when it cannot save**, and the window stays open. An almost full disk no longer empties the settings.
- **HP-75C: closing in the middle of a copy to a disk no longer destroys the disk.** Version 1.0 could overwrite the directory on reopening and lose every file. The copy now resumes where it stopped if the disks are unchanged. If you closed the calculator in version 1.0 during a copy or changed a disk before reopening it, copy the file again even if the HP-75C showed no error.
- **Web and Nonpareil-Lite: a file copied to an HP-75C disk is kept**, and so is the HP-97's paper, when the page is closed right after. Before, closing within two seconds lost it.
- **Nonpareil-Lite: a saved calculator that cannot be opened is no longer overwritten.** You are told, and can save it as a file, now also in the web page and on Android.
- **Nonpareil-Lite: a saved calculator no longer seems to be gone.** Now and then Chrome gives a page opened from a file an empty storage. The page showed a new calculator, and what was keyed in there was not kept. It now loads itself again, and asks if the saved calculator still cannot be read.
- **Nonpareil-Lite: a calculator that was set aside can be opened again.** Settings has a button for it when there is one, for example after Start New. The one you have then takes its place.
- **Web and Nonpareil-Lite: an HP-75C is on the disk within about a minute.** Chrome could leave it in memory for several minutes, and a crash of the browser lost that work. It is now stored in less than a tenth of the space. Going back to 1.0: the web page says that it cannot open it and leaves it stored; a Lite file shows the calculator as it was in 1.0.
- **Web and Nonpareil-Lite: a running program is saved once a minute.** Until now nothing was saved between the R/S and the end of the program, and a crash of the browser lost all of a long run. This includes a program that an alarm of the HP-41 starts.
- **Paste ends a number that is still being keyed in.** Its digits used to be added to that number. The number now stays in Y, and the pasted one is in X. The HP-01 has no stack, and says that the number must be finished first.
- **Web and Nonpareil-Lite: Ctrl+C copies the display as a value**, as on Windows, and Ctrl+V pastes a number into X as before (Cmd on a Mac). The browser asks for no permission. In text fields and dialogs, and with selected text, both work as everywhere else. On the HP-75C, too, they copy and paste: CTL C is F11, or C clicked with Ctrl held or after CTL.
- **Web: Open state… also keeps what it replaces when an older file of the same calculator is opened.** Until now it did so only for a file of another calculator.
- **Web: a second tab with the same calculator says why it does not save:** the other tab saved it first.
- **Web: a state with a module of your own opens in another browser.** The page asks for the module's file by name.
- **Web: closing the page writes only a calculator that you used.** One you only looked at stays as it is stored. Calculators with a clock are still saved each time.
- **Web: Settings can ask the browser to keep the saved calculators** when the disk is almost full. Until now they could be deleted then, and nothing told you.
- **Keys on a slow computer or phone.** The HP-75C no longer drops a key typed right after RTN, CLR or ATTN, a key pressed right after another is seen at a quarter of the speed, and a short tap is no longer taken for a long press.
- **HP-75C by touch: SHIFT and CTL stay down while your finger is on them.** After half a second the next key used to release them, so SHIFT held with A and B gave Ab.
- **Android: a calculator narrower than the screen is drawn sharp** in landscape. It could be half a pixel off.
- **Windows and Linux: every entry of the File menu has a letter of its own**, so that Alt+F and the letter opens it at once.
- **The Debian package is called `nonpareil-plus-1.1-amd64.deb`**, with the same hyphens as the other downloads.
- **The source also compiles with libxml2 2.15**, which some Linux distributions already have.
- **HP-41 overlays:** the lettering stands clear and beside its own key in landscape too, and FIRE on the PINBALL overlay is larger.
- **HP-35 Version 4:** SIN, LN and R on the keys are as large as the other words, and the x of CLx is as tall as CL.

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
