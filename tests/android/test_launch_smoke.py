#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Cold-launch smoke test on an exclusively assigned emulator; restores APK, data and rotation as the other
gate scripts do (test_release_candidate.py).

Added after the 0.19 gate found that the release APK crashed at launch on Android 15 (applySystemBars() ran
before the window had a content view) and that opening the menu crashed (prepareMenu() looked up the menu item
that had been removed). Every instrumentation test failed with "Process crashed" and the cause was only in logcat.
This test says it first, in one place:

  * a cold start (am force-stop, am start -W): the process stays alive, MainActivity has the focus, and the crash
    log has no FATAL EXCEPTION of the app;
  * the same after a rotation to landscape and back (the Activity is recreated, so onCreate runs with a saved state);
  * the same after opening the menu drawer and closing it (prepareMenu runs);
  * the status and navigation bars are dark at each of those moments: the corner pixels of a
    screencap, where the app's own dark chrome is expected (full screen is off for the test: the preference is
    cleared with the rest of the app data, and restored afterwards).
"""
import argparse, hashlib, io, json, pathlib, re, subprocess, tarfile, time

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial', required=True)
p.add_argument('--apk', type=pathlib.Path, required=True)
p.add_argument('--output', type=pathlib.Path, required=True)
a = p.parse_args()
assert a.apk.is_file(), 'Build the app APK before device changes'
a.output.mkdir(parents=True, exist_ok=True)
adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', a.serial]
pkg = 'org.nonpareil.plus'
DARK = 90      # the bars are (35,35,35); the light system bars are above 180


def run(*args, binary=False, timeout=60):
    return subprocess.check_output(adb + list(map(str, args)), text=not binary, timeout=timeout)


def shell(*args):
    return run('shell', *args)


def inventory(data):
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        return {m.name: tar.extractfile(m).read() for m in tar.getmembers() if m.isfile()}


def has(d):
    # One string: adb shell joins its arguments unquoted, and the remote shell would split the && itself.
    return shell(f"run-as {pkg} sh -c 'test -d {d} && echo yes; true'").strip() == 'yes'


def focus():
    return next((l.strip() for l in shell('dumpsys', 'window').splitlines() if 'mCurrentFocus' in l), '')


def crashes():
    return [l for l in run('logcat', '-d', '-b', 'crash').splitlines() if 'FATAL EXCEPTION' in l]


def wait_focus(what):
    until = time.time() + 20
    while time.time() < until:
        if pkg + '/' + pkg + '.MainActivity' in focus():
            return
        time.sleep(0.5)
    raise AssertionError(f'{what}: MainActivity does not have the focus: {focus()}; crashes: {crashes()}')


def settle(what, seconds=3):
    time.sleep(seconds)
    assert not crashes(), f'{what}: the app crashed:\n' + run('logcat', '-d', '-b', 'crash', timeout=60)[-3000:]
    wait_focus(what)
    assert shell('pidof', pkg).strip(), f'{what}: the app process is gone'


def bars_dark(what):
    from PIL import Image
    png = run('exec-out', 'screencap', '-p', binary=True, timeout=60)
    (a.output / (re.sub(r'\W+', '-', what) + '.png')).write_bytes(png)
    im = Image.open(io.BytesIO(png)).convert('RGB')
    w, h = im.size
    # Left of the status bar's clock and the corners of the navigation bar: nothing of the app's own
    # drawing, only the bars (the drawer scrim darkens the status bar further, never lightens it).
    spots = {'status-left': (w // 2, 4), 'nav-left': (4, h - 4), 'nav-right': (w - 4, h - 4)}
    values = {k: im.getpixel(v) for k, v in spots.items()}
    bad = {k: v for k, v in values.items() if max(v) > DARK}
    assert not bad, f'{what}: light system bars {bad} (want dark status and navigation bars)'
    return values


rotation = {k: shell('settings', 'get', 'system', k).strip() for k in ('accelerometer_rotation', 'user_rotation')}
(a.output / 'rotation.json').write_text(json.dumps(rotation))
shell('am', 'force-stop', pkg)
original = a.output / 'original.apk'
run('pull', shell('pm', 'path', pkg).strip().split('package:', 1)[1], original)
# An app that has not run has neither folder: then there is nothing to restore but the removal of what the test makes.
have = [d for d in ('files', 'shared_prefs') if has(d)]
backup = run('exec-out', 'run-as', pkg, 'tar', '-cf', '-', *have, binary=True) if have else b''
(a.output / 'data.tar').write_bytes(backup)
results = {}
try:
    run('install', '-r', '-d', a.apk)
    installed = run('exec-out', 'cat', shell('pm', 'path', pkg).strip().split('package:', 1)[1], binary=True)
    assert hashlib.sha256(installed).digest() == hashlib.sha256(a.apk.read_bytes()).digest(), 'Installed APK hash mismatch'
    shell('run-as', pkg, 'rm', '-rf', 'files', 'shared_prefs')      # a clean first start; the original data comes back below
    shell('settings', 'put', 'system', 'accelerometer_rotation', '0')
    shell('settings', 'put', 'system', 'user_rotation', '0')
    run('logcat', '-b', 'all', '-c')
    out = shell('am', 'start', '-W', '-n', f'{pkg}/.MainActivity')
    assert 'Status: ok' in out, out
    settle('cold start', 8)       # the first start copies the packaged calculators
    results['cold start'] = bars_dark('cold start')
    shell('settings', 'put', 'system', 'user_rotation', '1')
    settle('landscape')
    results['landscape'] = bars_dark('landscape')
    shell('settings', 'put', 'system', 'user_rotation', '0')
    settle('portrait again')
    results['portrait again'] = bars_dark('portrait again')
    # The menu button is the three dots at the upper left of the face; the drawer lists "Choose calculator…".
    size = re.search(r'(\d+)x(\d+)', shell('wm', 'size')).groups()
    w, h = int(size[0]), int(size[1])
    shell('input', 'tap', str(int(w * 0.058)), str(int(h * 0.073)))
    time.sleep(2)
    shell('uiautomator', 'dump', '/sdcard/np-smoke.xml')
    xml = shell('cat', '/sdcard/np-smoke.xml')
    shell('rm', '-f', '/sdcard/np-smoke.xml')
    assert not crashes(), 'the menu crashed:\n' + run('logcat', '-d', '-b', 'crash')[-3000:]
    assert 'Choose calculator…' in xml, 'the menu drawer did not open (no "Choose calculator…")'
    shell('input', 'keyevent', 'KEYCODE_BACK')
    settle('after the menu', 2)
    results['after the menu'] = bars_dark('after the menu')
    (a.output / 'summary.json').write_text(json.dumps({'passed': True, 'apk_sha256': hashlib.sha256(a.apk.read_bytes()).hexdigest(),
                                                       'bars': results}, indent=2) + '\n')
    print('LAUNCH SMOKE PASS', json.dumps(results))
finally:
    shell('am', 'force-stop', pkg)
    run('install', '-r', '-d', original)
    shell('run-as', pkg, 'rm', '-rf', 'files', 'shared_prefs')
    if backup:
        subprocess.run(adb + ['shell', f'run-as {pkg} tar -xf -'], input=backup, check=True, timeout=60)
    for k, v in rotation.items():
        shell('settings', 'delete', 'system', k) if v == 'null' else shell('settings', 'put', 'system', k, v)
    if backup:
        restored = run('exec-out', 'run-as', pkg, 'tar', '-cf', '-', *have, binary=True)
        assert inventory(restored) == inventory(backup), 'App data restoration mismatch'
    else:
        assert not [d for d in ('files', 'shared_prefs') if has(d)], 'the test left app data behind'
