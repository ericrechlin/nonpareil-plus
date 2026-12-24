#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Isolated filesystem regressions for the build-time asset completeness gate."""
from copy import deepcopy
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from verify_android_assets import ROOT, validate_assets
from card_pac_assets import stage
from program_library import stage as stage_programs  # noqa: E402
import program_library  # noqa: E402
from overlay_library import stage as stage_overlays  # noqa: E402
from prepare_models import RETIRED_MODELS  # noqa: E402


class AssetsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # Stage the real libraries once. Each test gets its own copy so
        # corrupting a fixture never affects another test.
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
        cls.overlay_inventory = stage_overlays(cls.libraries / 'overlays')
        cls.ids = sorted(p.stem for p in (ROOT / 'nui').rglob('*.kml') if p.stem not in RETIRED_MODELS)

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.assets = Path(self.temp.name) / "calculators"
        self.assets.mkdir()
        # Firmware of a model, not a model: no models.json entry (RETIRED_MODELS).
        self.assertTrue({"01", "10", "25c"}.issubset(self.ids))
        self.assertGreaterEqual(len(self.ids), 36)   # the catalog today: 40 skins less the 4 retired firmwares
        for library in ('cards', 'programs', 'overlays'):
            shutil.copytree(self.libraries / library, self.assets.parent / library,
                            copy_function=shutil.copyfile)
        self.document = {'models': [], 'failures': {},
                         'card_pacs': deepcopy(self.card_inventory),
                         'program_library': deepcopy(self.program_inventory),
                         'overlays': deepcopy(self.overlay_inventory)}
        for model in self.ids:
            files = [model + '.kml', model + '.ncd', 'background.png', 'lcd.png']
            for label in (model, model + '-portrait'):
                directory = self.assets / label
                directory.mkdir()
                (directory / files[0]).write_text('global image "background.png" end\n'
                                                'display segments bitmap"lcd.png" end end\n')
                (directory / files[1]).write_bytes(b'identical model data')
                (directory / files[2]).write_bytes(b'image fixture')
                (directory / files[3]).write_bytes(b'image fixture')
            self.document['models'].append({'id': model, 'default_skin': '', 'variants': [
                {'model': model, 'variant': 'portrait', 'files': files}]})
        self.write_manifest()

    def write_manifest(self):
        (self.assets / 'models.json').write_text(json.dumps(self.document))

    def rejects(self, pattern):
        with self.assertRaisesRegex(ValueError, pattern):
            validate_assets(self.assets)

    def test_valid_complete_catalog(self):
        self.assertEqual(len(validate_assets(self.assets)), len(self.ids) * 8 + 1)

    def test_program_library_required(self):
        # An APK with loader-supported models must carry the Program Library.
        del self.document['program_library']
        self.write_manifest()
        self.rejects('Program library inventory is missing or stale')
        self.document['program_library'] = deepcopy(self.program_inventory)
        listing = next((self.assets.parent / 'programs').rglob('*.txt'))
        listing.write_text(listing.read_text() + '\n')
        self.write_manifest()
        self.rejects('Missing or stale program library file')

    def test_overlays_required(self):
        # An APK with an HP-41 or a Voyager must carry the overlay library its View > Overlay lists.
        del self.document['overlays']
        self.write_manifest()
        self.rejects('Overlay inventory is missing or stale')
        self.document['overlays'] = deepcopy(self.overlay_inventory)
        (self.assets.parent / 'overlays' / '41' / 'stopwatch.nov').write_text('overlay 1\n')
        self.write_manifest()
        self.rejects('Missing or stale overlay file: overlays/41/stopwatch.nov')

    def test_missing_canonical_folder(self):
        shutil.rmtree(self.assets / '25c')
        self.rejects('Missing prepared asset: 25c/')

    def test_missing_variant_folder(self):
        shutil.rmtree(self.assets / '25c-portrait')
        self.rejects('Missing prepared asset: 25c-portrait/')

    def test_missing_variant_file(self):
        (self.assets / '25c-portrait/lcd.png').unlink()
        self.rejects('25c-portrait/lcd.png')

    def test_stale_zero_variants(self):
        self.document['models'][0]['variants'] = []
        self.write_manifest()
        self.rejects('expected one generated orientation variant')

    def test_missing_catalog_model(self):
        self.document['models'] = [m for m in self.document['models'] if m['id'] != '25c']
        self.write_manifest()
        self.rejects("missing \\['25c'\\]")

    def test_stale_copied_ncd(self):
        (self.assets / '25c-portrait/25c.ncd').write_bytes(b'old data')
        self.rejects('NCD differs')

    def test_manifest_omits_referenced_image(self):
        self.document['models'][0]['variants'][0]['files'].remove('lcd.png')
        self.write_manifest()
        self.rejects('manifest omits required files')

    def test_default_skin(self):
        # 0.16: every model names its default skin, one it offers;
        # with an adaptive face that is the adaptive face.
        del self.document['models'][0]['default_skin']
        self.write_manifest()
        self.rejects('no default_skin')
        self.document['models'][0]['default_skin'] = 'adaptive'
        self.write_manifest()
        self.rejects("default_skin 'adaptive' is not one of its skins")
        self.document['models'][0]['default_skin'] = 'portrait'
        self.write_manifest()
        validate_assets(self.assets)

    def test_adaptive_only_model(self):
        """0.16: "stock": false ships only the adaptive face, whose
        NCD is then the canonical one; a bitmap folder left behind fails."""
        model = self.document['models'][0]
        name = model['id']
        adaptive = self.assets / (name + '-adaptive')
        adaptive.mkdir()
        (adaptive / (name + '.kml')).write_text(f'global model "{name}" face "{name}.face" end\n')
        (adaptive / (name + '.face')).write_text('face 1\n')
        (adaptive / (name + '.ncd')).write_bytes(b'identical model data')
        model.update(stock=False, variants=[], default_skin='adaptive',
                     adaptive={'variant': 'adaptive', 'files': [name + '.kml', name + '.face', name + '.ncd']})
        self.write_manifest()
        self.rejects('present but models.json says "stock": false')
        for label in (name, name + '-portrait'):
            shutil.rmtree(self.assets / label)
        files = validate_assets(self.assets)
        self.assertIn(Path(name + '-adaptive') / (name + '.ncd'), files)
        self.assertFalse(any(p.parts[0] in (name, name + '-portrait') for p in files))
        model['variants'] = self.document['models'][1]['variants'][:1]
        self.write_manifest()
        self.rejects('bitmap variants listed')
        model.update(variants=[], default_skin='')
        self.write_manifest()
        self.rejects('default_skin must be its adaptive face')

    def test_commented_and_quoted_hash_reference(self):
        directory = self.assets / '25c'
        (directory / '25c.kml').write_text('# image "absent.png"\nglobal IMAGE # intervening comment\n"a#b.png" end')
        (directory / 'a#b.png').write_bytes(b'image')
        self.assertIn(Path('25c/a#b.png'), validate_assets(self.assets))


if __name__ == '__main__':
    unittest.main()
