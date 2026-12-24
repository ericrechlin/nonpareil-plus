#!/usr/bin/env python3
"""Bounded POSIX timer-driver failures using only disposable child processes."""
import importlib.util
import os
from pathlib import Path
import signal
import sys
import tempfile
import time
import unittest
from unittest.mock import patch, Mock

spec = importlib.util.spec_from_file_location('timer_driver', Path(__file__).resolve().parents[1]/'tools/test_v41_timer_native.py')
driver = importlib.util.module_from_spec(spec)
spec.loader.exec_module(driver)


def fails_once(message):
    """A time.sleep whose first real wait fails. Only the first: subprocess waits for a child with
    time.sleep too, whenever the child has not ended by the time it looks."""
    sleep, failures = time.sleep, [RuntimeError(message)]

    def fail(seconds):
        if seconds and failures:
            raise failures.pop()
        sleep(seconds)
    return patch.object(driver.time, 'sleep', side_effect=fail)


class TimerDriverTests(unittest.TestCase):
    def run_fake(self, body, mode='wall', **kwargs):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            code = ('import os,signal,time\n'
                    'open("pid", "w").write(str(os.getpid()))\n' + body)
            start = time.monotonic()
            limits = dict(startup_timeout=1, completion_timeout=.2, cleanup_timeout=.1,
                          suspend_delay=0, suspend_seconds=.01)
            limits.update(kwargs)
            result = driver.run_probe([sys.executable, '-u', '-c', code], 'fake', mode, work, **limits)
            self.assertLess(time.monotonic()-start, 3)
            if (work/'pid').exists():
                pid = int((work/'pid').read_text())
                with self.assertRaises(ProcessLookupError):
                    os.kill(pid, 0)
                with self.assertRaises(ChildProcessError):
                    os.waitpid(pid, os.WNOHANG)
            return result, (work/'stdout.log').read_text()

    def test_never_ready(self):
        result, _ = self.run_fake('time.sleep(60)\n')
        self.assertFalse(result['gate_passed'])
        self.assertIn('Timed out waiting', result['error'])

    def test_partial_line_never_ready(self):
        result, log = self.run_fake('os.write(1,b"REA");time.sleep(60)\n')
        self.assertFalse(result['gate_passed'])
        self.assertEqual(log, 'REA')

    def test_malformed_ready(self):
        result, log = self.run_fake('print("WRONG");time.sleep(60)\n')
        self.assertFalse(result['gate_passed'])
        self.assertIn('expected READY', result['error'])
        self.assertTrue(log.startswith('WRONG\n'))

    def test_stuck_after_ready_ignores_terminate(self):
        result, log = self.run_fake('signal.signal(signal.SIGTERM,signal.SIG_IGN)\nprint("READY")\ntime.sleep(60)\n')
        self.assertFalse(result['gate_passed'])
        self.assertEqual(result['returncode'], -signal.SIGKILL)
        self.assertEqual(log, 'READY\n')

    def test_exception_while_stopped(self):
        with fails_once('injected failure while stopped'):
            result, log = self.run_fake('signal.signal(signal.SIGTERM,signal.SIG_IGN)\nprint("READY")\ntime.sleep(60)\n',
                                        'suspend', cleanup_timeout=1)
        self.assertFalse(result['gate_passed'])
        self.assertEqual(result['returncode'], -signal.SIGKILL)
        self.assertIn('injected failure while stopped', result['error'])
        self.assertEqual(log, 'READY\n')

    def test_stopped_child_runs_termination_handler(self):
        body = ('def term(*_):\n'
                ' os.write(1,b"CONTINUED-CLEANUP\\n")\n'
                ' raise SystemExit(0)\n'
                'signal.signal(signal.SIGTERM,term)\n'
                'print("READY")\nwhile 1: time.sleep(.05)\n')
        with fails_once('stop cleanup'):
            result, log = self.run_fake(body, 'suspend', cleanup_timeout=2)
        self.assertFalse(result['gate_passed'])
        self.assertEqual(result['returncode'], 0)
        self.assertEqual(log, 'READY\nCONTINUED-CLEANUP\n')

    def test_fast_success_keeps_json(self):
        result, log = self.run_fake('os.write(1,b\'READY\\n{"wallclock_gate":true,"error_seconds":0}\\n\')\n')
        self.assertTrue(result['gate_passed'])
        self.assertEqual(log, 'READY\n{"wallclock_gate":true,"error_seconds":0}\n')

    def test_alarm_keeps_complete_stdout(self):
        expected = 'alarm setup clock=1\nmessage alarm: original=1 restored=1 awake=1/1\n'
        result, log = self.run_fake('print('+repr(expected)+',end="")\n', 'message-alarm')
        self.assertTrue(result['gate_passed'])
        self.assertEqual(log, expected)

    def test_bounded_post_kill_pipe_cleanup(self):
        proc = Mock()
        proc.poll.return_value = None
        proc.communicate.side_effect = [
            driver.subprocess.TimeoutExpired('fake', .1, output=b'prefix'),
            driver.subprocess.TimeoutExpired('fake', .1, output=b'prefix tail')]
        self.assertEqual(driver.finish_failed_child(proc, .1), b'prefix tail')
        proc.send_signal.assert_called_once_with(signal.SIGCONT)
        proc.terminate.assert_called_once()
        proc.kill.assert_called_once()
        proc.stdout.close.assert_called_once()
        proc.wait.assert_called_once_with(timeout=.1)
        self.assertEqual(proc.communicate.call_args_list[0].kwargs, {'timeout': .1})
        self.assertEqual(proc.communicate.call_args_list[1].kwargs, {'timeout': .1})

    def test_missing_json_is_failure(self):
        result, _ = self.run_fake('print("READY")\n')
        self.assertFalse(result['gate_passed'])
        self.assertIn('Missing or malformed', result['error'])


if __name__ == '__main__':
    unittest.main()
