#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check that the Android emulator gate runs exactly the shared CTRL copy cases.

tests/fixtures/ctrl-copy-cases.txt rows marked "all" must equal, in order,
the copyCase(...) calls in tests/android/KeysCopyGateTest.java: name,
expected copy count and key event sequence. Since 0.15 neither
Win32 nor Android copies on Ctrl alone (Ctrl+C value, Ctrl+Shift+C text,
Ctrl+Alt+C image); Win32's host test (tests/win32_ctrl_copy.c) replays
tests/fixtures/win32-copy-cases.txt.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KEYS = {'CL': 'CtrlL', 'CR': 'CtrlR', 'KeyEvent.KEYCODE_C': 'C', 'KeyEvent.KEYCODE_V': 'V',
        'KeyEvent.KEYCODE_A': 'A', 'KeyEvent.KEYCODE_TAB': 'Tab', 'KeyEvent.KEYCODE_SHIFT_LEFT': 'ShiftL',
        'KeyEvent.KEYCODE_ALT_LEFT': 'AltL', 'KeyEvent.KEYCODE_ALT_RIGHT': 'AltR'}


def fixture(path):
    rows = []
    for line in path.read_text().splitlines():
        if line.startswith('#') or '|' not in line:
            continue
        platform, name, expected, events = [x.strip() for x in line.split('|')]
        rows.append((platform, name, int(expected), events.split()))
    return rows


def android(path):
    cases = []
    for m in re.finditer(r'copyCase\("([^"]+)",(\d+),[^,]+,new int\[\]\[\]\{(.*?)\}\);', path.read_text()):
        events = []
        for key, action, _meta, repeat in re.findall(r'\{([\w.]+),(DOWN|UP),([^,{}]+),(\d+)\}', m.group(3)):
            op = '-' if action == 'UP' else ('*' if int(repeat) else '+')
            events.append(KEYS[key] + op)
        cases.append((m.group(1), int(m.group(2)), events))
    return cases


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--fixture', type=Path, default=ROOT / 'tests/fixtures/ctrl-copy-cases.txt')
    p.add_argument('--java', type=Path, default=ROOT / 'tests/android/KeysCopyGateTest.java')
    a = p.parse_args()
    shared = [(n, e, ev) for plat, n, e, ev in fixture(a.fixture) if plat == 'all']
    found = android(a.java)
    for want, got in zip(shared, found):
        print(('OK  ' if want == got else 'DIFF') + f' {want[0]}: {want[1]} {" ".join(want[2])}'
              + ('' if want == got else f'\n     android: {got[1]} {" ".join(got[2])}'))
    if shared != found:
        print(f'FAIL: fixture has {len(shared)} shared cases, Android gate has {len(found)}')
        sys.exit(1)
    print(f'PASS: {len(shared)} shared CTRL copy cases match the Android gate')


if __name__ == '__main__':
    main()
