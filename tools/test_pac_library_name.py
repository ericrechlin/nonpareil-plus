#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the card library name and its platform-specific capitalization:
the Win32 Tools menu and window title, the
web panel heading, the Android menu item and its dialog title."""
import pathlib, re, sys

root = pathlib.Path(__file__).resolve().parent.parent
uses = {
    'native/win32_ux.h': [r'\{"&Card Library\.\.\.", "Card Library",'],
    # the panel is titled by its toolbar button
    'web/index.html': [r'data-tab="cards"[^>]*aria-label="Card library"'],
    # Android's menu is one table shared by the drawer and the overflow popup.
    'android/app/src/main/java/org/nonpareil/plus/MainActivity.java': [r'\{G_CARDS,42,"Card library"\}'],
    'android/app/src/main/java/org/nonpareil/plus/CardLibrary.java': [r'setTitle\("Card library · "'],
}
old = re.compile(r'Application (?:Pac )?Library|Application-pac', re.I)
failures = []
for rel, patterns in uses.items():
    text = (root / rel).read_text(encoding='utf-8')
    for pattern in patterns:
        if not re.search(pattern, text): failures.append(f'{rel}: missing {pattern}')
    for m in old.finditer(text):
        line = text.count('\n', 0, m.start()) + 1
        failures.append(f'{rel}:{line}: old name {m.group(0)!r}')
for f in failures: print('FAIL', f)
if failures: sys.exit(1)
print('PASS "Card Library" on Windows and "Card library" on the web and Android')
