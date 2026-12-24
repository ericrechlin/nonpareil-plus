#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build and run the frontend adapter with ASan/UBSan against prepared ROM assets."""
import argparse, pathlib, subprocess, shlex
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--build',type=pathlib.Path,required=True)
p.add_argument('--models',type=pathlib.Path,required=True)
a=p.parse_args();root=pathlib.Path(__file__).resolve().parents[2];build=a.build.resolve();build.mkdir(parents=True,exist_ok=True)
def run(args):subprocess.run(list(map(str,args)),cwd=build,check=True)
flags=['-g','-fsanitize=address,undefined','-fno-omit-frame-pointer']
run(['cmake','-S',root,'-B',build,'-DCMAKE_BUILD_TYPE=Debug','-DCMAKE_C_FLAGS='+' '.join(flags)])
run(['cmake','--build',build,'--target','nonpareil_core','-j4'])
xml=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','libxml-2.0'],text=True))
run(['cc',*flags,'-DNP_NATIVE','-DHAS_DEBUGGER','-I'+str(root/'src'),'-I'+str(root/'native'),'-I'+str(build),root/'tests/android/register_adapter.c',build/'libnonpareil_core.a',*xml,'-lm','-o',build/'register-adapter-test'])
run([build/'register-adapter-test',a.models.resolve()])
