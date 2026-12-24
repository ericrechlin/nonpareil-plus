#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What a check left out. A test that was skipped, whole or in part, is not a test that passed.

    check_result.py REPORT.xml [--left-out 'NAME: WHY']...
    check_result.py --scripts tests/test_NAME.py...        run these tests here, without CTest

REPORT.xml is what `ctest --output-junit` wrote; --left-out names something that was no CTest test. Prints the
recorded passes (tools/release_stamp.py: the same files passed before, in the run it names), then what was left out.

Exit status: 0 when everything ran, 77 when something was left out (the last line then begins NOT COMPLETE), 1 when the
report is missing, a test failed or NP_ALLOW_SKIP names something that was not left out.

A test says that it left something out by exit code 77, or by a line that begins with SKIP or NOT CHECKED and says why;
unittest's own "skipped" lines count too. It must end with 77 itself when nothing failed.

NP_ALLOW_SKIP="TEST:REASON..." allows one reason of one test, where that part is checked on another machine: REASON is
words of the test's own line, joined by "-" (source-policy:private-terms). Everything else the test leaves out still
counts, and the last line names what was allowed. Only the person who starts a check sets it, never a script here.
"""
import argparse
import os
import re
import subprocess
import sys
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

SKIP = 77
# (The skip lines of the tests, of unittest with verbosity 2 and, where that is off, of its last line.)
LINE = re.compile(r"^\s*((?:SKIP|NOT CHECKED)\b.*|skip: .*|.* \.\.\. skipped .*|OK \(.*\bskipped=\d+.*\))\s*$", re.M)
RECORDED = re.compile(r'^RECORDED .*', re.M)
# ctest keeps only 1 KB of a passed test's output unless it is told otherwise.
CTEST_OUTPUT = ['--test-output-size-passed', '10000000', '--test-output-size-failed', '10000000']


def left_out(output):
    """The lines in which a test says what it did not check."""
    lines = [line.strip() for line in LINE.findall(output or '')]
    named = [line for line in lines if not line.startswith('OK (')]
    return named or lines


def tests(report):
    """(name, status, output) of every test in a JUnit report of ctest; status is run, fail, skipped or notrun."""
    for case in ET.parse(report).getroot().iter('testcase'):
        output = ''.join(case.findtext(tag) or '' for tag in ('system-out', 'system-err'))
        status = case.get('status') or 'run'
        if case.find('failure') is not None:
            status = 'fail'
        elif case.find('skipped') is not None or status in ('notrun', 'disabled'):
            status = 'skipped'
        yield case.get('name'), status, output


def summary(report):
    """(number of tests, failed names, [(name, one reason)] left out, recorded passes)."""
    count, failed, missing, recorded = 0, [], [], []
    for name, status, output in tests(report):
        count += 1
        recorded += [f'{name}: {line[len("RECORDED "):]}' for line in RECORDED.findall(output)]
        why = left_out(output)
        if status == 'fail':
            failed.append(name)
        elif status == 'skipped' or why:
            missing += [(name, line) for line in why or ['skipped, without a reason']]
    return count, failed, missing, recorded


def slug(text):
    return '-' + re.sub(r'[^a-z0-9]+', '-', text.lower()).strip('-') + '-'


def finish(missing, recorded=(), what='the check'):
    """Print what was left out, as [(name, one reason)], and the last line; returns the exit status."""
    if recorded:
        print(f'\n{len(recorded)} passed in a recorded run, with the same files:')
        print(*(f'  {line}' for line in recorded), sep='\n')
    entries = os.environ.get('NP_ALLOW_SKIP', '').split()
    used, allowed, left = set(), [], []
    for name, why in missing:
        fits = [e for e in entries if e.partition(':')[0] == name and e.partition(':')[2]
                and slug(e.partition(':')[2]) in slug(why)]
        used.update(fits)
        (allowed if fits else left).append((name, why))
    unused = [e for e in entries if e not in used]
    for title, lines in ((f'Left out of {what}:', left), (f'Left out of {what}, allowed by NP_ALLOW_SKIP:', allowed)):
        if lines:
            print('\n' + title, *(f'  {name}: {why}' for name, why in lines), sep='\n')
    names = ', '.join(dict.fromkeys(name for name, _ in left))
    if unused:
        print(f'FAIL: NP_ALLOW_SKIP names what was not left out: {", ".join(unused)} (TEST:REASON, see tools/check_result.py)')
    if left:
        print(f'NOT COMPLETE: not run or not run in full: {names}', flush=True)
    elif not unused and allowed:
        print('COMPLETE, except (allowed): ' + '; '.join(f'{name}: {why}' for name, why in allowed), flush=True)
    return 1 if unused else SKIP if left else 0


def unittest_main():
    """unittest.main() for a test that can leave a part out: names it, and ends with 77."""
    result = unittest.main(module='__main__', exit=False, verbosity=2).result
    sys.stderr.flush()
    sys.exit(1 if not result.wasSuccessful() else SKIP if result.skipped else 0)


def run_scripts(paths):
    """(failed names, [(name, one reason)] left out) of test scripts run one after the other."""
    failed, missing = [], []
    environment = {name: value for name, value in os.environ.items() if name != 'NP_ALLOW_SKIP'}   # for the report, not for them
    for path in paths:
        name = path.stem.removeprefix('test_').replace('_', '-')
        print(f'== {name}', flush=True)
        run = subprocess.run([sys.executable, str(path)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace',
                             env=environment)
        print(run.stdout, end='', flush=True)
        why = left_out(run.stdout)
        if run.returncode not in (0, SKIP):
            failed.append(name)
        elif why or run.returncode == SKIP:
            missing += [(name, line) for line in why or ['skipped, without a reason']]
    return failed, missing


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('report', type=Path, nargs='?')
    parser.add_argument('--left-out', action='append', default=[], metavar='NAME: WHY')
    parser.add_argument('--scripts', type=Path, nargs='+')
    args = parser.parse_args()
    if bool(args.report) == bool(args.scripts):
        parser.error('a report or --scripts')
    if args.scripts:
        count, recorded = len(args.scripts), []
        failed, missing = run_scripts(args.scripts)
    elif not args.report.is_file():
        print(f'FAIL {args.report}: ctest wrote no report')
        return 1
    else:
        count, failed, missing, recorded = summary(args.report)
    missing += [tuple(item.split(': ', 1)) for item in args.left_out]
    status = finish(missing, recorded)
    if failed or not count:
        print(f'FAILED: {", ".join(failed)}' if failed else 'FAIL: no test was run')
        return 1
    if not status and not missing:
        print(f'COMPLETE: {count} tests')
    return status


if __name__ == '__main__':
    sys.exit(main())
