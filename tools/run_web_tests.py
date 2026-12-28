#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run the browser test scripts (tools/test_web*.py), each on its own private port.

    python3 tools/run_web_tests.py                 every script
    python3 tools/run_web_tests.py --only input    scripts whose name contains "input"
    python3 tools/run_web_tests.py --list          list scripts and how each is run
    python3 tools/run_web_tests.py --tier quick    the scripts check.sh runs (see QUICK)
    python3 tools/run_web_tests.py --packages dist only the scripts for a release's finished ZIPs

Setup done here, so a script does not have to know it:
  * build/wasm must exist (see README-web.md); the runner stops with that message otherwise;
  * a script that takes --url gets a private server of build/wasm on a free port;
  * a script that takes --output writes into a fresh temporary directory, never into the tree;
  * a script that serves the site itself picks its own free port;
  * a script for the finished ZIPs (PACKAGED) gets those of this version from dist/, or with --packages DIR from
    there, where a missing one fails.
A script passes when its exit code is 0. A script that runs out of time is reported TIMEOUT. One that leaves a part out
(no Firefox) is SKIP, and the run then ends with NOT COMPLETE and exit status 77 (tools/check_result.py).
A script that needs more than this build is not part of a plain run without it; the run names it, and RELEASING.md says
when it is due. Start those of BY_HAND with their own arguments; those of PACKAGED run with --packages.
NP_SLOT (or --slot) wraps every script in a job-slot command (`CMD -k 2 -- ...`).
Results go to stdout as `STATUS seconds script`; the full output of each script is kept
under --logs (default: a temporary directory that is printed).
"""
import argparse
import concurrent.futures
import contextlib
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request
from pathlib import Path

from check_result import finish, left_out

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / 'tools'
BUILD = ROOT / 'build' / 'wasm'

# Not scripts: helpers the scripts import.
HELPERS = {'web_test_support.py', 'web_acceptance.py', 'web_bitmap_skins.py'}

# Scripts that compare two builds: started by hand with their own arguments (RELEASING.md).
BY_HAND = {
    'test_web_cache_busting.py': 'two builds to compare (--old, --candidate, --work); see its docstring',
    'test_web_rc_upgrade.py': 'two release builds (--old, --candidate, --directory); see its docstring',
}
# Scripts for a release's finished files: they get the web ZIP and this faceplate pac's ZIP.
PACKAGED = {'test_web_faceplate_pac.py': 'classic', 'test_web_photo_faceplates.py': 'photo'}
# Scripts that legitimately run longer than the default time limit (every face, at several sizes, with its switches; files that stand still).
LONG = {'test_web_adaptive_faces.py': 3600, 'test_web_card_art.py': 2400, 'test_web_loading.py': 1800}
# Scripts that need the `upstream` remote (the original Nonpareil repository) for its skins: by hand where it is missing.
UPSTREAM = {'test_web_load_skin.py', 'test_web_adaptive_resize_proportions.py'}


def has_upstream():
    return subprocess.run(['git', 'rev-parse', '--verify', '-q', 'upstream/main'], cwd=ROOT,
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0


def setup_arguments(path, work):
    """Arguments a script needs that the generic rules do not give it."""
    name = path.name
    if name == 'test_web_timer_elapsed.py':
        return ['--build', str(BUILD), '--time-module', str(ROOT / 'roms' / '41-modules' / 'TIME.MOD'),
                '--output', str(work / 'timer')]
    if name == 'test_web_nut_dialects.py':
        return ['--models', str(BUILD / 'calculators'), '--output', str(work / 'nut')]
    return []


def packages(name, folder):
    """The two ZIPs that a PACKAGED script takes: this version's, and the pac's, from NP_PUBLISHED_PACS when the
    release does not hold it."""
    from faceplate_pac import pac_version
    from native_version import asset_names
    pac = PACKAGED[name]
    zipped = folder / f'nonpareil-faceplates-{pac}-{pac_version(pac)[0]}.zip'
    if not zipped.is_file() and os.environ.get('NP_PUBLISHED_PACS'):
        zipped = Path(os.environ['NP_PUBLISHED_PACS']) / zipped.name
    return [folder / asset_names(ROOT)['web'], zipped]


def scripts():
    return sorted(p for p in TOOLS.glob('test_web*.py') if p.name not in HELPERS)


def options(path):
    text = path.read_text()
    return {name for name in re.findall(r"add_argument\(\s*'(--[a-z0-9-]+)'", text)}


def free_port():
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


@contextlib.contextmanager
def server():
    port = free_port()
    process = subprocess.Popen(
        [sys.executable, '-m', 'http.server', str(port), '--bind', '127.0.0.1', '--directory', str(BUILD)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    base = f'http://127.0.0.1:{port}'
    try:
        for _ in range(100):
            try:
                urllib.request.urlopen(base + '/index.html', timeout=2).close()
                break
            except OSError:
                time.sleep(0.1)
        else:
            raise RuntimeError(f'server on {base} did not start')
        yield base
    finally:
        process.terminate()
        process.wait()


def missing(path, args):
    """What this script needs and does not have here, or ''."""
    if path.name in BY_HAND:
        return BY_HAND[path.name]
    if path.name in UPSTREAM and not has_upstream():
        return 'the `upstream` git remote: git remote add upstream <original Nonpareil repository>; git fetch upstream'
    if path.name in PACKAGED:
        return ' and '.join(str(f) for f in packages(path.name, args.packages or ROOT / 'dist') if not f.is_file())
    return ''


def run(path, args, logs):
    """(status, seconds, script, what it left out)"""
    opts = options(path)
    started = time.time()
    needs = missing(path, args)
    if needs:
        return 'FAIL' if args.packages else 'SKIP', 0.0, path.name, 'needs ' + needs
    work = Path(tempfile.mkdtemp(prefix='np-web-'))
    command = [sys.executable, str(path)]
    extra = setup_arguments(path, work)
    if path.name in PACKAGED:
        extra += [str(f.resolve()) for f in packages(path.name, args.packages or ROOT / 'dist')]
    if '--output' in opts and '--output' not in extra:
        extra += ['--output', str(work)]
    if '--screenshots' in opts:
        extra += ['--screenshots', str(work)]
    slot = args.slot or os.environ.get('NP_SLOT')
    prefix = [slot, '-k', '2', '--'] if slot else []
    log = logs / (path.stem + '.log')
    try:
        with contextlib.ExitStack() as stack:
            if '--url' in opts:
                base = stack.enter_context(server())
                extra += ['--url', base]
            with log.open('w') as out:
                try:
                    result = subprocess.run(prefix + command + extra, cwd=ROOT, stdout=out,
                                            stderr=subprocess.STDOUT, timeout=max(args.timeout, LONG.get(path.name, 0)))
                    status = {0: 'PASS', 77: 'SKIP'}.get(result.returncode, 'FAIL')
                except subprocess.TimeoutExpired:
                    status = 'TIMEOUT'
    except Exception as error:
        log.write_text(f'runner error: {error}\n')
        status = 'ERROR'
    finally:
        shutil.rmtree(work, ignore_errors=True)
    # What the script left out, such as a browser that is not installed.
    parts = left_out(log.read_text(errors='replace')) if status in ('PASS', 'SKIP') else []
    return 'SKIP' if parts else status, time.time() - started, path.name, '; '.join(parts)


# The scripts check.sh runs: the ones that passed in the full sweep and take well under a minute.
# Filled in from the sweep results; see the commit that added them.
QUICK = [
    'test_web_25c_power.py',
    'test_web_adaptive.py',
    'test_web_adaptive_model_switch.py',
    'test_web_audio.py',
    'test_web_back_faceplate.py',
    'test_web_card_capacity.py',
    'test_web_card_discovery.py',
    'test_web_card_storage_audit.py',
    'test_web_copy_display.py',
    'test_web_crash.py',
    'test_web_default_skin.py',
    'test_web_display_mirror.py',
    'test_web_execution_debugger.py',
    'test_web_flags_debugger.py',
    'test_web_focus_ring.py',
    'test_web_hidden.py',
    'test_web_hp10_resize.py',
    'test_web_hp41_card_library.py',
    'test_web_hp41_progmem.py',
    'test_web_hp41_session_audit.py',
    'test_web_hp65_progmem.py',
    'test_web_hp6797_progmem.py',
    'test_web_hp75_load.py',
    'test_web_close_keeps.py',
    'test_web_storage.py',
    'test_web_hp75_tabs.py',
    'test_web_hp95c_progmem.py',
    'test_web_hpil_module.py',
    'test_web_input.py',
    'test_web_fit.py',
    'test_web_fit_and_labels.py',
    'test_web_paper_kept.py',
    'test_web_kml.py',
    'test_web_lost_key.py',
    'test_web_magnify.py',
    'test_web_memory.py',
    'test_web_memory_tab.py',
    'test_web_model_hash.py',
    'test_web_model_switch_audit.py',
    'test_web_module_browser.py',
    'test_web_module_configuration.py',
    'test_web_module_memory.py',
    'test_web_module_refusal.py',
    'test_web_name.py',
    'test_web_nut_dialects.py',
    'test_web_on_top_panels.py',
    'test_web_orientation_memory.py',
    'test_web_paper_export.py',
    'test_web_paper_text_audit.py',
    'test_web_paused_notice.py',
    'test_web_pointer.py',
    'test_web_power_switch.py',
    'test_web_preferences.py',
    'test_web_progmem_font.py',
    'test_web_progmem_layout.py',
    'test_web_progmem_text.py',
    'test_web_program_library.py',
    'test_web_program_library_page.py',
    'test_web_program_loader.py',
    'test_web_program_memory.py',
    'test_web_register_batch.py',
    'test_web_release_failures.py',
    'test_web_reset_confirm.py',
    'test_web_rom_load.py',
    'test_web_rotate_compact.py',
    'test_web_speed_hold.py',
    'test_web_runtime_guard.py',
    'test_web_state_module.py',
    'test_web_state_other.py',
    'test_web_timer55.py',
    'test_web_toolbar_focus.py',
    'test_web_toolbar_rows.py',
    'test_web_topcat_paper.py',
    'test_web_v41_debugger.py',
    'test_web_zoom_bars.py',
    'test_web_zoom_steps.py',
]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--only', action='append', default=[], help='run scripts whose name contains this')
    parser.add_argument('--tier', choices=('all', 'quick'), default='all')
    parser.add_argument('--packages', type=Path, metavar='DIR',
                        help='run only the scripts for the finished ZIPs, on those in DIR; one that is missing fails')
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--timeout', type=int, default=900)
    parser.add_argument('--slot', help='job-slot command (default: $NP_SLOT)')
    parser.add_argument('--logs', type=Path)
    parser.add_argument('--list', action='store_true')
    args = parser.parse_args()
    chosen = scripts()
    if args.tier == 'quick':
        chosen = [p for p in chosen if p.name in QUICK]
    if args.only:
        chosen = [p for p in chosen if any(o in p.name for o in args.only)]
    if args.packages:
        chosen = [p for p in chosen if p.name in PACKAGED]
    # Named, not run: what a plain run cannot have.
    if not args.only and not args.packages:
        for p in [p for p in chosen if missing(p, args)]:
            chosen.remove(p)
            if not args.list:
                print(f'not in this run: {p.name} (needs {missing(p, args)}; see RELEASING.md)', flush=True)
    if args.list:
        for p in chosen:
            print(p.name, *sorted(options(p)))
        return 0
    if not chosen:
        sys.exit('no script is left by --only, --tier and --packages')
    for needed, why in (('nonpareil_js.wasm', 'the WebAssembly build (README-web.md, "Try it" step 2)'),
                        ('models.json', 'the prepared models: run step 1 of "Try it" (cmake --build build/native) '
                                        'first, then step 2 again so the site links them')):
        if not (BUILD / needed).is_file() and any(p.name not in PACKAGED for p in chosen):
            sys.exit(f'{BUILD / needed} missing: needs {why}')
    logs = args.logs or Path(tempfile.mkdtemp(prefix='np-web-logs-'))
    logs.mkdir(parents=True, exist_ok=True)
    print(f'logs: {logs}', flush=True)
    failed, skipped = 0, []
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for status, seconds, name, why in pool.map(lambda p: run(p, args, logs), chosen):
            print(f'{status:8} {seconds:6.0f}s {name}' + (f'  ({why})' if why else ''), flush=True)
            failed += status not in ('PASS', 'SKIP')
            if status == 'SKIP':
                skipped.append((Path(name).stem, why or 'skipped, without a reason'))
    print(f'{len(chosen) - failed - len(skipped)} of {len(chosen)} passed, {failed} failed, {len(skipped)} left out')
    status = finish(skipped, what='the web tests')
    return 1 if failed else status


if __name__ == '__main__':
    sys.exit(main())
