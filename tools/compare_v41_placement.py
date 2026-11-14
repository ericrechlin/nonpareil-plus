#!/usr/bin/env python3
"""Compare Nonpareil's physical-port module placement with V41 R9O first-fit.

Loads random ordered pairs of V41 corpus MODs (those that load alone) with
np-module-placement-probe and compares each module's (bank, page) placement
with tools/v41_placement_reference.py. Counts: identical, differ, V41 model
fails (unmodelled RAMBOX overlay or collision), Nonpareil fails, both fail.
Reproducible with a fixed seed; writes a JSON report. Headless, no GUI.
"""
import argparse
import json
import random
import subprocess
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from v41_placement_reference import pages, place


def probe(binary, kml, paths):
    out = subprocess.run([str(binary), str(kml)] + [str(p) for p in paths],
                         capture_output=True, text=True, timeout=120).stdout
    base, ok, mods = set(), [], {}
    for line in out.splitlines():
        if line.startswith('base '):
            for t in line[5:].split(','):
                if t:
                    b, p = t.split(':')
                    base.add((int(b), int(p, 16)))
        elif line.startswith('load '):
            ok.append(line.endswith('OK'))
        elif line.startswith('module '):
            path = line.split('path=')[1].split(' pages=')[0]
            mods[path] = sorted((int(t.split(':')[0]), int(t.split(':')[1], 16))
                                for t in line.split('pages=')[1].split(',') if t)
    return base, ok, mods


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--probe', type=Path, required=True)
    p.add_argument('--kml', type=Path, required=True)
    p.add_argument('--modules', type=Path, required=True, help='V41 R9O MOD directory')
    p.add_argument('--pairs', type=int, default=600)
    p.add_argument('--seed', type=int, default=1)
    p.add_argument('--output', type=Path)
    a = p.parse_args()
    mods = sorted(a.modules.glob('*.MOD'))
    single = [m for m in mods if probe(a.probe, a.kml, [m])[1] == [True]]
    rng = random.Random(a.seed)
    pairs = [(x, y) for x in single for y in single if x != y]
    rng.shuffle(pairs)
    pairs = pairs[:a.pairs]
    stats = dict(identical=0, differ=0, v41_model_fails=0, nonpareil_fails=0, both_fail=0)
    rows = []
    for x, y in pairs:
        base, ok, got = probe(a.probe, a.kml, [x, y])
        ref = place([pages(x), pages(y)], used=base)
        ours_ok, v41_ok = all(ok), all(r is not None for r in ref)
        if not ours_ok and not v41_ok:
            kind = 'both_fail'
        elif not ours_ok:
            kind = 'nonpareil_fails'
        elif not v41_ok:
            kind = 'v41_model_fails'
        else:
            kind = 'identical' if [got[str(x)], got[str(y)]] == ref else 'differ'
        stats[kind] += 1
        rows.append(dict(order=[x.name, y.name], result=kind,
                         nonpareil=[got.get(str(x)), got.get(str(y))],
                         v41=[r if r is None else [list(t) for t in r] for r in ref]))
    report = dict(model=a.kml.parent.name, loadable_alone=len(single), pairs=len(pairs),
                  seed=a.seed, counts=stats, rows=rows)
    print(json.dumps(dict(loadable_alone=len(single), pairs=len(pairs), seed=a.seed, counts=stats)))
    if a.output:
        a.output.write_text(json.dumps(report, indent=1) + '\n')


if __name__ == '__main__':
    main()
