#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Which tracked files go into the public source archive.

The source ZIP (tools/package_native.py) is built from `git ls-files`. A few
tracked files may be kept in the repository but must not be redistributed;
they are listed here, each with the reason, and `source_members` leaves them
out. tests/test_source_policy.py checks the rules against the tracked tree.

Run directly to list what would be excluded:
    python3 tools/source_policy.py [--included]
"""
from fnmatch import fnmatchcase
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
LIBXML_DIR = Path('third_party/libxml2')
STOCK_ART_NOTICE = 'nui/stock-art-omitted.txt'
STOCK_ART_NOTICE_TEXT = (
    b'The application source ZIP includes the model KML layouts. '
    b'Stock bitmap fixtures are available in the Git repository.\n'
)
# Uncompressed bytes of the retained files in the pinned 2.12.10 release.
LIBXML_SOURCE_BYTES = 5_531_765

# Sources in the upstream LIBXML2_SRCS list, with the private and configure inputs
# that list does not name. LIBXML2_HDRS is the set of public .h files.
LIBXML_BUILD_FILES = frozenset("""
    buf.c c14n.c catalog.c chvalid.c debugXML.c dict.c encoding.c entities.c error.c
    globals.c hash.c HTMLparser.c HTMLtree.c legacy.c list.c nanoftp.c nanohttp.c
    parser.c parserInternals.c pattern.c relaxng.c SAX.c SAX2.c schematron.c
    threads.c tree.c uri.c valid.c xinclude.c xlink.c xmlIO.c xmlmemory.c xmlmodule.c
    xmlreader.c xmlregexp.c xmlsave.c xmlschemas.c xmlschemastypes.c xmlstring.c
    xmlunicode.c xmlwriter.c xpath.c xpointer.c xzlib.c
    CMakeLists.txt Copyright config.h.cmake.in configure.ac libxml.h timsort.h
    libxml-2.0.pc.in libxml2-config.cmake.cmake.in libxml.m4 xml2-config.in
    include/libxml/xmlversion.h.in include/win32config.h include/wsockcompat.h
    win32/libxml2.rc
""".split())


def libxml_source(build, root=ROOT):
    vendored = root / LIBXML_DIR
    return vendored if (vendored / 'CMakeLists.txt').is_file() else build / '_deps/libxml2-src'


def libxml_members(directory):
    """Library inputs from the verified upstream tarball for the source ZIP."""
    headers = {*directory.glob('include/libxml/*.h'), *directory.glob('include/private/*.h')}
    return sorted(path for path in (*headers, *(directory / name for name in LIBXML_BUILD_FILES))
                  if path.is_file())

# (pattern, reason). Patterns use fnmatch against the repository-relative POSIX
# path; '*' also matches '/'.
EXCLUDE = (
    # Records: measurements, where they come from, and logs. The repository keeps
    # the records; the archive is for building and studying the program.
    # KEEP below brings back the few measurements and inputs that generators and tests read.
    ('tests/test_source_policy.py', 'checkout-only release policy check'),
    ('doc/native/evidence/*', 'development evidence (validation records)'),
    ('pacs/*/evidence/*', 'development evidence (validation records)'),
    ('*.log', 'build and test logs'),
    ('pacs/*/logs/*.py', 'one-off probe scripts kept with their logs'),
    # Notes about how rules and programs were checked, not about using the program.
    *((f'doc/native/{name}', 'development working notes') for name in (
        'face-design-rules.md', 'games-pac.md', 'nut-dialect-audit.md')),
    ('upstream/photos/*', 'inputs for the separately released Photo pac'),
    ('tools/data/photo-faceplates-blobs.json', 'input for the separately released Photo pac'),
    ('tools/data/photo-0.8.sha256', 'reference assets for the separately released Photo pac'),
    ('tools/data/photo-switches/*', 'inputs for the separately released Photo pac'),
    ('tools/photo_faceplates.py', 'builder for the separately released Photo pac'),
    ('tools/photo_faceplate_geometry.py', 'inputs for the separately released Photo pac'),
    ('tools/photo_faceplate_report.py', 'review tool for the separately released Photo pac'),
    ('tools/check_photo_digits.py', 'test for the separately released Photo pac'),
    ('tools/test_photo_faceplates.py', 'test for the separately released Photo pac'),
    ('tools/test_photo_provenance.py', 'test for the separately released Photo pac'),
    ('tools/test_web_photo_faceplates.py', 'test for the separately released Photo pac'),
    ('nui/*.png', 'stock bitmap and development face artwork'),
    ('nui/*/face/*', 'sources of the development bitmap faces'),
    ('nui/classic/35/35-later.kml.in', 'development bitmap face template'),
    ('doc/native/*.png', 'reference images kept with the repository documentation'),
    ('doc/native/*.jpg', 'reference images kept with the repository documentation'),
    ('doc/native/*.jpeg', 'reference images kept with the repository documentation'),
    ('pacs/verification-hp65-*/*.png', 'manual review crops without a checked provenance record'),
    ('doc/native/card-presentation-samples/*', 'historical card-presentation fixtures'),
    # Prebuilt third-party Windows binaries of the original GTK/SCons build, which
    # the CMake build does not use.
    ('third_party/panamatik/HP25E119.zip', 'benchmark reference for the physical repair kit'),
    ('third_party/panamatik/HP25LP110.zip', 'duplicate archive of the PC tool sources'),
    ('win32/dll/*.zip', 'unused prebuilt binaries of the original GTK build'),
)

# Inputs inside excluded folders that generators and tests read.
KEEP = (
    'pacs/verification-hp65-chemical/review/ChmE1-06A3-col2-rows1-4.png',
    'pacs/verification-hp65-ee2/logs/EE2-10A-col2-row11-conflict.png',
    'pacs/verification-hp65-ee2/logs/EE2-20A2-col1-review.png',
    'pacs/verification-hp65-machine/logs/MD1-03A-col3-row6-conflict.png',
    'pacs/verification-hp65-machine/logs/MD1-04A1-col1-row34-conflict.png',
    'pacs/verification-hp65-medical/review/Med1-10A1-col2-row35.png',
    'pacs/verification-hp65-navigation/logs/NAV1-04A-col2-row21-conflict.png',
    'pacs/verification-hp65-surveying/logs/Surv1-18A-col3-29-rows.png',

    'doc/native/evidence/hp41-module-memory/inputs/*',
    'doc/native/evidence/release-0.12/web/card-band/results.json',
    'doc/native/evidence/card-visual-drawn-706feb9b/staging.json',
)

# Fonts that may be redistributed in the source archive, with their notices
# (third_party/*/README.md, LICENSES/). Any other font file is an error.
FONT_SUFFIXES = ('.ttf', '.otf', '.ttc', '.woff', '.woff2', '.pfb', '.pfa')
ALLOWED_FONTS = (
    'nui/*/NonpareilHeros-*.ttf',          # TeX Gyre Heros subsets (GUST Font License)
    'pacs/adaptive/faces/*/NonpareilHeros-*.ttf',  # the Default faces' subsets (GUST Font License)
    'nui/*/DejaVuSansCondensed-*.ttf',     # DejaVu subsets (Bitstream Vera / DejaVu license)
    'third_party/tex-gyre-heros/*',        # GUST Font License
    'third_party/tex-gyre-termes/texgyretermes-bolditalic.otf',  # GUST Font License
    'third_party/dejavu/*',                # Bitstream Vera / DejaVu license
    'pacs/adaptive/faces/01-adaptive/NonpareilJost-01.ttf',  # Jost subset, the HP-01's a (SIL Open Font License 1.1)
    'third_party/jost/*',                  # SIL Open Font License 1.1
    'third_party/fonts/HP_15c_v2.0.ttf',  # Eric Rechlin's keycap font
    'third_party/fonts/HP16C.ttf',        # Eric Rechlin's keycap font
    'third_party/hpprinter/HPprinter.ttf',        # from teenix.org
    'android/app/src/main/assets/HPprinter.ttf',
    'web/HPprinter.ttf',
    'android/app/src/main/assets/DejaVuSansMono.ttf',   # DejaVu Sans Mono (Bitstream Vera / DejaVu license)
    'web/DejaVuSansMono.ttf',
)


def excluded(path):
    """The reason `path` (repository-relative, POSIX) stays out, or None."""
    if any(fnmatchcase(path, pattern) for pattern in KEEP) and not path.endswith('.log'):
        return None
    for pattern, reason in EXCLUDE:
        if fnmatchcase(path, pattern):
            return reason
    return None


def font_allowed(path):
    return any(fnmatchcase(path, pattern) for pattern in ALLOWED_FONTS)


def tracked(root=ROOT):
    """[(mode, path)] for every tracked file, as `git ls-files --stage` gives them."""
    out = subprocess.check_output(['git', 'ls-files', '--stage', '-z'], cwd=root)
    result = []
    for record in out.split(b'\0'):
        if record:
            metadata, raw = record.split(b'\t', 1)
            result.append((metadata.split()[0].decode(), raw.decode('utf-8', 'surrogateescape')))
    return result


def source_members(root=ROOT):
    """[(mode, path)] of the tracked files the source archive contains.
    Raises ValueError if a font outside ALLOWED_FONTS would be included."""
    members = [(mode, path) for mode, path in tracked(root) if excluded(path) is None]
    fonts = [path for _, path in members
             if path.lower().endswith(FONT_SUFFIXES) and not font_allowed(path)]
    if fonts:
        raise ValueError('Fonts without a redistribution notice in source_policy.ALLOWED_FONTS: '
                         + ', '.join(fonts))
    return members


if __name__ == '__main__':
    if sys.argv[1:] == ['--included']:
        for _, path in source_members():
            print(path)
    else:
        for _, path in tracked():
            reason = excluded(path)
            if reason:
                print(f'{path}\t{reason}')
