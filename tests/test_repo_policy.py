#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Repository policy checks; need no prepared tree. CTest repo-policy.

1. No test takes over the user's mouse, keyboard or focus
   (tools/check_no_input_hijack.py, the user's standing rule): the tracked scripts are
   scanned, and a planted SetCursorPos and a stale allow-list entry must fail.
2. No ncd/*/*.json provenance 'source' is a filesystem path.
3. Planted violations for the adaptive-face guards:

tools/prepared_inputs_guard.py runs against a small synthetic source tree (its own
CMakeLists.txt, tests/prepared-inputs.txt and prepared trees), which must pass when
complete and fail, naming the input and the tests it guards, for each of:
  - a listed input missing from its prepared tree;
  - a prepared KML the list lacks;
  - only some of the trees prepared;
  - a configure that predates the preparation;
  - a guard on an input the list lacks;
and skip (77) with nothing prepared. tools/clean_checkout_report.py runs on a
synthetic gate output: it must fail when a tier, or the full run, discovered fewer
tests than tests/clean-checkout-minimum.tsv, and pass at the floor.
The real CMakeLists.txt must also be read without an unresolved guard.
"""
import contextlib
import io
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import check_no_input_hijack as hijack  # noqa: E402
import prepared_inputs_guard as guard  # noqa: E402
from provenance_source import check_source  # noqa: E402

CMAKELISTS = '''\
foreach(model 15c 41cx)
 if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/${model}/${model}.kml")
  add_test(NAME app-${model} COMMAND t)
 endif()
endforeach()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/stamp-calculators/97/97.kml")
 add_test(NAME stamp-97 COMMAND t)
endif()
if(EXISTS "${CMAKE_SOURCE_DIR}/build/calculators/12c/12c.kml")
 add_test(NAME voyager-12c COMMAND t)
endif()
file(GLOB skins "${CMAKE_SOURCE_DIR}/build/all-calculators/*/*.kml")
foreach(skin ${skins})
 get_filename_component(model "${skin}" NAME_WE)
 add_test(NAME model-${model} COMMAND t "${skin}")
endforeach()
'''
LIST = '''\
build/calculators 12c/12c.kml
build/all-calculators 15c/15c.kml
build/all-calculators 41cx/41cx.kml
build/stamp-calculators 97/97.kml
'''
failures = []


def expect(cond, msg):
    if not cond:
        failures.append(msg)
    print(('ok   ' if cond else 'FAIL ') + msg)


def make(root, cmake=CMAKELISTS, listing=LIST, trees=True, snapshot=None):
    if root.exists():
        shutil.rmtree(root)
    (root / 'tests').mkdir(parents=True)
    (root / 'CMakeLists.txt').write_text(cmake)
    (root / 'tests/prepared-inputs.txt').write_text(listing)
    inputs = [l.split() for l in listing.splitlines() if l.strip()]
    if trees:
        for tree, inp in inputs:
            f = root / tree / inp
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_text('kml\n')
    build = root / 'build/native-small'
    build.mkdir(parents=True, exist_ok=True)
    present = [f'{t}/{i}' for t, i in inputs if (root / t / i).exists()] if snapshot is None else snapshot
    (build / guard.SNAPSHOT).write_text(''.join(p + '\n' for p in present))
    return build


def run(root, build):
    saved = guard.ROOT, guard.LIST, guard.CMAKE
    guard.ROOT, guard.LIST, guard.CMAKE = root, root / 'tests/prepared-inputs.txt', root / 'CMakeLists.txt'
    out = io.StringIO()
    try:
        with contextlib.redirect_stdout(out):
            rc = guard.check(build)
    finally:
        guard.ROOT, guard.LIST, guard.CMAKE = saved
    return rc, out.getvalue()


def guard_cases(tmp):
    root = tmp / 'src'
    rc, out = run(root, make(root))
    expect(rc == 0, f'complete synthetic tree passes (rc {rc})')

    build = make(root)
    (root / 'build/all-calculators/41cx/41cx.kml').unlink()
    rc, out = run(root, build)
    expect(rc == 1 and '41cx/41cx.kml is missing' in out and 'app-41cx' in out and 'model-*' in out,
           'planted: a missing stock KML fails, naming its guard, its test and the glob group')

    build = make(root, listing=LIST + 'build/all-calculators 41cx-adaptive/41cx.kml\n')
    notice = root / 'nui/stock-art-omitted.txt'
    notice.parent.mkdir()
    notice.touch()
    for path in LIST.splitlines():
        if path:
            tree, name = path.split()
            (root / tree / name).unlink()
    rc, out = run(root, build)
    expect(rc == 0, f'archive preparation accepts missing stock fixtures (rc {rc})')
    (root / 'build/all-calculators/41cx-adaptive/41cx.kml').unlink()
    rc, out = run(root, build)
    expect(rc == 1 and '41cx-adaptive/41cx.kml is missing' in out,
           'archive preparation still requires the Default face')

    build = make(root)
    extra = root / 'build/all-calculators/16c/16c.kml'
    extra.parent.mkdir(parents=True)
    extra.write_text('kml\n')
    rc, out = run(root, build)
    expect(rc == 1 and '16c/16c.kml is prepared but not listed' in out, 'planted: an unlisted prepared KML fails')

    build = make(root)
    shutil.rmtree(root / 'build/stamp-calculators')
    rc, out = run(root, build)
    expect(rc == 1 and 'build/stamp-calculators is not prepared' in out, 'planted: a partly prepared set of trees fails')

    build = make(root, snapshot=[])
    rc, out = run(root, build)
    expect(rc == 1 and 'prepared after CMake last ran' in out, 'planted: a configure older than the preparation fails')

    build = make(root, cmake=CMAKELISTS + 'if(EXISTS "${CMAKE_SOURCE_DIR}/build/all-calculators/10/10.kml")\n'
                 ' add_test(NAME hp10 COMMAND t)\nendif()\n')
    rc, out = run(root, build)
    expect(rc == 1 and 'all-calculators/10/10.kml, which' in out, 'planted: a guard on an unlisted input fails')

    build = make(root, trees=False)
    rc, out = run(root, build)
    expect(rc == guard.SKIP and 'SKIP' in out, f'nothing prepared exits 77, not 0 (rc {rc})')


def report_cases(tmp):
    src, out = tmp / 'clone', tmp / 'report'
    for d in (src / 'tests', out):
        d.mkdir(parents=True, exist_ok=True)
    (src / 'CMakeLists.txt').write_text('\n')
    (src / 'tests/clean-checkout-minimum.tsv').write_text('# tier minimum\n0-none 2\n4-stamp-calculators 3\nctest 3\n')
    (out / 'steps.tsv').write_text('ctest\t0\t1\n')
    case = '<testcase name="t{0}" status="run" time="0"/>'

    def gate(tier0, tier4, full):
        (out / 'discovery.tsv').write_text(f'0-none\t{tier0}\n4-stamp-calculators\t{tier4}\n')
        (out / 'ctest-junit.xml').write_text('<testsuite>' + ''.join(case.format(i) for i in range(full)) + '</testsuite>')
        (out / 'ctest-tier0-junit.xml').write_text('<testsuite>' + ''.join(case.format(i) for i in range(tier0)) + '</testsuite>')
        r = subprocess.run([sys.executable, str(ROOT / 'tools/clean_checkout_report.py'), '--src', str(src),
                            '--out', str(out), '--commit', '0' * 40], capture_output=True, text=True)
        return r.returncode, r.stdout

    rc, text = gate(2, 3, 3)
    expect(rc == 0, f'gate report at the committed minimum passes (rc {rc})')
    rc, text = gate(2, 2, 3)
    expect(rc == 1 and '4-stamp-calculators: 2 < 3' in text, 'planted: a tier below the committed minimum fails the gate')
    rc, text = gate(2, 3, 2)
    expect(rc == 1 and 'ctest (full run): 2 < 3' in text, 'planted: a full run below the committed minimum fails the gate')


def hijack_cases(tmp):
    failures_now, notes = hijack.verdict(hijack.offenders())
    for f in failures_now:
        print('     ' + f)
    expect(not failures_now, f'no script under tools/ or tests/ takes over the mouse, keyboard or focus '
           f'({len(notes)} allowed until fixed)')
    (tmp / 'tools').mkdir()
    (tmp / 'tools/test_planted.ps1').write_text('[Win32]::SetCursorPos(10, 10)\n')
    planted, _ = hijack.verdict(hijack.offenders(tmp, ['tools/test_planted.ps1']), allowed={})
    expect(len(planted) == 1 and 'test_planted.ps1' in planted[0], 'planted: a SetCursorPos harness fails')
    stale, _ = hijack.verdict({}, allowed={'tools/fixed.ps1': ('owner', 'fixed')})
    expect(len(stale) == 1 and 'no longer offends' in stale[0], 'planted: a fixed file left on the allow-list fails')


def provenance_cases():
    def accepted(source):
        try:
            check_source(source)
            return True
        except ValueError:
            return False

    reports = sorted((ROOT / 'ncd').glob('*/*.json'))
    bad = [str(p.relative_to(ROOT)) for p in reports
           if not accepted(json.loads(p.read_text()).get('source', ''))]
    expect(reports and not bad, f'no firmware provenance source is a filesystem path {bad}')
    planted = ['/tmp/x/x11-calc-10.c', '~/x.c', './x.c', '..\\x.c', 'C:\\x.c', 'copy of /home/user/x.c',
               'file:///x.c']
    expect(not any(map(accepted, planted)), 'planted: a path as a provenance source fails')


def main():
    with tempfile.TemporaryDirectory(prefix='np-repo-policy-') as d:
        hijack_cases(Path(d))
    provenance_cases()
    reader = guard.Reader()
    expect(not reader.unresolved, 'CMakeLists.txt: every prepared-input guard is resolved'
           + (f' (not: {reader.unresolved[:3]})' if reader.unresolved else ''))
    with tempfile.TemporaryDirectory(prefix='np-prepared-guard-') as d:
        guard_cases(Path(d))
        report_cases(Path(d))
    print('FAIL' if failures else 'PASS', f'{len(failures)} failure(s)')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
