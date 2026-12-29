#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/check_version.py on a synthetic repository. CTest version-check.
A code that is not higher than every other tag's, or a reused name, fails;
the next code passes; tags on the packaged commit itself are ignored. The last
version from before the tags counts too."""
from datetime import date
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import check_version  # noqa: E402
from check_apk_signer import new_pacs  # noqa: E402
from faceplate_pac import pac_version  # noqa: E402
from native_version import asset_names, version_pair, windows_name  # noqa: E402
from package_macos import info_plist  # noqa: E402


def problems(repo, earlier=None):
    return check_version.problems(repo, earlier=earlier)


failures = []
with tempfile.TemporaryDirectory() as tmp:
    repo = Path(tmp)

    def git(*args):
        subprocess.run(['git', '-c', 'user.name=t', '-c', 'user.email=t@example.invalid', *args],
                       cwd=repo, check=True, capture_output=True)

    def commit(name, code, tag=None):
        (repo / 'VERSION').write_text(f'name={name}\ncode={code}\n')
        git('add', 'VERSION')
        git('commit', '-q', '-m', name)
        if tag:
            git('tag', tag)

    git('init', '-q')
    commit('0.93', 95, 'release-0.93')
    commit('0.93 preview 18', 103, 'preview-a')
    commit('0.94', 96)
    if not any('not higher than 103' in p for p in problems(repo)):
        failures.append('a code below a published preview passed')
    commit('0.93 preview 18', 104)
    if not any('already published' in p for p in problems(repo)):
        failures.append('a reused name passed')
    commit('0.94', 104)
    if problems(repo):
        failures.append(f'the next code failed: {problems(repo)}')
    git('tag', 'release-0.94')
    if problems(repo):
        failures.append('a tag on the packaged commit itself was counted')
    if problems(repo, ('0.93', 103)):
        failures.append('a version above the last one from before the tags failed')
    if not any('not higher than 104' in p for p in problems(repo, ('0.95', 104))):
        failures.append('a code from before the tags passed')
    if not any('already published' in p for p in problems(repo, ('0.94', 90))):
        failures.append('a name from before the tags passed')

def check_release():
    name, code = version_pair()
    windows = windows_name()
    if name == '1.0' or int(code) <= 130:
        failures.append('the app must update 1.0 (129) and its later build (130)')
    if not re.fullmatch(r'\d+\.\d+(?:\.\d+)*', name):
        return  # preview names need no dated changelog entry
    notes = (ROOT / 'CHANGELOG.md').read_text().split('## ', 2)
    heading = re.match(re.escape(windows) + r' \((\d{4}-\d{2}-\d{2})\)\n', notes[1])
    if not heading or date.fromisoformat(heading[1]).isoformat() != heading[1]:
        failures.append(f'missing dated changelog for {windows}')
    versions = {pac: pac_version(pac) for pac in ('classic', 'photo')}
    if name == '1.1' and (new_pacs() or set(versions.values()) != {('1.0', 1000)}):
        failures.append('1.1 comes with the published faceplate pacs 1.0')
    plist = info_plist()
    if (plist['CFBundleShortVersionString'], plist['CFBundleVersion']) != (name, code):
        failures.append('macOS bundle version differs from VERSION')
    if not all(f'-{v}.' in path or f'-{v}-' in path for kind, path in asset_names().items()
               for v in [windows if kind in ('win64', 'source') else name]):
        failures.append('release filenames differ from VERSION')

    # Run the actual version generator without a compiler or a build tree.
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        script = work / 'generate.cmake'
        script.write_text(f'set(CMAKE_SOURCE_DIR [=[{ROOT.as_posix()}]=])\n'
                          'include("${CMAKE_SOURCE_DIR}/cmake/np_version.cmake")\n')
        subprocess.run(['cmake', '-P', script], cwd=work, check=True)
        generated = work / 'np_version'
        dotted, dotted_windows = ('.'.join((v.split('.') + ['0'] * 4)[:4]) for v in (name, windows))
        checks = {
            generated / 'np_version.h': [f'NP_VERSION_NAME "{name}"', f'NP_VERSION_CODE {code}\n',
                                         f'NP_VERSION_COMMAS {dotted.replace(".", ",")}',
                                         f'NP_VERSION_NAME "{windows}"',
                                         f'NP_VERSION_COMMAS {dotted_windows.replace(".", ",")}'],
            generated / 'win32.manifest': [f'assemblyIdentity version="{dotted_windows}"'],
            generated / 'version.js': [f"window.NP_VERSION = '{name}'",
                                       *(f"{pac}: '{v}'" for pac, (v, _) in versions.items())],
            ROOT / 'native/about_text.h': ['"Nonpareil+ " NP_VERSION_NAME'],
            ROOT / 'native/qt/qt_bridge.c': ['return np_about_windows('],
            ROOT / 'android/app/src/main/java/org/nonpareil/plus/MainActivity.java':
                ['getPackageInfo(getPackageName(),0).versionName'],
            ROOT / 'native/win32.rc': ['FILEVERSION NP_VERSION_COMMAS', 'PRODUCTVERSION NP_VERSION_COMMAS'],
            ROOT / 'android/app/build.gradle': ["file('../VERSION')", 'versionCode npVersion.code as int',
                                                "versionName project.findProperty('npVersionName') ?: npVersion.name"],
            ROOT / 'web/app.js': ["'nonpareil-web ' + window.NP_VERSION"],
            ROOT / 'tools/package_linux.py': ['version, when = release_version(ROOT)', '{PROGRAM}-{version}-amd64.deb',
                                              '{PROGRAM}-{version}-x86_64.AppImage'],
            ROOT / 'tools/package_lite.py': ["nonpareil-lite-{version}-all.zip"],
            ROOT / 'CMakeLists.txt': ['project(NonpareilNative VERSION ${NP_VERSION_DOTTED}'],
        }
        for path, wanted in checks.items():
            text = path.read_text()
            for part in wanted:
                if part not in text:
                    failures.append(f'{path.name} is missing {part.strip()}')


check_release()
for failure in failures:
    print('FAIL', failure)
print('PASS' if not failures else '')
sys.exit(1 if failures else 0)
