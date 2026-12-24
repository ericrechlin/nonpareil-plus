#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run many small test commands as one CTest entry (cmake/np_test_batches.cmake).

    ctest_batch.py MANIFEST [--only REGEX] [--list]

MANIFEST has one case per line, tab-separated: name, a failure regex ('-' for
none; '|' separates alternatives), the skip exit code ('-' for none), then the
command and its arguments. A case fails when it exits non-zero (other than its
skip code), times out, or prints text matching its failure regex. Every case
runs; the failures are listed at the end with the tail of their output.

Every case runs in the batch's own working directory, MANIFEST without .tsv plus
.work beside it: many tests write scratch files with fixed names (model-test.nst)
to their working directory, and two batches CTest runs at once would share them.
The commands name their inputs by absolute path. An argument @NEW@ becomes a path that does not
exist yet, for a command that makes its own output directory; it is deleted after the case.

A case that ends with its skip code, or says in its output that it left a part
out (tools/check_result.py), is named with the reason.

Exit status: 0 when every case passed in full, 1 when one failed, and 77 (CTest
SKIP_RETURN_CODE) when none failed but one was left out, whole or in part. A
sweep with a current stamp counts as passed (tools/release_stamp.py).
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release_stamp  # noqa: E402
from check_result import left_out  # noqa: E402


def cases(path):
    with open(path, encoding='utf-8') as manifest:
        for line in manifest:
            line = line.rstrip('\n')
            if not line:
                continue
            name, fail, skip, *command = line.split('\t')
            yield name, None if fail == '-' else re.compile(fail), None if skip == '-' else int(skip), command


def main():
    args = sys.argv[1:]
    if not args:
        sys.exit(__doc__)
    path, only, listing = args[0], None, '--list' in args
    if '--only' in args:
        only = re.compile(args[args.index('--only') + 1])
    timeout = float(os.environ.get('NP_BATCH_CASE_TIMEOUT', '900'))
    work = os.path.splitext(os.path.abspath(path))[0] + '.work'
    os.makedirs(work, exist_ok=True)
    passed, recorded, skipped, failed = 0, 0, 0, []
    batch = os.path.splitext(os.path.basename(path))[0]
    stamps = release_stamp.load()
    for name, fail, skip, command in cases(path):
        if only and not only.search(name):
            continue
        if listing:
            print(name)
            continue
        # A stamped release sweep whose inputs have not changed since a green run is not run again
        # (tools/release_stamp.py); one that passes now is noted for the record step.
        stamp_name = f'{batch}/{name}'
        stamped = release_stamp.sweep_for(stamps, stamp_name)[1] is not None
        record = release_stamp.current(stamps, stamp_name) if stamped else None
        if record:
            recorded += 1
            print(release_stamp.recorded_line(name, record), flush=True)
            continue
        hashed = release_stamp.digest(stamps, stamp_name)[0] if stamped else None
        start = time.monotonic()
        opened = None
        fresh = tempfile.mkdtemp(prefix='new-', dir=work) if '@NEW@' in command else None
        command = [os.path.join(fresh, 'out') if part == '@NEW@' else part for part in command]
        try:
            if hashed and os.environ.get('NP_STAMP_TRACE'):
                status, opened, raw = release_stamp.run_traced(command, work, capture=True, timeout=timeout)
                output, code = raw.decode('utf-8', 'replace'), status
            else:
                run = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                     timeout=timeout, check=False, cwd=work)
                output, code = run.stdout.decode('utf-8', 'replace'), run.returncode
        except subprocess.TimeoutExpired as expired:
            output, code = (expired.stdout or b'').decode('utf-8', 'replace') + '\nTIMEOUT', -1
        except OSError as error:
            output, code = str(error), -1
        finally:
            if fresh:
                shutil.rmtree(fresh, ignore_errors=True)
        took = time.monotonic() - start
        missing = left_out(output)
        if (skip is not None and code == skip) or (code == 0 and missing and not (fail and fail.search(output))):
            skipped += 1
            print(f'SKIP {name} ({took:.1f}s): {"; ".join(missing[:3]) or "no reason given"}', flush=True)
        elif code == 0 and not (fail and fail.search(output)):
            passed += 1
            if hashed:
                release_stamp.note_pass(stamps, stamp_name, hashed, opened)
            print(f'PASS {name} ({took:.1f}s)', flush=True)
        else:
            failed.append((name, code, output))
            print(f'FAIL {name} (exit {code}, {took:.1f}s)', flush=True)
    if listing:
        return 0
    for name, code, output in failed:
        tail = '\n'.join(output.rstrip().splitlines()[-25:])
        print(f'\n==== {name} (exit {code})\n{tail}')
    print(f'\n{passed} passed, {recorded} passed in a recorded run, {skipped} skipped, {len(failed)} failed')
    if failed:
        return 1
    return 77 if skipped else 0


if __name__ == '__main__':
    sys.exit(main())
