#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HP-41 configuration and debugger tools on an installed APK: module report,
an HP-IL module through the HP-41 Modules view, V41 ZIP export and import
through the system document picker, RAM blocks, instruction trace, and module
persistence after a restart.

Runs inside a byte-restore envelope (tools/android_envelope.py): every saved
state, preference and private file is put back and files the run created are
removed. Requires the APK installed (never installs one) and exclusive use of
the serial. Any screen size: keys are found through the face's KML.
"""
import argparse, io, json, re, shlex, subprocess, tarfile, time, zipfile
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial', required=True)
p.add_argument('--output', type=Path, default=Path('build/android-features'))
p.add_argument('--hierarchy-jar', type=Path, required=True, help='compiled org.nonpareil.test.FastDump helper')
a = p.parse_args(); a.output.mkdir(parents=True, exist_ok=True)
root = Path(__file__).resolve().parents[1]; pkg = 'org.nonpareil.plus'
adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', a.serial]
exec(compile((root/'tools/android_harness.py').read_text(), 'android_harness', 'exec'), globals())


def module_report(name):
    menu('HP-41 module information'); text = capture(name); click('Close'); return text


harness_open()
try:
    rotate(False, 'portrait')
    shell('am', 'start', '-W', '-n', pkg+'/.MainActivity'); app_started = True; wait_ready()
    choose('41cv'); power_on('41cv')
    text = module_report('installed-module-report')
    if 'HP-IL' not in text:
        # The HP-41 Modules view replaces the old "Load HP-41 module" dialog.
        # The 82160A is not among the Modules view's bundled choices (the core's
        # np_standard_modules), so it goes in through From file… with the
        # HPIL.MOD the app ships (build/all-calculators/modules).
        modules_view()
        port = modules_load_file(root/'build/all-calculators/modules/HPIL.MOD', 'HPIL-'+token+'.MOD')
        capture('modules-hpil-loaded'); click('Close')
        print('HP-IL loaded into port %d' % port, flush=True)
        assert 'HP-IL' in module_report('module-report-hpil')
    print('PASS HP-IL in a port through the HP-41 modules view (From file…)', flush=True)

    menu('Export V41 configuration'); text = capture('module-zip-picker'); assert 'Cannot export' not in text, text
    shell('input', 'keyevent', 'KEYCODE_BACK'); time.sleep(.8)
    raw = read_file('cache/export-v41.zip')
    with zipfile.ZipFile(io.BytesIO(raw)) as archive:
        assert 'calculator.lod' in archive.namelist()
        assert any(n.lower().endswith('.mod') for n in archive.namelist()), archive.namelist()
    (a.output/'export-v41-modules.zip').write_bytes(raw)
    print('PASS module-containing V41 ZIP export', flush=True)

    menu('HP-41 memory tools'); click('RAM blocks')
    text = capture('ram-blocks-hidden'); assert 'Status' in text and 'Hide empty registers' in text, text
    click('Hide empty registers'); text = capture('ram-blocks-all'); assert 'Status' in text
    assert (a.output/'ram-blocks-hidden.txt').read_text() != text
    click('Close')
    # Memory tools pause explicitly; resume so the trace contains instructions.
    menu('Show debugger'); cache = None
    if find('Run') is not None:
        click('Run')
    menu('Show calculator')
    menu('Instruction trace'); click('Start'); click('OK')
    # A sleeping Nut CPU emits no instruction trace until key input.
    s = Skin('41cv'); hp41_keys(s, ['2', 8]); time.sleep(1)
    menu('Instruction trace'); click('Stop / export')
    text = capture('trace-finished'); assert 'Trace finished' in text and 'EXPORT' in text.upper(), text
    assert re.search(r'Trace stopped \(([1-9][0-9]*) instructions', text), text
    click('Export'); capture('trace-export-picker'); shell('input', 'keyevent', 'KEYCODE_BACK'); time.sleep(.8)
    print('PASS RAM blocks toggle and running trace status/export', flush=True)

    # The system document picker, then module paths survive a restart.
    name = 'nonpareil-test-v41-'+token+'.zip'
    envelope_push(a.output/'export-v41-modules.zip', '/sdcard/Download/'+name)
    menu('Import V41 configuration'); saf_open(name)
    text = capture('v41-import-result'); assert 'Cannot import' not in text and 'IOException' not in text, text
    if find('OK') is not None:
        click('OK')
    assert 'HP-IL' in module_report('v41-imported-modules')
    shell('input', 'keyevent', 'KEYCODE_HOME'); time.sleep(1)
    shell('am', 'force-stop', pkg); shell('am', 'start', '-W', '-n', pkg+'/.MainActivity'); wait_ready()
    assert 'HP-IL' in module_report('v41-imported-modules-restarted')
    print('PASS V41 ZIP import and module persistence after restart', flush=True)
    print('ALL ANDROID FEATURES CHECKS PASS', flush=True)
except BaseException:
    try:
        shot('FAILURE')
    except Exception:
        pass
    raise
finally:
    harness_close()
