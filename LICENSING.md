# Licensing

This file states the licenses Nonpareil+ actually carries.
`python3 tools/license_inventory.py` recounts the program sources. The
`license-inventory` test fails when a source goes without a declaration, when
new work is not under the project's own license, when the license of someone
else's file changes, and when the counts below are wrong.

## Program sources

The simulator descends from Eric Smith's Nonpareil. **What comes from
Nonpareil is `GPL-3.0-only`** (confirmed by Eric Smith). That covers its
sources, the files that hold or follow passages of them, the skins with his
segments and scancodes, and its files that carry no notice of their own (for the `ncd/` files, see
"Model definitions, artwork and fonts").
Some of his notices named GPL version 2; they now name version 3.
`COPYING` is the text of GPL version 3. The `COPYING` and README that came with
Nonpareil are kept as they were in `doc/COPYING-upstream.txt` and
`doc/README-upstream.txt`.

**New work written for Nonpareil+ is `GPL-2.0-or-later`**: the frontends, the
face renderer, the keyboard overlays, the program translator, Nonpareil-Lite
(`lite/`, including its page fragments, stylesheet and README, which carry no
header), and their tools and tests. Its history, and a comparison with every
version of Eric Smith's sources and with the third-party code here, show
nothing taken from them beyond ordinary boilerplate. The text of GPL version 2
is in `LICENSES/GPL-2.txt`.

New files that hold or follow code of others keep the license that belongs to
that code. `tests/license-kept.txt` lists every program source under another
license than `GPL-2.0-or-later`, and every file that names Eric Smith as an
author, with the reason. No other file may name him:

- `src/dis_classic.c`, `src/dis_cricket.c`, `src/proc_cricket.c`,
  `src/proc_cricket.h` and `native/paper_text.c` hold passages of Eric Smith's
  files. They are `GPL-3.0-only` and name him. So are the default skins of the
  Classic and Woodstock calculators, whose segments and scancodes are his.
- `src/proc_woodstock_hp10.inc` follows x11-calc by Mike Turner (GPL-3) and
  stays `GPL-3.0-only`. The files that follow
  other emulators' formats or protocols keep the license they had.

Parts of the HP-41 support are adapted from V41 by Warren Furlow, Christoph
Gießelink and contributors, which is GPL version 2 or later:
`native/hp41_program.c` (with DecodeUCByte by Leo Duran), `native/hpil.c`,
`native/infrared.c`, `native/memory_edit.c`, `native/module_info.c` and
`tools/v41_placement_reference.py` are under that license and name V41 as
their source, and the HP-41 instruction names in `src/dis_nut.c` follow it.

The HP-75C core (`src/hp75/`) is ported from J-F Garnier's Emu75/DOS 1.34,
which is GPL version 2 or later; it keeps that license and his copyright
notice, and its Nonpareil+ glue (`src/proc_capricorn.c`, `src/proc_capricorn.h`,
`native/hp75_ports.c`, `native/hp75_ports.h` and the HP-75 Modules window in
`native/win32_hp75_modules.h`) uses the same license. Its HP-IL printer
interface (`src/hp75/hp75_ildev.c`) comes from the same source, his HP-IL
device emulation shared with Emu41, Emu71 and ILPer (copyright 1986-2026),
under the same license. Its HP-IL drives and DOSLINK (`src/hp75/hp75_ilper.c`)
are a C port of ILPer 2.43's, copyright 2008-2020 J-F Garnier and Christoph
Giesselink, GPL version 2 or later, keeping their notices; their Nonpareil+
glue (`native/hp75_hpil.c`, `native/hp75_hpil.h` and the HP-75 HP-IL Devices
window in `native/win32_hp75_hpil.h`) uses the same license, as does the LIF
volume layer from Emu71+ (`third_party/emu71plus-lif/`). The Large Screen's HP-IL video
interface (`src/ilvideo/`) is a C version of Emu71+'s ILVideo80 and ILPer's
HP-IL device engine, also GPL-2.0-or-later; its font, `src/ilvideo/termfont.h`,
is Spleen, under the BSD 2-Clause license (`LICENSES/Spleen-BSD-2-Clause.txt`,
shipped with every package), and its Roman-8 characters,
`src/ilvideo/roman8_glyphs.h`, are glyphs of Terminus Font 4.49, under the SIL
Open Font License 1.1 (`LICENSES/Terminus-OFL-1.1.txt`, shipped with every
package). The Large Screen's other fonts (`third_party/hp75-screen-fonts/README.md`)
are Terminus Font's and Spleen's ASCII and HP-75 characters
(`src/ilvideo/terminus_font.h`, `src/ilvideo/spleen_extra.h`, under the same
two licenses), and subsets of Inconsolata, JetBrains Mono and Cascadia Code
(renamed Nonpareil Terminal Code, as its Reserved Font Name asks) compiled in
as bytes (`native/hp75_screen_font_data.c`), all under the SIL Open Font
License 1.1 (`LICENSES/Inconsolata-OFL-1.1.txt`,
`LICENSES/JetBrainsMono-OFL-1.1.txt`, `LICENSES/CascadiaCode-OFL-1.1.txt`,
shipped with every package). The HP-75C's LCD character set, `src/hp75/hp75_lcd_font.c`, is read
from the character table in HP's HP-75 Owner's Manual (the HP-75 draws its
characters in its display chips, so the ROMs have no table to take). GPL-2.0-or-later
combines with all of the licenses above.

Counts at the time of writing (`tools/license_inventory.py`):

| Declared license | Files |
| --- | --- |
| GPL-2.0-or-later | 342 |
| GPL-3.0-only | 102 |
| OFL-1.1 (font data) | 3 |
| Unlicense OR 0BSD | 2 |
| BSD-2-Clause (font data) | 2 |
| No declaration (listed in `tests/license-undeclared.txt`) | 8 |

The files without a declaration are font, glyph and table data, whose sources
are named in them.

Every executable (Windows, Linux, WebAssembly and Android) combines
`GPL-3.0-only` files with `GPL-2.0-or-later` and other compatible files, and is
distributed under GPL version 3.

Third-party code keeps its own terms: libxml2 (MIT, fetched at build time and
included in the source archive), lodepng (zlib, `third_party/lodepng`),
stb_truetype (public domain or MIT, `third_party/stb`).

## Model definitions, artwork and fonts

The calculator firmware is public domain (see "Calculator firmware" below).
Eric Smith's own text in Nonpareil's files, the comments and labels of the
listings and the `ncd/` model definitions, is under GPL version 3. The HP-75C's
definition is under GPL version 2 or later.

Warren Young contributed the application icon design in
[pull request 11](https://github.com/ericrechlin/nonpareil-plus/pull/11).
The Windows, Linux and Android drawings are adaptations of his design.
Like the project's own code, the application icon is under `GPL-2.0-or-later`.

Other assets carry their own
notices beside them and in `LICENSES/`: TeX Gyre Heros and Termes subsets (GUST
Font License), a Jost subset for the HP-01's a (SIL Open Font License 1.1), DejaVu
Sans Condensed subsets (Bitstream Vera and DejaVu terms),
Eric Rechlin's keycap fonts and Voyager
back-label drawings (free for anyone to use for documenting HP calculators), and
the HPprinter font (from teenix.org). Hewlett-Packard's HP
Simplified typeface is not redistributed (`tools/source_policy.py`).

## HP-41 Wand constants

Standard Atomic Weights 2024 and Abridged Standard Atomic Weights 2024
© CIAAW 2024 ([standard](https://ciaaw.org/atomic-weights.htm) and
[abridged](https://ciaaw.org/abridged-atomic-weights.htm) values, IUPAC).
The source of the pound definition is Schedule 1 of the UK Weights and
Measures Act 1985. Contains public sector information licensed under the
[Open Government Licence v3.0](https://www.nationalarchives.gov.uk/doc/open-government-licence/version/3/).

Physical constants follow the [2022 CODATA adjustment](https://doi.org/10.1063/5.0279860)
as published by NIST. Conversion factors and mathematical constants use
NIST SP 811 Appendix B.8, 27 CFR §19.1, NIST DLMF §3.12 and the definitions
in [HP-41 card reader and wand](doc/native/v41-card-wand.md). The keyboard
uses selected values rounded for the calculator. The downloaded reference
tables are separate from the program and its packages.

## Calculator firmware

The calculator firmware (ROM images in `ncd/`, `roms/` and the module files)
is Hewlett-Packard's work, or the work of the module authors named in
`roms/*/README.md`, whose embedded notices are kept intact. The ROMs of the
calculators that Nonpareil emulates are in the public domain: HP did not secure
copyright in them at the time. That includes the HP-15C's (`ncd/15c/15c.rom`)
and the HP-16C's. The changes of the extended HP-16C (`ncd/16c-extended/`) were
machine-made and add no new copyright.

The HP-75C's system ROMs and original modules (`roms/hp75/`) come from J-F
Garnier's Emu75 site (<https://www.jeffcalc.hp41.eu/emu75/>), as his
`rom75.zip`. The ROM directory's README records the origins of the additional
modules. `tools/hp75_roms.py` checks all the images against pinned SHA-256 hashes.

The Panamatik LP firmware and flash images (`third_party/panamatik/`) are
Bernhard Emese's work, kept exactly as he published them on panamatik.de, under
the terms in `third_party/panamatik/LICENSE.txt`. The HP-01 microcode listings
(`roms/hp01/`) are published freely on the same site.

## Qt (the Linux and macOS front end)

The Linux and macOS versions of Nonpareil+ link Qt 6 (QtCore, QtGui, QtWidgets, QtNetwork and QtMultimedia) as shared libraries under the GNU Lesser
General Public License, version 3. The Qt libraries are not modified and can be replaced. The `.deb` uses the
distribution's Qt; the AppImage carries Qt together with the copyright file of each bundled package. Both ship
`Qt-notice.txt` and `LICENSES/Qt-LGPL-3.0.txt` (the system's exact text of the LGPL-3, which refers to the GPL-3
in `LICENSES/GPL-3.0.txt`). The macOS development build uses Homebrew’s Qt (`qtbase` and `qtmultimedia`) as shared libraries in the same way.
The macOS DMG (`nonpareil-plus.dmg`) carries the official universal Qt 6.12 frameworks, unmodified and replaceable,
including QtConcurrent and the Darwin multimedia plugin. The AppImage carries the Qt GStreamer plugin and its dependencies.
Neither bundle includes FFmpeg. `LICENSES/Qt-LGPL-3.0.txt` in the tree is the LGPL-3 text that package ships.

## The AppImage runtime

An AppImage starts with a small program, the AppImage runtime, that mounts the image and runs the application. The
Linux AppImage of Nonpareil+ embeds the official type2-runtime release `20251108`
(https://github.com/AppImage/type2-runtime), unmodified, pinned by SHA-256 in `tools/package_linux.py`. The
runtime is under the MIT license (`LICENSES/AppImage-type2-runtime-MIT.txt`, the repository's exact text). It is
statically linked with musl libc, libfuse (LGPL-2), squashfuse, libzstd and zlib; the runtime lists them itself,
and its source and build are in the release's tag. The AppImage carries this text as `AppImage-notice.txt`.
The `.deb` does not contain the runtime.

## Trademarks

HP, Hewlett-Packard and their logos are trademarks of HP Inc or Hewlett Packard Enterprise Company.
