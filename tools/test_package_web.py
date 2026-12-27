#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Host-only release packaging checks; no browser or toolchain needed."""
import hashlib
import json
from pathlib import Path
import time
import tempfile
import unittest
from unittest.mock import patch
import zipfile
from program_library import stage as stage_programs
from release_notices import ROOT as NOTICE_ROOT, WEB_SDK, app_sources
from package_web import package, RUNTIME, MODULES
import adaptive_only


class PackageTest(unittest.TestCase):
    def setUp(self):
        # The synthetic payload has no commit history. Give the real ZIP writer
        # explicit fixture times. check_package_times.py audits release inputs.
        times = patch('release_zip.file_times', side_effect=lambda names, *_:
                      {name: 1600000001 + len(name) for name in names})
        times.start()
        self.addCleanup(times.stop)
        # The path that ships every variant; the adaptive-only path (the default
        # since 0.16) is tests/test_package_skins.py's AdaptiveOnlyTest.
        self.addCleanup(setattr, adaptive_only, 'SHIP_ADAPTIVE_ONLY', adaptive_only.SHIP_ADAPTIVE_ONLY)
        adaptive_only.SHIP_ADAPTIVE_ONLY = False

    def test_release(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source, build, assets = (root / n for n in ('source', 'build', 'assets'))

            def put(path, data=b'fixture'):
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)

            put(source / 'nui/x/x.kml')
            for name in ('COPYING', 'CREDITS', 'FACEPLATE-PACS.md', 'LICENSES/GPL-2.txt', 'third_party/lodepng/lodepng.h',
                         'third_party/hpprinter/README.md'):
                put(source / name)
            for name in app_sources(NOTICE_ROOT).values():
                notice = source / name
                if not notice.is_file():
                    put(notice, (NOTICE_ROOT / name).read_bytes())
            for name in WEB_SDK.values():
                put(build / name)
            for name in RUNTIME:
                put(build / name)
            for name in ('index.html', 'app.webmanifest'):
                put(build / name, (NOTICE_ROOT / 'web' / name).read_bytes())
            put(build / 'style.css', b'src: url("DejaVuSansMono.ttf")')
            put(source / 'doc/native/back-labels-sources.txt')
            put(source / 'doc/native/alpha-reference.md')
            put(source / 'ncd/16c-extended/README.md')
            put(build / 'np-native-test.wasm', b'EXCLUDE')
            put(assets / 'secret.tmp', b'EXCLUDE')
            names = ['x.kml', 'x.ncd', 'face.png']
            for folder in ('x', 'x-landscape'):
                for name in names:
                    put(assets / folder / name, b'image "face.png"\n' if name.endswith('.kml') else b'fixture')
            document = {'failures': {}, 'program_library': stage_programs(assets.parent / 'programs'),
                        'models': [{'id': 'x', 'default_skin': '', 'variants': [
                {'model': 'x', 'variant': 'landscape', 'files': names}]}],
                'modules': ['82143a.mod', 'HPIL.MOD', 'IR-PRINT.MOD', 'TIME.MOD']}
            put(assets / 'models.json', json.dumps(document).encode())
            for name in MODULES + ('TIME.MOD',):
                put(assets / 'modules' / name)
            one, two = root / 'one.zip', root / 'two.zip'
            package(build, assets, one, source)
            (build / 'index.html').touch()
            package(build, assets, two, source)
            self.assertEqual(one.read_bytes(), two.read_bytes())
            with zipfile.ZipFile(one) as archive:
                self.assertNotIn('FACEPLATE-PACS.md', archive.namelist())
                self.assertNotIn('np-native-test.wasm', archive.namelist())
                self.assertNotIn('calculators/secret.tmp', archive.namelist())
                self.assertIn('programs/library.xml', archive.namelist())
                page = archive.read('index.html').decode()
                digest = json.loads(archive.read('models.json'))['web_assets']
                self.assertIn(f'data-assets="{digest}"', page)
                listing = archive.read(f'assets-{digest[:16]}.txt')
                self.assertEqual(hashlib.sha256(listing).hexdigest(), digest)
                hashes = {n: h for h, n in (line.split('  ', 1) for line in listing.decode().splitlines())}
                manifest = f'app-{hashes["app.webmanifest"][:16]}.webmanifest'
                self.assertIn(f'rel="manifest" href="{manifest}"', page)
                app = json.loads(archive.read(manifest))
                # An empty id takes the resolved start URL. A nonempty id such
                # as "./" resolves at the origin and collides with sibling apps.
                self.assertEqual([app[key] for key in ('id', 'start_url', 'scope')], ['', './', './'])
                self.assertEqual(app['display'], 'standalone')
                for icon in app['icons']:
                    self.assertIn(icon['src'], archive.namelist())
                self.assertIn(f'apple-touch-icon-{hashes["apple-touch-icon.png"][:16]}.png', page)
                self.assertNotIn('faceplates/variants.txt', list(hashes))
                self.assertFalse(any(n.startswith('faceplates/variants') for n in archive.namelist()))
                for name in ('style.css', 'favicon.ico', 'version.js', 'app.js', 'card-reader-worker.js',
                             'nonpareil_js.js', 'nonpareil_js.wasm', 'HPprinter.ttf', 'DejaVuSansMono.ttf',
                             'faceplates/x-landscape/face.png', 'calculators/x/x.ncd'):
                    base, suffix = name.rsplit('.', 1)
                    actual = f'{base}-{hashes[name][:16]}.{suffix}'
                    self.assertNotIn(name, archive.namelist())
                    data = archive.read(actual)
                    self.assertEqual(hashlib.sha256(data).hexdigest(), hashes[name])
                    if name in ('style.css', 'favicon.ico', 'version.js', 'app.js'):
                        self.assertIn(f'"{actual}"', page)
                    if name == 'style.css':
                        self.assertIn('DejaVuSansMono-' + hashes['DejaVuSansMono.ttf'][:16] + '.ttf', data.decode())
                    elif name in RUNTIME:
                        self.assertEqual(data, (build / name).read_bytes())
                self.assertIn('LICENSES/HPprinter-provenance.txt', archive.namelist())
                self.assertFalse(any(name.startswith(('provenance/', 'back-labels/'))
                                     for name in archive.namelist()))
                # Every module models.json lists, and the one provenance file.
                self.assertIn('modules/TIME.MOD', archive.namelist())
                self.assertIn('modules/MODULES-provenance.md', archive.namelist())
                manifest = archive.read('SHA256SUMS').decode().splitlines()
                self.assertEqual(len(manifest), sum(not item.is_dir() for item in archive.infolist()) - 1)
                files = [item.filename for item in archive.infolist() if not item.is_dir()]
                for item in archive.infolist():
                    self.assertEqual(item.create_system, 3)
                    self.assertEqual(item.external_attr >> 16, 0o40755 if item.is_dir() else
                                     0o100755 if item.filename == 'serve.py' else 0o100644)
                    longest = (max(len(n) for n in files if n.startswith(item.filename))
                               if item.is_dir() else len(item.filename))
                    expected = time.gmtime(1600000001 + longest)[:6]
                    self.assertEqual(item.date_time, (*expected[:5], expected[5] & ~1))
                for line in manifest:
                    digest, name = line.split('  ', 1)
                    self.assertEqual(digest, hashlib.sha256(archive.read(name)).hexdigest())
                self.assertNotIn(directory, archive.read('README.txt').decode())
            before = one.read_bytes()
            for missing in (assets / 'x/face.png', assets / 'x-landscape/x.ncd',
                            build / 'nonpareil_js.wasm', assets / 'modules/HPIL.MOD',
                            assets / 'modules/TIME.MOD'):
                saved = missing.read_bytes()
                missing.unlink()
                with self.assertRaises(ValueError):
                    package(build, assets, one, source)
                self.assertEqual(before, one.read_bytes())
                missing.write_bytes(saved)
            library = document.pop('program_library')
            put(assets / 'models.json', json.dumps(document).encode())
            with self.assertRaisesRegex(ValueError, 'Program library'):
                package(build, assets, one, source)
            self.assertEqual(before, one.read_bytes())
            document['program_library'] = library
            put(assets / 'models.json', json.dumps(document).encode())
            # A bundled faceplate pac: its files are packaged
            # and its faces listed in models.json, so a static host offers them.
            put(source / 'web/serve.py', (Path(__file__).resolve().parents[1] / 'web/serve.py').read_bytes())
            pac = root / 'pac.zip'
            with zipfile.ZipFile(pac, 'w') as archive:
                archive.writestr('faceplate-pacs/', b'')
                archive.writestr('faceplate-pacs/demo/manifest.xml',
                                 '<faceplate-pac id="demo" version="1" title="Demo">'
                                 '<face model="x"/></faceplate-pac>')
                archive.writestr('faceplate-pacs/demo/x-demo/x.kml', 'face "x.face"\n')
                archive.writestr('faceplate-pacs/demo/x-demo/x.face', 'face 1\nsize 300 200\n')
            bundled = root / 'bundled.zip'
            package(build, assets, bundled, source, [pac])
            with zipfile.ZipFile(bundled) as archive:
                self.assertIn('faceplate-pacs/demo/x-demo/x.face', archive.namelist())
                catalog = json.loads(archive.read('models.json'))
                demo = [v for v in catalog['models'][0]['variants'] if v.get('pac') == 'demo']
                self.assertEqual(len(demo), 1)
                self.assertEqual((demo[0]['pac_path'], demo[0]['display_label'], demo[0]['files']),
                                 ('faceplate-pacs/demo', 'Demo', ['x.face']))
                self.assertTrue(demo[0]['adaptive_face'])
                sums = archive.read('SHA256SUMS').decode()
                self.assertIn('  faceplate-pacs/demo/manifest.xml\n', sums)
            classic = root / 'classic.zip'
            with zipfile.ZipFile(classic, 'w') as archive:
                archive.writestr('faceplate-pacs/classic/manifest.xml',
                                 '<faceplate-pac id="classic" version="1" title="Classic">'
                                 '<face model="x"/></faceplate-pac>')
                archive.writestr('faceplate-pacs/classic/x-classic/x.kml', 'face "x.face"\n')
                archive.writestr('faceplate-pacs/classic/x-classic/x.face', 'face 1\nsize 300 200\n')
            refused = root / 'refused.zip'
            with self.assertRaisesRegex(ValueError, 'Classic faceplate pac'):
                package(build, assets, refused, source, [classic])
            self.assertFalse(refused.exists())
            with zipfile.ZipFile(pac, 'a') as archive:
                archive.writestr('elsewhere/x.kml', 'x')
            with self.assertRaisesRegex(ValueError, 'not under faceplate-pacs'):
                package(build, assets, bundled, source, [pac])
            document['models'][0]['variants'] = []
            put(assets / 'models.json', json.dumps(document).encode())
            with self.assertRaises(ValueError):
                package(build, assets, one, source)


class BundledPacTimesTest(unittest.TestCase):
    def test_desktop_catalog_dates_follow_collection_inputs(self):
        from package_times import PackageTimes
        epochs = {'tools/runtime_layout.py': 1, 'tools/card_pac_assets.py': 2,
                  'pacs/cards-example/manifest.xml': 3, 'tools/package_web.py': 4,
                  'tools/prepare_models.py': 5, 'pacs/adaptive/faces/manifest.xml': 6}
        times = PackageTimes(epochs=epochs)
        for kind in ('win64', 'linux'):
            self.assertEqual(times.files(['models.json'], kind), {'models.json': 3})

    def test_bundled_pac_keeps_its_own_times(self):
        # A pac in the web ZIP (package_web.py --pac) is dated as in its own ZIP.
        from package_times import PackageTimes
        names = ['faceplate-pacs/photo/15c-photo/15c.kml', 'faceplate-pacs/photo/COPYING']
        times = PackageTimes()
        self.assertEqual(times.files(names, 'web'), times.files(names, 'photo'))

    def test_hp75_lex_files_are_dated_from_their_pac(self):
        # The Program Library's HP-75 LEX files: programs/lex75/ comes from pacs/programs-hp75-lex.
        from package_times import PackageTimes
        times = PackageTimes()
        self.assertEqual(times.origin('programs/lex75/HPILCMDS.75', 'web'), 'pacs/programs-hp75-lex/HPILCMDS.75')


if __name__ == '__main__':
    unittest.main()
