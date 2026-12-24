#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""One batched Android run for the 0.14 faces on an
exclusively assigned emulator.

    run_faces_batch.py --serial emulator-5580 --artifacts DIR --output DIR \
        --face-test build/native-small/np-face-test --calculators build/all-calculators

DIR (artifacts) holds app-debug.apk, hierarchy.jar, adaptive_face_test.apk,
card_band_test.apk and card_band_shots.apk.

Envelope: records whether org.nonpareil.plus is installed and the
rotation settings. If the app is installed, its APK and files/shared_prefs are
backed up and byte-restored at the end; if not, it is uninstalled completely.
A Google Messages "Application Not Responding" dialog is answered with Wait
only, and each dismissal is logged. No other package is touched.

Steps, stopping at the first failure (the envelope is always restored):
  1. hp01      tools/test_android_hp01.py: the HP-01 with the smoothed display
  2. cardband  tests/android/test_card_band_gate.py: the HP-65 card band in
               the new card window, stock and landscape
  3. adaptive  tests/android/test_adaptive_face.py: the seven adaptive skins
               under their new names
"""
import argparse, hashlib, io, json, pathlib, re, subprocess, sys, tarfile, time
p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument('--serial', required=True)
p.add_argument('--artifacts', type=pathlib.Path, required=True)
p.add_argument('--output', type=pathlib.Path, required=True)
p.add_argument('--face-test', type=pathlib.Path, required=True)
p.add_argument('--calculators', type=pathlib.Path, required=True)
p.add_argument('--only', nargs='+', choices=['hp01', 'cardband', 'adaptive'])
p.add_argument('--startup-seconds', type=int, default=600,
               help='first launch: time allowed for "Preparing calculators" (default 600)')
a = p.parse_args()
A = a.artifacts
need = ['app-debug.apk', 'hierarchy.jar', 'adaptive_face_test.apk', 'card_band_test.apk',
        'card_band_shots.apk']
missing = [n for n in need if not (A / n).is_file()]
assert not missing, f'build these before touching the device: {missing}'
a.output.mkdir(parents=True, exist_ok=True)
adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', a.serial]
pkg = 'org.nonpareil.plus'
log = open(a.output / 'run.log', 'a')


def say(msg):
    print(msg, flush=True)
    log.write(msg + '\n')
    log.flush()


def run(*args, binary=False, timeout=120):
    return subprocess.check_output(adb + list(map(str, args)), text=not binary, timeout=timeout)


def shell(*args):
    return run('shell', *args)


def installed(name):
    return any(l.strip() == 'package:' + name for l in shell('pm', 'list', 'packages', name).splitlines())


def inventory(data):
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        return {m.name: tar.extractfile(m).read() for m in tar.getmembers() if m.isfile()}


dismissals = []


def answer_anr_wait(when):
    for _ in range(3):
        current = next((l.strip() for l in shell('dumpsys', 'window').splitlines() if 'mCurrentFocus' in l), '')
        if 'Application Not Responding' not in current:
            return
        shell('uiautomator', 'dump', '/sdcard/np-faces-anr.xml')
        xml = shell('cat', '/sdcard/np-faces-anr.xml')
        shell('rm', '-f', '/sdcard/np-faces-anr.xml')
        m = re.search(r'text="Wait"[^>]*bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', xml)
        assert m, 'ANR dialog without a Wait button: ' + current
        x, y = (int(m[1]) + int(m[3])) // 2, (int(m[2]) + int(m[4])) // 2
        shell('input', 'tap', x, y)
        dismissals.append(f'{when}: {current} -> Wait at {x},{y}')
        say('ANR dismissed with Wait: ' + dismissals[-1])
        time.sleep(2)
    raise AssertionError('ANR dialog persists after Wait')


present = installed(pkg)
rotation = {k: shell('settings', 'get', 'system', k).strip() for k in ('accelerometer_rotation', 'user_rotation')}
(a.output / 'device-before.json').write_text(json.dumps({'app_present': present, 'rotation': rotation}, indent=1))
original = backup = None
if present:
    shell('am', 'force-stop', pkg)
    original = a.output / 'original.apk'
    run('pull', shell('pm', 'path', pkg).strip().split('package:', 1)[1], original)
    backup = run('exec-out', 'run-as', pkg, 'tar', '-cf', '-', 'files', 'shared_prefs', binary=True)
    (a.output / 'data.tar').write_bytes(backup)
apk = A / 'app-debug.apk'
(a.output / 'tested-apk-sha256.txt').write_text(hashlib.sha256(apk.read_bytes()).hexdigest() + '\n')
O = a.output
steps = [
    ('hp01', ['python3', 'tools/test_android_hp01.py', '--serial', a.serial, '--output', O / 'hp01',
              '--hierarchy-jar', A / 'hierarchy.jar']),
    ('cardband', ['python3', 'tests/android/test_card_band_gate.py', '--serial', a.serial,
                  '--shots-apk', A / 'card_band_shots.apk', '--shots', O / 'cardband-shots', '--apk', apk,
                  '--test-apk', A / 'card_band_test.apk', '--output', O / 'cardband']),
    ('adaptive', ['python3', 'tests/android/test_adaptive_face.py', '--serial', a.serial, '--apk', apk,
                  '--test-apk', A / 'adaptive_face_test.apk', '--face-test', a.face_test,
                  '--calculators', a.calculators, '--output', O / 'adaptive']),
]
results = {}
try:
    run('install', '-r', '-d', apk, timeout=300)
    on_device = run('exec-out', 'cat', shell('pm', 'path', pkg).strip().split('package:', 1)[1], binary=True, timeout=120)
    assert on_device == apk.read_bytes(), 'Installed APK mismatch'
    # Warm-up: the first launch unpacks the calculators. Let it finish once,
    # as a user's first start would, so no harness starts mid-preparation.
    shell('am', 'start', '-W', '-n', pkg + '/.MainActivity')
    deadline = time.monotonic() + a.startup_seconds
    while True:
        answer_anr_wait('first launch')
        shell('uiautomator', 'dump', '/sdcard/np-faces-ui.xml')
        ui = shell('cat', '/sdcard/np-faces-ui.xml')
        if 'Preparing calculators' not in ui and 'Nonpareil' in ui:
            break
        assert time.monotonic() < deadline, 'first launch did not finish preparing'
        time.sleep(5)
    time.sleep(3)
    shell('uiautomator', 'dump', '/sdcard/np-faces-ui.xml')
    ui = shell('cat', '/sdcard/np-faces-ui.xml')
    shell('rm', '-f', '/sdcard/np-faces-ui.xml')
    (O / 'first-launch.png').write_bytes(run('exec-out', 'screencap', '-p', binary=True))
    titles = re.findall(r'text="(Nonpareil[^"]*)"', ui)
    say(f'first launch ready: {titles}')
    assert 'Cannot restore state' not in ui, 'first launch shows "Cannot restore state"'
    shell('am', 'force-stop', pkg)
    for name, command in steps:
        if a.only and name not in a.only:
            continue
        answer_anr_wait('before ' + name)
        say(f'== {name}: ' + ' '.join(map(str, command)))
        with open(O / f'{name}.log', 'w') as out:
            code = subprocess.run(list(map(str, command)), stdout=out, stderr=subprocess.STDOUT, timeout=5400).returncode
        results[name] = code
        say(f'== {name}: exit {code}')
        if code:
            say(f'STOP: {name} failed; see {name}.log')
            break
finally:
    shell('am', 'force-stop', pkg)
    for k, v in rotation.items():
        shell('settings', 'delete', 'system', k) if v == 'null' else shell('settings', 'put', 'system', k, v)
    if present:
        run('install', '-r', '-d', original, timeout=300)
        shell('run-as', pkg, 'rm', '-rf', 'files', 'shared_prefs')
        subprocess.run(adb + ['shell', f'run-as {pkg} tar -xf -'], input=backup, check=True, timeout=120)
        restored = run('exec-out', 'run-as', pkg, 'tar', '-cf', '-', 'files', 'shared_prefs', binary=True, timeout=120)
        assert inventory(restored) == inventory(backup), 'App data restoration mismatch'
        current = run('exec-out', 'cat', shell('pm', 'path', pkg).strip().split('package:', 1)[1], binary=True, timeout=120)
        assert current == original.read_bytes(), 'APK restoration mismatch'
        say('Original APK and data restored and byte-verified; rotation restored.')
    else:
        if installed(pkg):
            run('uninstall', pkg, timeout=120)
        assert not installed(pkg), 'App still installed after uninstall'
        say(f'{pkg} was not installed before: uninstalled completely; rotation restored.')
    (O / 'anr-dismissals.txt').write_text('\n'.join(dismissals) + '\n')
    after = {k: shell('settings', 'get', 'system', k).strip() for k in rotation}
    (O / 'device-after.json').write_text(json.dumps({'app_present': installed(pkg), 'rotation': after}, indent=1))
    (O / 'results.json').write_text(json.dumps(results, indent=1))
    assert after == rotation, f'rotation not restored: {after} vs {rotation}'
ok = results and all(v == 0 for v in results.values()) and len(results) == len(a.only or steps)
say('ALL FACE BATCH STEPS PASS' if ok else f'BATCH INCOMPLETE OR FAILED: {results}')
sys.exit(0 if ok else 1)
