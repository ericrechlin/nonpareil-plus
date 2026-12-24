#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare HP-10 arithmetic checkpoints and decoded paper to external x11-calc."""
import argparse
from pathlib import Path
import subprocess
import tempfile
p=argparse.ArgumentParser()
p.add_argument('--x11-source',required=True,type=Path)
p.add_argument('--native-test',required=True,type=Path)
p.add_argument('--kml',required=True,type=Path)
a=p.parse_args()
root=Path(__file__).resolve().parent.parent
src=a.x11_source/'src'
with tempfile.TemporaryDirectory(prefix='np-hp10-reference-') as folder:
    exe=Path(folder)/'reference'
    subprocess.run(['cc','-DHP10','-I'+str(src),str(root/'tests/reference/hp10/probe.c'),
                    *[str(src/('x11-calc-'+s+'.c')) for s in ('cpu','register','messages')],
                    '-o',str(exe)],check=True,capture_output=True,text=True)
    reference=subprocess.run([str(exe),str(root/'ncd/10/10.rom')],check=True,capture_output=True,text=True).stdout.splitlines()
    native=subprocess.run([str(a.native_test.resolve()),str(a.kml.resolve())],check=True,capture_output=True,text=True).stdout.splitlines()
    actual=[line for line in native if ' a=' in line or line.startswith('PAPER|')]
    actual=[line[6:-1] if line.startswith('PAPER|') else line for line in actual]
    if reference!=actual:
        raise SystemExit('Reference mismatch:\nREFERENCE\n'+repr(reference)+'\nNATIVE\n'+repr(actual))
    print('PASS: five A/B/P arithmetic checkpoints and four complete paper rows match x11-calc.')
