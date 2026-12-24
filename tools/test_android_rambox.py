#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""RAMBOX firmware startup, arithmetic and persistence on an installed APK.

Imports a V41 ZIP of the HP-41CV with the original RAMBOX MOD (and optionally
HEPAX) through the system document picker, lets the firmware start (it may ask
CLR RAMBOX? or TEST RAMBOX?, answered with ENTER), keys 2 ENTER 3 + by touch,
checks X = 5 in the native register report, then the module configuration and
X after a lifecycle save and a process restart. Pass the original RAMBOX MOD
(V41's WWRAMBOXI.MOD or WWRAMBOXII.MOD) and optionally HEPAX; the synthetic
np-rambox-test fixtures hold no firmware and cannot run this.

Runs inside a byte-restore envelope (tools/android_envelope.py). Requires the
APK installed (never installs one) and exclusive use of the serial. Any
screen size: keys come from the face's KML.
"""
import argparse, io, json, re, shlex, subprocess, tarfile, time, zipfile
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial', required=True)
p.add_argument('--output', type=Path, default=Path('build/android-rambox'))
p.add_argument('--hierarchy-jar', type=Path, required=True, help='compiled org.nonpareil.test.FastDump helper')
p.add_argument('--rambox', type=Path, required=True)
p.add_argument('--hepax', type=Path)
a = p.parse_args(); a.output.mkdir(parents=True, exist_ok=True)
root = Path(__file__).resolve().parents[1]; pkg = 'org.nonpareil.plus'
adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', a.serial]
exec(compile((root/'tools/android_harness.py').read_text(), 'android_harness', 'exec'), globals())

expected_titles = []
for module_path in [a.rambox]+([a.hepax] if a.hepax else []):
    data = module_path.read_bytes(); assert data[:5] in (b'MOD1\0', b'MOD2\0'), module_path
    title = data[5:55].split(b'\0', 1)[0].decode('latin1'); assert title
    expected_titles.append(title)
archive = a.output/('nonpareil-rambox-'+token+'.zip')
with zipfile.ZipFile(archive, 'w') as z:
    lod = '$MODULE NUT-CV\n$MODULE rambox\n'
    z.write(a.rambox, 'rambox.mod')
    if a.hepax:
        z.write(a.hepax, 'hepax.mod'); lod += '$MODULE hepax\n'
    z.writestr('calculator.lod', lod)


def modules(name):
    menu('HP-41 module information'); text = capture(name); click('Close')
    assert 'RAMBOX' in text.upper(), text
    if a.hepax:
        assert 'HEPAX' in text.upper(), text
    for title in expected_titles:
        assert title in text, (title, text)


def debugger_capture(name):
    """The register report with the core paused (the debugger page's own
    Pause), so the hierarchy snapshot sees a still report; resumed after."""
    global cache
    menu('Show debugger'); cache = None
    paused_here = find('Pause') is not None
    if paused_here:
        click('Pause')
    try:
        text = capture(name); assert find('Run') is not None, 'Expected a paused debugger'
        return text
    finally:
        if paused_here:
            click('Run')
        menu('Show calculator')


def lcd(text):
    section = text.split('[Coconut LCD]', 1)[1]

    def value(name):
        match = re.search(r'\b'+name+r'\[0\] = ([0-9a-fA-F]+)', section)
        assert match, section
        return int(match.group(1), 16)
    la, lb = value('a'), value('b')
    chars = []
    for i in range(12):
        shift = (11-i)*4; c = ((la >> shift) & 15) | (((lb >> shift) & 3) << 4)
        chars.append(chr(c+64 if c < 32 else c))
    return value('enable'), ''.join(chars)


harness_open()
try:
    rotate(False, 'portrait')
    envelope_push(archive, '/sdcard/Download/'+archive.name)
    shell('am', 'start', '-W', '-n', pkg+'/.MainActivity'); app_started = True; wait_ready()
    choose('41cv')
    menu('Import V41 configuration'); saf_open(archive.name)
    text = capture('import-result'); assert 'Cannot import' not in text and 'IOException' not in text, text
    if find('OK') is not None:
        click('OK')
    modules('modules-imported')
    s = Skin('41cv')
    for attempt in range(6):
        enabled, message = lcd(debugger_capture('startup-'+str(attempt)))
        print('LCD startup:', enabled, repr(message), flush=True)
        if enabled and message.replace(' ', '') not in ('CLRRAMBOX?', 'TESTRAMBOX?'):
            break
        if enabled:
            hp41_keys(s, [13])  # ENTER answers the firmware's question
        else:
            hp41_on(s)
        time.sleep(1)
    else:
        raise AssertionError('RAMBOX firmware startup did not finish')
    # ← acknowledges MEMORY LOST; the keyed entry is checked in raw X below.
    hp41_keys(s, [8, '2', 13, '3', '+']); time.sleep(1)
    text = debugger_capture('arithmetic')
    assert re.search(r'\bX\s+5\.000000000e\+00', text), text
    print('PASS original RAMBOX firmware startup and 2 ENTER 3 + = 5', flush=True)
    # HOME starts a synchronous atomic save in onPause; large banked module
    # snapshots can take over a second, so wait for it before killing.
    before = read_file('files/41cv.nst'); started = time.monotonic()
    shell('input', 'keyevent', 'KEYCODE_HOME')
    for attempt in range(60):
        data = read_file('files/41cv.nst')
        if data != before:
            names = [m.get('name') for m in ET.fromstring(data).findall('module')]
            if all(title in names for title in expected_titles):
                break
        time.sleep(.25)
    else:
        raise AssertionError('Lifecycle save did not publish the expected module configuration')
    print('Lifecycle save completed after %.2fs' % (time.monotonic()-started), flush=True)
    shell('am', 'force-stop', pkg); shell('am', 'start', '-W', '-n', pkg+'/.MainActivity'); wait_ready()
    modules('modules-restarted')
    text = debugger_capture('arithmetic-restarted')
    assert re.search(r'\bX\s+5\.000000000e\+00', text), text
    print('PASS RAMBOX module configuration and arithmetic state after process restart', flush=True)
    print('ALL ANDROID RAMBOX CHECKS PASS', flush=True)
except BaseException:
    try:
        shot('FAILURE')
    except Exception:
        pass
    raise
finally:
    harness_close()
