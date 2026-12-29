#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The last steps of a release: the privacy check reads the Linux packages (tools/check_package_privacy.py),
SHA256SUMS and SOURCE-COMMIT are written for the whole folder (tools/release_sums.py), and an APK has no entries
for folders, with which the app does not start on Android 8 (tools/release_zip.py). The browser tests of the
finished ZIPs get those of this version (tools/run_web_tests.py), and no archive's times go unchecked
(tools/check_package_times.py)."""
import argparse
import contextlib
import hashlib
import io
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import types
import unittest
from unittest import mock
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import check_package_privacy as privacy  # noqa: E402
import check_package_times as times_check  # noqa: E402
import faceplate_sources  # noqa: E402
from check_result import unittest_main  # noqa: E402
import release_sums  # noqa: E402
import release_zip  # noqa: E402
import run_web_tests  # noqa: E402

# Written in two parts, so that no check of the sources finds them here.
HEADER = b'-----BEGIN PRIV' + b'ATE KEY-----'
HOME = b'/ho' + b'me/somebody/tree/'
PATTERNS = privacy.build_patterns(['zorbleby'], user_names=['snorkelwick'])


class Folder(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.folder = Path(temporary.name)

    def tree(self, files):
        root = self.folder / 'tree'
        shutil.rmtree(root, ignore_errors=True)
        for name, data in files.items():
            (root / name).parent.mkdir(parents=True, exist_ok=True)
            if isinstance(data, str):
                (root / name).symlink_to(data)
            else:
                (root / name).write_bytes(data)
        return root


class Privacy(Folder):
    @unittest.skipUnless(shutil.which('dpkg-deb'), 'no dpkg-deb')
    def test_deb(self):
        root = self.tree({'DEBIAN/control': b'Package: x\nVersion: 1\nArchitecture: all\nMaintainer: zorbleby\nDescription: x\n',
                          'usr/lib/x/clean': b'nothing', 'usr/lib/x/text': b'made in ' + HOME, 'usr/lib/x/link': '/opt/zorbleby', 'usr/lib/x/link.zip': 'other.zip',
                          'usr/lib/x/libgio-2.0.so.0': HEADER})
        deb = self.folder / 'x.deb'
        subprocess.run(['dpkg-deb', '--root-owner-group', '-Zxz', '--build', root, deb], check=True, stdout=subprocess.DEVNULL)
        self.assertEqual(set(privacy.scan('x.deb', deb.read_bytes(), PATTERNS)), {
            ('x.deb/control', 'private term'), ('x.deb/usr/lib/x/text', 'home folder'),
            ('x.deb/usr/lib/x/link', 'private term'), ('x.deb/usr/lib/x/libgio-2.0.so.0', 'access token')})
        with self.assertRaises(ValueError):
            list(privacy.scan('x.deb', b'no package', PATTERNS))

    def appimage(self, files):
        image = self.folder / 'image'
        image.unlink(missing_ok=True)
        subprocess.run(['mksquashfs', self.tree(files), image, '-quiet', '-noappend', '-root-owned'], check=True,
                       stdout=subprocess.DEVNULL)
        runtime = bytearray(64)                      # an ELF header whose section table ends the file, as the runtime's does
        runtime[:4] = b'\x7fELF'
        struct.pack_into('<Q', runtime, 40, 64)
        return set(privacy.scan('x.AppImage', bytes(runtime) + image.read_bytes(), PATTERNS))

    @unittest.skipUnless(shutil.which('mksquashfs') and shutil.which('unsquashfs'), 'no squashfs-tools')
    def test_appimage(self):
        found = self.appimage({'usr/lib/x/clean': b'nothing', 'usr/lib/x/text': b'by zorbleby', 'AppRun': 'x/snorkelwick/run',
                               'link.zip': 'other.zip'})
        self.assertEqual(found, {('x.AppImage/usr/lib/x/text', 'private term'), ('x.AppImage/AppRun', 'user name of this machine')})
        with self.assertRaises(ValueError):
            list(privacy.scan('x.AppImage', b'\x7fELF' + bytes(100), PATTERNS))

    @unittest.skipUnless(shutil.which('mksquashfs') and shutil.which('unsquashfs'), 'no squashfs-tools')
    def test_a_known_text_is_passed_over_only_as_it_is_and_where_it_is(self):
        known = {'usr/lib/liba.so.1': {hashlib.sha256(HEADER).hexdigest()}}
        hit = {('x.AppImage/usr/lib/liba.so.1', 'access token')}
        with mock.patch.object(privacy, 'KNOWN', known):
            self.assertEqual(self.appimage({'usr/lib/liba.so.1': b'\0a\0' + HEADER + b'\0b' + HEADER + b'\0'}), set())
            self.assertEqual(self.appimage({'usr/lib/liba.so.1': b'\0' + HEADER + b'\nMIIEogIBAAKC\0'}), hit)      # a key behind it
            self.assertEqual(self.appimage({'usr/lib/liba.so.1': HEADER + b'\0gh' + b'p_' + b'a' * 36 + b'\0'}), hit)   # and another one
            self.assertEqual(self.appimage({'usr/lib/liba.so.1': HEADER.replace(b'PRIV', b'EC PRIV') + b'\0'}), hit)
            self.assertEqual(self.appimage({'usr/lib/libb.so.1': HEADER + b'\0'}), {('x.AppImage/usr/lib/libb.so.1', 'access token')})
            self.assertEqual(self.appimage({'usr/lib/liba.so.1': HEADER + b'\0' + HOME}), {('x.AppImage/usr/lib/liba.so.1', 'home folder')})
            self.assertEqual(self.appimage({'usr/lib/liba.so.1': HEADER + b'\0zorbleby'}), {('x.AppImage/usr/lib/liba.so.1', 'private term')})

    def test_a_folder_gives_the_linux_packages_too(self):
        for name in ('a.zip', 'b.deb', 'c.AppImage', 'SHA256SUMS'):
            (self.folder / name).write_bytes(b'')
        self.assertEqual([p.name for p in privacy.artifacts([self.folder])], ['a.zip', 'b.deb', 'c.AppImage'])


class Sums(Folder):
    def setUp(self):
        super().setUp()
        self.repo, self.dist = self.folder / 'repo', self.folder / 'dist'
        self.repo.mkdir()
        self.dist.mkdir()
        self.git('init', '-q')
        self.commit('one')
        for name in ('n_1.deb', 'n-1.AppImage', 'n-1.zip', 'n-1.apk'):
            (self.dist / name).write_bytes(name.encode())

    def git(self, *args):
        return release_sums.git(self.repo, '-c', 'user.name=x', '-c', 'user.email=x@example.invalid', *args)

    def commit(self, text):
        (self.repo / 'file').write_text(text)
        self.git('add', 'file')
        self.git('commit', '-qm', text)

    def test_a_pac_that_is_not_released_stops_it(self):
        (self.dist / 'nonpareil-faceplates-classic-0.3.zip').write_bytes(b'')
        self.assertIn('nonpareil-faceplates-classic-0.3.zip', release_sums.write(self.dist, self.repo))
        (self.dist / 'nonpareil-faceplates-other-0.2.zip').write_bytes(b'')
        with self.assertRaisesRegex(ValueError, 'other-0.2.zip'):
            release_sums.write(self.dist, self.repo)

    def test_every_file_is_listed_and_the_commit_named(self):
        release_sums.write(self.dist, self.repo)
        release_sums.write(self.dist, self.repo)      # again: the same
        self.assertEqual((self.dist / 'SHA256SUMS').read_text(), ''.join(
            f'{hashlib.sha256(n.encode()).hexdigest()}  {n}\n' for n in ('n-1.AppImage', 'n-1.apk', 'n-1.zip', 'n_1.deb')))
        self.assertEqual((self.dist / 'SOURCE-COMMIT').read_text(), self.git('rev-parse', 'HEAD') + '\n')

    def test_what_does_not_belong_together_is_refused(self):
        release_sums.write(self.dist, self.repo)
        before = (self.dist / 'SHA256SUMS').read_text()
        (self.dist / 'n.AppDir.tar').write_bytes(b'x')
        with self.assertRaisesRegex(ValueError, 'n.AppDir.tar'):
            release_sums.write(self.dist, self.repo)
        (self.dist / 'n.AppDir.tar').unlink()
        (self.repo / 'file').write_text('changed')
        with self.assertRaisesRegex(ValueError, 'changes'):
            release_sums.write(self.dist, self.repo)
        self.commit('two')
        with self.assertRaisesRegex(ValueError, 'built from'):
            release_sums.write(self.dist, self.repo)
        self.assertEqual((self.dist / 'SHA256SUMS').read_text(), before)


class Apk(Folder):
    """normalize_apk, for the app and the faceplate packages, with a stand-in for zipalign."""
    FILES = {'AndroidManifest.xml': b'manifest', 'assets/calculators/35/35.ncd': b'rom' * 99,
             'assets/calculators/models.txt': b'35', 'resources.arsc': b'table'}

    def normalized(self, kind):
        source, output = self.folder / 'gradle.apk', self.folder / 'normalized.apk'
        with zipfile.ZipFile(source, 'w') as archive:
            archive.writestr('assets/calculators/', b'')     # a build may bring some of its own
            for name, data in self.FILES.items():
                archive.writestr(name, data, zipfile.ZIP_STORED if name.endswith('.arsc') else zipfile.ZIP_DEFLATED)

        def program(command, check):
            self.assertEqual(command[0].name, 'zipalign')
            shutil.copy(command[-2], command[-1])
        stamps = {name: 1700000000 + 2 * i for i, name in enumerate(self.FILES)}
        with mock.patch.object(release_zip, 'file_times', side_effect=lambda names, *_: {n: stamps[n] for n in names}), \
                mock.patch.object(release_zip.subprocess, 'run', side_effect=program):
            release_zip.normalize_apk(source, output, self.folder, kind=kind)
        return zipfile.ZipFile(output)

    def test_no_folder_entries(self):
        for kind in 'android', 'classic', 'photo':
            with self.subTest(kind), self.normalized(kind) as apk:
                self.assertEqual([n for n in apk.namelist() if n.endswith('/')], [])
                self.assertEqual({n: apk.read(n) for n in apk.namelist()}, self.FILES)
                self.assertEqual(apk.namelist(), sorted(self.FILES))
                self.assertEqual(apk.getinfo('resources.arsc').compress_type, zipfile.ZIP_STORED)

    def test_other_archives_keep_them(self):
        output = self.folder / 'web.zip'
        release_zip.write_zip(output, self.FILES, kind='web', stamps=dict.fromkeys(self.FILES, 1700000000))
        with zipfile.ZipFile(output) as archive:
            self.assertEqual([n for n in archive.namelist() if n.endswith('/')],
                             ['assets/', 'assets/calculators/', 'assets/calculators/35/'])


class PacSource(Folder):
    """tools/faceplate_sources.py: the build's inputs in a pac's source ZIP."""
    def package(self, used):
        """The source ZIP of a pac with one tracked photo, one tracked script and the photos the build used."""
        tracked = self.folder / 'tracked.png'
        tracked.write_bytes(b'tracked')
        inputs = self.folder / 'inputs/photos'
        inputs.mkdir(parents=True, exist_ok=True)
        for name, data in used.items():
            (inputs / name).write_bytes(data)
        times = types.SimpleNamespace(epochs={'upstream/photos/A.png': 1600000000, 'tools/a.py': 1700000000},
                                      files=lambda names, pac: dict.fromkeys(names, 1700000000))
        sources = [('100644', 'upstream/photos/A.png', tracked), ('100644', 'tools/a.py', b'')]
        output = self.folder / 'pac-source.zip'
        with mock.patch.multiple(faceplate_sources, PackageTimes=lambda: times, source_files=lambda pac: sources,
                                 pac_sources=lambda pac: {}, verify_archive=mock.Mock()):
            faceplate_sources.package_sources(output, 'photo', [], inputs.parent)
        with zipfile.ZipFile(output) as bundle:
            return ({entry.filename.removeprefix('pac-source/'): entry.date_time for entry in bundle.infolist()},
                    json.loads(bundle.read('pac-source/UPSTREAM-SHA256.json')))

    def test_a_tracked_input_keeps_its_time(self):
        times, checksums = self.package({'A.png': b'tracked', 'B.png': b'fetched'})
        self.assertEqual(times['upstream/photos/A.png'], (2020, 9, 13, 12, 26, 40))
        self.assertEqual(times['upstream/photos/B.png'], times['tools/a.py'])
        self.assertEqual(set(checksums), {'upstream/photos/A.png', 'upstream/photos/B.png'})

    def test_another_file_than_the_tracked_one_fails(self):
        with self.assertRaisesRegex(ValueError, 'upstream/photos/A.png: the build used another file'):
            self.package({'A.png': b'changed'})


class Times(Folder):
    """tools/check_package_times.py checks every archive of a release folder."""
    def names(self):
        app = times_check.asset_names(times_check.ROOT)
        pacs = [f'nonpareil-faceplates-{pac}-{times_check.pac_version(pac)[0]}{end}'
                for pac in ('classic', 'photo') for end in ('.zip', '.apk', '-source.zip')]
        win64 = app['win64']
        return [*app.values(), win64.replace('win64', 'win32'),
                f'nonpareil-lite-{times_check.release_version(times_check.ROOT)}-all.zip', *pacs]

    def test_every_archive_is_checked_or_it_fails(self):
        for name in [*self.names(), 'SHA256SUMS', 'SOURCE-COMMIT']:
            (self.folder / name).touch()
        files = times_check.release_files(self.folder)
        self.assertEqual({path.name for path in files}, set(self.names()))
        self.assertEqual({kind for path, kind in files.items() if 'photo' in path.name}, {'photo', 'photo-source'})
        for name in 'nonpareil-faceplates-classic.zip', 'nonpareil-faceplates-photo-9.99.apk', 'nonpareil-plus-1-amd64.deb', \
                f'nonpareil-plus_{times_check.release_version(times_check.ROOT)}_amd64.deb':
            (self.folder / name).touch()
            with self.assertRaisesRegex(ValueError, 'no rule for its times: ' + re.escape(name)):
                times_check.release_files(self.folder)
            (self.folder / name).unlink()
        (self.folder / self.names()[0]).unlink()
        with self.assertRaisesRegex(ValueError, 'missing: ' + re.escape(self.names()[0])):
            times_check.release_files(self.folder)

    def test_the_linux_packages_are_named_as_not_checked(self):
        for name in self.names():
            (self.folder / name).touch()
        version = times_check.release_version(times_check.ROOT)
        linux = [f'nonpareil-plus-{version}-x86_64.AppImage', f'nonpareil-plus-{version}-amd64.deb']
        for name in linux:
            (self.folder / name).touch()
        said = io.StringIO()
        with contextlib.redirect_stdout(said):
            files = times_check.release_files(self.folder)
        self.assertEqual({path.name for path in files}, set(self.names()))
        self.assertEqual([line.split(':')[0] for line in said.getvalue().splitlines()],
                         [f'NOT CHECKED here {name}' for name in linux])

    def test_a_generated_file_has_the_time_of_its_newest_source(self):
        tracked = subprocess.check_output(['git', 'ls-files', '-z'], cwd=times_check.ROOT, text=True).split('\0')[:-1]
        old, new = 1600000000, 1700000000
        web = ('nonpareil_js.wasm', 'index.html', 'version.js', 'calculators/15c/15c.ncd', 'calculators/15c/15c-ce.ncd', 'calculators/19c/19c.ncd',
               'calculators/21/21-lp.ncd', 'calculators/75c/roms/IOROM.BIN', 'calculators/01/01.ncd',
               'cards/cards-hp65-math1/Math1-01A.vector', 'cards/cards-hp67-97-standard/SD-14A.vector')
        lite = ('15c.html', '15cce.html', '35.html', '41cx.html', '75c.html', 'index.html', 'COPYING', 'LICENSES/GPL-2.txt', 'README.txt')
        photo = [f'faceplate-pacs/photo/{name}' for name in (
            '10-photo/switch-1-0.png', '10-photo/switch-1-1.png', 'LICENSES/Jost-OFL.txt')]
        photo += ['assets/' + name for name in photo]
        apk = 'AndroidManifest.xml', 'resources.arsc', 'classes.dex'
        pac_versions = 'tools/data/faceplate-pac-versions.txt'
        source = 'nonpareil-plus/third_party/libxml2/Copyright', 'nonpareil-plus/third_party/libxml2/dict.c'
        for changed, kind, names, expected in (
                ('native/web.c', 'web', web, {'nonpareil_js.wasm'}),
                ('native/win32.c', 'web', web, set()),
                ('native/qt/main.cpp' if 'native/qt/main.cpp' in tracked else next(p for p in tracked if p.startswith('native/qt/')),
                 'web', web, set()),
                ('web/app.js', 'web', web, {'index.html'}),
                (pac_versions, 'web', web, {'index.html', 'version.js'}),
                ('VERSION', 'web', web, {'index.html', 'version.js', 'nonpareil_js.wasm'}),
                *((pac_versions, pac, apk[:2], {apk[0]}) for pac in ('classic', 'photo')),
                *(('tools/faceplate_pac.py', pac, apk[:2], set(apk[:2])) for pac in ('classic', 'photo')),
                ('VERSION', 'android', apk, {apk[0]}),
                ('android/app/build.gradle', 'android', apk, set(apk)),
                ('android/app/src/main/AndroidManifest.xml', 'android', apk, {apk[0]}),
                ('pacs/card-vector/cards-hp67-97-standard.cards', 'web', web, {web[-1]}),
                ('ncd/15c/15c-ce.ncd.tmpl', 'web', web, {'calculators/15c/15c-ce.ncd'}),
                ('ncd/15c/15c.rom', 'web', web, {'calculators/15c/15c.ncd', 'calculators/15c/15c-ce.ncd'}),
                ('roms/hp75/IOROM.BIN', 'web', web, {'calculators/75c/roms/IOROM.BIN'}),
                ('roms/hp01/HP01.obj', 'web', web, {'calculators/01/01.ncd'}),
                ('LICENSES/GPL-2.txt', 'lite', lite, {'15c.html', '15cce.html', '35.html', '41cx.html', '75c.html', 'LICENSES/GPL-2.txt'}),
                ('roms/hp75/IOROM.BIN', 'lite', lite, {'75c.html'}),
                ('ncd/15c/15c-ce.ncd.tmpl', 'lite', lite, set()),
                ('COPYING', 'lite', lite, {'COPYING'}),
                ('tools/package_lite.py', 'lite', lite, {'README.txt'}),
                ('native/web.c', 'lite', lite, set()),
                ('tools/data/photo-switches/10-1-1.png', 'photo', photo, {photo[1], 'assets/' + photo[1]}),
                ('tools/photo_faceplates.py', 'photo', photo, set()),
                ('third_party/jost/OFL.txt', 'photo', photo, {photo[2], 'assets/' + photo[2]}),
                ('third_party/libxml2-notices/Copyright', 'source', source, {source[0]}),
                ('CMakeLists.txt', 'source', source, {source[1]})):
            with self.subTest(changed, kind=kind):
                self.assertIn(changed, tracked)
                times = times_check.PackageTimes(epochs=dict.fromkeys(tracked, old) | {changed: new})
                self.assertEqual({name for name, epoch in times.files(names, kind).items() if epoch == new}, expected)

    def test_a_wrong_time_fails(self):
        name, right = 'faceplate-pacs/classic/35-classic/35.kml', 1700000000
        times = types.SimpleNamespace(files=lambda names, kind: dict.fromkeys(names, right))
        pac = self.folder / 'pac.zip'
        with contextlib.redirect_stdout(io.StringIO()):
            release_zip.write_zip(pac, {name: b'x'}, kind='classic', stamps={name: right})
            times_check.check(pac, 'classic', times, {}, None, {})
            release_zip.write_zip(pac, {name: b'x'}, kind='classic', stamps={name: right + 2})
            with self.assertRaises(AssertionError):
                times_check.check(pac, 'classic', times, {}, None, {})

    def test_a_copied_file_with_another_time_than_its_own_fails(self):
        # In a ZIP, an APK and a source ZIP, even where the rule for the name gives that other time.
        own, other = 1600000000, 1700000000
        blobs = {hashlib.sha1(b'blob 4\0copy').hexdigest(): ['a.png', 'b.png']}
        for kind, name in (('win64', 'faceplates/a.png'), ('android', 'assets/a.png'), ('photo', 'faceplate-pacs/a.png'),
                           ('photo-source', 'pac-source/a.png')):
            for data, epoch, right in (b'copy', own, True), (b'copy', own + 100, True), (b'copy', other, False), (b'made', other, True):
                with self.subTest(kind, data=data, epoch=epoch), contextlib.redirect_stdout(io.StringIO()):
                    times = types.SimpleNamespace(files=lambda names, kind, epoch=epoch: dict.fromkeys(names, epoch),
                                                  epochs={'a.png': own, 'b.png': own + 100})
                    archive = self.folder / 'package.zip'
                    release_zip.write_zip(archive, {name: data}, kind=kind, stamps={name: epoch})
                    with mock.patch.object(times_check, 'pac_source_stamps', lambda names, pac, times, epoch=epoch: (
                            dict.fromkeys(names, epoch), set())):
                        if right:
                            times_check.check(archive, kind, times, {}, None, blobs)
                        else:
                            with self.assertRaisesRegex(AssertionError, 'a time other than their own: ' + re.escape(name)):
                                times_check.check(archive, kind, times, {}, None, blobs)


class PackagedWebTests(Folder):
    """tools/run_web_tests.py: the scripts for a release's finished ZIPs."""
    def run_all(self, given):
        args = argparse.Namespace(packages=self.folder if given else None, slot=None, timeout=60)
        with mock.patch.object(run_web_tests, 'ROOT', self.folder / 'none'), \
                mock.patch('native_version.asset_names', lambda source: {'web': 'web.zip'}), \
                mock.patch.object(run_web_tests.subprocess, 'run') as program:
            program.return_value.returncode = 0
            results = [run_web_tests.run(ROOT / 'tools' / name, args, self.folder)[0]
                       for name in run_web_tests.PACKAGED if (ROOT / 'tools' / name).is_file()]
        return results, [call.args[0][2:] for call in program.call_args_list]

    def test_missing(self):
        for given, status in (False, 'SKIP'), (True, 'FAIL'):
            results, commands = self.run_all(given)
            self.assertEqual((set(results), commands), ({status}, []))

    def test_found(self):
        from faceplate_pac import pac_version
        names = [f'nonpareil-faceplates-{pac}-{pac_version(pac)[0]}.zip' for pac in run_web_tests.PACKAGED.values()]
        for name in ['web.zip', *names]:
            (self.folder / name).touch()
        self.found('web.zip', names)
        published = self.folder / 'published'   # pacs that this release does not hold
        published.mkdir()
        for name in names:
            (self.folder / name).rename(published / name)
        with mock.patch.dict(run_web_tests.os.environ, NP_PUBLISHED_PACS=str(published)):
            self.found('web.zip', names)

    def found(self, web, names):
        results, commands = self.run_all(True)
        self.assertEqual(set(results), {'PASS'})
        for command in commands:
            self.assertEqual(Path(command[0]).name, web)
            self.assertIn(Path(command[1]).name, names)


if __name__ == '__main__':
    unittest_main()
