#!/usr/bin/env python3
"""Actual 41Z ROM applications; retain exact cubic/startup failures as failures."""
import argparse
from decimal import Decimal, ROUND_HALF_UP, localcontext
import hashlib
import json
import re
from pathlib import Path
import subprocess

MODULE_SHA256 = '07cf95434342855ed6d6c91b4b26d5fa700632e32a787f6c42cb1d624cdf3e0b'


def hp_number(word):
    # Decode only for reporting: the C fixture retains its exact independent
    # expected HP-41 words. This is not an encode/decode roundtrip oracle.
    if len(word) != 14 or not word.isdigit() or word[0] not in '09':
        raise ValueError('Unexpected numeric HP-41 register')
    exponent = int(word[11:])
    if exponent >= 500:
        exponent -= 1000
    return Decimal(word[1:11]).scaleb(exponent - 9) * (-1 if word[0] == '9' else 1)


def cubic_error(observation):
    match = re.fullmatch(r'X=([0-9a-f]{14}) Y=([0-9a-f]{14}) expected=.*', observation)
    if not match:
        raise ValueError('Missing exact cubic register observation')
    with localcontext() as ctx:
        ctx.prec = 40
        values = [hp_number(match[1]), hp_number(match[2])]
        expected = [Decimal(-11), Decimal(-2)]
        errors = [a-b for a,b in zip(values, expected)]
        components = []
        for value, target, error in zip(values, expected, errors):
            components.append(dict(actual=str(value), mathematical=str(target),
                                   absolute_error=str(abs(error)),
                                   relative_error=str(abs(error/target)),
                                   rounded_4_decimal_places=str(value.quantize(Decimal('.0001'), rounding=ROUND_HALF_UP)),
                                   rounded_9_decimal_places=str(value.quantize(Decimal('.000000001'), rounding=ROUND_HALF_UP))))
        absolute = sum(e*e for e in errors).sqrt()
        relative = absolute / sum(v*v for v in expected).sqrt()
        return dict(real=components[0], imaginary=components[1],
                    complex_absolute_error=str(absolute), complex_relative_error=str(relative),
                    rounding='ROUND_HALF_UP descriptive quantization, not observed LCD text or a relaxed acceptance gate',
                    accuracy_contract='No quantitative error bound established for this binary/Z^X. Manual pp28-29 describes exp(x*Ln(z)) and loss of precision; p26 working precision is not an accuracy bound.')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--binary', type=Path, required=True)
    p.add_argument('--models', type=Path, required=True)
    p.add_argument('--module', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    a = p.parse_args()
    digest = hashlib.sha256(a.module.read_bytes()).hexdigest()
    if digest != MODULE_SHA256:
        p.error('Unexpected 41Z binary: fixture FAT/source audit applies to the pinned module')
    a.output.mkdir(parents=True, exist_ok=False)
    results = []
    for model in ('41c', '41cv', '41cx'):
        for case in ('reciprocal', 'cubic', 'automatic', 'missing'):
            work = a.output / (model + '-' + case)
            work.mkdir()
            command = [str(a.binary.resolve()), str((a.models/model/(model+'.kml')).resolve()),
                       'missing' if case == 'missing' else str(a.module.resolve()),
                       'reciprocal' if case == 'missing' else case]
            proc = subprocess.run(command, cwd=work, text=True, capture_output=True, timeout=20)
            (work/'stdout.log').write_text(proc.stdout)
            (work/'stderr.log').write_text(proc.stderr)
            sanitized = not any(s in proc.stdout + proc.stderr for s in
                                ('ERROR: AddressSanitizer', 'ERROR: LeakSanitizer', 'runtime error:',
                                 'AddressSanitizer:DEADLYSIGNAL'))
            marker = ('PASS exact published cubic result' if case == 'cubic' else
                      'PASS published reciprocal/LastZ/multiply/snapshot application')
            application_pass = proc.returncode == 0 and marker in proc.stdout
            control = case == 'missing' and proc.returncode == 1 and 'NONEXISTENT' in proc.stderr
            item = dict(model=model, case=case, returncode=proc.returncode,
                        application_pass=application_pass, missing_control_pass=control,
                        sanitizer_diagnostics_absent=sanitized,
                        numeric_observations=[line for line in proc.stdout.splitlines() if line.startswith('X=')],
                        boot_warnings=[line for line in proc.stdout.splitlines() if 'stray read' in line])
            if case == 'cubic' and item['numeric_observations']:
                item['error_characterization'] = cubic_error(item['numeric_observations'][-1])
            results.append(item)
            print(model, case, 'CONTROL PASS' if control else 'PASS' if application_pass else 'FAIL (preserved)')
    (a.output/'results.json').write_text(json.dumps(dict(module_sha256=digest, results=results), indent=2)+'\n')
    return 0 if all((r['missing_control_pass'] if r['case'] == 'missing' else r['application_pass'])
                    and r['sanitizer_diagnostics_absent'] for r in results) else 1


if __name__ == '__main__':
    raise SystemExit(main())
