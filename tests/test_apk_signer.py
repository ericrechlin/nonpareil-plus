#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/sign_release.py and tools/check_apk_signer.py: the two signatures of an APK, what each Android version sees of
them, and the pacs that stay as they were published. The SDK's programs are stand-ins, but for Real, which signs with
two keys of its own where the SDK is installed."""
from pathlib import Path
import hashlib
import io
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import check_apk_signer
import sign_release as signing
from check_apk_signer import problems
from check_result import unittest_main
from sign_release import MAGIC, ROTATION, Keys, is_signed, sign_release, without_signature

A, B, OTHER = ('a' * 64, 'b' * 64, 'c' * 64)
GOOD = {26: [A], 28: [B], 33: [B], 'lineage': [A, B]}
SDK = os.environ.get('ANDROID_HOME') or os.environ.get('ANDROID_SDK_ROOT')
TOOLS = Path(SDK or '/none') / 'build-tools/35.0.0'

# The APKs of the stand-ins say in lines of text what the real programs would find in them.
APKSIGNER = '''#!/bin/sh
here=$(dirname "$0")
case $1 in
verify) LC_ALL=C sed -n "s/^API $4 /Signer #1 certificate SHA-256 digest: /p" "$7";;
lineage) LC_ALL=C sed -n "s/^lineage /Signer in lineage certificate SHA-256 digest: /p" "$3";;
sign) echo "$@" >> "$here/commands"; while [ $# -gt 2 ]; do shift; done; cat "$2" "$here/marks" > "$1";;
esac
'''
AAPT2 = '''#!/bin/sh
grep -a -q "^debug" "$3" && echo application-debuggable
echo "package: name='x'"
'''


def marks(seen, debug=False):
    lines = [f'API {k} {d}\n' if k != 'lineage' else f'lineage {d}\n' for k, digests in seen.items() for d in digests]
    return ('\n' + ''.join(lines) + ('debug\n' if debug else '')).encode()


def zipped(contents=b'contents', folders=True):
    """The same bytes at every call: its entries do not take the time of the clock."""
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, 'w') as archive:
        if folders:
            archive.writestr(zipfile.ZipInfo('assets/', (2026, 1, 2, 3, 4, 6)), b'')
        archive.writestr(zipfile.ZipInfo('assets/a', (2026, 1, 2, 3, 4, 6)), contents)
    return buffer.getvalue()


def signed(data):
    """The ZIP with a made-up APK Signing Block before its directory."""
    end = data.rfind(b'PK\x05\x06')
    directory = struct.unpack_from('<I', data, end + 16)[0]
    size = struct.pack('<Q', 40 + 8 + 16)
    block = size + b'x' * 40 + size + MAGIC
    tail = bytearray(data[directory:])
    struct.pack_into('<I', tail, end - directory + 16, directory + len(block))
    return data[:directory] + block + bytes(tail)


class Folder(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.tools, self.dist, self.published = (Path(temporary.name) / n for n in ('tools', 'dist', 'published'))
        for folder in self.tools, self.dist, self.published:
            folder.mkdir()
        for name, text in ('apksigner', APKSIGNER), ('aapt2', AAPT2):
            (self.tools / name).write_text(text)
            (self.tools / name).chmod(0o755)
        (self.tools / 'marks').write_bytes(marks(GOOD))

    def release(self, apks):
        for name, data in apks.items():
            (self.dist / name).write_bytes(data)
        (self.dist / 'SHA256SUMS').write_text(''.join(f'{"0" * 64}  {name}\n' for name in apks) + f'{"1" * 64}  web.zip\n')

    def sign(self):
        keys = Keys(*(self.tools / n for n in ('old.keystore', 'old.password', 'new.keystore', 'new.password', 'lineage')))
        return sign_release(self.dist, self.tools, keys, self.published, (A, B))


class Check(Folder):
    def check(self, seen, debug=False):
        (self.dist / 'app.apk').write_bytes(marks(seen, debug))
        return problems(self.dist, self.tools, (A, B))

    def test_both_keys_pass(self):
        self.assertEqual(self.check(GOOD), [])

    def test_everything_else_fails(self):
        for what, seen in {
                'the old key alone': {**GOOD, 28: [A], 33: [A], 'lineage': []},
                'the new key alone': {**GOOD, 26: [B], 'lineage': []},
                'rotation from 33': {**GOOD, 28: [A]},
                'both seen from 33': {**GOOD, 33: [A, B]},
                'another key': {**GOOD, 26: [OTHER]},
                'nothing for Android 8': {**GOOD, 26: []},
                'no lineage': {**GOOD, 'lineage': []},
                'the lineage of another key': {**GOOD, 'lineage': [OTHER, B]}}.items():
            with self.subTest(what):
                found = self.check(seen)
                self.assertTrue(found and all(line.startswith('app.apk:') for line in found), found)

    def test_a_debug_build_fails(self):
        self.assertEqual(self.check(GOOD, debug=True), ['app.apk: a debug build'])

    def test_a_folder_without_apks_fails(self):
        self.assertEqual(len(problems(self.dist, self.tools, (A, B))), 1)


class Sign(Folder):
    PAC = 'nonpareil-faceplates-classic-0.3'

    def test_only_the_signing_block_is_removed(self):
        data = zipped()
        self.assertEqual(without_signature(signed(data)), data)
        self.assertEqual(without_signature(data), data)
        self.assertEqual([is_signed(signed(data)), is_signed(data)], [True, False])

    def test_app_and_new_pacs_get_both_signatures_and_their_checksums(self):
        self.release({'app.apk': zipped(), 'pac-9.9.apk': signed(zipped())})
        self.assertEqual(self.sign(), [])
        for name in 'app.apk', 'pac-9.9.apk':
            self.assertEqual((self.dist / name).read_bytes(), zipped() + marks(GOOD))
        self.assertEqual((self.dist / 'SHA256SUMS').read_text(), ''.join(
            f'{hashlib.sha256((self.dist / n).read_bytes()).hexdigest()}  {n}\n' for n in ('app.apk', 'pac-9.9.apk'))
            + f'{"1" * 64}  web.zip\n')
        for command in (self.tools / 'commands').read_text().splitlines():
            self.assertIn(f'--lineage {self.tools}/lineage --rotation-min-sdk-version 28 ', command)
            self.assertLess(command.index('old.keystore'), command.index('--next-signer'))
            self.assertLess(command.index('--next-signer'), command.index('new.keystore'))
            self.assertEqual(command.count('--ks-pass file:'), command.count('-pass'))   # a path, never a password

    def test_a_wrong_result_is_reported(self):
        self.release({'app.apk': zipped()})
        (self.tools / 'marks').write_bytes(marks({**GOOD, 28: [A]}))
        self.assertEqual(len(self.sign()), 1)

    def test_a_pac_that_is_not_released_stops_it(self):
        other = 'nonpareil-faceplates-other-0.2'
        self.assertFalse([name for name in check_apk_signer.PUBLISHED_PACS if name.startswith(other)])
        for suffix in '.apk', '.zip', '-source.zip':
            self.release({'app.apk': zipped(), other + suffix: zipped()})
            with self.assertRaisesRegex(ValueError, 'not part of a release.*' + re.escape(other + suffix)):
                self.sign()
            self.assertFalse((self.tools / 'commands').exists())   # nothing was signed
            self.assertIn(f'{other}{suffix}: not part of a release', problems(self.dist, self.tools, (A, B)))
            (self.dist / (other + suffix)).unlink()
        self.release({'app.apk': zipped(), self.PAC.replace('0.3', '9.9') + '.apk': zipped()})
        self.assertEqual(self.sign(), [])

    def test_a_release_holds_only_new_pacs(self):
        with mock.patch('faceplate_pac.pac_version', lambda pac: ({'classic': '0.3', 'photo': '9.9'}[pac], 1)):
            self.assertEqual(check_apk_signer.new_pacs(), ['photo'])

    def test_a_published_pac_stays_the_three_published_files(self):
        files = {self.PAC + '.apk': zipped() + b'the published signature', self.PAC + '.zip': zipped(b'zip'),
                 self.PAC + '-source.zip': zipped(b'old scripts')}
        built = {self.PAC + '.apk': zipped(folders=False), self.PAC + '.zip': zipped(b'zip', folders=False),
                 self.PAC + '-source.zip': zipped(b'new scripts')}
        for name, data in files.items():
            (self.published / name).write_bytes(data)
        pins = {name: hashlib.sha256(data).hexdigest() for name, data in files.items()}
        with mock.patch.dict(check_apk_signer.PUBLISHED_PACS, pins):
            for given in built, files:
                self.release(given)
                self.assertEqual(self.sign(), [])
                self.assertEqual({name: (self.dist / name).read_bytes() for name in files}, files)
                self.assertEqual((self.dist / 'SHA256SUMS').read_text(),
                                 ''.join(f'{pins[name]}  {name}\n' for name in files) + f'{"1" * 64}  web.zip\n')
            self.assertFalse((self.tools / 'commands').exists())
            for name in self.PAC + '.apk', self.PAC + '.zip':
                self.release({'app.apk': zipped(), **built, name: zipped(b'changed')})
                with self.assertRaisesRegex(ValueError, re.escape(name) + '.*raise it'):
                    self.sign()
                self.assertEqual((self.dist / (self.PAC + '-source.zip')).read_bytes(), built[self.PAC + '-source.zip'])
            (self.published / (self.PAC + '-source.zip')).unlink()
            self.release(built)
            with self.assertRaisesRegex(ValueError, 'source.zip was published before: give --published'):
                self.sign()
            self.assertFalse((self.tools / 'commands').exists())   # nothing was signed before it stopped
            self.assertEqual(sorted(line.split(':')[0] for line in problems(self.dist, self.tools, (A, B))
                                    if 'not the file that was published' in line), sorted(files))


@unittest.skipUnless((TOOLS / 'apksigner').is_file() and shutil.which('keytool'), 'no Android SDK or keytool here')
class Real(unittest.TestCase):
    def test_two_keys(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder, certificates = Path(tmp), []
            for key in 'old', 'new':
                (folder / f'{key}.password').write_text(f'{key}-secret\n')
                store = ['-keystore', folder / f'{key}.keystore', '-storepass', f'{key}-secret', '-alias', 'k']
                subprocess.run(['keytool', '-genkeypair', *store, '-keyalg', 'RSA', '-keysize', '2048', '-validity', '1000',
                                '-dname', f'CN={key}'], check=True, capture_output=True)
                certificate = subprocess.run(['keytool', '-exportcert', *store], check=True, capture_output=True).stdout
                certificates.append(hashlib.sha256(certificate).hexdigest())
            keys = Keys(*(folder / n for n in ('old.keystore', 'old.password', 'new.keystore', 'new.password', 'lineage')))
            subprocess.run([TOOLS / 'apksigner', 'rotate', '--out', keys.lineage, '--old-signer', '--ks', keys.old,
                            '--ks-pass', f'file:{keys.old_password}', '--new-signer', '--ks', keys.new,
                            '--ks-pass', f'file:{keys.new_password}'], check=True)
            (folder / 'AndroidManifest.xml').write_text(
                '<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="org.example.x">'
                '<uses-sdk android:minSdkVersion="26" android:targetSdkVersion="35"/>'
                '<application android:hasCode="false"/></manifest>')
            dist = folder / 'dist'
            dist.mkdir()
            apk = dist / 'app.apk'
            subprocess.run([TOOLS / 'aapt2', 'link', '-I', Path(SDK) / 'platforms/android-35/android.jar', '--manifest',
                            folder / 'AndroidManifest.xml', '-o', folder / 'unaligned.apk'], check=True)
            subprocess.run([TOOLS / 'zipalign', '-P', '16', '4', folder / 'unaligned.apk', apk], check=True)
            (dist / 'SHA256SUMS').write_text(f'{"0" * 64}  app.apk\n')
            before = apk.read_bytes()
            self.assertEqual(sign_release(dist, TOOLS, keys, None, tuple(certificates)), [])
            entries = []
            for data in before, apk.read_bytes():
                with zipfile.ZipFile(io.BytesIO(data)) as archive:
                    entries.append([(e.filename, e.date_time, e.extra, e.external_attr, e.compress_type, archive.read(e))
                                    for e in archive.infolist()])
            self.assertEqual(entries[1], entries[0])
            self.assertTrue(is_signed(apk.read_bytes()))
            subprocess.run([TOOLS / 'zipalign', '-c', '-P', '16', '4', apk], check=True)
            self.assertEqual(ROTATION, 28)
            with mock.patch.object(signing, 'ROTATION', 33):
                found = sign_release(dist, TOOLS, keys, None, tuple(certificates))
            self.assertTrue(any('API 28 to 32' in line for line in found), found)


if __name__ == '__main__':
    unittest_main()
