# SPDX-License-Identifier: GPL-2.0-or-later
"""Answer a system "Application Not Responding" dialog of another app with Wait.

The rule (first in test_adaptive_face.py): on a busy emulator a system
app (Google Messages, Digital Wellbeing, System UI) can show an ANR dialog over
the calculator, and every later step then times out; the 0.15 release gate lost
a whole Android run to one. The dialog is answered with Wait, never by stopping
or disabling that app, and each answer is logged.

    from anr_wait import answer_anr_wait
    answer_anr_wait(shell, 'before instrumentation', dismissals)

shell(*args) runs `adb shell ARGS...` and returns its text output.
"""
import re
import time


def answer_anr_wait(shell, when, dismissals, dump='/sdcard/np-anr-wait.xml', attempts=3):
    for _ in range(attempts):
        focus = shell('dumpsys', 'window')
        current = next((l.strip() for l in focus.splitlines() if 'mCurrentFocus' in l), '')
        if 'Application Not Responding' not in current:
            return
        shell('uiautomator', 'dump', dump)
        xml = shell('cat', dump)
        shell('rm', '-f', dump)
        m = re.search(r'text="Wait"[^>]*bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', xml)
        if not m:
            raise AssertionError('ANR dialog without a Wait button: ' + current)
        x, y = (int(m.group(1)) + int(m.group(3))) // 2, (int(m.group(2)) + int(m.group(4))) // 2
        shell('input', 'tap', x, y)
        dismissals.append(f'{when}: {current} -> Wait at {x},{y}')
        print('ANR dismissed with Wait:', dismissals[-1], flush=True)
        time.sleep(2)
    raise AssertionError('ANR dialog persists after Wait')
