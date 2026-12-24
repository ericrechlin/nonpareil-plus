#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run on an exclusively assigned emulator; restore APK, states, prefs, pacs, rotation."""
import argparse, subprocess, pathlib, json, io, tarfile, hashlib, shlex
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True)
p.add_argument('--apk',type=pathlib.Path,required=True)
p.add_argument('--test-apk',type=pathlib.Path,required=True)
p.add_argument('--output',type=pathlib.Path,required=True)
a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
adb=['adb','-H','127.0.0.1','-P','5037','-s',a.serial];pkg='org.nonpareil.plus';testpkg='org.nonpareil.registertests'
def run(*args,binary=False):return subprocess.check_output(adb+list(map(str,args)),text=not binary,timeout=60)
def shell(*args):return run('shell',*args)
def inventory(data):
 with tarfile.open(fileobj=io.BytesIO(data)) as tar:return {m.name:tar.extractfile(m).read() for m in tar.getmembers() if m.isfile()}
assert not shell('pm','list','packages',testpkg).strip(),'Preserve existing test package'
shell('am','force-stop',pkg)
rotation={k:shell('settings','get','system',k).strip() for k in ('accelerometer_rotation','user_rotation')}
(a.output/'rotation.json').write_text(json.dumps(rotation))
original=a.output/'original.apk';run('pull',shell('pm','path',pkg).strip().split('package:',1)[1],original)
# Full files/prefs backup also preserves calculator assets installed by previous tests.
backup=run('exec-out','run-as',pkg,'tar','-cf','-','files','shared_prefs',binary=True)
(a.output/'data.tar').write_bytes(backup)
(a.output/'tested-apk-sha256.txt').write_text(hashlib.sha256(a.apk.read_bytes()).hexdigest()+'\n')
try:
 run('install','-r','-d',a.apk);run('install',a.test_apk)
 result=shell('am','instrument','-w',testpkg+'/org.nonpareil.plus.RegisterEditorTest')
 (a.output/'instrumentation.txt').write_text(result);print(result,flush=True)
 assert 'ALL REGISTER CHECKS PASS' in result,result
finally:
 shell('am','force-stop',pkg)
 run('uninstall',testpkg)
 run('install','-r','-d',original)
 shell('run-as',pkg,'rm','-rf','files','shared_prefs')
 subprocess.run(adb+['shell',f'run-as {pkg} tar -xf -'],input=backup,check=True,timeout=60)
 for k,v in rotation.items():shell('settings','delete','system',k) if v=='null' else shell('settings','put','system',k,v)
 restored=run('exec-out','run-as',pkg,'tar','-cf','-','files','shared_prefs',binary=True)
 assert inventory(restored)==inventory(backup),'App data restoration mismatch'
 current=run('exec-out','cat',shell('pm','path',pkg).strip().split('package:',1)[1],binary=True)
 assert current==original.read_bytes(),'APK restoration mismatch'
 print('Original APK/data/rotation restored and byte-verified; app stopped.',flush=True)
