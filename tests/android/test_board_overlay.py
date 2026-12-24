#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Laitram XQ2 board overlay (BoardOverlayTest), on an exclusively assigned emulator; restores APK, states, prefs, pacs, rotation."""
import argparse, subprocess, pathlib, json, io, tarfile, hashlib, shlex
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True)
p.add_argument('--phase',choices=['full','remaining','rotation'],default='full')
p.add_argument('--instrument-phase',help="the test class's own phase (-e phase): font, default, ...; default: its full run")
p.add_argument('--wm',help='a window size for the run, as `wm size` takes it (1080x1500: a window of another ratio); the previous override is restored')
p.add_argument('--apk',type=pathlib.Path,required=True)
p.add_argument('--test-apk',type=pathlib.Path,required=True)
p.add_argument('--output',type=pathlib.Path,required=True)
p.add_argument('--instrument-timeout',type=int,default=240,help='seconds allowed for am instrument (default 240; --phase full needs more on slower emulators)')
a=p.parse_args();assert a.apk.is_file() and a.test_apk.is_file(),'Build app/test APKs before device changes';a.output.mkdir(parents=True,exist_ok=True)
adb=['adb','-H','127.0.0.1','-P','5037','-s',a.serial];pkg='org.nonpareil.plus';testpkg='org.nonpareil.boardoverlaytests'
def run(*args,binary=False):return subprocess.check_output(adb+list(map(str,args)),text=not binary,timeout=a.instrument_timeout if 'instrument' in args else 60)
def shell(*args):return run('shell',*args)
def inventory(data):
 with tarfile.open(fileobj=io.BytesIO(data)) as tar:return {m.name:tar.extractfile(m).read() for m in tar.getmembers() if m.isfile()}
assert not shell('pm','list','packages',testpkg).strip(),'Preserve existing test package'
shell('am','force-stop',pkg)
rotation={k:shell('settings','get','system',k).strip() for k in ('accelerometer_rotation','user_rotation')}
wm=next((l.split(':',1)[1].strip() for l in shell('wm','size').splitlines() if l.startswith('Override size:')),None) or None
if a.wm:
 assert ':' not in a.wm and 'x' in a.wm,'--wm is WxH'
 shell('wm','size',a.wm);import time;time.sleep(3)
(a.output/'rotation.json').write_text(json.dumps(rotation))
original=a.output/'original.apk';run('pull',shell('pm','path',pkg).strip().split('package:',1)[1],original)
# Full files/prefs backup also preserves calculator assets installed by previous tests.
backup=run('exec-out','run-as',pkg,'tar','-cf','-','files','shared_prefs',binary=True)
(a.output/'data.tar').write_bytes(backup)
(a.output/'tested-apk-sha256.txt').write_text(hashlib.sha256(a.apk.read_bytes()).hexdigest()+'\n')
try:
 run('install','-r','-d','-t',a.apk);run('install',a.test_apk)
 installed=run('exec-out','cat',shell('pm','path',pkg).strip().split('package:',1)[1],binary=True)
 assert hashlib.sha256(installed).digest()==hashlib.sha256(a.apk.read_bytes()).digest(),'Installed APK hash mismatch'
 (a.output/'installed-apk-sha256.txt').write_text(hashlib.sha256(installed).hexdigest()+'\n')
 try:
  result=shell('am','instrument','-w',*(['-e','phase',a.instrument_phase] if a.instrument_phase else []),testpkg+'/org.nonpareil.plus.BoardOverlayTest')
 except subprocess.TimeoutExpired:
  (a.output/'timeout-status.txt').write_text(shell('pidof',pkg)+'\n'+shell('dumpsys','activity','instrumentation'))
  (a.output/'timeout-logcat.txt').write_text(run('logcat','-d','-t','200','-s','AndroidRuntime','ActivityManager'))
  try:(a.output/'timeout-presentation.tar').write_bytes(run('exec-out','run-as',pkg,'tar','-cf','-','cache/board-overlay',binary=True))
  except subprocess.CalledProcessError:pass
  raise
 (a.output/'instrumentation.txt').write_text(result);print(result,flush=True)
 (a.output/'presentation.tar').write_bytes(run('exec-out','run-as',pkg,'tar','-cf','-','cache/board-overlay',binary=True))
 shell('run-as',pkg,'rm','-rf','cache/board-overlay')
 assert 'ALL BOARD OVERLAY CHECKS PASS' in result,result
finally:
 shell('am','force-stop',pkg)
 if shell('pm','list','packages',testpkg).strip():run('uninstall',testpkg)
 run('install','-r','-d','-t',original)
 shell('run-as',pkg,'rm','-rf','files','shared_prefs')
 subprocess.run(adb+['shell',f'run-as {pkg} tar -xf -'],input=backup,check=True,timeout=60)
 for k,v in rotation.items():shell('settings','delete','system',k) if v=='null' else shell('settings','put','system',k,v)
 shell('wm','size',wm) if wm else shell('wm','size','reset')
 restored=run('exec-out','run-as',pkg,'tar','-cf','-','files','shared_prefs',binary=True)
 assert inventory(restored)==inventory(backup),'App data restoration mismatch'
 current=run('exec-out','cat',shell('pm','path',pkg).strip().split('package:',1)[1],binary=True)
 assert current==original.read_bytes(),'APK restoration mismatch'
 print('Original APK/data/rotation restored and byte-verified; app stopped.',flush=True)
