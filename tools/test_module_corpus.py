#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Isolated load/report/XML persistence coverage, not module ROM conformance.

Usage: test_module_corpus.py RUNNER MODEL_KML CORPUS_DIRECTORY OUTPUT_JSON
Each fixture gets a fresh process and a temporary state path; timeout is 30s.
The JSON preserves diagnostic output so rejections can be classified by the
loader's actual reason rather than inferred solely from MOD hardware fields.
"""
import collections
import json
from pathlib import Path
import subprocess
import sys
import tempfile

# Main memory only, and the HP-41CV has all it can hold: the calculator stays as it was.
REJECTED = ['MEM.MOD', 'QUADMEM.MOD']


def main():
    if len(sys.argv) != 5:
        raise SystemExit(__doc__)
    runner, model, corpus, destination = map(Path, sys.argv[1:])
    fixtures = sorted(p for p in corpus.iterdir() if p.is_file() and p.suffix.lower() == '.mod')
    if not fixtures or len(fixtures) > 1000:
        raise SystemExit('Expected 1 through 1000 MOD fixtures')
    results = []
    with tempfile.TemporaryDirectory(prefix='np-module-corpus-') as directory:
        for index, fixture in enumerate(fixtures):
            try:
                proc = subprocess.run([str(runner.resolve()), str(model.resolve()),
                                       str(fixture.resolve()), str(Path(directory) / 'state.xml')],
                                      capture_output=True, text=True, errors='replace', timeout=30)
                lines = [line for line in proc.stdout.splitlines() if line.startswith('CORPUS ')]
                status = lines[-1].split()[1] if lines and proc.returncode == 0 else 'FAIL'
                row = dict(module=fixture.name, status=status, returncode=proc.returncode,
                           output=proc.stdout[-131072:], diagnostics=proc.stderr[-131072:])
            except subprocess.TimeoutExpired:
                row = dict(module=fixture.name, status='TIMEOUT')
            results.append(row)
            print(f'{index + 1}/{len(fixtures)} {fixture.name}: {row["status"]}', flush=True)
    summary = dict(collections.Counter(row['status'] for row in results))
    destination.write_text(json.dumps(dict(model=str(model), corpus=str(corpus), summary=summary,
                                          results=results), indent=2) + '\n')
    print(summary)
    rejected = [row['module'] for row in results if row['status'] == 'REJECTED_PRESERVED']
    if rejected != REJECTED:
        print('FAIL rejected:', *rejected, '- expected:', *REJECTED)
        return 1
    return int(any(row['status'] in ('FAIL', 'TIMEOUT') for row in results))


if __name__ == '__main__':
    sys.exit(main())
