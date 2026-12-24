#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/check_version.py on a synthetic repository. CTest version-check.
A code that is not higher than every other tag's, or a reused name, fails;
the next code passes; tags on the packaged commit itself are ignored. The last
version from before the tags counts too."""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import check_version  # noqa: E402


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

for failure in failures:
    print('FAIL', failure)
print('PASS' if not failures else '')
sys.exit(1 if failures else 0)
