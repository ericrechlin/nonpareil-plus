#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every skin models.json offers ships in the Web and Windows ZIPs.

Regression for the 0.15 candidate: tools/verify_android_assets.validate_assets
ignored models.json "adaptive" entries, so package_web.py and package_native.py
left out every <id>-adaptive/ folder while the Web skin menu still offered
"HP-15C Adaptive". Host-only, on a synthetic catalog: the real
Web packager writes a ZIP and the Windows packager's payload is dry-run, then
tools/check_package_skins.py must resolve every offered skin (stock, variant,
adaptive: KML, NCD, images, face and fonts) in both, and validate_assets must
reject a damaged adaptive skin.
"""
from copy import deepcopy
import json
import os
import posixpath
import re
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from card_pac_assets import stage  # noqa: E402
from program_library import stage as stage_programs  # noqa: E402
import program_library  # noqa: E402
from check_package_skins import check, check_payload, check_zip  # noqa: E402
from release_notices import ROOT as NOTICE_ROOT, WEB_SDK, app_notices, app_sources
from package_native import user_documents, win64_payload  # noqa: E402
from package_web import MODULES, RUNTIME, package  # noqa: E402
from runtime_layout import runtime_files  # noqa: E402
from verify_android_assets import ROOT, validate_assets  # noqa: E402
import adaptive_only  # noqa: E402
import package_linux  # noqa: E402
import package_macos  # noqa: E402
import package_web  # noqa: E402
from web_assets import named  # noqa: E402

ADAPTIVE = ['x.face', 'x.kml', 'x.ncd', 'Font-x.ttf', 'Font-Bold-x.ttf']


class SkinPackageFixture(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.libraries = Path(temp.name)
        # program_library.build() compiles the whole library from the repository sources (about 2.5 s)
        # and validate_assets calls it on every check; the sources do not change during the run.
        built = program_library.build()
        memo = patch.object(program_library, 'build', lambda: dict(built))
        memo.start()
        cls.addClassCleanup(memo.stop)
        cls.card_inventory = stage(ROOT / 'pacs', cls.libraries / 'cards')
        cls.program_inventory = stage_programs(cls.libraries / 'programs')

    def setUp(self):
        # The synthetic payload has no commit history. Give the real ZIP writer
        # explicit fixture times. check_package_times.py audits release inputs.
        times = patch('release_zip.file_times', side_effect=lambda names, *_:
                      {name: 1600000001 + len(name) for name in names})
        times.start()
        self.addCleanup(times.stop)
        # These cover the path that ships every variant; the adaptive-only path
        # (the default since 0.16) is AdaptiveOnlyTest's.
        self.addCleanup(setattr, adaptive_only, 'SHIP_ADAPTIVE_ONLY', adaptive_only.SHIP_ADAPTIVE_ONLY)
        adaptive_only.SHIP_ADAPTIVE_ONLY = False
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.source, self.build, self.assets = (self.root / n for n in ('source', 'build', 'calculators'))
        put = self.put
        put(self.source / 'nui/x/x.kml')
        for name in ('COPYING', 'CREDITS', 'FACEPLATE-PACS.md', 'README.md', 'doc/package/README.md',
                     'doc/package/doc/hp75.md', 'LICENSES/GPL-2.txt', 'doc/native/guide.md',
                     'third_party/lodepng/lodepng.h', 'third_party/hpprinter/README.md',
                     'ncd/16c-extended/README.md'):
            put(self.source / name)
        # The real pac sources (read only), staged text-only beside the calculators.
        (self.source / 'pacs').symlink_to(ROOT / 'pacs', target_is_directory=True)
        for name in app_sources(NOTICE_ROOT).values():
            notice = self.source / name
            if not notice.is_file() and not name.startswith('pacs/'):
                self.put(notice, (NOTICE_ROOT / name).read_bytes())
        for name in WEB_SDK.values():
            self.put(self.build / name)
        upstream = self.build / '_deps/libxml2-src'
        for name, copy in (
            ('Copyright', 'Copyright'), ('dict.c', 'dict.c.txt'),
            ('list.c', 'list.c.txt'), ('timsort.h', 'timsort.h.txt'),
        ):
            self.put(upstream / name, (NOTICE_ROOT / 'third_party/libxml2-notices' / copy).read_bytes())
        for name in list(RUNTIME) + ['nonpareil.exe']:
            put(self.build / name)
        # The page names each file the packager stamps with its hash (package_web.PAGE_FILES).
        put(self.build / 'index.html', ('<link href="style.css"><link href="favicon.ico">'
                                        '<link href="app.webmanifest"><link href="apple-touch-icon.png">'
                                        '<script src="version.js"></script><script src="app.js"></script>').encode())
        for folder in ('x', 'x-landscape'):
            put(self.assets / folder / 'x.kml', b'global image "face.png" end\n')
            put(self.assets / folder / 'x.ncd', b'model data')
            put(self.assets / folder / 'face.png')
        adaptive = self.assets / 'x-adaptive'
        put(adaptive / 'x.kml', b'global\n title "HP-X Adaptive"\n model "x"\n face "x.face"\nend\n')
        put(adaptive / 'x.face', b'face 1\nsize 558 350\nfont regular "Font-x.ttf"\nfont bold "Font-Bold-x.ttf"\n')
        put(adaptive / 'x.ncd', b'model data')
        put(adaptive / 'Font-x.ttf')
        put(adaptive / 'Font-Bold-x.ttf')
        for name in MODULES:
            put(self.assets / 'modules' / name)
        put(self.source / 'doc/native/back-labels-sources.txt')
        # The skin tests only edit the calculator fixture. Package the same
        # real, read-only libraries in each test without restaging them.
        for library in ('cards', 'programs'):
            (self.root / library).symlink_to(self.libraries / library, target_is_directory=True)
        self.document = {'failures': {}, 'card_pacs': deepcopy(self.card_inventory),
                         'program_library': deepcopy(self.program_inventory), 'models': [
            {'id': 'x', 'default_skin': 'adaptive',
             'variants': [{'model': 'x', 'variant': 'landscape', 'files': ['x.kml', 'x.ncd', 'face.png']}],
             'adaptive': {'variant': 'adaptive', 'display_label': 'HP-X Adaptive', 'files': list(ADAPTIVE)}}]}
        self.write_manifest()

    @staticmethod
    def put(path, data=b'fixture'):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)

    def write_manifest(self):
        self.put(self.assets / 'models.json', json.dumps(self.document).encode())

    def rejects(self, pattern):
        with self.assertRaisesRegex(ValueError, pattern):
            validate_assets(self.assets, self.source / 'nui')


class PackageSkinsTest(SkinPackageFixture):
    def test_desktop_catalog_preserves_only_bundled_ids_in_order(self):
        prepared = (self.assets / 'models.json').read_bytes()
        windows = win64_payload(self.build, self.assets, self.source)
        with patch.object(package_linux, 'check_exe'), patch.object(package_linux, 'qt_notices', return_value={}):
            linux = package_linux.payload(self.build / 'nonpareil.exe', self.assets, self.source)
        with patch.object(package_macos, 'check_exe'):
            macos = package_macos.payload(self.build / 'nonpareil.exe', self.assets, self.source)
        expected = [{'id': entry['id']} for entry in self.card_inventory['collections']]
        self.assertTrue(expected)
        for platform, files in (('windows', windows), ('linux', linux), ('macos', macos)):
            with self.subTest(platform=platform):
                self.assertEqual(list(json.loads(files['models.json'])), ['card_pacs'])
                self.assertEqual(json.loads(files['models.json']), {'card_pacs': {'collections': expected}})
                self.assertIn('faceplates/variants.txt', files)
        self.assertEqual((self.assets / 'models.json').read_bytes(), prepared)
        web = package_web.payload(self.build, self.assets, self.source)
        self.assertEqual(json.loads(web['models.json'])['card_pacs'], self.card_inventory)
        windows['models.json'] = b'{"card_pacs":{"collections":[]}}'
        problems, _ = check_payload(windows, self.document)
        self.assertIn('models.json: expected the ordered IDs of the packaged card collections', problems)

    def test_license_files_for_each_reader(self):
        for platform in ('windows', 'linux', 'macos', 'web', 'android'):
            with self.subTest(platform=platform):
                files = app_notices(platform, self.source, self.build)
                self.assertNotIn('LICENSES/logo_code.gif', list(files))
                self.assertIn('LICENSES/CC-BY-SA-2.5.html', files)
                self.assertIn(b'License Grant', files['LICENSES/index.html'])
                for name in ('LICENSES/catalog.tsv', 'LICENSES/CC-BY-SA-2.5-display.txt'):
                    self.assertEqual(name in files, platform == 'android', name)
                if platform == 'android':
                    for row in files['LICENSES/catalog.tsv'].decode().splitlines():
                        self.assertIn(row.split('\t')[1], files)

    def test_web_zip_ships_every_offered_skin(self):
        output = self.root / 'web.zip'
        package(self.build, self.assets, output, self.source)
        with zipfile.ZipFile(output) as archive:
            names = set(archive.namelist())
        for name in ADAPTIVE:
            path = 'calculators/x/x.ncd' if name == 'x.ncd' else 'faceplates/x-adaptive/' + name
            self.assertIn(named(path, (self.assets / 'x-adaptive' / name).read_bytes()), names)
        self.assertEqual(check_zip(output), ([], 3))

    def test_windows_payload_carries_notices_and_only_user_documents(self):
        # The README and the guides of doc/package go in; the rest of doc/ is for developers, who have the source archive
        # (tests/test_card_pac_packaging.py packages it). The Windows ZIP carries the
        # program, its runtime assets and the licence and notice texts.
        names = set(win64_payload(self.build, self.assets, self.source))
        self.assertEqual({n for n in names if n.startswith('doc/')}, {'doc/hp75.md'})
        self.assertFalse(any(n.startswith(('ncd/', 'back-labels/')) for n in names))
        self.assertNotIn('FACEPLATE-PACS.md', names)
        self.assertEqual(win64_payload(self.build, self.assets, self.source)['README.md'],
                         self.source / 'doc/package/README.md')

    def test_links_of_the_packaged_documents_are_in_the_package(self):
        documents = user_documents(ROOT)
        self.assertIn('README.md', documents)
        linked = {'README.md'}
        for name, path in documents.items():
            for target in re.findall(r'\]\(([^)#\s]+)', path.read_text(encoding='utf-8')):
                if not target.startswith(('http://', 'https://')):
                    self.assertIn(posixpath.normpath(posixpath.join(posixpath.dirname(name), target)), documents, name)
                    linked.add(posixpath.normpath(posixpath.join(posixpath.dirname(name), target)))
        self.assertEqual(linked, set(documents), 'a guide that nothing links to')

    def test_windows_payload_is_complete(self):
        names = set(win64_payload(self.build, self.assets, self.source))
        self.assertLessEqual({'nonpareil.exe', 'README.md', 'COPYING', 'CREDITS',
                              'LICENSES/GPL-2.txt', 'LICENSES/libxml2-Copyright.txt',
                              'LICENSES/lodepng-license-and-header.txt', 'models.json',
                              'faceplates/x-adaptive/x.face', 'modules/' + MODULES[0]}, names)

    def test_win64_payload_ships_every_offered_skin(self):
        files = win64_payload(self.build, self.assets, self.source)
        for name in ADAPTIVE:
            self.assertIn('calculators/x/x.ncd' if name == 'x.ncd' else 'faceplates/x-adaptive/' + name, files)
        self.assertEqual(check_payload(files, self.document), ([], 3))
        del files['faceplates/x-adaptive/x.kml']
        problems, count = check_payload(files, self.document)
        self.assertEqual(count, 3)
        self.assertIn("x skin 'HP-X Adaptive': faceplates/x-adaptive/x.kml is missing", problems)

    def test_validate_assets_requires_adaptive_files(self):
        self.assertTrue({Path('x-adaptive') / n for n in ADAPTIVE} <= validate_assets(self.assets, self.source / 'nui'))

    def test_missing_adaptive_font_is_rejected(self):
        (self.assets / 'x-adaptive/Font-Bold-x.ttf').unlink()
        self.rejects('Missing prepared asset: x-adaptive/Font-Bold-x.ttf')

    def test_manifest_omitting_the_face_is_rejected(self):
        self.document['models'][0]['adaptive']['files'].remove('x.face')
        self.write_manifest()
        self.rejects(r"manifest omits required files \['x.face'\]")

    def test_stale_adaptive_ncd_is_rejected(self):
        self.put(self.assets / 'x-adaptive/x.ncd', b'old data')
        self.rejects('x-adaptive: NCD differs')

    def test_adaptive_folder_without_manifest_entry_is_rejected(self):
        del self.document['models'][0]['adaptive']
        self.write_manifest()
        self.rejects('x-adaptive: present but models.json offers no adaptive skin')

    def test_checker_reports_an_offered_skin_without_its_files(self):
        document = json.dumps(self.document).encode()
        members = {'models.json': document,
                   'faceplates/x/x.kml': b'global image "face.png" end\n', 'calculators/x/x.ncd': b'',
                   'faceplates/x/face.png': b'', 'faceplates/x-landscape/x.kml': b'image "face.png"',
                   'faceplates/x-adaptive/x.kml': b'face "x.face"',
                   'faceplates/x-adaptive/x.face': b'font regular "Font-x.ttf"\n'}
        problems, count = check(members, members.__getitem__)
        self.assertEqual(count, 3)
        self.assertIn("x skin 'landscape': faceplates/x-landscape/face.png is missing", problems)
        self.assertIn("x skin 'HP-X Adaptive': faceplates/x-adaptive/Font-x.ttf is missing", problems)
        self.assertIn("x skin 'HP-X Adaptive': faceplates/x-adaptive/Font-Bold-x.ttf is missing", problems)


class AdaptiveOnlyTest(SkinPackageFixture):
    """0.16 (step 3 is adaptive_only.SHIP_ADAPTIVE_ONLY):
    a package of only the adaptive faces is valid, and a bitmap skin left in
    it is caught. Same fixture as PackageSkinsTest."""

    def strip_bitmaps(self):
        for folder in ('x', 'x-landscape'):
            shutil.rmtree(self.assets / folder)
        self.document = adaptive_only.shipped_models(self.document)
        self.write_manifest()

    def test_shipped_models_drops_the_bitmap_skins(self):
        shipped = adaptive_only.shipped_models(self.document)['models'][0]
        self.assertEqual((shipped['stock'], shipped['variants'], shipped['default_skin']), (False, [], 'adaptive'))
        self.assertEqual(self.document['models'][0]['variants'][0]['variant'], 'landscape')  # a copy

    def test_adaptive_only_tree_validates_and_packages(self):
        self.strip_bitmaps()
        required = validate_assets(self.assets, self.source / 'nui')
        self.assertFalse(any(p.parts[0] in ('x', 'x-landscape') for p in required), required)
        output = self.root / 'web.zip'
        package(self.build, self.assets, output, self.source)
        self.assertEqual(check_zip(output), ([], 1))
        self.assertEqual(check_payload(win64_payload(self.build, self.assets, self.source), self.document), ([], 1))

    def test_stray_bitmap_in_adaptive_only_tree_is_rejected(self):
        self.strip_bitmaps()
        self.put(self.assets / 'x' / 'x.kml', b'global image "face.png" end\n')
        self.rejects('present but models.json says "stock": false')

    def test_adaptive_only_needs_an_adaptive_face(self):
        self.strip_bitmaps()
        self.document['models'][0].pop('adaptive')
        self.write_manifest()
        self.rejects('no adaptive face')

    def test_checker_reports_an_unlisted_skin_folder(self):
        self.strip_bitmaps()
        files = win64_payload(self.build, self.assets, self.source)
        files['faceplates/x-landscape/x.kml'] = b'global end\n'
        problems, _ = check_payload(files, self.document)
        self.assertEqual(problems, ['faceplates/x-landscape/x.kml: in a skin folder the catalog does not offer'])

    def test_flag_on_packages_only_adaptive_faces(self):
        """The step 3 flip itself, from the development tree with its bitmaps."""
        self.addCleanup(setattr, adaptive_only, 'SHIP_ADAPTIVE_ONLY', adaptive_only.SHIP_ADAPTIVE_ONLY)
        adaptive_only.SHIP_ADAPTIVE_ONLY = True
        output = self.root / 'web.zip'
        package_web.package(self.build, self.assets, output, self.source)
        with zipfile.ZipFile(output) as archive:
            names = archive.namelist()
            shipped = json.loads(archive.read('models.json'))
        self.assertFalse([n for n in names if n.startswith(('faceplates/x/', 'faceplates/x-landscape/'))])
        self.assertEqual(adaptive_only.check_shipped(names), [])
        self.assertEqual(shipped['models'][0]['stock'], False)
        self.assertEqual(check_zip(output), ([], 1))

    def test_flag_on_windows_payload_and_android_prune(self):
        """The step 3 flip for the Windows ZIP and the APK's assets copy."""
        self.addCleanup(setattr, adaptive_only, 'SHIP_ADAPTIVE_ONLY', adaptive_only.SHIP_ADAPTIVE_ONLY)
        adaptive_only.SHIP_ADAPTIVE_ONLY = True
        files = win64_payload(self.build, self.assets, self.source)
        self.assertEqual(adaptive_only.check_shipped(files), [])
        self.assertEqual(check_payload(files, adaptive_only.shipped_models(self.document)), ([], 1))
        self.assertNotIn('models', json.loads(files['models.json']))
        android = self.root / 'android'
        shutil.copytree(self.assets, android)
        self.assertEqual(adaptive_only.prune_tree(android), ['x', 'x-landscape'])
        self.assertEqual(sorted(p.name for p in android.iterdir()), ['models.json', 'modules', 'x-adaptive'])
        # The APK and the development runtime still need the full catalog.
        staged = runtime_files(android, validate_assets(android, self.source / 'nui'))
        self.assertEqual(json.loads(staged['models.json'])['models'][0]['adaptive']['files'],
                         [n for n in ADAPTIVE if not n.endswith('.ncd')])


if __name__ == '__main__':
    unittest.main()
