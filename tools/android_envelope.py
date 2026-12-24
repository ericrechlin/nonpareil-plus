# SPDX-License-Identifier: GPL-2.0-or-later
"""Byte-restore envelope for the installed-APK harnesses.

A harness exec()s this file into its globals (after run, shell and pkg) and
brackets its work with envelope_open() and envelope_close():

    exec(compile((root/'tools/android_envelope.py').read_text(),'android_envelope','exec'),globals())
    envelope_open(a.output)
    try: ...
    finally: envelope_close()

envelope_open() records the rotation settings and the bytes of every private
file the app may change (saved states, preferences, imported modules and
exports; not the packaged calculators, pacs and programs it copies from the
APK) and writes them to a ZIP in the output directory. envelope_close()
stops the app, writes those bytes back, removes every private file the run
created, removes files the harness pushed to shared storage and restores the
rotation settings. It never installs, clears or uninstalls the app.
"""
import json as _json
import zipfile as _zipfile

_PACKAGED = ('files/calculators/', 'files/pacs/', 'files/programs/')
_envelope = None


def _private_files():
    out = shell('run-as', pkg, 'find', 'files', 'shared_prefs', 'cache', '-type', 'f')
    return {line.strip() for line in out.splitlines()
            if line.strip() and not line.startswith('find:') and not line.strip().startswith(_PACKAGED)}


def envelope_open(output):
    global _envelope
    shell('am', 'force-stop', pkg)
    rotation = {k: shell('settings', 'get', 'system', k).strip() for k in ('accelerometer_rotation', 'user_rotation')}
    files = _private_files()
    original = {path: run('exec-out', 'run-as', pkg, 'cat', path, binary=True) for path in sorted(files)}
    with _zipfile.ZipFile(output/'envelope-original.zip', 'w') as z:
        for path, data in original.items():
            z.writestr(path, data)
        z.writestr('rotation.json', _json.dumps(rotation))
    _envelope = {'rotation': rotation, 'original': original, 'shared': []}


def envelope_push(local, remote):
    """Push a file to shared storage; it is removed again on close."""
    run('push', str(local), remote)
    _envelope['shared'].append(remote)


def envelope_close():
    shell('am', 'force-stop', pkg)
    original = _envelope['original']
    for path in sorted(_private_files() - set(original)):
        shell('run-as', pkg, 'rm', '-f', path)
    for path, data in original.items():
        subprocess.run(adb+['shell', f"run-as {pkg} sh -c {shlex.quote('cat > '+shlex.quote(path))}"],
                       input=data, check=True, timeout=60)
    for path, data in original.items():
        assert run('exec-out', 'run-as', pkg, 'cat', path, binary=True) == data, 'Restore mismatch '+path
    for remote in _envelope['shared']:
        shell('rm', '-f', remote)
    for name, value in _envelope['rotation'].items():
        if value == 'null':
            shell('settings', 'delete', 'system', name)
        else:
            shell('settings', 'put', 'system', name, value)
    print('Restored private files, preferences and rotation; removed files the run created; app stopped.', flush=True)
