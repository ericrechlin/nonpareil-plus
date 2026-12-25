#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compile production bridge section against the real parser, without Emscripten."""
import argparse
from pathlib import Path
import subprocess
import shlex
import sys
import xml.etree.ElementTree as ET
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from sanitized_core import core_flags
p=argparse.ArgumentParser();p.add_argument('build',type=Path);p.add_argument('--sanitize',action='store_true');p.add_argument('--skip-real-catalog',action='store_true');a=p.parse_args()
root=Path(__file__).resolve().parents[1];build=a.build.resolve();build.mkdir(parents=True,exist_ok=True)
s=(root/'native/web.c').read_text()
section=s[s.index('#define WEB_LIBRARIES'):s.index('/* ---- On-screen printer paper')]
assert 'npw_library_capture' in section
(build/'card_web_section.inc').write_text(section)
cmd=['cc',*core_flags(build),'-DNP_NATIVE','-DHAS_DEBUGGER','-I'+str(root/'native'),'-I'+str(root/'src'),'-I'+str(build),str(root/'tests/card_catalog_capacity.c'),str(build/'libnonpareil_core.a'),'-lm']
cmd+=shlex.split(subprocess.check_output(['pkg-config','--cflags','--libs','libxml-2.0'],text=True))
if a.sanitize:cmd+=['-fsanitize=address,undefined','-fno-pie','-no-pie']
subprocess.run(cmd+['-o',str(build/'card-catalog-capacity')],check=True)
subprocess.run([str(build/'card-catalog-capacity')],check=True)

s=(root/'native/win32_cards.h').read_text()
section=s[s.index('static size_t np_cl_card_count'):s.index('/* ---- end of the discovery section')]
(build/'card_win_section.inc').write_text(section)
cmd[cmd.index(str(root/'tests/card_catalog_capacity.c'))]=str(root/'tests/win32_card_capacity_portable.c')
subprocess.run(cmd+['-o',str(build/'card-win-capacity-portable')],check=True)
manifests=list((root/'pacs').glob('*/manifest.xml'))
subprocess.run([str(build/'card-win-capacity-portable'),'-' if a.skip_real_catalog else str(root/'pacs'),str(len(manifests)),str(sum(len(ET.parse(p).getroot().findall('card')) for p in manifests))],check=True)
