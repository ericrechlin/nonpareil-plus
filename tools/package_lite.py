#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Package every Nonpareil-Lite page as dist/nonpareil-lite-VERSION-all.zip.

The pages are packed (lite/pack.py, minified) from already-built engines and
host tools, then zipped with their index, a README and the license texts. The
time of each file is that of its own last change (tools/package_times.py), so one
commit always gives the same bytes.
Its line is added to dist/SHA256SUMS."""
import argparse
import hashlib
import subprocess
import sys
import tempfile
from pathlib import Path

from native_version import release_version
from release_zip import write_zip

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'lite'))
from pack import MODELS  # noqa: E402  (the calculators and the CE variants)

README = """Nonpareil-Lite {version}

Calculator simulators as single web pages. Each .html file is one calculator
and works on its own, offline: save the one you want and open it in a browser.
index.html lists them all and links to the files beside it.

If local storage is available, your browser keeps your session when you use
the same file path and browser profile.
To keep a copy, use Settings, Save State As.
If your saved calculator cannot be read, try Reload.
If it becomes readable after Start New, choose Open It to continue, or Save It
as a File to download it first.

Nothing is installed and nothing is sent anywhere. Each page's About dialog
(the i button) holds the licenses and credits for what that page contains; the
license texts of the project are also in LICENSES. The source code is the
nonpareil-plus-{version}-source.zip of the same release.
"""


def package(tools, engines, output, terser, csso, reference=None):
    version = release_version(ROOT)
    name = f'nonpareil-lite-{version}-all.zip'
    with tempfile.TemporaryDirectory(prefix='lite-pages-') as pages:
        command = [sys.executable, ROOT / 'lite/pack.py', '--tools', tools, '--engines', engines,
                   '--output', pages, '--terser', terser, '--csso', csso]
        if reference:
            command += ['--reference-assets', reference]
        subprocess.run(command, check=True)
        files = {f'{model}.html': Path(pages, f'{model}.html') for model in MODELS}
        files['index.html'] = Path(pages, 'index.html')
        files['README.txt'] = README.format(version=version).encode()
        for text in ('COPYING', 'CREDITS', 'LICENSING.md'):
            files[text] = ROOT / text
        for path in sorted((ROOT / 'LICENSES').iterdir()):
            files[f'LICENSES/{path.name}'] = path
        write_zip(output / name, files, kind='lite')
    sums = output / 'SHA256SUMS'
    lines = sums.read_text().splitlines() if sums.is_file() else []
    lines = [line for line in lines if not line.endswith(f'  {name}')]
    lines.append(f'{hashlib.sha256((output / name).read_bytes()).hexdigest()}  {name}')
    sums.write_text(''.join(line + '\n' for line in sorted(lines, key=lambda line: line.split('  ', 1)[1])))
    return output / name


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--tools', required=True, type=Path, help='the host build with uasm and build_ncd')
    parser.add_argument('--engines', required=True, type=Path, help='the Emscripten build with np_lite_wasm')
    parser.add_argument('--output-dir', type=Path, default=ROOT / 'dist')
    parser.add_argument('--terser', required=True, type=Path)
    parser.add_argument('--csso', required=True, type=Path)
    parser.add_argument('--reference-assets', type=Path, help='also write what lite/replay.py compares with')
    args = parser.parse_args()
    args.output_dir.mkdir(parents=True, exist_ok=True)
    print(package(args.tools.resolve(), args.engines.resolve(), args.output_dir, args.terser, args.csso,
                  args.reference_assets))


if __name__ == '__main__':
    main()
