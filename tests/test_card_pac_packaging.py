#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Runtime ZIP/APK path and completeness checks; no emulator/toolchain required."""
import hashlib
import json
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
from urllib.request import urlopen
import xml.etree.ElementTree as ET
import zipfile
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from card_pac_assets import ROOT, runtime_files, stage, validate
from program_library import build as program_files, stage as stage_programs  # noqa: E402
from release_notices import ROOT as NOTICE_ROOT, WEB_SDK, app_notices, app_sources, file_bytes
from package_native import package as native_package
from package_web import package as web_package, RUNTIME, MODULES
from verify_android_assets import validate_assets
from runtime_layout import runtime_files as calculator_files
from native_version import asset_names
import adaptive_only


class CardPackagingTest(unittest.TestCase):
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
        self.temp = tempfile.TemporaryDirectory(); self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.source, self.build = self.root / 'source', self.root / 'build'
        self.assets = self.root / 'prepared/calculators'
        self.cards = self.assets.parent / 'cards'
        shutil.copytree(ROOT / 'pacs', self.source / 'pacs')
        # Source-only material must not leak even when present locally.
        self.put(self.source / 'pacs/manuals-hp65/manual.pdf', b'not runtime')
        self.put(self.source / 'pacs/cards-hp65-ee1/download.zip', b'not runtime')
        for name in ('README.md', 'COPYING', 'CREDITS', 'FACEPLATE-PACS.md', 'LICENSES/GPL-3.txt',
                     'third_party/lodepng/lodepng.h', 'third_party/hpprinter/README.md',
                     'ncd/16c-extended/README.md'):
            self.put(self.source / name)
        # Asset names derive from the source VERSION,
        # and the source ZIP lists the tree like the real checkout (a repo).
        self.put(self.source / 'VERSION',
                 b'# fixture version\nname=9.99-fixture\ncode=999\n')
        subprocess.run(['git', 'init', '-q'], cwd=self.source, check=True,
                       stdout=subprocess.DEVNULL)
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
        for name in (*RUNTIME, 'nonpareil.exe'):
            self.put(self.build / name)
        # package_web stamps each file the page names with its hash, so the page names them once.
        self.put(self.build / 'index.html', b'<link rel="stylesheet" href="style.css"><link rel="icon" href="favicon.ico">'
                                            b'<link href="app.webmanifest"><link href="apple-touch-icon.png">'
                                            b'<script src="version.js"></script><script src="app.js"></script>')
        for name in MODULES:
            self.put(self.assets / 'modules' / name)
        self.put(self.source / 'doc/native/back-labels-sources.txt')
        self.document = {'models': [], 'failures': {},
                         'card_pacs': stage(self.source / 'pacs', self.cards),
                         'program_library': stage_programs(self.assets.parent / 'programs')}
        for model in ('65', '67', '97'):
            self.put(self.source / 'nui' / model / (model + '.kml'))
            names = [model + '.kml', model + '.ncd', 'face.png']
            for folder in (model, model + '-portrait'):
                for name in names:
                    self.put(self.assets / folder / name,
                             b'image "face.png"\n' if name.endswith('.kml') else b'fixture')
            self.document['models'].append({'id': model, 'default_skin': '', 'variants': [
                {'model': model, 'variant': 'portrait', 'files': names}]})
        self.write_manifest()
        self.apk = self.root / 'packaging-fixture.apk'  # asset fixture, not an installable APK
        self.make_apk()

    def put(self, path, data=b'fixture'):
        path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(data)

    def write_manifest(self):
        self.put(self.assets / 'models.json', json.dumps(self.document).encode())

    def make_apk(self, missing=None, wrong_prefix=False):
        with zipfile.ZipFile(self.apk, 'w') as archive:
            for name, value in app_notices("android", self.source).items():
                archive.writestr('assets/' + name, file_bytes(value))
            for name, value in calculator_files(self.assets, validate_assets(self.assets, self.source / 'nui')).items():
                archive.writestr('assets/' + name, value if isinstance(value, bytes) else value.read_bytes())
            files, _ = runtime_files(self.source / 'pacs')
            for relative in files:
                if relative == missing:
                    continue
                prefix = 'assets/calculators/cards/' if wrong_prefix else 'assets/cards/'
                archive.write(self.cards / relative, prefix + relative.as_posix())
            for relative in program_files():
                archive.write(self.assets.parent / 'programs' / relative, 'assets/programs/' + relative)

    def assert_loadable(self, archive, prefix):
        names = archive.namelist()
        self.assertEqual([n for n in names if n.startswith(prefix) and n.lower().endswith('.json')], [])
        sources = {p.parent.name: p for p in (self.source / 'pacs').glob('*/manifest.xml')}
        manifests = [prefix + c + '/manifest.xml' for c in sources]
        runtime, _ = runtime_files(self.source / 'pacs')
        expected = {prefix + p.as_posix() for p in runtime}
        self.assertEqual({n for n in names if n.startswith(prefix) and not n.endswith('/')}, expected)
        for relative, content in runtime.items():
            self.assertEqual(archive.read(prefix + relative.as_posix()), content)
        for name in manifests:
            manifest = archive.read(name)
            self.assertFalse(b'.json' in manifest.lower(), f'{name} refers to a JSON file')
            library = ET.fromstring(manifest); cards = library.findall('card')
            source = ET.parse(sources[Path(name).parent.name]).getroot()
            expected = source.findall('card')
            identity = lambda c: (c.findtext('pac'), c.findtext('id'), c.findtext('file'),
                                  c.get('kind', 'hp65-prog'))
            self.assertEqual(len(cards), len(expected))
            self.assertEqual([identity(c) for c in cards], [identity(c) for c in expected])
            self.assertEqual([p.attrib for p in library.findall('pac')],
                             [p.attrib for p in source.findall('pac')])
            for card in cards:
                path = str(Path(name).parent / card.findtext('file'))
                self.assertIn(path, names)
                data = archive.read(path)
                if card.get('kind', 'hp65-prog') == 'hp65-prog':
                    self.assertTrue(data.startswith(b'PROG '))
                else:
                    self.assertEqual(ET.fromstring(data).tag, 'magcard')
            readme = str(Path(name).parent / 'README.md')
            self.assertIn(readme, names)
            self.assertNotIn(b'.json', archive.read(readme).lower(), readme)
        ee2_prefix = prefix + 'cards-hp65-ee2/'
        ee2 = ET.fromstring(archive.read(ee2_prefix + 'manifest.xml'))
        ee2_cards = {card.findtext('id'): card for card in ee2.findall('card')}
        self.assertEqual(len(ee2_cards), 40)
        for side, code, step, instruction, note in (
            ('10A', 592, 46, '34 03', 'misprints the code at step 46'),
            ('25A1', 609, 38, '84', 'ends with R/S'),
            ('25A2', 610, 75, '81', 'correct operation is division'),
            ('25A3', 611, None, None, 'photo of the physical card confirms edge code 611'),
        ):
            card = ee2_cards['EE2-' + side]
            path = ee2_prefix + card.findtext('file')
            self.assertIn(note, card.findtext('provenance'))
            self.assertIn(f'code: {code}\n', archive.read(path + '.vector').decode())
            if step:
                self.assertEqual(archive.read(path).decode().splitlines()[step], instruction)
            if side == '10A':
                self.assertEqual(archive.read(path).decode().splitlines()[48:51], ['01', '83', '05'])
        for pac, side, code, printed_id in (
            ('navigation', 'NAV1-12B', 456, 'NAV 1-12B'),
            ('navigation', 'NAV1-16A', 578, 'NAV 1-16B'),
            ('navigation', 'NAV1-16B', 578, 'NAV 1-16B'),
            ('medical', 'Med1-01A1', 81, 'MED 1-01A1'),
            ('chemical', 'ChmE1-14A3', 444, 'CHM E1-14A3'),
            ('machine', 'MD1-10A1', 623, 'MD1-10B1'),
            ('machine', 'MD1-10B1', 623, 'MD1-10B1'),
        ):
            root = prefix + f'cards-hp65-{pac}/'
            catalog = ET.fromstring(archive.read(root + 'manifest.xml'))
            card = catalog.find(f'card[id="{side}"]')
            self.assertIsNotNone(card)
            self.assertIn(f'edge code {code}', card.findtext('provenance'))
            self.assertIn('physical card photo', card.findtext('provenance').lower())
            if side == 'NAV1-16B':
                self.assertIn('6.3114', card.findtext('provenance'))
                self.assertEqual(card.findtext('steps'), '98')
                self.assertEqual(archive.read(root + 'NAV1-16B.prog').decode().splitlines()[:2], ['PROG 98', '15'])
            if side == 'MD1-10B1':
                self.assertEqual(card.findtext('steps'), '92')
                self.assertEqual(archive.read(root + 'MD1-10B1.prog').decode().splitlines()[:2], ['PROG 92', '33 01'])
                self.assertIn('49 card-1 answers', card.findtext('provenance'))
            if side in ('NAV1-16A', 'MD1-10A1'):
                self.assertIn('B printing', card.findtext('provenance'))
                self.assertIn('loads the manual’s A', card.findtext('provenance'))
            artwork = archive.read(root + card.findtext('file') + '.vector').decode().splitlines()
            self.assertIn(f'code: {code}', artwork)
            self.assertIn(f'id: {printed_id}', artwork)
        for pac, side, code, step, instruction, note in (
            ('chemical', 'ChmE1-06A5', 425, None, None, 'HP gives no worked example'),
            ('machine', 'MD1-03A', 499, None, None, 'misprints the code at step 76'),
            ('machine', 'MD1-04A1', 500, 34, '35 08', 'either roll gives the same solution'),
            ('machine', 'MD1-04A2', 501, None, None, 'MD1-04A1'),
        ):
            root = prefix + f'cards-hp65-{pac}/'
            catalog = ET.fromstring(archive.read(root + 'manifest.xml'))
            card = catalog.find(f'card[id="{side}"]')
            self.assertIsNotNone(card)
            path = root + card.findtext('file')
            self.assertIn(note, card.findtext('provenance'))
            self.assertIn(f'code: {code}', archive.read(path + '.vector').decode().splitlines())
            if step:
                self.assertEqual(archive.read(path).decode().splitlines()[step], instruction)
            if side == 'MD1-03A':
                steps = archive.read(path).decode().splitlines()
                self.assertEqual(len(steps), 63)
                self.assertEqual(steps[0], 'PROG 62')
        business = ET.fromstring(archive.read(prefix + 'cards-hp67-97-business/manifest.xml'))
        self.assertTrue(any(c.findtext('id') == 'BD19A' and
                            c.findtext('file') == 'BD-19A.xml' and
                            c.get('kind') == 'hp67-xml' for c in business.findall('card')))
        self.assertFalse(any(n.startswith(prefix) and n.endswith(('.pdf', '.zip', '.txt', '.listing', '.examples')) for n in names))

    def test_all_three_runtime_roots_and_real_card_data(self):
        windows = native_package(self.build, self.assets, self.apk, self.root / 'native-dist',
                                 self.source, include_source=False)
        web = self.root / 'web.zip'; web_package(self.build, self.assets, web, self.source)
        with zipfile.ZipFile(windows) as archive:
            self.assertFalse(any(n.startswith(('back-labels/', 'ncd/')) for n in archive.namelist()))
        for path, prefix in ((windows, 'cards/'), (web, 'cards/'), (self.apk, 'assets/cards/')):
            with zipfile.ZipFile(path) as archive:
                self.assert_loadable(archive, prefix)
                self.assertFalse(any(n.startswith(('pacs/', 'assets/pacs/')) for n in archive.namelist()))
                extracted = self.root / ('extract-' + path.stem)
                archive.extractall(extracted)
                for manifest in extracted.glob(prefix + '*/manifest.xml'):
                    for card in ET.parse(manifest).getroot().findall('card'):
                        self.assertTrue((manifest.parent / card.findtext('file')).is_file())

    def test_web_serves_canonical_card(self):
        shutil.copyfile(ROOT / 'web/serve.py', self.build / 'serve.py')
        web = self.root / 'web.zip'
        web_package(self.build, self.assets, web, self.source)
        extracted = self.root / 'web'
        with zipfile.ZipFile(web) as archive:
            archive.extractall(extracted)
            card_pacs = json.loads(archive.read('models.json'))['card_pacs']
            self.assertNotIn('aliases', card_pacs)
            self.assertNotIn('file_aliases', card_pacs)
        canonical = '/cards/cards-hp65-standard/STD-08A.prog'
        server = subprocess.Popen([sys.executable, str(extracted / 'serve.py'), '0'],
                                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        try:
            started = server.stdout.readline()
            base = started.removeprefix('Serving Nonpareil at ').strip().rstrip('/')
            self.assertTrue(base.startswith('http://127.0.0.1:'), started)
            with urlopen(base + canonical, timeout=5) as response:
                self.assertEqual(response.read(), (extracted / canonical.lstrip('/')).read_bytes())
        finally:
            server.terminate()
            server.wait(timeout=5)
            server.stdout.close()

    def test_doc_folder_ships_in_the_source_archive_only(self):
        # The real packager. doc/ (design specs, test scenarios) is for
        # developers: the source archive carries it, the Windows ZIP none of it. Development
        # evidence stays out of both (tools/source_policy.py).
        docs = ('doc/native/design.md',
                'doc/keyboard_fsm.dia', 'doc/native/back-labels-sources.txt', 'ncd/16c-extended/README.md')
        self.put(self.source / 'doc/native/evidence/release-0.67/run.log')
        xml = self.build / '_deps/libxml2-src'
        self.put(xml / 'parser.c')
        self.put(xml / 'include/libxml/parser.h')
        self.put(xml / 'doc/manual.html')
        self.put(xml / 'result/expected.xml')
        self.put(xml / 'test/input.xml')
        for name in docs:
            self.put(self.source / name)
        dist = self.root / 'doc-dist'
        subprocess.run(['git', 'add', '.'], cwd=self.source, check=True)
        windows = native_package(self.build, self.assets, self.apk, dist, self.source, include_source=True)
        with zipfile.ZipFile(windows) as archive:
            self.assertEqual([n for n in archive.namelist() if n.startswith('doc/')], [])
        with zipfile.ZipFile(dist / asset_names(self.source)['source']) as archive:
            names = set(archive.namelist())
        self.assertLessEqual({'nonpareil-plus/' + n for n in docs}, names)
        self.assertNotIn('nonpareil-plus/LICENSES/logo_code.gif', names)
        self.assertNotIn('nonpareil-plus/doc/native/evidence/release-0.67/run.log', names)
        self.assertIn('nonpareil-plus/nui/stock-art-omitted.txt', names)
        vendor = 'nonpareil-plus/third_party/libxml2/'
        self.assertEqual({name.removeprefix(vendor) for name in names
                          if name.startswith(vendor) and not name.endswith('/')},
                         {'Copyright', 'dict.c', 'list.c', 'timsort.h', 'parser.c', 'include/libxml/parser.h'})

    def test_release_asset_names_carry_the_version(self):
        # Every asset package_native writes is named
        # from the source VERSION, and SHA256SUMS lists exactly those names.
        names = asset_names(self.source)
        self.assertEqual(names, {'win64': 'nonpareil-plus-9.99-win64.zip',
                                 'apk': 'nonpareil-plus-9.99.apk',
                                 'web': 'nonpareil-plus-9.99-web.zip',
                                 'source': 'nonpareil-plus-9.99-source.zip'})
        dist = self.root / 'named-dist'
        self.put(dist / names['web'])
        self.put(dist / 'nonpareil-plus-9.98-web.zip')
        self.put(dist / 'unrelated.apk')
        subprocess.run(['git', 'add', '.'], cwd=self.source, check=True)
        windows = native_package(self.build, self.assets, self.apk, dist,
                                 self.source, include_source=True)
        self.assertEqual(windows.name, names['win64'])
        for kind in ('win64', 'apk', 'source'):
            self.assertTrue((dist / names[kind]).is_file(), names[kind])
        self.assertFalse((dist / 'nonpareil-plus-win64.zip').exists())
        manifest = (dist / 'SHA256SUMS').read_text().splitlines()
        for line in manifest:
            digest, name = line.split('  ', 1)
            self.assertEqual(hashlib.sha256((dist / name).read_bytes()).hexdigest(), digest)
        self.assertEqual(sorted(line.split('  ')[1] for line in manifest),
                         sorted(names.values()))
        native_package(self.build, self.assets, self.apk, dist, self.source, include_source=False)
        manifest = (dist / 'SHA256SUMS').read_text().splitlines()
        self.assertEqual(sorted(line.split('  ')[1] for line in manifest),
                         sorted(names[kind] for kind in ('win64', 'apk', 'web')))


    def test_missing_and_stale_cards_rejected(self):
        card = self.cards / 'cards-hp65-standard/STD-01A.prog'; original = card.read_bytes()
        for content in (None, b'PROG 0\n'):
            if content is None:
                card.unlink()
            else:
                card.write_bytes(content)
            with self.assertRaisesRegex(ValueError, 'runtime card asset'):
                validate_assets(self.assets, self.source / 'nui')
            card.write_bytes(original)

    def test_missing_inventory_rejected(self):
        del self.document['card_pacs']; self.write_manifest()
        with self.assertRaisesRegex(ValueError, 'inventory'):
            validate_assets(self.assets, self.source / 'nui')

    def test_apk_missing_or_misplaced_cards_preserves_existing_zip(self):
        output = self.root / 'dist'; output.mkdir()
        previous = output / asset_names(self.source)['win64']; previous.write_bytes(b'existing')
        for missing, misplaced in ((Path('cards-hp67-97-business/BD-19A.xml'), False), (None, True)):
            self.make_apk(missing, misplaced)
            with self.assertRaisesRegex(ValueError, 'APK required asset'):
                native_package(self.build, self.assets, self.apk, output, self.source, False)
            self.assertEqual(previous.read_bytes(), b'existing')

    def test_runtime_extras_rejected_and_restage_cleans_generated_tree(self):
        stale = self.cards / 'cards-hp67-97-business/evidence.json'
        self.put(stale, b'{}')
        with self.assertRaisesRegex(ValueError, 'Unexpected runtime'):
            validate(self.cards, self.document['card_pacs'], self.source / 'pacs')
        self.assertEqual(stage(self.source / 'pacs', self.cards), self.document['card_pacs'])
        self.assertFalse(stale.exists())

    def test_bad_source_card_reference_and_missing_source_declined_before_stage(self):
        manifest = self.source / 'pacs/cards-hp67-97-business/manifest.xml'
        original = manifest.read_bytes()
        for bad in (b'../BD-19A.xml', b'absent.xml'):
            manifest.write_bytes(original.replace(b'<file>BD-19A.xml</file>', b'<file>' + bad + b'</file>'))
            with self.assertRaises(ValueError):
                stage(self.source / 'pacs', self.cards)
            self.assertEqual((self.cards / 'cards-hp67-97-business/manifest.xml').read_bytes(), original)

    def test_source_tree_cannot_be_runtime_destination(self):
        with self.assertRaisesRegex(ValueError, 'separate'):
            stage(self.source / 'pacs', self.source / 'pacs')


class NoScannedArtGuardTest(unittest.TestCase):
    """The release packagers (Windows ZIP, Web ZIP) and the APK build's Gradle
    preBuild asset check no longer know of the scanned card art (the drawn cards,
    <card>.vector, replaced it): whatever NP_CARD_ART holds, they fail only on
    their own terms."""

    def tools(self, root):
        missing = root / 'absent'
        return {
            'package_native': (['--windows-build', str(missing), '--calculators', str(missing / 'calculators'),
                                '--apk', str(missing / 'app.apk'), '--output-dir', str(root / 'dist')],
                               root / 'dist', 'Cannot package native release'),
            'package_web': (['--build', str(missing), '--calculators', str(missing / 'calculators'),
                             '--output', str(root / 'web.zip')],
                            root / 'web.zip', 'Cannot package WebAssembly release'),
            'verify_android_assets': (['--assets', str(missing / 'calculators')],
                                      None, 'Calculator assets are incomplete or stale'),
        }

    def test_packagers_ignore_the_old_art_setting(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for tool, (arguments, _, own_failure) in self.tools(root).items():
                for choice in (None, 'none', str(root / 'no-package')):
                    with self.subTest(tool=tool, art=choice):
                        env = {k: v for k, v in os.environ.items() if k != 'NP_CARD_ART'}
                        if choice:
                            env['NP_CARD_ART'] = choice
                        result = subprocess.run([sys.executable, str(ROOT / 'tools' / (tool + '.py')), *arguments],
                                                env=env, capture_output=True, text=True, timeout=120)
                        self.assertEqual(result.returncode, 1, result.stderr)
                        self.assertIn(own_failure, result.stderr)
                        self.assertNotIn('card art', result.stderr.lower())

if __name__ == '__main__':
    unittest.main()
