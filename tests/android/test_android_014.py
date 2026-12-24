#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""0.14 Android items (1, 21, 22, 23, 24, 27) on an exclusively
assigned emulator.

Records whether org.nonpareil.plus is installed. If it is, its APK and
files/shared_prefs are backed up and byte-restored afterwards; if it is not,
it is uninstalled completely at the end. Rotation settings are restored. No
other package is touched. Screenshots from the instrumentation
(cache/android-014/*.png) are copied to OUTPUT/screenshots.

    test_android_014.py [--serial S] --apk APP.apk --test-apk TEST.apk --output DIR

--serial defaults to emulator-5582; any emulator serial works.
"""
import argparse, hashlib, io, json, pathlib, subprocess, tarfile, time
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial', default='emulator-5582',
               help='adb serial of the emulator to use (the 0.16 gate passes emulator-5580)')
p.add_argument('--apk', type=pathlib.Path, required=True)
p.add_argument('--test-apk', type=pathlib.Path, required=True)
p.add_argument('--output', type=pathlib.Path, required=True)
p.add_argument('--instrument-timeout', type=int, default=3600)
p.add_argument('--warmup-timeout', type=int, default=900, help='seconds allowed for the first launch to prepare assets')
# Another gate inside the same restore envelope (e.g. the existing
# ModuleConfigGateTest, whose own driver needs the app already installed).
p.add_argument('--instrumentation', default='org.nonpareil.android014tests/org.nonpareil.plus.Android014Test')
p.add_argument('--expect', default='ALL ANDROID 0.14 CHECKS PASS')
p.add_argument('--shots', default='cache/android-014')
p.add_argument('--phase', default=None, help='instrumentation argument phase (e.g. keymap)')
p.add_argument('--arg', action='append', default=[], metavar='KEY=VALUE', help='extra instrumentation argument (repeatable), e.g. catalogSides=869')
a = p.parse_args()
assert a.apk.is_file() and a.test_apk.is_file(), 'Build app/test APKs before device changes'
a.output.mkdir(parents=True, exist_ok=True)
adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', a.serial]
pkg, testpkg = 'org.nonpareil.plus', a.instrumentation.split('/', 1)[0]


def run(*args, binary=False, timeout=60):
    return subprocess.check_output(adb + list(map(str, args)), text=not binary, timeout=timeout)


def shell(*args):
    return run('shell', *args)


def installed(name):
    return any(line.strip() == 'package:' + name for line in shell('pm', 'list', 'packages', name).splitlines())


def inventory(data):
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        return {m.name: tar.extractfile(m).read() for m in tar.getmembers() if m.isfile()}


assert not installed(testpkg), 'Preserve existing test package'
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
(a.output / 'tested-apk-sha256.txt').write_text(hashlib.sha256(a.apk.read_bytes()).hexdigest() + '\n')
result = ''
dismissals = []


def answer_anr_wait(when):
    """A system "Application Not Responding" dialog of another
    app (Google Messages on this AVD) is answered with Wait, never by stopping
    or disabling that app. Each dismissal is logged."""
    import re, time
    for _ in range(8):
        focus = shell('dumpsys', 'window')
        current = next((l.strip() for l in focus.splitlines() if 'mCurrentFocus' in l), '')
        if 'Application Not Responding' not in current:
            return
        # uiautomator itself can be killed while the system is this busy: no
        # dump this round means try again shortly, not a failed run.
        dumped = subprocess.run(adb + ['shell', 'uiautomator dump /sdcard/np-014-anr.xml && cat /sdcard/np-014-anr.xml'],
                                capture_output=True, text=True, timeout=120)
        subprocess.run(adb + ['shell', 'rm', '-f', '/sdcard/np-014-anr.xml'], capture_output=True, timeout=60)
        xml = dumped.stdout if dumped.returncode == 0 else ''
        if 'text="Wait"' not in xml:
            print(f'ANR dialog ({when}): window dump unavailable, retrying', flush=True)
            time.sleep(5)
            continue
        m = re.search(r'text="Wait"[^>]*bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"', xml)
        assert m, 'ANR dialog without a Wait button: ' + current
        x, y = (int(m.group(1)) + int(m.group(3))) // 2, (int(m.group(2)) + int(m.group(4))) // 2
        shell('input', 'tap', x, y)
        dismissals.append(f'{when}: {current} -> Wait at {x},{y}')
        print('ANR dismissed with Wait:', dismissals[-1], flush=True)
        time.sleep(2)
    raise AssertionError('ANR dialog persists after Wait')


try:
    run('install', '-r', '-d', a.apk, timeout=300)
    run('install', a.test_apk, timeout=300)
    on_device = run('exec-out', 'cat', shell('pm', 'path', pkg).strip().split('package:', 1)[1], binary=True, timeout=120)
    assert hashlib.sha256(on_device).digest() == hashlib.sha256(a.apk.read_bytes()).digest(), 'Installed APK hash mismatch'
    # First launch copies the calculator assets; under heavy host load that
    # can outlast the tests' 30 s startup wait. Launch once and wait for it
    # (inside the envelope: the app's data is restored or removed below).
    import time
    shell('am', 'start', '-W', '-n', pkg + '/.MainActivity')
    deadline = time.time() + a.warmup_timeout
    while time.time() < deadline:
        answer_anr_wait('during first launch')
        done = subprocess.run(adb + ['shell', f'run-as {pkg} grep -q assets/update shared_prefs/MainActivity.xml && echo ready'],
                              capture_output=True, text=True, timeout=60).stdout
        if 'ready' in done:
            break
        time.sleep(5)
    else:
        raise AssertionError('first launch did not finish preparing calculators')
    time.sleep(5)
    print(f'First launch prepared the calculators in {a.warmup_timeout - (deadline - time.time()):.0f} s.', flush=True)
    shell('am', 'force-stop', pkg)
    answer_anr_wait('before instrumentation')
    result = run('shell', 'am', 'instrument', '-w', *(['-e', 'phase', a.phase] if a.phase else []),
                 *[x for kv in a.arg for x in ('-e', *kv.split('=', 1))], a.instrumentation,
                 timeout=a.instrument_timeout)
    (a.output / 'instrumentation.txt').write_text(result)
    print(result, flush=True)
    (a.output / 'screenshots').mkdir(exist_ok=True)
    # A test or phase that takes no screenshots leaves no folder to copy.
    if run('shell', f'run-as {pkg} ls {a.shots} 2>/dev/null; true').strip():
        shots = run('exec-out', 'run-as', pkg, 'tar', '-cf', '-', a.shots, binary=True, timeout=120)
        for name, data in inventory(shots).items():
            (a.output / 'screenshots' / pathlib.Path(name).name).write_bytes(data)
    else:
        print('No screenshots to copy.')
    assert a.expect in result, result
finally:
    shell('am', 'force-stop', pkg)
    if installed(testpkg):
        run('uninstall', testpkg)
    for k, v in rotation.items():
        shell('settings', 'delete', 'system', k) if v == 'null' else shell('settings', 'put', 'system', k, v)
    if present:
        run('install', '-r', '-d', original, timeout=300)
        shell('run-as', pkg, 'rm', '-rf', 'files', 'shared_prefs', a.shots)
        subprocess.run(adb + ['shell', f'run-as {pkg} tar -xf -'], input=backup, check=True, timeout=120)
        restored = run('exec-out', 'run-as', pkg, 'tar', '-cf', '-', 'files', 'shared_prefs', binary=True, timeout=120)
        assert inventory(restored) == inventory(backup), 'App data restoration mismatch'
        current = run('exec-out', 'cat', shell('pm', 'path', pkg).strip().split('package:', 1)[1], binary=True, timeout=120)
        assert current == original.read_bytes(), 'APK restoration mismatch'
        print('Original APK and data restored and byte-verified; rotation restored.', flush=True)
    else:
        if installed(pkg):
            run('uninstall', pkg, timeout=120)
        assert not installed(pkg), 'App still installed after uninstall'
        print(f'{pkg} was not installed before: uninstalled completely; rotation restored.', flush=True)
    (a.output / 'anr-dismissals.txt').write_text('\n'.join(dismissals) + '\n')
    after = {k: shell('settings', 'get', 'system', k).strip() for k in rotation}
    (a.output / 'device-after.json').write_text(json.dumps({'app_present': installed(pkg), 'rotation': after}, indent=1))
    assert after == rotation, f'rotation not restored: {after} vs {rotation}'

print('PASS', a.expect, '; screenshots in', a.output / 'screenshots', flush=True)
