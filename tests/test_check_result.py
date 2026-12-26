#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A test that left something out never counts as passed (tools/check_result.py), and every test is started by
a check or stands in tests/by-hand.tsv with the reason."""
from contextlib import redirect_stdout
import fnmatch
import io
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import check_result  # noqa: E402
import ctest_batch  # noqa: E402
import release_stamp  # noqa: E402
import run_web_tests  # noqa: E402

RECORD = {'hash': 'a' * 64, 'commit': 'c' * 40, 'date': '2026-01-02'}


class Case(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        environment = mock.patch.dict(os.environ)
        environment.start()
        self.addCleanup(environment.stop)
        for name in ('NP_ALLOW_SKIP', 'NP_STAMP_FORCE', 'NP_STAMP_TRACE'):
            os.environ.pop(name, None)

    def printed(self, function, argv=None):
        out = io.StringIO()
        with redirect_stdout(out), mock.patch.object(sys, 'argv', ['x', *map(str, argv or [])]):
            status = function()
        return status, out.getvalue()


class Lines(Case):
    def test_what_counts(self):
        for line in ('SKIP: no Pillow', '  SKIP firefox: not installed', 'NOT CHECKED: private terms', 'skip: no node',
                     "test_deb (x.Privacy.test_deb) ... skipped 'no dpkg-deb'", 'OK (skipped=2)'):
            self.assertEqual(check_result.left_out('PASS a\n' + line + '\nPASS b\n'), [line.strip()], line)
        for line in ('5 passed, 0 skipped, 0 failed', 'PASS: a skipped card is named', 'pack7 skipped (over the limit)', 'OK'):
            self.assertEqual(check_result.left_out(line + '\n'), [], line)


class Report(Case):
    CTEST = {'run': '<testcase name="{0}" status="run"><system-out>{1}</system-out></testcase>',
             'skipped': '<testcase name="{0}" status="notrun"><skipped message="x"/><system-out>{1}</system-out></testcase>',
             'fail': '<testcase name="{0}" status="fail"><failure message=""/><system-out>{1}</system-out></testcase>'}

    def result(self, *tests, extra=()):
        report = self.folder / 'r.xml'
        report.write_text('<testsuite>' + ''.join(self.CTEST[s].format(n, o) for n, s, o in tests) + '</testsuite>')
        return self.printed(check_result.main, [report, *extra])

    def test_complete(self):
        status, out = self.result(('a', 'run', 'fine'), ('b', 'run', '0 skipped'))
        self.assertEqual((status, 'NOT COMPLETE' in out), (0, False))

    def test_left_out(self):
        for tests, extra in (([('b', 'skipped', 'SKIP: no Pillow')], ()), ([('b', 'run', 'ok\nSKIP no fonts\nok')], ()),
                             # A test that ends with 0 all the same.
                             ([('b', 'run', 'PASS x\nSKIP the times in an AppImage: no squashfs-tools\nPASS y')], ()),
                             ([], ['--left-out', 'b: no Emscripten'])):
            status, out = self.result(('a', 'run', ''), *tests, extra=extra)
            self.assertEqual(status, 77)
            self.assertRegex(out, r'  b: .*no (Pillow|fonts|squashfs-tools|Emscripten)')
            self.assertEqual(out.splitlines()[-1], 'NOT COMPLETE: not run or not run in full: b')

    def test_allowed_is_named(self):
        terms, git = 'NOT CHECKED: the private terms', 'SKIP: not a Git checkout'
        os.environ['NP_ALLOW_SKIP'] = 'b:private-terms'
        status, out = self.result(('a', 'run', ''), ('b', 'skipped', terms))
        self.assertEqual((status, out.splitlines()[-1]), (0, 'COMPLETE, except (allowed): b: ' + terms))
        # Another reason of the same test, the same reason of another test: not allowed.
        for test in (('b', 'skipped', terms + '\n' + git), ('c', 'skipped', terms)):
            status, out = self.result(('b', 'skipped', terms), test)
            self.assertEqual((status, out.splitlines()[-1]), (77, 'NOT COMPLETE: not run or not run in full: ' + test[0]))

    def test_an_entry_that_allows_nothing_is_an_error(self):
        for entry in ('b:private-terms', 'none:x', 'a', 'a:'):
            os.environ['NP_ALLOW_SKIP'] = entry
            status, out = self.result(('a', 'run', ''), ('b', 'run', ''))
            self.assertEqual(status, 1, entry)
            self.assertIn('NP_ALLOW_SKIP names what was not left out: ' + entry, out)

    def test_no_script_here_allows_anything(self):
        for path in [ROOT / 'Makefile', ROOT / 'CMakeLists.txt', *(ROOT / 'tools').rglob('*.sh'), *(ROOT / 'cmake').rglob('*'),
                     ROOT / 'tools/sign_release.py', ROOT / 'tools/check_package_privacy.py']:
            text = path.read_text(encoding='utf-8')
            self.assertNotRegex(re.sub(r'(?m)^\s*#.*|env -u NP_ALLOW_SKIP', '', text), 'NP_ALLOW_SKIP', path)

    def test_recorded_pass_is_complete_and_named(self):
        line = release_stamp.recorded_line('sweep', RECORD)
        status, out = self.result(('a', 'run', line))
        self.assertEqual(status, 0)
        self.assertIn('a: sweep: passed on 2026-01-02 at commit cccccccccccc', out)

    def test_failure_and_no_test(self):
        self.assertEqual(self.result(('a', 'fail', 'SKIP x'))[0], 1)
        self.assertEqual(self.result()[0], 1)
        self.assertEqual(self.printed(check_result.main, [self.folder / 'none.xml'])[0], 1)


class Scripts(Case):
    def test_scripts(self):
        for body, status in (('print("fine")', 0), ('print("NOT CHECKED: terms")', 77), ('raise SystemExit(77)', 77),
                             ('raise SystemExit(1)', 1)):
            script = self.folder / 'test_some_policy.py'
            script.write_text(body + '\n')
            result, out = self.printed(check_result.main, ['--scripts', script])
            self.assertEqual((result, 'NOT COMPLETE: not run or not run in full: some-policy' in out), (status, status == 77), body)

    def test_the_tests_do_not_see_what_is_allowed(self):
        script = self.folder / 'test_some_policy.py'
        script.write_text('import os\nprint("NOT CHECKED: terms", os.environ.get("NP_ALLOW_SKIP"))\n')
        os.environ['NP_ALLOW_SKIP'] = 'some-policy:terms'
        status, out = self.printed(check_result.main, ['--scripts', script])
        self.assertEqual((status, out.splitlines()[-1]), (0, 'COMPLETE, except (allowed): some-policy: NOT CHECKED: terms None'))
        for file in ('tools/check.sh', 'tools/clean_checkout_gate.sh'):
            for line in (ROOT / file).read_text().splitlines():
                if re.match(r'(if ! |step \S+ )?(env .*)?ctest .*("\$@"|--timeout)', line):
                    self.assertIn('env -u NP_ALLOW_SKIP ctest', line, file)


class Batch(Case):
    def run_batch(self, *cases):
        manifest = self.folder / 'b.tsv'
        manifest.write_text(''.join(f'{name}\t-\t77\tsh\t-c\t{script}\n' for name, script in cases))
        return self.printed(ctest_batch.main, [manifest])

    def test_one_case_left_out(self):
        self.assertEqual(self.run_batch(('a', 'true'))[0], 0)
        for script in ('echo SKIP: no font; exit 77', 'echo fine; echo SKIP no font'):
            status, out = self.run_batch(('a', 'true'), ('b', script))
            self.assertEqual(status, 77, script)
            self.assertRegex(out, r'SKIP b \(.*no font')
        self.assertEqual(self.run_batch(('a', 'exit 77'), ('b', 'false'))[0], 1)

    def test_recorded(self):
        with mock.patch.object(release_stamp, 'load', return_value={'sweeps': {'b/a': {}}}), \
             mock.patch.object(release_stamp, 'current', return_value=RECORD):
            status, out = self.run_batch(('a', 'false'))
        self.assertEqual((status, 'RECORDED b/a' in out or 'RECORDED a' in out), (0, True))


class Stamps(Case):
    def test_only_a_record_with_its_commit(self):
        with mock.patch.object(release_stamp, 'digest', return_value=(RECORD['hash'], None)):
            for stamp, current in ((RECORD, RECORD), (RECORD['hash'], None), ({'hash': RECORD['hash']}, None),
                                   (dict(RECORD, hash='b'), None)):
                self.assertEqual(release_stamp.current({'sweeps': {'s': {'stamps': {'s': stamp}}}}, 's'), current)
            os.environ['NP_STAMP_FORCE'] = '1'
            self.assertIsNone(release_stamp.current({'sweeps': {'s': {'stamps': {'s': RECORD}}}}, 's'))

    def test_a_changed_input_runs_again(self):
        def git(*args):
            subprocess.run(['git', '-c', 'user.name=t', '-c', 'user.email=t@example.org', *args], cwd=self.folder, check=True,
                           capture_output=True)
        (self.folder / 'in').mkdir()
        file = self.folder / 'in/data'
        file.write_text('one')
        git('init', '-q')
        git('add', '.')
        git('commit', '-qm', 'one')
        data = {'groups': {'g': {'paths': ['in'], 'exclude': []}}, 'sweeps': {'s': {'group': 'g'}}}
        with mock.patch.object(release_stamp, 'ROOT', self.folder), \
             mock.patch.dict(os.environ, NP_STAMP_PENDING=str(self.folder / 'pending')):
            def run(command):
                release_stamp._inputs.clear()
                return self.printed(lambda: release_stamp.run_case(data, 's', command))
            self.assertEqual(run(['true'])[0], 0)
            self.assertEqual(release_stamp.record(data), [])
            status, out = run(['false'])                            # recorded: not run, and named
            self.assertEqual(status, 0)
            self.assertRegex(out, r'^RECORDED s: passed on \d{4}-\d\d-\d\d at commit [0-9a-f]{12}, inputs unchanged')
            file.write_text('two')
            self.assertEqual(run(['false'])[0], 1)                  # changed, not committed
            git('commit', '-qam', 'two')
            self.assertEqual(run(['false'])[0], 1)                  # changed and committed
        release_stamp._inputs.clear()


class Tools(unittest.TestCase):
    def test_a_missing_tool_leaves_a_skipped_test(self):
        text = (ROOT / 'CMakeLists.txt').read_text(encoding='utf-8')
        body = re.search(r'function\(np_no_tool .*?endfunction\(\)', text, re.S)
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(t NONE)\nenable_testing()\n'
                                                         + body.group() + '\nnp_no_tool("no node" one two)\n')
            for command in (['cmake', '-S', '.', '-B', 'b'],
                            ['ctest', '--test-dir', 'b', '--output-junit', 'r.xml', *check_result.CTEST_OUTPUT]):
                subprocess.run(command, cwd=folder, check=True, capture_output=True)
            count, failed, missing, _ = check_result.summary(Path(folder) / 'b/r.xml' if (Path(folder) / 'b/r.xml').is_file()
                                                             else Path(folder) / 'r.xml')
        self.assertEqual((count, failed, missing), (2, [], [('one', 'SKIP one: no node'), ('two', 'SKIP two: no node')]))


class Web(Case):
    def test_a_part_left_out(self):
        script = self.folder / 'test_web_x.py'
        args = mock.Mock(slot=None, timeout=60, packages=None)
        for body, status in (('pass', 'PASS'), ('print("  SKIP firefox")', 'SKIP'), ('raise SystemExit(77)', 'SKIP'),
                             ('raise SystemExit(1)', 'FAIL')):
            script.write_text(body + '\n')
            self.assertEqual(run_web_tests.run(script, args, self.folder)[0], status, body)


class Started(unittest.TestCase):
    """No test is forgotten: CMake, a check or a runner names it, or tests/by-hand.tsv does, with the reason."""
    @staticmethod
    def names(text):
        """The whole file names in a build file or script, without its comments."""
        return set(re.findall(r'[\w.-]+', re.sub(r'(?m)(^|\s)(#|//).*', '', text)))

    def test_whole_names_only(self):
        found = self.names('add_test(x "${D}/tests/test_one.py")\n# not here: tests/test_two.py\n run tools/test_three_more.py  # test_four.py\n')
        self.assertEqual({n for n in found if n.startswith('test_')}, {'test_one.py', 'test_three_more.py'})

    def test_every_test(self):
        files = subprocess.run(['git', 'ls-files'], cwd=ROOT, capture_output=True, text=True).stdout.split()
        if not files:
            self.skipTest('not a git checkout')
        starters = [f for f in files if f.endswith(('CMakeLists.txt', '.cmake', '.gradle', '.gradle.kts'))
                    or f.startswith('tools/') and f.endswith('.sh') or f in ('Makefile', 'tools/run_web_tests.py')]
        named = {path.name for path in run_web_tests.scripts()}   # the full browser run, before a release
        for file in starters:
            named |= self.names((ROOT / file).read_text(encoding='utf-8', errors='replace'))
        rows = [line.split('\t') for line in (ROOT / 'tests/by-hand.tsv').read_text(encoding='utf-8').splitlines()
                if line and not line.startswith('#')]
        self.assertTrue(all(len(row) == 2 and row[1].strip() for row in rows), 'tests/by-hand.tsv: FILE<tab>REASON')
        used = set()
        for file in files:
            name = file.rsplit('/', 1)[-1]
            if not fnmatch.fnmatchcase(file, 'lite/check_*.py') and not (file.startswith(('tests/', 'tools/')) and
                    (re.match(r'test_.*\.(py|sh|ps1)$', name) or file.startswith('tests/') and name.endswith(('_test.py', '.cjs')))):
                continue
            by_hand = [row[0] for row in rows if fnmatch.fnmatchcase(file, row[0])]
            used.update(by_hand)
            started = name in named or name.rsplit('.', 1)[0] in named
            self.assertTrue(started or by_hand, f'{file}: no check starts it; add it to one, or to tests/by-hand.tsv')
        self.assertEqual({row[0] for row in rows} - used, set(), 'tests/by-hand.tsv names files that are not there')


if __name__ == '__main__':
    check_result.unittest_main()
