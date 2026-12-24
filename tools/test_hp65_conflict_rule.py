#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Controls for the CODE/KEYS conflict rule in tools/hp65_manual_pac.py.

A printed CODE/KEYS conflict may be resolved only when a published example executes the
step and the chosen reading passes while the other reading fails a printed output.
  positive: EE2-21A step 38 (09 vs 00) satisfies the rule.
  negative: EE2-25A1 step 38 (34 vs 84) — the p89 example executes the step but both
            readings pass, so conflict_evidence() must refuse it (simulated in memory only;
            program 25 stays excluded on disk).
Arguments: build directory, HP65 KML.
"""
import importlib.util
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('pac', ROOT/'tools/hp65_manual_pac.py')
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)


def written_cards(pac, sides, temporary, allowed=None):
    written = {}
    for side in sides:
        steps, _, _ = pac.checked_steps(side, (allowed or {}).get(side))
        out = temporary/f'{side}.prog'
        pac.rom_write(steps, out)
        written[str((pac.library/f'{side}.prog').relative_to(ROOT))] = out
    return written


def main():
    build, kml = Path(sys.argv[1]), Path(sys.argv[2])
    pac = m.Pac('ee2', build, kml)
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        log = m.conflict_evidence(pac, 21, ['EE2-21A'], written_cards(pac, ['EE2-20A1', 'EE2-21A'], t), t)
        assert 'other reading 00: fails printed expectation' in log, log
        # Negative control: pretend 25A1 step 38 were resolved to KEYS (R/S).
        item = pac.item(25)
        conflicts = item['exclusion']['listing_conflicts']
        item['resolved_listing_conflicts'] = {'EE2-25A1': conflicts['EE2-25A1']}
        item['listing_conflict_resolution'] = 'simulated for this control only'
        item['listing_conflict_resolutions'] = {'EE2-25A1': [
            {'line': 40, 'step': 38, 'printed_code': '34', 'printed_keys_code': '84', 'use': 'keys'}]}
        sides = ['EE2-25A1', 'EE2-25A3', 'EE2-25A4', 'EE2-25A5']
        written = written_cards(pac, sides, t, allowed={'EE2-25A1': conflicts['EE2-25A1']})
        try:
            m.conflict_evidence(pac, 25, ['EE2-25A1'], written, t)
        except AssertionError as error:
            assert 'other reading does not fail' in str(error), error
        else:
            raise AssertionError('EE2-25A1 step 38 must not be resolvable: both readings pass p89')
    print('PASS: conflict rule enforced (EE2-21A step 38 resolvable; EE2-25A1 step 38 rejected: '
          'both readings pass the published example)')


if __name__ == '__main__':
    sys.exit(main())
