# SPDX-License-Identifier: GPL-2.0-or-later
"""Resolve distribution names to tracked inputs and their Git committer times."""
from functools import cache, cached_property
import json
from pathlib import Path
import os
import re
import subprocess
import sys

from prepare_models import MODULE_SOURCES
from release_notices import WEB_SDK, app_sources, pac_sources
from source_policy import LIBXML_DIR, STOCK_ART_NOTICE
from web_assets import original

ROOT = Path(__file__).resolve().parents[1]
# Each faceplate pac's version: in its companion APK's manifest and in the web page's version.js.
PAC_VERSIONS = 'tools/data/faceplate-pac-versions.txt'

# The built-in Default faces: <model>-adaptive/ with each file as the packages have it.
FACES = 'pacs/adaptive/faces'


def git(root, *args):
    return subprocess.check_output(['git', *args], cwd=root)


@cache
def history(root, revision):
    """Batch the path-limited git log walk for the entire source distribution.

    At a merge, git log -- path follows the first parent with an identical
    entry. If every parent differs, the merge itself touched that path.
    """
    if git(root, 'rev-parse', '--is-shallow-repository').strip() == b'true':
        raise ValueError('Package timestamps require full Git history.')
    paths = git(root, 'ls-tree', '-rz', '--name-only', revision).split(b'\0')[:-1]
    pending = {revision: set(paths)}
    result = {}
    for row in git(root, 'rev-list', '--parents', '--timestamp', '--topo-order', revision).splitlines():
        epoch, commit, *parents = row.split()
        remaining = pending.pop(commit, None)
        if not remaining:
            continue
        for parent in parents:
            changed = git(root, 'diff-tree', '--no-renames', '-r', '-z', '--name-only',
                          parent, commit).split(b'\0')
            touched = remaining.intersection(changed)
            pending.setdefault(parent, set()).update(remaining - touched)
            remaining = touched
            if not remaining:
                break
        result.update((os.fsdecode(path), int(epoch)) for path in remaining)
    return result


class PackageTimes:
    def __init__(self, root=ROOT, *, epochs=None):
        self.root = Path(root)
        self.notice_sources = app_sources(self.root)
        self.epochs = epochs if epochs is not None else history(
            self.root, git(self.root, 'rev-parse', 'HEAD').strip())
        self.model_dirs = {p.stem: p.parent for p in map(Path, self.epochs)
                           if p.parts[0] == 'nui' and p.suffix == '.kml'}
        self.programs = {}
        self.lite_shared = [p for p in self.epochs if p.startswith(('LICENSES/', 'pacs/programs-', 'pacs/program-listing')) or
                            (p.startswith('lite/') and (p.endswith(('.js', '.html', '.css')) or p.endswith(
                                ('/pack.py', '/models.py', '/card_pack.py', '/back_pack.py'))))]
        self.program_dirs = sorted({p.split('/')[1] for p in self.epochs
                                    if p.startswith('pacs/programs-')})

    @cached_property
    def photo_switches(self):
        """{file in the Photo pac: its source} of the switch pictures tools/photo_faceplates.py (switch_kml) copies.
        The position without a picture there is cut out of the photo."""
        folder = 'tools/data/photo-switches/'
        models = json.loads((self.root / folder / 'switches.json').read_text(encoding='utf-8'))
        return {f'{model}-photo/switch-{number}-{position}.png': folder + image
                for model, art in models.items() for number, switch in art['switches'].items()
                for position, image in enumerate(switch['images']) if image}

    def newest(self, paths):
        """The path among these that changed last."""
        return max(sorted(set(map(str, paths))), key=self.epochs.__getitem__)

    def program(self, kind):
        """The newest source of a compiled program: 'win64', 'web', 'android', 'linux', 'macos' or 'lite'. The native
        files of the other systems do not count; the Qt program (Linux and macOS) shares headers with the Windows one and has two fonts in it."""
        if kind == 'macos':
            kind = 'linux'
        if kind not in self.programs:
            foreign = {'win64': r'qt/|web|\w*android', 'web': r'qt/|win32|\w*android|\w*windows',
                       'android': r'qt/|win32|web|\w*windows',
                       'linux': r'win32(?!_(?:calculators|model_title|paste|settings|ux)\.h)|web|\w*android|\w*windows',
                       'lite': r'qt/|win32|web|\w*android|\w*windows'}[kind]
            code = re.compile(r'CMakeLists\.txt|VERSION|(?:cmake|src)/.+|native/(?!' + foreign + r').+|'
                              r'third_party/.+\.(?:c|h|inc|cmake)' + {'lite': r'|lite/.+\.(?:c|h|cmake)',
                                                                          'linux': r'|third_party/(?:dejavu|hpprinter)/.+\.ttf'}.get(kind, ''))
            self.programs[kind] = self.newest(p for p in self.epochs if code.fullmatch(p))
        return self.programs[kind]

    def firmware(self, model, name):
        """The newest source of calculators/<model>/<name>: an .ncd is assembled from the object code or
        listings its template names (prepare_models.build_ncd); the HP-75C's ROMs are copied."""
        if '/' in name:
            return 'roms/hp75/' + name.split('/')[1]
        if model == '01':
            return self.newest(['tools/import_hp01.py', 'roms/hp01/HP01.obj', 'roms/hp01/HP01p.obj'])
        stem = name.removesuffix('.ncd')
        inputs = ['src/build_ncd.c']
        if stem == '80-regular':
            stem = '80'
            inputs.append('tools/prepare_models.py')
        if stem.endswith('-lp'):   # prepare_models.build_lp
            stem = stem.removesuffix('-lp')
            inputs.append('tools/prepare_models.py')
        template, = (Path(p) for p in self.epochs if p.startswith('ncd/') and p.endswith(f'/{stem}.ncd.tmpl'))
        inputs.append(template)
        for file in re.findall(r'<obj_file[^>]*>\s*([^<]+?)\s*</obj_file>', (self.root / template).read_text(encoding='utf-8')):
            source = template.parent / file
            listing = source.with_suffix('.asm')
            if source.suffix == '.obj' and str(listing) in self.epochs:
                inputs += ['src/asm.c', listing]
                inputs += [p for p in self.epochs if Path(p).parent == template.parent and p.endswith('.inc')]
            else:
                inputs.append(source)
        return self.newest(inputs)

    def lite_page(self, name):
        """The newest source of a Nonpareil-Lite page (lite/pack.py)."""
        lite = str(ROOT / 'lite')
        if lite not in sys.path:
            sys.path.insert(0, lite)
        from models import MODELS, face_pages
        from voyager_ce import VARIANTS
        if name == 'index.html':
            return self.newest(['lite/index.html', 'lite/combined_index.py', 'lite/models.py', 'lite/pack.py'])
        spec = (MODELS | face_pages(VARIANTS))[name.removesuffix('.html')]
        base = spec.get('base', name.removesuffix('.html'))
        stem = f"{base}-{spec['variant']}" if 'variant' in spec else base
        folder = f'{FACES}/{base}-adaptive/'
        inputs = [*self.lite_shared, 'web/index.html', 'web/app.js', self.program('lite'), self.firmware(base, spec.get('firmware', base) + '.ncd'),
                  *(folder + stem + suffix for suffix in ('.kml', '.face'))]
        if spec.get('hp75'):
            inputs += [p for p in self.epochs if p.startswith('roms/hp75/')]
        if spec.get('modules'):
            inputs += [p for p in self.epochs if p.startswith('roms/41-modules/')]
        if spec.get('card'):
            inputs += [p for p in self.epochs if p.startswith(('pacs/cards-', 'pacs/card-art/', 'pacs/card-vector/'))]
        return self.newest(inputs)

    def default_face(self, model, variant, file):
        """The source of a built-in default face's file (faceplates/<model>-adaptive/ or
        faceplates/<model>-<variant>/; tools/prepare_models.py stage_default_face), or None."""
        stem = model if variant == 'adaptive' else f'{model}-{variant}'
        if f'{FACES}/{model}-adaptive/{stem}.kml' not in self.epochs:
            return None
        return f'{FACES}/{model}-adaptive/' + (f'{stem}.kml' if file == f'{model}.kml' else file)

    def origin(self, name, kind):
        """Return the tracked file copied into the package or its generator."""
        if kind in ('classic', 'photo') and name in ('AndroidManifest.xml', 'resources.arsc'):
            # The companion APK's own files (faceplate_pac.build_apk): the manifest has the pac's version.
            return self.newest([f'tools/{kind}_faceplates.py', 'tools/faceplate_pac.py',
                                *([PAC_VERSIONS] if name == 'AndroidManifest.xml' else [])])
        if kind == 'classic':
            relative = name.removeprefix('assets/').removeprefix('faceplate-pacs/classic/')
            return pac_sources('classic').get(relative, 'tools/classic_faceplates.py')
        if kind == 'photo':
            relative = name.removeprefix('assets/').removeprefix('faceplate-pacs/photo/')
            if relative in pac_sources('photo'):
                return pac_sources('photo')[relative]
            leaf = Path(name).name
            switch = self.photo_switches.get(relative)
            if switch:
                return switch
            if leaf.endswith(('.kml', '.png')) and leaf != 'face.png':
                return 'tools/photo_faceplate_geometry.py'
            if leaf in ('COPYING', 'CREDITS'):
                return leaf
            if leaf == 'GPL-2.txt':
                return 'LICENSES/GPL-2.txt'
            return 'tools/photo_faceplates.py'
        if kind == 'source':
            path = name.removeprefix('nonpareil-plus/')
            if path == STOCK_ART_NOTICE:
                return 'tools/source_policy.py'
            if path == f'{LIBXML_DIR}/Copyright':   # the same file (release_notices.check_libxml)
                return 'third_party/libxml2-notices/Copyright'
            if path.startswith(f'{LIBXML_DIR}/') and path != f'{LIBXML_DIR}/README.md':
                return 'CMakeLists.txt'  # FetchContent archive pin
            return path
        if kind == 'android':
            direct = 'android/app/src/main/' + name
            if name == 'AndroidManifest.xml':   # with the version and the SDK levels that build.gradle gives it
                return self.newest([direct, 'android/app/build.gradle', 'VERSION'])
            if direct in self.epochs:
                return direct
            if name.startswith('res/'):
                target = direct.replace('-v4/', '/')
                if target in self.epochs:
                    return target
            if name.startswith('lib/'):
                return self.program('android')
            if name.endswith('.dex') and '/' not in name:
                return self.newest(['android/app/build.gradle', *(p for p in self.epochs
                                                                  if p.startswith('android/app/src/main/java/'))])
            if name == 'resources.arsc':
                return self.newest(['android/app/build.gradle', *(p for p in self.epochs
                                                                  if p.startswith('android/app/src/main/res/'))])
            if not name.startswith('assets/'):
                return 'android/app/build.gradle'
            name = name.removeprefix('assets/')

        if kind == 'lite':
            if name == 'README.txt':
                return self.newest(['tools/package_lite.py', 'VERSION'])
            return self.lite_page(name) if name.endswith('.html') and '/' not in name else name

        if name == 'faceplates/variants.txt':
            # Windows's built-in variant order (prepare_models.variant_lines), the manifest's.
            return self.newest(['tools/prepare_models.py', f'{FACES}/manifest.xml'])
        if name.startswith('faceplates/'):
            _, folder, file = name.split('/')
            model, _, variant = folder.partition('-')
            rotated = variant in ('landscape', 'portrait')
            default = self.default_face(model, variant, file)
            if default:
                return default
            if file.endswith('.kml'):
                return 'tools/layouts.py' if rotated else 'tools/prepare_models.py'
            # Development packages can include the original bitmap faces.
            # prepare_models.stage_images searches from the KML up to nui/.
            directory = self.model_dirs[model]
            for parent in (directory, *directory.parents):
                path = (parent / file).as_posix()
                if path in self.epochs:
                    return path
                if parent == Path('nui'):
                    break
            if rotated:
                return 'tools/layouts.py'
            raise ValueError(f'Cannot identify the source of {name}')
        if name.startswith('calculators/'):
            _, model, file = name.split('/', 2)
            return self.firmware(model, file)
        if name.startswith('modules/'):
            file = Path(name).name
            if file == 'MODULES-provenance.md':
                return 'roms/MODULES-provenance.md'
            for folder in MODULE_SOURCES:
                path = (folder.relative_to(ROOT) / file).as_posix()
                if path in self.epochs:
                    return path
        if name.startswith('programs/'):
            relative = name.removeprefix('programs/')
            if relative == 'library.xml':
                return 'tools/program_library.py'
            for prefix, folder in [('ul6797/', 'programs-ul-6797'), ('ul41/', 'programs-ul-41'),
                                   ('ul75/', 'programs-ul-75'), ('lex75/', 'programs-hp75-lex')]:
                if relative.startswith(prefix):
                    return 'pacs/' + folder + '/' + relative.removeprefix(prefix)
            candidates = [f'pacs/{folder}/{relative}' for folder in self.program_dirs]
            match, = [p for p in candidates if p in self.epochs]
            return match
        if name.startswith('overlays/'):
            # The keyboard overlay library (tools/overlay_library.stage): nui/overlays as it is,
            # a folder per family (overlays/41, overlays/voyager) and the index.
            return 'nui/overlays/' + name.removeprefix('overlays/')
        if name.startswith('cards/'):
            # The packaged card libraries (cards/) are staged from the source pacs/ tree.
            name = 'pacs/' + name.removeprefix('cards/')
            if name.endswith('.vector') and name not in self.epochs:
                collection = Path(name).parent.name
                return self.newest(['tools/card_pac_assets.py', f'pacs/card-vector/{collection}.cards'])
            return name
        if name in self.notice_sources:
            return self.notice_sources[name]
        if name in WEB_SDK:
            return 'CMakeLists.txt'
        if kind in ('win64', 'linux', 'macos') and 'doc/package/' + name in self.epochs:
            return 'doc/package/' + name
        if name in ('LICENSES/index.html', 'LICENSES/catalog.tsv', 'LICENSES/CC-BY-SA-2.5-display.txt'):
            return 'tools/release_notices.py'
        aliases = {
            'LICENSES/libxml2-Copyright.txt': 'CMakeLists.txt',
            'LICENSES/HPprinter-provenance.txt': 'third_party/hpprinter/README.md',
            'LICENSES/lodepng-license-and-header.txt': 'third_party/lodepng/lodepng.h',
            'README.txt': 'tools/package_web.py',
            'favicon.ico': 'native/nonpareil.ico',
            'icon-192.png': 'native/icons/192.png',
            'icon-512.png': 'native/icons/512.png',
            'Qt-notice.txt': f'tools/package_{"macos" if kind == "macos" else "linux"}.py',
            'AppImage-notice.txt': 'tools/package_linux.py',
        }
        if name == 'models.json':
            if kind in ('win64', 'linux', 'macos'):
                # The bundled IDs follow the collection manifest directories.
                manifests = [p for p in self.epochs if re.fullmatch(r'pacs/[^/]+/manifest\.xml', p)]
                return self.newest(['tools/runtime_layout.py', 'tools/card_pac_assets.py', *manifests])
            return self.newest(['tools/runtime_layout.py', 'tools/prepare_models.py', 'tools/package_web.py'])
        if name == 'nonpareil.exe':
            return self.program('win64')
        if kind in ('linux', 'macos') and name == 'nonpareil-plus':
            return self.program(kind)
        if name in ('nonpareil_js.js', 'nonpareil_js.wasm'):
            return self.program('web')
        if name in aliases:
            return aliases[name]
        if kind == 'web' and 'web/' + name in self.epochs:
            return 'web/' + name
        return name

    def files(self, names, kind):
        if kind == 'web' and any(original(n) == 'assets.txt' for n in names):
            # Resolve each renamed file through exactly the same sources as its
            # original. The generated list names all the runtime and model data.
            paths = {n: original(n) for n in names}
            sources = self.files([p for p in paths.values() if p != 'assets.txt'], kind)
            packer = max(self.epochs[p] for p in ('tools/package_web.py', 'tools/web_assets.py'))
            sources['style.css'] = max(sources['style.css'], sources['DejaVuSansMono.ttf'], packer)
            if 'app.webmanifest' in sources:
                sources['app.webmanifest'] = max(packer, *(sources[name] for name in
                    ('app.webmanifest', 'icon-192.png', 'icon-512.png', 'icon-maskable.png')))
            listed = [sources[p] for n, p in paths.items() if n != p and p != 'assets.txt'
                      or p.startswith(('cards/', 'programs/', 'modules/'))]
            sources['assets.txt'] = max(listed)
            for p in ('index.html', 'models.json'):
                sources[p] = max(sources[p], sources['assets.txt'])
            sources['SHA256SUMS'] = max(sources.values())
            return {n: sources[p] for n, p in paths.items()}
        stamps = {}
        for name in names:
            if kind == 'photo' and (name.endswith('/face.png') or name.endswith('/SOURCE-COMMIT')):
                stamps[name] = 1796369458  # Pinned Real Calcs source commit.
                continue
            if kind == 'web' and name == 'SHA256SUMS':
                continue
            pac = name.split('/')[1] if name.startswith('faceplate-pacs/') and name.count('/') >= 2 else None
            if kind == 'web' and pac in ('classic', 'photo'):
                # A pac bundled in the web ZIP (package_web.py --pac) keeps its own package's times.
                stamps[name] = self.files([name], pac)[name]
                continue
            version = ('VERSION', 'cmake/version.js.in', 'cmake/np_version.cmake', PAC_VERSIONS)
            if kind == 'web' and name == 'version.js':
                stamps[name] = max(self.epochs[p] for p in version)
            elif kind == 'web' and name == 'index.html':   # it names these with their checksums (package_web.stamp_page)
                stamps[name] = max(self.epochs[p] for p in (
                    'web/index.html', 'web/style.css', 'web/app.js', 'native/nonpareil.ico', *version))
            else:
                stamps[name] = self.epochs[self.origin(name, kind)]
        if kind == 'web' and 'SHA256SUMS' in names:
            stamps['SHA256SUMS'] = max(stamps.values())
        return stamps
