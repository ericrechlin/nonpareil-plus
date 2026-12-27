/* SPDX-License-Identifier: GPL-2.0-or-later
 * Help > About says the version number on every platform.
 * The one source is ./VERSION, which the build turns into the generated
 * np_version.h (this header and the Windows VERSIONINFO), the web page's
 * version.js and Android's versionName. The message is formatted here, in a
 * portable header, so host tests (tests/win32_ux_policy.c) check the same
 * text the frontends show.
 */
#ifndef NP_ABOUT_H
#define NP_ABOUT_H
#include <stdio.h>
#include <string.h>
#include "np_version.h"

/* First line of every About: the product and its release version. */
static inline const char *np_about_head(void) {
  return "Nonpareil+ " NP_VERSION_NAME;
}

#define NP_WAND_CREDITS "HP-41 Wand constants from NIST (CODATA 2022, SP 811, DLMF). " \
  "Standard Atomic Weights 2024 and Abridged Standard Atomic Weights 2024 \302\251 CIAAW 2024. " \
  "Contains public sector information licensed under the Open Government Licence v3.0."

/* The Windows About body, under the name/version line. */
static inline size_t np_about_windows(char *buffer, size_t size) {
  return snprintf(buffer, size,
                  "%s\n\n"
                  "An emulator for pre-Saturn HP calculators.  Microcode-level calculator "
                  "simulator copyright 1995-2025 Eric "
                  "Smith and contributors.  Native Win32 frontend and faceplate skins by "
                  "Eric Rechlin, 2026.\n\n"
                  "HP-75C emulation adapted from Emu75 by J-F Garnier, copyright 2010-2026 "
                  "J-F Garnier.\n\n"
                  "Parts of the HP-41 support are adapted from V41 by Warren Furlow, "
                  "Christoph Gie\303\237elink and contributors.\n\n"
                  NP_WAND_CREDITS "\n\n"
                  "Code from Nonpareil: GPL version 3.  New code of Nonpareil+: GPL "
                  "version 2 or later.",
                  np_about_head());
}

/* The About message (first line np_about_head, then the credits, the
   frontend's own line when it has one, and the terms). */
static inline size_t np_about_text(char *buffer, size_t size,
                                   const char *frontend) {
  return snprintf(buffer, size,
                  "%s\n"
                  "Upstream emulator: Eric Smith and contributors\n"
                  "HP-75C: Emu75 by J-F Garnier\n"
                  "HP-41: parts adapted from V41 by Warren Furlow, Christoph Gie\303\237elink and contributors\n"
                  NP_WAND_CREDITS "\n"
                  "%s"
                  "Code from Nonpareil: GPL version 3. New code of Nonpareil+: GPL version 2 or later.\n"
                  "See COPYING and LICENSES for source and asset terms.",
                  np_about_head(), frontend && *frontend ? frontend : "");
}
#endif
