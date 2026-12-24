#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Install the .deb in clean Ubuntu 24.04 and Debian 13 containers and start the program once.

    python3 tools/test_deb_install.py nonpareil-plus_VERSION_amd64.deb [--image ubuntu:24.04 --image debian:trixie]

Needs Docker with those images and the distributions' package mirrors (nothing else is fetched): each
container runs `apt-get install ./file.deb` (so a Depends name that is no package fails here), starts the
installed program headless (QT_QPA_PLATFORM=offscreen, no sound) from an empty home with a screenshot
of the opened calculator, checks the screenshot is a real image, and removes the package. Not part of
ctest (it needs the network); run it before a Linux release.
"""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

IMAGES = ('ubuntu:24.04', 'debian:trixie')
SCRIPT = r'''
set -e
export DEBIAN_FRONTEND=noninteractive
apt-get update -qq >/dev/null
apt-get install -y -qq /pkg/*.deb >/dev/null
export HOME=/tmp/fresh XDG_CONFIG_HOME=/tmp/fresh/c XDG_DATA_HOME=/tmp/fresh/d QT_QPA_PLATFORM=offscreen
mkdir -p "$HOME"
nonpareil-plus --no-sound --screenshot /out/shot.png --screenshot-after 1500
test "$(head -c 8 /out/shot.png | od -An -tx1 | tr -d ' ')" = 89504e470d0a1a0a
test "$(stat -c %s /out/shot.png)" -gt 5000
apt-get remove -y -qq nonpareil-plus >/dev/null
test ! -e /usr/bin/nonpareil-plus
echo INSTALL-OK
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('deb')
    parser.add_argument('--image', action='append')
    args = parser.parse_args()
    deb = Path(args.deb).resolve()
    failed = []
    for image in args.image or IMAGES:
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            pkg = out / 'pkg'
            pkg.mkdir()
            (pkg / deb.name).write_bytes(deb.read_bytes())
            result = subprocess.run(['docker', 'run', '--rm', '-v', f'{pkg}:/pkg:ro', '-v', f'{out}:/out', image,
                                     'sh', '-c', SCRIPT], capture_output=True, text=True)
            ok = result.returncode == 0 and 'INSTALL-OK' in result.stdout
            print(f'{"PASS" if ok else "FAIL"} {image}')
            if not ok:
                failed.append(image)
                print((result.stdout + result.stderr)[-1500:])
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
