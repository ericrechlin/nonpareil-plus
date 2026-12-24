#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HP-82143A printer mode on an installed APK: the module through the HP-41
Modules view, MAN/NORM/TRACE selection, and the mode kept after a restart.

Since 0.14 the menu offers "82143A printer mode" only with the
printer module plugged in (as Win32's menu_capable), so the harness first
checks the entry is absent, removes HP-IL if present (its ROM pages conflict
with the printer's), and plugs the 82143A into a free port.

Runs inside a byte-restore envelope (tools/android_envelope.py). Requires the
APK installed (never installs one) and exclusive use of the serial.
"""
import argparse, io, json, re, shlex, subprocess, tarfile, time, zipfile
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial', required=True)
p.add_argument('--output', type=Path, default=Path('build/android-printer'))
p.add_argument('--hierarchy-jar', type=Path, required=True, help='compiled org.nonpareil.test.FastDump helper')
a = p.parse_args(); a.output.mkdir(parents=True, exist_ok=True)
root = Path(__file__).resolve().parents[1]; pkg = 'org.nonpareil.plus'
adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', a.serial]
exec(compile((root/'tools/android_harness.py').read_text(), 'android_harness', 'exec'), globals())

MODES = ['Manual (MAN)', 'Normal (NORM)', 'Trace (TRACE)']
harness_open()
try:
    rotate(False, 'portrait')
    shell('am', 'start', '-W', '-n', pkg+'/.MainActivity'); app_started = True; wait_ready()
    choose('41cv'); power_on('41cv')
    modules_view(); ports = module_ports(); capture('modules-before')
    if not any('82143A' in label for label in ports.values()):
        click('Close')
        entries = all_menu()
        assert '82143A printer mode' not in entries, 'Printer mode offered without the printer module'
        print('PASS no "82143A printer mode" entry without the printer module', flush=True)
        modules_view()
        for port, label in module_ports().items():
            if 'HP-IL' in label:
                modules_remove(port)
        modules_load_any('82143A')
        capture('modules-printer-loaded')
    click('Close')
    assert '82143A printer mode' in all_menu(), 'Printer mode not offered with the printer module'
    for label in MODES:
        menu('82143A printer mode'); click(label)
        menu('82143A printer mode')
        assert any(n.get('text') == label and n.get('checked') == 'true' for n in nodes()), label
        capture('printer-mode-'+label.split()[0].lower()); click('Cancel')
    shell('input', 'keyevent', 'KEYCODE_HOME'); time.sleep(1)
    shell('am', 'force-stop', pkg); shell('am', 'start', '-W', '-n', pkg+'/.MainActivity'); wait_ready()
    menu('82143A printer mode')
    assert any(n.get('text') == 'Trace (TRACE)' and n.get('checked') == 'true' for n in nodes())
    capture('printer-mode-restored'); click('Cancel')
    print('PASS Android MAN/NORM/TRACE selection and state restoration', flush=True)
    print('ALL ANDROID PRINTER CHECKS PASS', flush=True)
except BaseException:
    try:
        shot('FAILURE')
    except Exception:
        pass
    raise
finally:
    harness_close()
