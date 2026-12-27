#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Regenerate application icons, overlay indexes, embedded fonts and generated tables in order.

    /usr/bin/python3 tools/regen_all.py            run every generator in place
    /usr/bin/python3 tools/regen_all.py --check    run them, report (exit 1) what
                                                   would change, then restore the tree
    /usr/bin/python3 tools/regen_all.py --list     print the steps and their outputs
    /usr/bin/python3 tools/regen_all.py --only STEP [STEP...]   (names from --list)

Use a Python with Pillow, NumPy, fontTools and lxml installed, such as
/usr/bin/python3 on the build host. All generators use the interpreter running
this script. See doc/native/regen-all.md for the regeneration environment.

The Default faces (pacs/adaptive/faces) and the HP-41 overlays (nui/overlays/41) are not generated:
they are edited there. The Voyager overlays and the embedded HP-41 font read them.

--check uses the icon generator's read-only check. For the other steps it
snapshots every file under the output roots, runs the generators, compares,
and puts the originals back, so it never leaves the tree changed (not even
files that were already modified; those are compared to what the generators write,
so a dirty tree reports its own edits as "would change").
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# Every file under these is a generated output (or sits beside one) and is snapshotted by --check.
SNAPSHOT_DIRS = ['nui', 'ncd/95c', 'native/back_labels']
SNAPSHOT_FILES = ['native/keymap_table.h', 'native/back_art.c', 'native/hp41_keyboard_fonts.c']


def steps():
    t = 'tools/'
    s = [
        ('app-icons', 'Windows, Linux, web and Android application icons', [t + 'app_icons.py']),
        ('voyager-overlays', 'HP-15C keyboard overlays (nui/overlays/voyager/*.nov), from the 15C face',
         [t + 'make_voyager_overlays.py']),
        ('overlay-boards', 'the Laitram XQ2 overlay (nui/overlays/41/3rd-party/laitram-xq2.nov), a board of its own',
         [t + 'make_laitram_overlay.py']),
        ('overlays-hp75', 'HP-75 keyboard overlays (nui/overlays/75: VisiCalc, Data Comm, Diagnostic ROM), from tools/overlay_sources_hp75',
         [t + 'make_hp75_overlays.py']),
        ('overlay-index', 'the overlay library index (nui/overlays/overlays.xml)', [t + 'overlay_library.py', 'index']),
        ('hp41-keyboard-font', "native/hp41_keyboard_fonts.c, the app's own HP-41 keyboard font for overlay legends a pac's font lacks",
         [t + 'embed_hp41_keyboard_fonts.py']),
    ]
    s += [
        # Generated tables the face and core tests read; each is deterministic from committed sources.
        ('keymap', 'native/keymap_table.h from native/keymaps.txt', [t + 'keymap.py', '--write']),
        ('95c-tables', 'ncd/95c/95c-keys.asm (and the files it writes) from 95c-steps.tsv', [t + 'gen_95c_tables.py']),
        ('95c-dtab', 'ncd/95c/95c-dtab.asm', [t + 'gen_95c_dtab.py']),
        ('95c-ptab', 'ncd/95c/95c-ptab.asm', [t + 'gen_95c_ptab.py']),
        ('95c-lab', 'ncd/95c/95c-lab.asm', [t + 'gen_95c_lab.py']),
        ('95c-b3lib', 'ncd/95c/95c-b3lib.asm', [t + 'gen_95c_b3lib.py']),
        ('back-labels', 'native/back_labels/*.svg, the drawn back labels (12C, 19C, 35, 45, 55, 65, 67, 70, 80)',
         ['-c', 'import subprocess, sys; [subprocess.run([sys.executable, f"tools/make_{b}_back.py"], check=True) '
                'for b in "12c 19c 35 45 55 65 67 70 80".split()]']),
        ('back-art', 'native/back_art.c from the back-label SVGs', [t + 'back_art.py', 'emit']),
    ]
    return s


def snapshot():
    snap = {}
    files = [ROOT / f for f in SNAPSHOT_FILES]
    for d in SNAPSHOT_DIRS:
        files += [p for p in (ROOT / d).rglob('*') if p.is_file() or p.is_symlink()]
    for p in files:
        if p.is_symlink():
            snap[p.relative_to(ROOT).as_posix()] = os.readlink(p)
        elif p.is_file():
            snap[p.relative_to(ROOT).as_posix()] = p.read_bytes()
    return snap


def restore(before):
    after = snapshot()
    for rel in set(after) - set(before):
        (ROOT / rel).unlink()
    for rel, data in before.items():
        p = ROOT / rel
        if after.get(rel) != data:
            p.parent.mkdir(parents=True, exist_ok=True)
            p.unlink(missing_ok=True)
            if isinstance(data, str):
                p.symlink_to(data)
            else:
                p.write_bytes(data)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--only', nargs='+', metavar='STEP')
    a = ap.parse_args()
    plan = steps()
    if a.list:
        for name, why, cmd in plan:
            print(f'{name:18} {why}\n{"":18} {sys.executable} {" ".join(cmd)}')
        return 0
    if a.only:
        known = {n for n, _, _ in plan}
        bad = [n for n in a.only if n not in known]
        if bad:
            ap.error('unknown step(s) ' + ', '.join(bad) + '; see --list')
        plan = [p for p in plan if p[0] in a.only]
    before = snapshot() if a.check and any(name != 'app-icons' for name, _, _ in plan) else None
    failed = []
    for name, why, cmd in plan:
        if a.check and name == 'app-icons':
            cmd = [*cmd, '--check']
        r = subprocess.run([sys.executable, *cmd], cwd=ROOT, capture_output=True, text=True)
        print(f'{"ok  " if r.returncode == 0 else "FAIL"} {name}', flush=True)
        if r.returncode:
            failed.append(name)
            sys.stderr.write((r.stdout + r.stderr)[-2000:])
    if failed:
        print('failed steps: ' + ', '.join(failed), file=sys.stderr)
    changed = []
    if before is not None:
        after = snapshot()
        changed = sorted(k for k in set(before) | set(after) if before.get(k) != after.get(k))
        restore(before)
        if changed:
            print(f'{len(changed)} file(s) would change:')
            print('\n'.join('  ' + c for c in changed))
    if a.check and not changed and not failed:
        print('regenerated outputs are up to date')
    return 1 if failed or changed else 0


if __name__ == '__main__':
    sys.exit(main())
