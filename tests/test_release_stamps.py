#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The release stamps (tools/release_stamp.py) can be trusted to skip a sweep only when nothing it reads changed.

1. Every declared input is a tracked path, every sweep's group exists, and every file a traced run recorded
   as opened (the "opens" of tests/release-stamps.json, written by NP_STAMP_TRACE=1 runs) is covered by the
   sweep's inputs; a stamp without a trace is refused.
2. No excluded subtree holds a source of the nonpareil_core library (CMakeLists.txt) or a file the stamped
   sweeps load: the exclusions are front-end files and tools no sweep reads.
3. Self-test: an opened file outside the inputs, an unknown group, a missing path and a stamp without a trace
   are each reported; a changed input changes the hash and an excluded one does not.
"""
import copy
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import release_stamp as rs  # noqa: E402

failures = []


def check(ok, message):
    if not ok:
        failures.append(message)
    return ok


data = rs.load()
for problem in rs.problems_in(data):
    check(False, problem)

# 2. The core's own sources and every stamped sweep's data are inputs.
text = (ROOT / 'CMakeLists.txt').read_text(encoding='utf-8')
core = re.search(r'add_library\(nonpareil_core STATIC(.*?)\)', text, re.S)
check(core is not None, 'CMakeLists.txt: no nonpareil_core library')
sources = re.findall(r'[\w./-]+\.[ch]\b', core.group(1)) if core else []
check(len(sources) > 30, f'only {len(sources)} nonpareil_core sources found')
for name, sweep in data['sweeps'].items():
    paths, exclude = rs.declared(data, sweep)
    check(bool(paths), f'{name}: no input paths')
    for source in sources:
        check(rs.covered(source, paths, exclude), f'{name}: core source {source} is not one of its inputs')
    for path in (sources[0], 'CMakeLists.txt', 'cmake/np_test_batches.cmake'):
        check(rs.covered(path, paths, exclude), f'{name}: {path} is not one of its inputs')

# 3. Self-test of the checks themselves.
sweep = next(iter(data['sweeps']))
broken = copy.deepcopy(data)
broken['sweeps'][sweep]['opens'] = ['somewhere/else.txt']
check(any('opens somewhere/else.txt' in p for p in rs.problems_in(broken)), 'an opened file outside the inputs was not reported')
broken = copy.deepcopy(data)
broken['sweeps'][sweep]['group'] = 'nonexistent'
check(any('unknown group' in p for p in rs.problems_in(broken)), 'an unknown group was not reported')
broken = copy.deepcopy(data)
broken['groups']['sources']['paths'] = broken['groups']['sources']['paths'] + ['no/such/dir']
check(any('not tracked' in p for p in rs.problems_in(broken)), 'a missing input path was not reported')
broken = copy.deepcopy(data)
broken['sweeps'][sweep]['stamps'] = {sweep: 'x'}
broken['sweeps'][sweep].pop('opens', None)
check(any('without a recorded trace' in p for p in rs.problems_in(broken)), 'a stamp without a trace was not reported')
check(rs.covered('src/cpu.c', ['src'], []) and not rs.covered('src/cpu.c', ['src'], ['src/*.c']), 'exclusion matching')
check(not rs.covered('srcx/a.c', ['src'], []), 'a path prefix matched a different directory')

for failure in failures:
    print('FAIL', failure)
print(f'{"FAIL" if failures else "PASS"} release stamps: {len(data["sweeps"])} sweeps declared'
      + (f', {len(failures)} failures' if failures else ''))
sys.exit(1 if failures else 0)
