#!/usr/bin/env python3
"""Distinguish 41Z cold load from actual deep-sleep OFF/ON on native C/CV/CX.

No direct register writes, firmware patches, Windows, GUI or clipboard access.
The default suite keeps application/startup failures nonzero.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

CASES = (
    ('fresh-no-cycle', 'automatic', 600, True),
    ('manual-recovery', 'reciprocal', 600, True),
    ('stock-off-on', 'cycle', 600, False),
    ('off-on-short', 'cycle', 1, True),
    ('off-on-normal', 'cycle', 600, True),
    ('off-on-long', 'cycle', 5000, True),
    ('retry-if-off', 'cycle-retry', 600, True),
    ('preinitialized-off-on', 'cycle-initialized', 600, True),
)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary', type=Path, required=True)
    p.add_argument('--models', type=Path, required=True)
    p.add_argument('--module', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    a = p.parse_args()
    digest = hashlib.sha256(a.module.read_bytes()).hexdigest()
    if digest != '07cf95434342855ed6d6c91b4b26d5fa700632e32a787f6c42cb1d624cdf3e0b':
        p.error('Unexpected 41Z MOD binary')
    a.output.mkdir(parents=True, exist_ok=False)
    rows = []
    for model in ('41c', '41cv', '41cx'):
        for case, mode, hold, module in CASES:
            work = a.output/(model+'-'+case)
            work.mkdir()
            command = [str(a.binary.resolve()), str((a.models/model/(model+'.kml')).resolve()),
                       str(a.module.resolve()) if module else 'missing', mode, str(hold)]
            env = dict(os.environ)
            env.pop('NP_41Z_TRACE', None)
            if case == 'off-on-normal':
                env['NP_41Z_TRACE'] = '1'
            proc = subprocess.run(command, cwd=work, text=True, capture_output=True, timeout=30, env=env)
            (work/'stdout.log').write_text(proc.stdout)
            (work/'stderr.log').write_text(proc.stderr)
            text = proc.stdout+proc.stderr
            marker = ('PASS stock powercycle and arithmetic control' if not module else
                      'PASS published reciprocal/LastZ/multiply/snapshot application')
            passed = proc.returncode == 0 and marker in proc.stdout
            stages = [line for line in proc.stdout.splitlines() if line.startswith('STAGE ')]
            trace = (work/'poll-trace.txt').read_text() if (work/'poll-trace.txt').exists() else ''
            item = dict(model=model, case=case, command=command, hold_sim_cycles=hold,
                        release_sim_cycles=200000, returncode=proc.returncode, application_pass=passed,
                        stages=stages, poll_and_key_events=[s for s in trace.splitlines() if not s.startswith('I ')],
                        raw_ram_warnings=[s for s in proc.stdout.splitlines() if 'stray read RAM' in s],
                        numeric_observations=[s for s in proc.stdout.splitlines() if s.startswith('X=')],
                        stderr=proc.stderr, sanitizer_diagnostics_absent=not any(s in text for s in
                            ('ERROR: AddressSanitizer', 'ERROR: LeakSanitizer', 'runtime error:', 'AddressSanitizer:DEADLYSIGNAL')))
            rows.append(item)
            print(model, case, 'PASS' if passed else 'FAIL (preserved)')
    (a.output/'results.json').write_text(json.dumps(dict(module_sha256=digest, cases=rows), indent=2)+'\n')
    return 0 if all(r['application_pass'] and r['sanitizer_diagnostics_absent'] for r in rows) else 1


if __name__ == '__main__':
    raise SystemExit(main())
