#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HP-41CV page swipes and debugger on an installed APK: Reset, ON and
2 ENTER 3 + by touch; a swipe from the calculator to the back faceplate and
on to the debugger; Pause, Home and resume, an in-place rotation, Step and
Run while paused; swipes back to the calculator.

Runs inside a byte-restore envelope (tools/android_envelope.py). Requires the
APK installed (never installs one) and exclusive use of the serial. Any
screen size: keys and the display come from the face's KML.
"""
import argparse, io, json, re, shlex, subprocess, tarfile, time, zipfile
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial', required=True)
p.add_argument('--output', type=Path, default=Path('build/android-ui'))
p.add_argument('--hierarchy-jar', type=Path, required=True, help='compiled org.nonpareil.test.FastDump helper')
a = p.parse_args(); a.output.mkdir(parents=True, exist_ok=True)
root = Path(__file__).resolve().parents[1]; pkg = 'org.nonpareil.plus'
adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', a.serial]
exec(compile((root/'tools/android_harness.py').read_text(), 'android_harness', 'exec'), globals())


def on_debugger():
    global cache
    cache = None
    return any('[DISASSEMBLY]' in n.get('text', '') for n in nodes())


def has(label):
    global cache
    cache = None
    return find(label) is not None


harness_open()
try:
    rotate(False, 'portrait')
    shell('am', 'start', '-W', '-n', pkg+'/.MainActivity'); app_started = True; wait_ready()
    choose('41cv'); skin('Auto (follow rotation)')  # the stock pair follows rotation: the rotation case below needs it
    # Running before a clean reset.
    menu('Show debugger')
    if has('Run'):
        click('Run')
    menu('Show calculator')
    menu('Soft reset...'); click('Reset'); time.sleep(.6)
    s = Skin('41cv'); hp41_on(s)
    hp41_keys(s, [8, '2', 13, '3', '+'])  # ← acknowledges MEMORY LOST, then 2 ENTER 3 +
    capture('41cv-arithmetic')
    swipe_display(s)
    capture('41cv-back')
    assert not has('Breakpoint') and not on_debugger(), 'The first swipe skipped the back faceplate'
    swipe_page()
    text = capture('41cv-debugger')
    assert '[RPN stack]' in text and '[DISASSEMBLY]' in text, 'Debugger report missing'
    assert re.search(r'\bX\s+5\.000000000e\+00', text), '2 ENTER 3 + did not produce X=5; see the captured report'
    click('Pause')
    assert has('Run'), 'Pause did not stop the simulation'
    capture('41cv-paused')
    shell('input', 'keyevent', 'KEYCODE_HOME'); time.sleep(.8)
    shell('am', 'start', '-W', '-n', pkg+'/.MainActivity'); wait_ready()
    assert has('Run'), 'Resume lost the paused debugger page'
    rotate(True, '41cv-rotated-paused')
    assert has('Run'), 'Rotation resumed paused execution'
    capture('41cv-rotated-paused')
    rotate(False, '41cv-portrait-paused')
    click('Step'); capture('41cv-step')
    assert has('Run'), 'Step resumed continuous execution'
    click('Run')
    swipe_page(False); swipe_page(False)
    capture('41cv-returned')
    assert not has('Breakpoint') and not on_debugger(), 'Swipes back did not return to the calculator'
    print('PASS HP-41CV arithmetic, calculator/back/debugger swipes, pause, home, resume, rotation, step, reverse navigation', flush=True)
    print('ALL ANDROID UI CHECKS PASS', flush=True)
except BaseException:
    try:
        shot('FAILURE')
    except Exception:
        pass
    raise
finally:
    harness_close()
