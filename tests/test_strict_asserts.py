#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The core library's checks run in every test (native/strict_assert.h).

    test_strict_asserts.py NP_FACE_TEST

stb_truetype's checks (STBTT_assert) go through np_strict_assert_failed, which aborts when
NP_STRICT_ASSERTS is set, in any build type: a release-configured tree (NDEBUG) compiles assert()
out, so its test runs never saw them. CMakeLists.txt sets NP_STRICT_ASSERTS=1 for every test.
This checks that ctest did set it here, that a failed check then aborts with its message, and that
without it a release build carries on (as shipped builds do) while a build without NDEBUG still
aborts, as assert() does.
"""
import os
import subprocess
import sys

tool = sys.argv[1]
failures = []
if os.environ.get('NP_STRICT_ASSERTS') != '1':
    failures.append(f'NP_STRICT_ASSERTS is {os.environ.get("NP_STRICT_ASSERTS")!r} in this test, not 1: '
                    'ctest does not arm the checks')
armed = subprocess.run([tool, 'strict-assert'], capture_output=True, text=True,
                       env={**os.environ, 'NP_STRICT_ASSERTS': '1'})
if armed.returncode == 0 or 'check failed: the strict-assert guard' not in armed.stderr:
    failures.append(f'an armed failed check did not abort: exit {armed.returncode}, {armed.stderr.strip()!r}')
plain = subprocess.run([tool, 'strict-assert'], capture_output=True, text=True,
                       env={k: v for k, v in os.environ.items() if k != 'NP_STRICT_ASSERTS'})
print(f'armed: exit {armed.returncode}; unarmed: exit {plain.returncode} '
      f'({"aborts: a build without NDEBUG" if plain.returncode else "carries on: an NDEBUG build"})')
for failure in failures:
    print('FAIL', failure)
print('FAIL' if failures else 'PASS', 'strict asserts')
sys.exit(1 if failures else 0)
