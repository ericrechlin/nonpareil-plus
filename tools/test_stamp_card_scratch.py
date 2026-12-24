#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""np-stamp-card must not leave files in the current directory or in TMPDIR.

Before this change, normal success and ordinary failures already removed their
temporaries, but they were created in the CWD and an interrupted run (signal)
left np-scenario-data-* / np-stamped-card.* behind; the SIGTERM case covers that.

Runs the stamp harness from an empty working directory with a private TMPDIR:
(1) a passing scenario that writes and reads a data card, (2) a forced
failure (wrong expected display), and (3) SIGTERM while the scenario runs.
After each run the working directory and TMPDIR must be exactly as they were
(empty); data cards and unpublished sides live in a private mkdtemp directory
that is removed on every exit path.

usage: test_stamp_card_scratch.py <np-stamp-card> <97.kml> <67.kml>
"""
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CARDS = ROOT / 'pacs/cards-hp67-97-business'
tool, kml97, kml67 = map(os.path.abspath, sys.argv[1:])


def run_case(name, scenario_text, expect_rc, kill_after=None):
    with tempfile.TemporaryDirectory(prefix='np-scratch-test-') as top:
        top = Path(top)
        cwd, tmp, inputs = top / 'cwd', top / 'tmp', top / 'inputs'
        for d in (cwd, tmp, inputs):
            d.mkdir()
        listing = inputs / 'BD21A.listing'
        shutil.copyfile(CARDS / 'BD21A.listing', listing)
        scenario = inputs / 'scenario.examples'
        scenario.write_text(scenario_text)
        env = dict(os.environ, TMPDIR=str(tmp))
        proc = subprocess.Popen([tool, kml97, str(listing), str(scenario), '-', kml67],
                                cwd=cwd, env=env, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, text=True)
        if kill_after is not None:
            # Wait until a temporary exists (scratch dir, or the CWD for a tool
            # without scratch handling), then terminate mid-run.
            deadline = time.time() + 60
            while time.time() < deadline and not (any(tmp.iterdir()) or any(cwd.iterdir())):
                time.sleep(0.01)
            assert any(tmp.iterdir()) or any(cwd.iterdir()), f'{name}: no temporary appeared'
            time.sleep(kill_after)
            proc.send_signal(signal.SIGTERM)
        out, _ = proc.communicate(timeout=600)
        left_cwd, left_tmp = sorted(p.name for p in cwd.iterdir()), sorted(p.name for p in tmp.iterdir())
        assert proc.returncode == expect_rc, f'{name}: exit {proc.returncode}, expected {expect_rc}\n{out[-2000:]}'
        assert not left_cwd, f'{name}: files left in CWD: {left_cwd}'
        assert not left_tmp, f'{name}: files left in TMPDIR: {left_tmp}'
        print(f'{name}: exit {proc.returncode}; CWD and TMPDIR unchanged: PASS')


examples = (CARDS / 'BD21A.examples').read_text()
assert 'data write' in examples, 'BD21A scenario must exercise a scenario data card'
run_case('success-with-data-card', examples, 0)
lines = examples.splitlines()
first = next(i for i, l in enumerate(lines) if l.startswith('expect ') and i > next(
    j for j, m in enumerate(lines) if m.startswith('data write')))
wrong = lines[:first] + ['expect 999999.99'] + lines[first + 1:]
run_case('forced-failure-after-data-card', '\n'.join(wrong) + '\n', 1)
run_case('sigterm-during-run', examples, -signal.SIGTERM, kill_after=0.05)
print('np-stamp-card scratch hygiene: PASS')
