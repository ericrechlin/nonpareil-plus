#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run MenuAuditTest on an
exclusively assigned emulator; restore APK, states, prefs and rotation. As
test_paper_scaling.py.

--phase runs one of the test's focused phases instead of the full audit:
android-paste, factory-reset or menu-labels.
"""
import argparse, subprocess, pathlib, json, io, tarfile, hashlib
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True)
p.add_argument('--apk',type=pathlib.Path,required=True)
p.add_argument('--test-apk',type=pathlib.Path,required=True)
p.add_argument('--output',type=pathlib.Path,required=True)
p.add_argument('--instrument-timeout',type=int,default=240)
p.add_argument('--phase',choices=['android-paste','factory-reset','menu-labels'])
p.add_argument('--expected',help='text that must end a passing run when --phase is given (the default audit prints ALL MENU AUDIT CHECKS PASS)')
a=p.parse_args();assert a.apk.is_file() and a.test_apk.is_file(),'Build app/test APKs before device changes'
if a.phase:assert a.expected,"--phase needs --expected (the phase's own PASS line)"
a.output.mkdir(parents=True,exist_ok=True)
adb=['adb','-H','127.0.0.1','-P','5037','-s',a.serial];pkg='org.nonpareil.plus';testpkg='org.nonpareil.menutests'
def run(*args,binary=False):return subprocess.check_output(adb+list(map(str,args)),text=not binary,timeout=a.instrument_timeout if 'instrument' in args else 60)
def shell(*args):return run('shell',*args)
assert not shell('pm','list','packages',testpkg).strip(),'Preserve existing test package'
shell('am','force-stop',pkg)
rotation={k:shell('settings','get','system',k).strip() for k in ('accelerometer_rotation','user_rotation')}
(a.output/'rotation.json').write_text(json.dumps(rotation))
original=a.output/'original.apk';run('pull',shell('pm','path',pkg).strip().split('package:',1)[1],original)
backup=run('exec-out','run-as',pkg,'tar','-cf','-','files','shared_prefs',binary=True)
(a.output/'data.tar').write_bytes(backup)
(a.output/'tested-apk-sha256.txt').write_text(hashlib.sha256(a.apk.read_bytes()).hexdigest()+'\n')
try:
 run('install','-r','-d',a.apk);run('install',a.test_apk)
 instrument=['am','instrument','-w']+(['-e','phase',a.phase] if a.phase else [])+[testpkg+'/org.nonpareil.plus.MenuAuditTest']
 result=shell(*instrument)
 (a.output/'instrumentation.txt').write_text(result);print(result,flush=True)
 try:(a.output/'presentation.tar').write_bytes(run('exec-out','run-as',pkg,'tar','-cf','-','cache/menu-audit',binary=True))
 except subprocess.CalledProcessError:pass
 assert (a.expected or 'ALL MENU AUDIT CHECKS PASS') in result,result
finally:
 shell('am','force-stop',pkg)
 if shell('pm','list','packages',testpkg).strip():run('uninstall',testpkg)
 run('install','-r','-d',str(original))
 for key,value in rotation.items():shell('settings','put','system',key,value)
 subprocess.run(adb+['shell',f'run-as {pkg} tar -xf -'],input=backup,check=True,timeout=60)
print('MENU AUDIT PASS')
