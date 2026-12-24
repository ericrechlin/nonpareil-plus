#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""No test may take over the user's mouse, keyboard or focus (the user's standing rule).

    check_no_input_hijack.py        list offenders; exit 1 on any not allowed below

Scans every script git tracks under tools/ and tests/ for the Windows calls that move
the real pointer, inject input or steal focus: SetCursorPos, SendInput, mouse_event,
keybd_event, SetForegroundWindow, BringWindowToTop, and the related SetActiveWindow,
SwitchToThisWindow, AttachThreadInput and SetKeyboardState (which share the user's
keyboard state), SendKeys, the cursor-position setters, pyautogui and xdotool.
Windows harnesses talk to the app only through messages posted to its own window
(PostMessage/SendMessage) and read results from the app or its frames.

ALLOWED lists the offenders known when the rule came in, each with its owner. It must
only shrink: an entry whose file no longer offends fails too, so it is removed when
the fix lands.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BANNED = re.compile(
    r'\b(SetCursorPos|SendInput|mouse_event|keybd_event|SetForegroundWindow|BringWindowToTop|'
    r'SetActiveWindow|SwitchToThisWindow|AttachThreadInput|SetKeyboardState|SendKeys|'
    r'pyautogui|xdotool)\b|Cursor\]::Position\s*=|Cursor\.Position\s*=')
SCRIPTS = ('.py', '.ps1', '.psm1', '.c', '.h', '.cs', '.js', '.cjs', '.mjs', '.ts', '.sh', '.bat', '.cmd',
           '.java', '.kt', '.ahk', '.vbs')
SELF = {'tools/check_no_input_hijack.py', 'tests/test_repo_policy.py'}

# Known offenders, 2026-11-16: (owner, what). Remove each line when its fix lands.
ALLOWED = {
}


def offenders(root=ROOT, files=None):
    """{path: [(line, text)]} for every banned call in tracked scripts."""
    if files is None:
        if (root / '.git').exists():
            files = subprocess.run(['git', '-C', str(root), 'ls-files', '--', 'tools', 'tests'],
                                   capture_output=True, text=True, check=True).stdout.splitlines()
        else:
            files = [p.relative_to(root).as_posix() for directory in ('tools', 'tests')
                     for p in (root / directory).rglob('*') if p.is_file()]
    found = {}
    for rel in files:
        if rel in SELF or not rel.endswith(SCRIPTS):
            continue
        try:
            text = (root / rel).read_text(encoding='utf-8', errors='replace')
        except OSError:
            continue
        for n, line in enumerate(text.splitlines(), 1):
            if BANNED.search(line):
                found.setdefault(rel, []).append((n, line.strip()[:120]))
    return found


def verdict(found, allowed=ALLOWED):
    """(failures, notes)."""
    failures, notes = [], []
    for rel, hits in sorted(found.items()):
        where = '; '.join(f'{n}: {t}' for n, t in hits[:3])
        if rel in allowed:
            notes.append(f'allowed until fixed ({allowed[rel][0]}): {rel}: {where}')
        else:
            failures.append(f'{rel} takes over the mouse, keyboard or focus: {where}. Talk to the app '
                            'through messages posted to its own window instead')
    for rel in sorted(set(allowed) - set(found)):
        failures.append(f'{rel} no longer offends: remove it from ALLOWED in tools/check_no_input_hijack.py')
    return failures, notes


def main():
    failures, notes = verdict(offenders())
    for n in notes:
        print('NOTE', n)
    for f in failures:
        print('FAIL', f)
    print(f'{"FAIL" if failures else "PASS"}: no input hijack outside {len(ALLOWED)} allowed file(s)')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
