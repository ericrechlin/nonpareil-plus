#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run one instrumentation of the app on an exclusively assigned emulator under
the byte-restore envelope the release stagings use (0.73's android-release-smoke.py).

Recorded first and restored after, byte for byte: the installed APK; the app's
private files, preferences and caches; the rotation, size, density and night
settings; the launcher's dynamic shortcuts; the resumed activity. The test
package is removed again. The device must equal the record when the run is
over, whether the instrumentation passed or not. Nothing else is touched.

    test_android_instrumentation.py --serial emulator-5602 --apk APP.apk --test-apk TEST.apk --output DIR
                            [--phase issue26] [--expect TEXT] [--instrumentation COMPONENT] [--shots DIR]

The default instrumentation and phase are Android014Test's issue26 phase
(tests/android/build_android_014_test.py builds its APK).
"""
import argparse
import hashlib
import json
import pathlib
import re
import signal
import subprocess
import tarfile
import time
import xml.etree.ElementTree as ET

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial', required=True, help='the assigned emulator (never another device)')
p.add_argument('--apk', type=pathlib.Path, required=True)
p.add_argument('--test-apk', type=pathlib.Path, required=True)
p.add_argument('--output', type=pathlib.Path, required=True)
p.add_argument('--logcat', action='append', default=[], metavar='TAG',
               help='also save what the app logged under this tag during the instrumentation (read-only; the log is not cleared)')
p.add_argument('--instrumentation', default='org.nonpareil.android014tests/org.nonpareil.plus.Android014Test')
p.add_argument('--phase', default='issue26')
p.add_argument('--expect', default='ISSUE 26 ANDROID CHECKS PASS')
p.add_argument('--shots', default='cache/android-014', help='the directory the instrumentation saves screenshots to')
p.add_argument('--startup-seconds', default='600')
p.add_argument('--warmup-timeout', type=int, default=900, help='seconds allowed for the first launch to prepare assets')
a = p.parse_args()
assert a.apk.is_file() and a.test_apk.is_file(), 'Build app/test APKs before device changes'
a.output.mkdir(parents=True, exist_ok=True)
adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', a.serial]
pkg = 'org.nonpareil.plus'
runner = a.instrumentation.split('/', 1)[0]
component = a.instrumentation
private = ('files', 'shared_prefs', 'cache', 'code_cache')


def interrupted(signum, _frame):
    raise InterruptedError(f'interrupted by signal {signum}')


signal.signal(signal.SIGTERM, interrupted)
signal.signal(signal.SIGINT, interrupted)


def command(*args, data=None, check=True, timeout=180):
    return subprocess.run([*adb, *map(str, args)], input=data, check=check, timeout=timeout,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def shell(*args):
    return command('shell', *args).stdout.decode().strip()


def archive(path):
    with path.open('wb') as output:
        subprocess.run([*adb, 'exec-out', 'run-as', pkg, 'tar', '-cf', '-', *private],
                       stdout=output, timeout=180, check=True)


def file_hash(path):
    with path.open('rb') as data:
        return hashlib.file_digest(data, 'sha256').hexdigest()


def apk_path():
    path = shell('pm', 'path', pkg).splitlines()
    assert len(path) == 1 and path[0].startswith('package:'), path
    return path[0].removeprefix('package:')


def installed_hash():
    result = command('exec-out', 'cat', apk_path())
    return hashlib.sha256(result.stdout).hexdigest()


def package_paths(name):
    return command('shell', 'pm', 'path', name, check=False).stdout.decode().strip()


def settings():
    return {
        'rotation': {key: shell('settings', 'get', 'system', key)
                     for key in ('accelerometer_rotation', 'user_rotation')},
        'size': shell('wm', 'size'),
        'density': shell('wm', 'density'),
        'night': shell('cmd', 'uimode', 'night'),
    }


def current_activity():
    text = shell('dumpsys', 'activity', 'activities')
    m = re.search(r'topResumedActivity=ActivityRecord\{[^ ]+ u\d+ ([^ ]+)', text)
    assert m, 'No resumed activity'
    return m.group(1)


def shortcuts(label=None):
    dump = shell('dumpsys', 'shortcut')
    if label is not None:
        (a.output / f'shortcuts-{label}.txt').write_text(dump + '\n')
    if 'Package: ' + pkg not in dump:
        return []
    block = dump.split('Package: ' + pkg, 1)[1].split('Package: ', 1)[0]
    result = []
    for match in re.finditer(r'ShortcutInfo \{id=calculator-([^,]+), flags=\S+ \[([^]]+)\](.*?)(?=\n\s*ShortcutInfo \{|\Z)', block, re.S):
        if 'Dyn' not in match[2]:
            continue
        rank = re.search(r'rank=(\d+)', match[3])
        if rank:
            result.append([int(rank[1]), match[1]])
    return sorted(result)


def inventory(path):
    with tarfile.open(path) as data:
        entries = {}
        for member in data:
            result = [member.type.decode(), member.mode, member.linkname]
            if member.isfile():
                result.append(hashlib.file_digest(data.extractfile(member), 'sha256').hexdigest())
            assert member.name not in entries, member.name
            entries[member.name] = result
        return entries


def snapshot(label, data):
    result = {'apk_sha256': installed_hash(), 'private': inventory(data),
              'settings': settings(), 'launcher_dynamic_shortcuts': shortcuts(label),
              'resumed_activity': current_activity(), 'test_package': package_paths(runner),
              'private_root': sorted(shell('run-as', pkg, 'ls', '-A').splitlines())}
    (a.output / f'device-{label}.json').write_text(json.dumps(result, indent=2, sort_keys=True)+'\n')
    return result


def restore_data():
    shell('am', 'force-stop', pkg)
    shell('run-as', pkg, 'rm', '-rf', *private)
    with original_data.open('rb') as src:
        subprocess.run([*adb, 'shell', '-T', 'run-as', pkg, 'tar', '-xf', '-'],
                       stdin=src, timeout=180, check=True)


def restore_shortcuts(expected):
    """The launcher rebuilds the app's dynamic shortcuts (the recent
    calculators) from its preferences after a launch: put the original order
    back the same way, then restore the data again."""
    if shortcuts() == expected:
        return
    assert expected and len(expected) >= 2, expected
    order = [model for _, model in expected]
    with tarfile.open(original_data) as data:
        prefs = ET.parse(data.extractfile('shared_prefs/MainActivity.xml')).getroot()
    recent = prefs.find("./string[@name='recent']")
    model = prefs.find("./string[@name='model']")
    assert recent is not None and model is not None
    first, second, *others = order
    recent.text = ','.join([second, first, *others])
    model.text = second
    xml = ET.tostring(prefs, encoding='utf-8', xml_declaration=True)
    command('shell', '-T', 'run-as', pkg, 'sh', '-c',
            "'cat > shared_prefs/MainActivity.xml'", data=xml)
    try:
        shell('am', 'start', '-W', '-a', 'android.intent.action.VIEW', '-f', '0x24000000',
              '-n', pkg+'/.MainActivity', '--es', pkg+'.MODEL', first)
        deadline = time.monotonic() + 900
        while time.monotonic() < deadline:
            if shortcuts() == expected:
                break
            time.sleep(3)
        assert shortcuts() == expected, (shortcuts(), expected)
        print('Restored the original dynamic shortcut IDs and ranks; Android regenerated launcher data.', flush=True)
    finally:
        restore_data()


def answer_anr_wait(when):
    """A system "Application Not Responding" dialog of another app is answered
    with Wait (never by stopping or disabling that app); each is logged."""
    for _ in range(8):
        focus = shell('dumpsys', 'window')
        current = next((line.strip() for line in focus.splitlines() if 'mCurrentFocus' in line), '')
        if 'Application Not Responding' not in current:
            return
        dumped = subprocess.run(adb + ['shell', 'uiautomator dump /sdcard/np-issue26-anr.xml && cat /sdcard/np-issue26-anr.xml'],
                                capture_output=True, text=True, timeout=120)
        subprocess.run(adb + ['shell', 'rm', '-f', '/sdcard/np-issue26-anr.xml'], capture_output=True, timeout=60)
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


original_apk = a.output / 'original.apk'
original_data = a.output / 'data.tar'
restored_data = a.output / 'restored-data.tar'
dismissals = []
if __name__ == '__main__':
    assert shell('getprop', 'ro.kernel.qemu') == '1'
    assert set(shell('run-as', pkg, 'ls', '-A').splitlines()) == set(private)
    assert not original_apk.exists() and not original_data.exists(), 'An earlier snapshot exists'
    initial_activity = current_activity()
    assert 'launcher' in initial_activity.lower(), initial_activity
    assert not package_paths(runner), 'Test instrumentation package already exists'
    shell('am', 'force-stop', pkg)
    command('pull', apk_path(), original_apk)
    archive(original_data)
    before = snapshot('before', original_data)
    assert before['apk_sha256'] == file_hash(original_apk)
    target = file_hash(a.apk)
    (a.output / 'tested-apk-sha256.txt').write_text(target+'\n')
    print('Recorded', a.serial, 'device-before for', len(before['private']), 'private entries', flush=True)
    try:
        command('install', '--no-incremental', '-r', '-d', a.apk)
        assert installed_hash() == target
        print('PASS exact APK installed', flush=True)
        command('install', '--no-incremental', a.test_apk)
        # The first launch may prepare the calculator assets; wait for it (inside the envelope).
        shell('am', 'start', '-W', '-n', pkg + '/.MainActivity')
        deadline = time.monotonic() + a.warmup_timeout
        while time.monotonic() < deadline:
            answer_anr_wait('during first launch')
            done = subprocess.run(adb + ['shell', f'run-as {pkg} grep -q assets/update shared_prefs/MainActivity.xml && echo ready'],
                                  capture_output=True, text=True, timeout=60).stdout
            if 'ready' in done:
                break
            time.sleep(5)
        else:
            raise AssertionError('first launch did not finish preparing calculators')
        print(f'First launch prepared the calculators in {a.warmup_timeout - (deadline - time.monotonic()):.0f} s.', flush=True)
        time.sleep(5)
        shell('am', 'force-stop', pkg)
        answer_anr_wait('before instrumentation')
        transcript_path = a.output / 'instrumentation.txt'
        with transcript_path.open('wb') as log:
            subprocess.run([*adb, 'shell', 'am', 'instrument', '-w', '-e', 'phase', a.phase,
                            '-e', 'startup_seconds', a.startup_seconds, component],
                           stdout=log, stderr=subprocess.STDOUT, timeout=3600, check=True)
        transcript = transcript_path.read_text()
        print(transcript, end='', flush=True)
        for tag in a.logcat:
            (a.output / f'logcat-{tag}.txt').write_text(
                subprocess.run([*adb, 'shell', 'logcat', '-d', '-v', 'threadtime', '-s', tag + ':V', '*:S'],
                               stdout=subprocess.PIPE, timeout=120, check=True).stdout.decode(errors='replace'))
        shots = a.output / 'screenshots'
        shots.mkdir(exist_ok=True)
        pulled = subprocess.run([*adb, 'exec-out', 'run-as', pkg, 'tar', '-cf', '-', a.shots],
                                stdout=subprocess.PIPE, timeout=180, check=False)
        if pulled.stdout:
            (a.output / 'screenshots.tar').write_bytes(pulled.stdout)
            with tarfile.open(a.output / 'screenshots.tar') as data:
                data.extractall(shots, filter='data')
        assert a.expect in transcript, 'the instrumentation did not report: ' + a.expect
    finally:
        shell('am', 'force-stop', pkg)
        if package_paths(runner):
            command('uninstall', runner)
        command('install', '--no-incremental', '-r', '-d', original_apk)
        restore_data()
        for key, value in before['settings']['rotation'].items():
            if shell('settings', 'get', 'system', key) != value:
                if value == 'null':
                    shell('settings', 'delete', 'system', key)
                else:
                    shell('settings', 'put', 'system', key, value)
        restore_shortcuts(before['launcher_dynamic_shortcuts'])
        shell('am', 'start', '-W', '-a', 'android.intent.action.MAIN', '-c', 'android.intent.category.HOME')
        archive(restored_data)
        after = snapshot('after', restored_data)
        differences = {key for key in before if before[key] != after[key]}
        if 'private' in differences:
            mismatches = [name for name in sorted(before['private'].keys() | after['private'].keys())
                          if before['private'].get(name) != after['private'].get(name)]
            print('Private differences:', mismatches[:25], flush=True)
        (a.output / 'anr-dismissals.txt').write_text('\n'.join(dismissals) + '\n')
        assert not differences, differences
        print('PASS', a.serial, 'device-after equals device-before: APK, private paths, bytes and modes, settings, launcher order and activity', flush=True)
