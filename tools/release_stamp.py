#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Stamps for release sweeps that are pure functions of the files they read.

A release sweep (every face, every book, every card, the generated files) gives the same result when none of
the files it can read has changed since a green run. tests/release-stamps.json names each stamped sweep, the
input paths it reads (whole source directories, minus a few named subtrees that no sweep reads), and, once a
green release run recorded it, the hash of those inputs (per case, for a batch). A sweep whose current hash equals the recorded one is
not run again: it counts as passed, with a RECORDED line that names the commit and the day of the recorded run. Any
other runs, and passes record the new hash. A record without its commit is not used.

    release_stamp.py run NAME -- COMMAND...    run COMMAND unless NAME's stamp is current (ctest_batch.py does
                                               the same for a batch case NAME "<batch>/<case>")
    release_stamp.py record [--traces]         write the stamps the last run passed into the stamp file
                                               (--traces: only the files the run opened, for a tree that is not the run's commit)
    release_stamp.py hash NAME                 the current hash (or why there is none)
    release_stamp.py check                     the declarations are sound (tests/test_release_stamps.py)

Environment:
    NP_STAMP_FORCE=1    never skip: run every sweep (every fifth release, and whenever inputs are edited)
    NP_STAMP_TRACE=1    also log every file the sweep opens (tools/openlog.c, LD_PRELOAD): the record step
                        refuses a stamp for a sweep that opened a file outside its declared inputs
    NP_STAMP_PENDING    where passes are noted until `record` (default: build/release-stamps-pending)

The hash is the git blob ids of the tracked input files, so it exists only for a clean tree: a modified or
untracked input file means no skip and no stamp.
"""
import fnmatch
import hashlib
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
STAMPS = ROOT / 'tests' / 'release-stamps.json'


def load(path=STAMPS):
    return json.loads(Path(path).read_text(encoding='utf-8'))


def save(data, path=STAMPS):
    Path(path).write_text(json.dumps(data, indent=1, sort_keys=True) + '\n', encoding='utf-8')


def sweep_for(data, name):
    """The declaration of a sweep NAME: its own, else its batch's ('<batch>/*')."""
    sweeps = data['sweeps']
    if name in sweeps:
        return name, sweeps[name]
    batch = name.split('/')[0] + '/*'
    return (batch, sweeps[batch]) if batch in sweeps else (None, None)


def declared(data, sweep):
    group = data['groups'][sweep['group']]
    return group['paths'] + sweep.get('paths', []), group['exclude'] + sweep.get('exclude', [])


def covered(path, paths, exclude):
    """Whether repository path `path` is one of a sweep's inputs."""
    if not any(path == p or path.startswith(p.rstrip('/') + '/') for p in paths):
        return False
    return not any(fnmatch.fnmatchcase(path, pattern) for pattern in exclude)


def git(*args):
    return subprocess.run(['git', *args], cwd=ROOT, check=True, capture_output=True).stdout


def tracked(paths, exclude):
    """(blob id, path) of every tracked input file."""
    out = git('ls-files', '-s', '-z', '--', *paths).decode()
    files = []
    for entry in filter(None, out.split('\0')):
        meta, path = entry.split('\t', 1)
        if covered(path, paths, exclude):
            files.append((meta.split()[1], path))
    return files


def dirty(paths, exclude):
    """The modified or untracked input files, if any."""
    out = git('status', '--porcelain=v1', '-z', '--untracked-files=normal', '--', *paths).decode()
    names = []
    parts = [p for p in out.split('\0') if p]
    for entry in parts:
        path = entry[3:]
        if covered(path, paths, exclude):
            names.append(path)
    return names


_inputs = {}


def digest(data, name):
    """(hash, None) for a sweep's current inputs, or (None, reason). The inputs are read once per declaration."""
    key, sweep = sweep_for(data, name)
    if sweep is None:
        return None, f'{name}: no stamp declared'
    if key not in _inputs:
        paths, exclude = declared(data, sweep)
        changed = dirty(paths, exclude)
        if changed:
            _inputs[key] = (None, f'{len(changed)} input file(s) changed or untracked, e.g. {changed[0]}')
        else:
            h = hashlib.sha256()
            for blob, path in sorted(tracked(paths, exclude), key=lambda f: f[1]):
                h.update(f'{blob} {path}\n'.encode())
            _inputs[key] = (h.hexdigest(), None)
    inputs, why = _inputs[key]
    if not inputs:
        return None, why
    return hashlib.sha256(f'{name} {inputs}'.encode()).hexdigest(), None


def pending_dir():
    return Path(os.environ.get('NP_STAMP_PENDING') or ROOT / 'build' / 'release-stamps-pending')


def current(data, name):
    """The record {hash, commit, date} of a pass on the inputs as they are now (so the sweep need not run), else None."""
    key, sweep = sweep_for(data, name)
    if sweep is None or os.environ.get('NP_STAMP_FORCE'):
        return None
    record = sweep.get('stamps', {}).get(name)
    if not isinstance(record, dict) or not record.get('commit') or not record.get('date'):
        return None
    return record if record.get('hash') == digest(data, name)[0] else None


def recorded_line(name, record):
    """What stands in the output in place of a run (tools/check_result.py lists these lines)."""
    return (f"RECORDED {name}: passed on {record['date']} at commit {record['commit'][:12]}, "
            f"inputs unchanged since ({record['hash'][:12]})")


def preload():
    """tools/openlog.c compiled once into the pending directory."""
    folder = pending_dir()
    folder.mkdir(parents=True, exist_ok=True)
    library = folder / 'openlog.so'
    source = ROOT / 'tools' / 'openlog.c'
    if not library.exists() or library.stat().st_mtime < source.stat().st_mtime:
        subprocess.run(['cc', '-shared', '-fPIC', '-O1', '-o', str(library), str(source), '-ldl'], check=True)
    return library


def run_traced(command, cwd=None, capture=False, timeout=None):
    """Run `command` logging the files it opens; returns (exit status, opened repository paths, output)."""
    library = preload()
    with tempfile.NamedTemporaryFile('w+', suffix='.opens', dir=pending_dir(), delete=False) as log:
        name = log.name
    env = dict(os.environ, LD_PRELOAD=str(library), NP_OPEN_LOG=name)
    done = subprocess.run(command, cwd=cwd, env=env, timeout=timeout,
                          **({'stdout': subprocess.PIPE, 'stderr': subprocess.STDOUT} if capture else {}))
    status, output = done.returncode, done.stdout
    opened = set()
    for line in Path(name).read_text(errors='replace').splitlines():
        path = os.path.normpath(line)
        try:
            relative = Path(path).relative_to(ROOT).as_posix()
        except ValueError:
            continue
        # build/ holds what the sources generate (the sources are the inputs); .git is read by tools that ask git.
        if not relative.startswith(('build/', '.git/')) and Path(path).is_file():
            opened.add(relative)
    os.unlink(name)
    return status, sorted(opened), output


def note_pass(data, name, hashed, opened):
    """Remember that sweep `name` passed on inputs `hashed` (written into the stamp file by `record`)."""
    folder = pending_dir()
    folder.mkdir(parents=True, exist_ok=True)
    safe = name.replace('/', '__')
    head = git('rev-parse', 'HEAD').decode().strip()
    (folder / f'{safe}.json').write_text(json.dumps({'name': name, 'stamp': hashed, 'opens': opened, 'head': head,
                                                     'date': time.strftime('%Y-%m-%d')}),
                                         encoding='utf-8')


def run_case(data, name, command, cwd=None):
    """Run one stamped sweep, or name its recorded pass; returns the exit status."""
    now = current(data, name)
    if now:
        print(recorded_line(name, now), flush=True)
        return 0
    hashed, why = digest(data, name)
    if os.environ.get('NP_STAMP_TRACE') and hashed:
        status, opened, _ = run_traced(command, cwd)
    else:
        status, opened = subprocess.run(command, cwd=cwd).returncode, None
    if status == 0 and hashed:
        note_pass(data, name, hashed, opened)
    elif status == 0:
        print(f'note: {name} passed but has no stamp to record ({why})', flush=True)
    return status


DATA_DIRS = ('pacs/', 'nui/', 'roms/', 'doc/', 'ncd/', 'upstream/', 'third_party/', 'dtd/', 'LICENSES/')


def compact(path):
    """A recorded open: the folder for data trees (thousands of files), the file for code (where an
    exclusion could hide a file the sweep reads)."""
    return os.path.dirname(path) if path.startswith(DATA_DIRS) else path


def record(data, traces_only=False):
    """Merge the passes noted since the last record into the stamp file; the sweeps a pass did not cover keep theirs.
    Returns the problems (an opened file outside the declared inputs)."""
    problems = []
    for note in sorted(pending_dir().glob('*.json')):
        info = json.loads(note.read_text(encoding='utf-8'))
        key, sweep = sweep_for(data, info['name'])
        if sweep is None:
            continue
        # A batch's cases share one declaration; each case has its own stamp, and the opens are the union.
        paths, exclude = declared(data, sweep)
        outside = [p for p in info['opens'] or [] if not p.startswith('.git/') and not covered(p, paths, exclude)]
        if outside:
            problems.append(f"{info['name']}: opened {len(outside)} file(s) outside its inputs, e.g. {outside[0]}")
            continue
        if traces_only:
            if info['opens'] is not None:
                sweep['opens'] = sorted(set(sweep.get('opens', [])) | {compact(o) for o in info['opens'] if not o.startswith('.git/')})
            note.unlink()
            continue
        # The pass is recorded against the inputs of the commit it ran on, not a tree edited since.
        hashed, why = digest(data, info['name'])
        if not hashed or info.get('head') != git('rev-parse', 'HEAD').decode().strip():
            problems.append(f"{info['name']}: the tree changed since its run ({why or 'another commit'})")
            continue
        sweep.setdefault('stamps', {})[info['name']] = {'hash': hashed, 'commit': info['head'], 'date': info['date']}
        if info['opens'] is not None:
            sweep['opens'] = sorted(set(sweep.get('opens', [])) | {compact(o) for o in info['opens'] if not o.startswith('.git/')})
        note.unlink()
    return problems


def problems_in(data):
    """The unsound declarations (the quick check): every declared path exists and is tracked, every
    sweep's group exists, and every recorded open is covered by its sweep's inputs."""
    problems = []
    for name, sweep in data['sweeps'].items():
        if sweep.get('group') not in data['groups']:
            problems.append(f'{name}: unknown group {sweep.get("group")!r}')
            continue
        paths, exclude = declared(data, sweep)
        for path in paths:
            if not git('ls-files', '--', path).strip():
                problems.append(f'{name}: input {path} is not tracked')
        for path in sweep.get('opens', []):
            if not covered(path, paths, exclude):
                problems.append(f'{name}: opens {path}, which its inputs do not cover')
        if sweep.get('stamps') and 'opens' not in sweep:
            problems.append(f'{name}: a stamp without a recorded trace of the files it opens (run with NP_STAMP_TRACE=1)')
    return problems


def main(argv):
    data = load()
    if not argv or argv[0] in ('-h', '--help'):
        print(__doc__)
        return 0
    verb = argv[0]
    if verb == 'run':
        dash = argv.index('--')
        return run_case(data, argv[1], argv[dash + 1:])
    if verb == 'record':
        problems = record(data, '--traces' in argv)
        save(data)
        for problem in problems:
            print('NOT RECORDED', problem)
        return 1 if problems else 0
    if verb == 'hash':
        hashed, why = digest(data, argv[1])
        print(hashed or why)
        return 0 if hashed else 1
    if verb == 'check':
        problems = problems_in(data)
        print('\n'.join(problems) or 'stamp declarations ok')
        return 1 if problems else 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
