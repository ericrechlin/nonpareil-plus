#!/usr/bin/env python3
"""Measure actual Time ROM wall pacing, own-process suspension, and alarm snapshots.

Default exits nonzero for a failed strict wall-clock gate. --characterize records
unsupported cases without claiming they pass. Only the spawned probe PID receives
SIGSTOP/SIGCONT. No direct timer register writes or Windows/ADB access.
"""
import argparse
import json
import os
from pathlib import Path
import selectors
import signal
import subprocess
import time


def read_ready(proc, timeout):
    """Read a bounded first line without a blocking buffered readline.

    Return every byte consumed, including any output following READY in the
    same read, so neither fast probes nor alarm/JSON output lose a prefix.
    """
    data = bytearray()
    deadline = time.monotonic() + timeout
    with selectors.DefaultSelector() as ready:
        ready.register(proc.stdout, selectors.EVENT_READ)
        while b'\n' not in data:
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not ready.select(remaining):
                return bytes(data), 'Timed out waiting for READY'
            chunk = os.read(proc.stdout.fileno(), 4096)
            if not chunk:
                return bytes(data), 'Probe exited before READY'
            data.extend(chunk)
            if b'\n' not in data and len(data) >= 4096:
                return bytes(data), 'Oversized startup line (expected READY)'
    if bytes(data).split(b'\n', 1)[0].strip() != b'READY':
        return bytes(data), 'Probe did not reach the measurement start (expected READY)'
    return bytes(data), None


def finish_failed_child(proc, timeout):
    """Resume only our own child before terminating; kill and reap if needed."""
    if proc.poll() is None:
        # Also handles an exception between SIGSTOP and normal SIGCONT.
        proc.send_signal(signal.SIGCONT)
        proc.terminate()
    try:
        output, _ = proc.communicate(timeout=timeout)
    except subprocess.TimeoutExpired:
        proc.kill()
        try:
            output, _ = proc.communicate(timeout=timeout)
        except subprocess.TimeoutExpired as exc:
            # An unrelated descendant could retain the inherited pipe even
            # after our child dies. Never wait unboundedly for that pipe EOF,
            # and never signal processes we did not launch.
            output = exc.output or b''
            proc.stdout.close()
            proc.wait(timeout=timeout)
    return output


def run_probe(command, model, mode, work, *, startup_timeout=5,
              completion_timeout=15, cleanup_timeout=1,
              suspend_delay=1, suspend_seconds=1.5):
    """Run one probe; every failed start/read/stop/timeout owns its cleanup."""
    started = time.monotonic()
    prefix, output = b'', b''
    stop_duration = 0.0
    proc = None
    completed = False
    error = None
    try:
        with (work/'stderr.log').open('wb') as err:
            try:
                proc = subprocess.Popen(command, cwd=work, stdout=subprocess.PIPE,
                                        stderr=err)
                if mode != 'message-alarm':
                    prefix, error = read_ready(proc, startup_timeout)
                    if error:
                        raise RuntimeError(error)
                if mode == 'suspend':
                    time.sleep(suspend_delay)
                    proc.send_signal(signal.SIGSTOP)
                    pause_start = time.monotonic()
                    time.sleep(suspend_seconds)
                    proc.send_signal(signal.SIGCONT)
                    stop_duration = time.monotonic() - pause_start
                output, _ = proc.communicate(timeout=completion_timeout)
                completed = True
            finally:
                if proc is not None and not completed:
                    output = finish_failed_child(proc, cleanup_timeout)
    except (OSError, RuntimeError, subprocess.TimeoutExpired) as exc:
        error = str(exc)
    log = (prefix + output).decode('utf-8', errors='replace')
    (work/'stdout.log').write_text(log)
    item = dict(model=model, mode=mode, returncode=proc.returncode if proc else None,
                process_stop_seconds=stop_duration, host_duration=time.monotonic()-started)
    if error:
        item['error'] = error
    if mode != 'message-alarm' and not error and proc.returncode == 0:
        try:
            item.update(json.loads(next(line for line in log.splitlines() if line.startswith('{'))))
        except (StopIteration, ValueError) as exc:
            item['error'] = 'Missing or malformed probe JSON: ' + str(exc)
    if mode == 'message-alarm':
        item['alarm_original_and_restored'] = 'message alarm: original=1 restored=1 ' in log
    item['gate_passed'] = (not item.get('error') and item['returncode'] == 0 and
                           item.get('wallclock_gate', item.get('alarm_original_and_restored', False)))
    return item


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', type=Path, required=True)
    parser.add_argument('--models', type=Path, required=True)
    parser.add_argument('--time-module', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--characterize', action='store_true')
    a = parser.parse_args()
    a.output.mkdir(parents=True, exist_ok=False)
    results = []
    for model in ('41c', '41cv', '41cx'):
        command = [str(a.binary.resolve()), str((a.models/model/(model+'.kml')).resolve()),
                   'builtin' if model == '41cx' else str(a.time_module.resolve())]
        for mode in ('wall', 'suspend', 'message-alarm'):
            work = a.output/(model+'-'+mode)
            work.mkdir()
            item = run_probe(command+['message-alarm' if mode == 'message-alarm' else 'wall'],
                             model, mode, work)
            results.append(item)
            print(model, mode, 'PASS' if item['gate_passed'] else 'UNSUPPORTED/FAIL',
                  item.get('error', item.get('error_seconds', 'alarm')))
    report = dict(clock=time.get_clock_info('monotonic').__dict__, results=results,
                  strict_gate='absolute clock versus monotonic elapsed error <= 0.05 seconds')
    (a.output/'results.json').write_text(json.dumps(report, indent=2)+'\n')
    execution_ok = all(not r.get('error') and r['returncode'] == 0 and
                       (r['mode'] != 'message-alarm' or r['alarm_original_and_restored'])
                       for r in results)
    return 0 if execution_ok and (a.characterize or all(r['gate_passed'] for r in results)) else 1


if __name__ == '__main__':
    raise SystemExit(main())
