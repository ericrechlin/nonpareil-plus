#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Time-module continuity gate on an exclusively assigned emulator.

Backs up and byte-restores the installed APK, files (states, pacs, calculators),
shared_prefs and rotation. Never restarts or kills the emulator.
Phases: background (5 min, alarm due), paused background, close/reopen (2 min),
paused close/reopen, injected stamps (30-day, 400-day cap, backwards clock,
setting off).
"""
import argparse, subprocess, pathlib, json, io, tarfile, hashlib, signal, time
def interrupted(signum, frame):
 raise RuntimeError("Runner interrupted by signal %d" % signum)
signal.signal(signal.SIGTERM, interrupted)
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True)
p.add_argument('--apk',type=pathlib.Path,required=True)
p.add_argument('--test-apk',type=pathlib.Path,required=True)
p.add_argument('--output',type=pathlib.Path,required=True)
p.add_argument('--background-seconds',type=int,default=300)
p.add_argument('--closed-seconds',type=int,default=120)
p.add_argument('--phases',default='background,paused,close,reopen,close-paused,reopen-paused,inject')
a=p.parse_args();assert a.apk.is_file() and a.test_apk.is_file(),'Build app/test APKs before device changes';a.output.mkdir(parents=True,exist_ok=True)
adb=['adb','-H','127.0.0.1','-P','5037','-s',a.serial];pkg='org.nonpareil.plus';testpkg='org.nonpareil.timetests'
def run(*args,binary=False,timeout=60):return subprocess.check_output(adb+list(map(str,args)),text=not binary,timeout=timeout)
def shell(*args):return run('shell',*args)
def note(text):
 print(text,flush=True)
 with (a.output/'runner.log').open('a') as f:f.write(time.strftime('%H:%M:%S ')+text+'\n')
def instrument(phase,extra=()):
 live=a.output/f'instrumentation-{phase}.txt'
 command=adb+['shell','am','instrument','-w','-e','phase',phase,*extra,testpkg+'/org.nonpareil.plus.TimeContinuityGateTest']
 note('instrument '+phase+' -> '+str(live))
 with live.open('w') as output:
  process=subprocess.Popen(command,stdout=output,stderr=subprocess.STDOUT)
  try:code=process.wait(timeout=a.background_seconds+300)
  except BaseException:
   process.kill();process.wait(timeout=5);raise
 text=live.read_text();print(text,flush=True)
 if code or f'TIME CONTINUITY PHASE {phase} PASS' not in text:raise AssertionError(f'phase {phase} failed (exit {code})')
 return text
def pid():return subprocess.run(adb+['shell','pidof',pkg],capture_output=True,text=True,timeout=30).stdout.strip()
def inventory(data):
 with tarfile.open(fileobj=io.BytesIO(data)) as tar:return {m.name:tar.extractfile(m).read() for m in tar.getmembers() if m.isfile()}
assert not shell('pm','list','packages',testpkg).strip(),'Preserve existing test package'
shell('am','force-stop',pkg)
rotation={k:shell('settings','get','system',k).strip() for k in ('accelerometer_rotation','user_rotation')}
(a.output/'rotation.json').write_text(json.dumps(rotation))
original=a.output/'original.apk';run('pull',shell('pm','path',pkg).strip().split('package:',1)[1],original)
(a.output/'original-apk-sha256.txt').write_text(hashlib.sha256(original.read_bytes()).hexdigest()+'\n')
backup=run('exec-out','run-as',pkg,'tar','-cf','-','files','shared_prefs',binary=True,timeout=120)
(a.output/'data.tar').write_bytes(backup)
(a.output/'tested-apk-sha256.txt').write_text(hashlib.sha256(a.apk.read_bytes()).hexdigest()+'\n')
start=shell("date '+%m-%d %H:%M:%S.000'").strip()
try:
 run('install','-r','-d',a.apk,timeout=180);run('install',a.test_apk,timeout=180)
 installed=run('exec-out','cat',shell('pm','path',pkg).strip().split('package:',1)[1],binary=True,timeout=120)
 assert hashlib.sha256(installed).digest()==hashlib.sha256(a.apk.read_bytes()).digest(),'Installed APK hash mismatch'
 (a.output/'installed-apk-sha256.txt').write_text(hashlib.sha256(installed).hexdigest()+'\n')
 for phase in a.phases.split(','):
  extra=('-e','seconds',str(a.background_seconds)) if phase=='background' else ()
  instrument(phase,extra)
  if phase.startswith('close'):
   for _ in range(50):
    if not pid():break
    time.sleep(0.2)
   left=pid();note(f'after {phase}: app process {"still running "+left if left else "gone"}')
   assert not left,'app process must end after close'
   wait=a.closed_seconds if phase=='close' else 60
   note(f'app closed; waiting {wait} s');time.sleep(wait)
 note('ALL TIME CONTINUITY PHASES PASS')
finally:
 try:(a.output/'logcat-NonpareilTime.txt').write_text(run('logcat','-d','-v','threadtime','-T',start,'-s','NonpareilTime:I','AndroidRuntime:E'))
 except Exception as ex:note('logcat capture failed: '+repr(ex))
 try:(a.output/'artifacts.tar').write_bytes(run('exec-out','run-as',pkg,'tar','-cf','-','cache/final-artifact','cache/time-gate',binary=True))
 except subprocess.CalledProcessError:pass
 shell('am','force-stop',pkg)
 if shell('pm','list','packages',testpkg).strip():run('uninstall',testpkg)
 run('install','-r','-d',original,timeout=180)
 shell('run-as',pkg,'rm','-rf','files','shared_prefs','cache/final-artifact','cache/time-gate')
 subprocess.run(adb+['shell',f'run-as {pkg} tar -xf -'],input=backup,check=True,timeout=120)
 for k,v in rotation.items():shell('settings','delete','system',k) if v=='null' else shell('settings','put','system',k,v)
 restored=run('exec-out','run-as',pkg,'tar','-cf','-','files','shared_prefs',binary=True,timeout=120)
 assert inventory(restored)==inventory(backup),'App data restoration mismatch'
 current=run('exec-out','cat',shell('pm','path',pkg).strip().split('package:',1)[1],binary=True,timeout=120)
 assert current==original.read_bytes(),'APK restoration mismatch'
 rot={k:shell('settings','get','system',k).strip() for k in rotation}
 assert rot==rotation,('rotation',rot,rotation)
 note('Original APK/data/rotation restored and byte-verified; app stopped.')
