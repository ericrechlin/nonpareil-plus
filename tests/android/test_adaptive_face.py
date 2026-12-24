#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Adaptive Voyager faces on an exclusively assigned emulator (M5
for the 15C, then all seven skins of the family in one batched run).

Records whether org.nonpareil.plus is installed. If it is, its APK and
files/shared_prefs are backed up and byte-restored afterwards; if it is not,
it is uninstalled completely at the end. Rotation settings are restored. No
other package is touched. The device frames are compared with the native
renderer at the same sizes (np-face-test render-one): a frame named
"<model>_<orientation>-off-WxH.bgra" against <calculators>/<model>-adaptive.

    test_adaptive_face.py --serial S --apk APP.apk --test-apk TEST.apk \
        --face-test build/native/np-face-test \
        --calculators build/all-calculators --output DIR
"""
import argparse, hashlib, io, json, pathlib, re, subprocess, sys, tarfile, tempfile
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import anr_wait  # noqa: E402

# Faces switched ON by default: their device frames show a running display.
RUNNING = {'10', '65', '67', '01', '41c', '41cv', '41cx', '31e', '32e', '33e', '33c', '34c', '37e', '38e', '38c',
           '19c', '21', '22', '25', '25c', '27', '29c', '35', '35-early', '45', '45-early', '55', '70', '80',
           '91', '92', '97'}
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial', required=True)
p.add_argument('--apk', type=pathlib.Path, required=True)
p.add_argument('--test-apk', type=pathlib.Path, required=True)
p.add_argument('--face-test', type=pathlib.Path, required=True)
p.add_argument('--calculators', type=pathlib.Path, required=True)
p.add_argument('--output', type=pathlib.Path, required=True)
p.add_argument('--instrument-timeout', type=int, default=3600)
p.add_argument('--startup-seconds', type=int, help='calculator startup wait in seconds (instrumentation argument startup_seconds; default: the test default, 300)')
a = p.parse_args()
assert a.apk.is_file() and a.test_apk.is_file(), 'Build app/test APKs before device changes'
a.output.mkdir(parents=True, exist_ok=True)
adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', a.serial]
pkg, testpkg = 'org.nonpareil.plus', 'org.nonpareil.adaptivetests'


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
    """Answer another app's system ANR dialog with Wait (tests/android/anr_wait.py)."""
    anr_wait.answer_anr_wait(shell, when, dismissals, dump='/sdcard/np-adaptive-anr.xml')


try:
    run('install', '-r', '-d', a.apk, timeout=300)
    run('install', a.test_apk, timeout=300)
    on_device = run('exec-out', 'cat', shell('pm', 'path', pkg).strip().split('package:', 1)[1], binary=True, timeout=120)
    assert hashlib.sha256(on_device).digest() == hashlib.sha256(a.apk.read_bytes()).digest(), 'Installed APK hash mismatch'
    answer_anr_wait('before instrumentation')
    result = run('shell', 'am', 'instrument', '-w',
                 *(['-e', 'startup_seconds', str(a.startup_seconds)] if a.startup_seconds else []),
                 testpkg + '/org.nonpareil.plus.AdaptiveFaceTest',
                 timeout=a.instrument_timeout)
    (a.output / 'instrumentation.txt').write_text(result)
    print(result, flush=True)
    frames = run('exec-out', 'run-as', pkg, 'tar', '-cf', '-', 'cache/adaptive-face', binary=True, timeout=120)
    (a.output / 'adaptive-face.tar').write_bytes(frames)
    assert 'ALL ADAPTIVE FACE CHECKS PASS' in result, result
finally:
    shell('am', 'force-stop', pkg)
    if installed(testpkg):
        run('uninstall', testpkg)
    for k, v in rotation.items():
        shell('settings', 'delete', 'system', k) if v == 'null' else shell('settings', 'put', 'system', k, v)
    if present:
        run('install', '-r', '-d', original, timeout=300)
        shell('run-as', pkg, 'rm', '-rf', 'files', 'shared_prefs', 'cache/adaptive-face')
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

# Host side: every dumped frame equals the native renderer at its size.
lines = []
with tarfile.open(a.output / 'adaptive-face.tar') as tar, tempfile.TemporaryDirectory() as tmp:
    for member in tar.getmembers():
        name = pathlib.Path(member.name).name
        if not name.endswith('.bgra'):
            continue
        device = tar.extractfile(member).read()
        w, h = map(int, name.rsplit('-', 1)[1][:-5].split('x'))
        model = name.split('_', 1)[0]
        kml = a.calculators / f'{model}-adaptive' / f'{model}.kml'
        native = pathlib.Path(tmp) / f'native-{model}-{w}x{h}.bgra'
        # Faces switched ON by default (the adaptive HP-10, 65 and 67) show
        # their powered-up display on the device: render after a 0.5 s run.
        run_first = ['run'] if model in RUNNING else []
        subprocess.run([str(a.face_test), 'render-one', str(kml), str(w), str(h), str(native)] + run_first,
                       check=True, capture_output=True)
        same = native.read_bytes() == device
        lines.append(f'{name}: device {hashlib.sha256(device).hexdigest()} native '
                     f'{hashlib.sha256(native.read_bytes()).hexdigest()} {"EQUAL" if same else "DIFFERENT"}')
        assert same, lines[-1]
(a.output / 'native-compare.txt').write_text('\n'.join(lines) + '\n')
print('\n'.join(lines))
models = int(re.search(r'ALL ADAPTIVE FACE CHECKS PASS \((\d+) models\)', result).group(1))
assert len(lines) == 2 * models, f'{len(lines)} frames, want {models} models x 2 orientations'
print(f'PASS {len(lines)} device frames equal the native renderer', flush=True)
