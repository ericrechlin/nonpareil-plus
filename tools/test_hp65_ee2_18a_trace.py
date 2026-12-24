#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Execution evidence for EE2-18A's blank printed row (treated as a layout gap).

Keys the 99 printed steps of transcriptions/EE2-18A into a fresh HP-65 ROM, writes
the card, then runs the published p62 scenario under tests/hp65_step_trace.c,
which samples the controller's own main-pointer marker. Requires that:
  * every display in the scenario matches its expected value, and
  * every rho R/S (after B or C) executes steps 54..68 — the printed steps
    immediately after the blank row's position (between step 53 R/S and 54 RCL 9).
Arguments: build directory, HP65 KML.
"""
import importlib.util
import re
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('pac', ROOT/'tools/hp65_manual_pac.py')
pac_mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(pac_mod)


def main():
    build, kml = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    pac = pac_mod.Pac('ee2', build, kml)
    tracer = pac_mod.compile_binary(build, 'hp65_step_trace.c', 'np-hp65-step-trace')
    columns = pac_mod.check.parse(pac.transcription('EE2-18A'))
    flat = [code for column in columns for _, code, _ in column]
    blank = flat.index(None)                       # 0-based printed row of the blank
    assert flat.count(None) == 1 and flat[blank - 1] == '84' and flat[blank + 1] == '34'
    after = blank + 1                              # 1-based program step right after the gap
    steps, _, _ = pac.checked_steps('EE2-18A')
    with tempfile.TemporaryDirectory() as temporary:
        card = Path(temporary)/'EE2-18A.prog'
        pac.rom_write(steps, card)
        scenario = Path(temporary)/'trace.examples'
        scenario.write_text((ROOT/'pacs/verification-hp65-ee2/EE2-18A.examples').read_text()
                            .replace('pacs/cards-hp65-ee2/EE2-18A.prog', str(card)))
        out = pac_mod.run_bounded([str(tracer), str(kml), str(scenario)], capture_output=True,
                                  text=True, check=True, timeout=600).stdout
    print(out, end='')
    lines = out.splitlines()
    expects = [l for l in lines if ': expect ' in l]
    assert expects and all(re.search(r'expect (\S+) display \1$', l) for l in expects), expects
    rho = [l for l in lines if l.split('|')[0].strip().endswith('keys 84') and
           int(l.split('steps:')[1].split()[0]) == after]
    assert len(rho) == 6, rho
    for l in rho:
        visited = [int(x) for x in l.split('steps:')[1].split()]
        assert visited == list(range(after, after + 16)), l   # 54..68 executed, stop at 69
    print(f'PASS: EE2-18A blank row between steps {after - 1} and {after}: all {len(expects)} displays match; '
          f'{len(rho)} published R/S continuations execute steps {after}-{after + 14} on the ROM')


if __name__ == '__main__':
    main()
