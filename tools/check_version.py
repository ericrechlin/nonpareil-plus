#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Refuse a version that another published build already used.

Android installs an update only when its versionCode is higher than the
installed one, and two different builds with one version name confuse
testers. Every tag marks a published build, so before a build is packaged
for release (tools/package_native.py runs this) VERSION must give:
  - a code higher than any code a tag on another commit carries, and
  - a name no tag on another commit carries.
The tags here start after EARLIER, the last version published before them; it
counts like a tag.
Tags on the commit being packaged are ignored, so repackaging a release passes.

    python3 tools/check_version.py            # check VERSION at HEAD
"""
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
EARLIER = '0.107', 128   # name and code


def git(root, *args):
    return subprocess.run(['git', *args], cwd=root, capture_output=True, text=True)


def parse(text):
    values = dict(re.findall(r'^([a-z]+)=(.*)$', text, re.M))
    return values.get('name', '').strip(), int(values.get('code', '0').strip() or 0)


def published(root=ROOT):
    """{tag: (commit, name, code)} for every tag whose commit has a VERSION."""
    result = {}
    listing = git(root, 'for-each-ref', '--format=%(refname:short) %(objectname) %(*objectname)', 'refs/tags')
    for line in listing.stdout.split('\n'):
        if not line.strip():
            continue
        parts = line.split()
        tag, commit = parts[0], parts[-1]
        shown = git(root, 'show', f'{commit}:VERSION')
        if shown.returncode == 0:
            name, code = parse(shown.stdout)
            result[tag] = (commit, name, code)
    return result


def problems(root=ROOT, revision='HEAD', earlier=EARLIER):
    head = git(root, 'rev-parse', revision).stdout.strip()
    name, code = parse((Path(root) / 'VERSION').read_text())
    found = []
    others = {tag: v for tag, v in published(root).items() if v[0] != head}
    if earlier:
        others['v' + earlier[0]] = (None, *earlier)
    if others:
        tag, (_, _, top) = max(others.items(), key=lambda item: item[1][2])
        if code <= top:
            found.append(f'VERSION code {code} is not higher than {top} (tag {tag}); use {top + 1} or more')
    for tag, (_, other_name, _) in sorted(others.items()):
        if other_name == name:
            found.append(f'VERSION name "{name}" was already published as tag {tag}')
            break
    return found


if __name__ == '__main__':
    issues = problems()
    for issue in issues:
        print('FAIL', issue)
    sys.exit(1 if issues else 0)
