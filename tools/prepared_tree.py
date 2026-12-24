#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepared calculator trees without stale files (used by prepare_native.py
and prepare_models.py with --prune).

The preparation scripts used to write into their --output tree in place and
never delete anything, so a file a generator no longer produces stayed there
(build/all-calculators/65/prgm.png from 11/14 failed card-visual-staging days
later). With --prune a full preparation writes a fresh sibling directory,
.<name>.staging, and only when it succeeds swaps it in for the tree. The new
tree then holds exactly what this preparation produced; every file only the
old tree had is reported as removed. A failed preparation leaves the old tree
as it was.

Only trees prepare_all.py owns are pruned: build/calculators,
build/all-calculators, build/stamp-calculators and the Android assets copy.
"""
import shutil
from pathlib import Path


def link_firmware(source, target):
    """Legacy combined test fixtures share their immutable firmware inode."""
    target.unlink(missing_ok=True)
    try:
        target.hardlink_to(source)
    except OSError:
        shutil.copyfile(source, target)  # filesystems without hard links


def files(root):
    """Every file under root, as POSIX paths relative to it."""
    root = Path(root)
    if not root.is_dir():
        return set()
    return {p.relative_to(root).as_posix() for p in root.rglob('*') if p.is_file() or p.is_symlink()}


def begin(out):
    """A fresh, empty staging directory beside out; write the preparation there."""
    out = Path(out)
    work = out.parent / f'.{out.name}.staging'
    if work.exists():
        shutil.rmtree(work)   # left by an interrupted preparation
    work.mkdir(parents=True)
    return work


def abandon(work):
    shutil.rmtree(work, ignore_errors=True)


def commit(out, work):
    """Replace out with work. Returns the files only the old tree had."""
    out, work = Path(out), Path(work)
    stale = sorted(files(out) - files(work))
    old = out.parent / f'.{out.name}.old'
    if old.exists():
        shutil.rmtree(old)
    if out.exists():
        out.rename(old)
    work.rename(out)
    if old.exists():
        shutil.rmtree(old)
    return stale


def report(out, stale, limit=20):
    for name in stale[:limit]:
        print(f'removed stale file: {Path(out).name}/{name}')
    if len(stale) > limit:
        print(f'removed {len(stale) - limit} more stale files')
    if stale:
        print(f'{Path(out).name}: {len(stale)} stale files removed')
