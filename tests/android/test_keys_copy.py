#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Android keyboard/Copy LCD gate on an exclusively assigned emulator.

Clipboard use is confined to the emulator (headless, -no-window); the test
restores the emulator's prior clip. As evidence that the host desktop
clipboard is untouched, the Windows clipboard sequence number (no contents) is
read before and after and must be unchanged. Backs up and byte-restores the
installed APK, files (states, calculators, pacs), shared_prefs and rotation.
"""
import argparse, subprocess, pathlib, json, io, tarfile, hashlib, signal, shutil
def interrupted(signum, frame):
 raise RuntimeError("Runner interrupted by signal %d" % signum)
signal.signal(signal.SIGTERM, interrupted)
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True)
p.add_argument('--apk',type=pathlib.Path,required=True)
p.add_argument('--test-apk',type=pathlib.Path,required=True)
p.add_argument('--output',type=pathlib.Path,required=True)
a=p.parse_args();assert a.apk.is_file() and a.test_apk.is_file(),'Build app/test APKs before device changes';a.output.mkdir(parents=True,exist_ok=True)
adb=['adb','-H','127.0.0.1','-P','5037','-s',a.serial];pkg='org.nonpareil.plus';testpkg='org.nonpareil.keystests'
def run(*args,binary=False,timeout=60):return subprocess.check_output(adb+list(map(str,args)),text=not binary,timeout=timeout)
def shell(*args):return run('shell',*args)
PS="Add-Type -Namespace NP -Name Clip -MemberDefinition '[DllImport(\"user32.dll\")] public static extern uint GetClipboardSequenceNumber();';[NP.Clip]::GetClipboardSequenceNumber()"
def desktop_sequence():
 exe=shutil.which('powershell.exe')
 if not exe:return None
 return subprocess.run([exe,'-NoProfile','-NonInteractive','-Command',PS],capture_output=True,text=True,timeout=60).stdout.strip()
def inventory(data):
 with tarfile.open(fileobj=io.BytesIO(data)) as tar:return {m.name:tar.extractfile(m).read() for m in tar.getmembers() if m.isfile()}
seq_before=desktop_sequence();(a.output/'desktop-clipboard-sequence-before.txt').write_text(str(seq_before)+'\n')
assert not shell('pm','list','packages',testpkg).strip(),'Preserve existing test package'
shell('am','force-stop',pkg)
rotation={k:shell('settings','get','system',k).strip() for k in ('accelerometer_rotation','user_rotation')}
(a.output/'rotation.json').write_text(json.dumps(rotation))
original=a.output/'original.apk';run('pull',shell('pm','path',pkg).strip().split('package:',1)[1],original)
(a.output/'original-apk-sha256.txt').write_text(hashlib.sha256(original.read_bytes()).hexdigest()+'\n')
backup=run('exec-out','run-as',pkg,'tar','-cf','-','files','shared_prefs',binary=True,timeout=120)
(a.output/'data.tar').write_bytes(backup)
(a.output/'tested-apk-sha256.txt').write_text(hashlib.sha256(a.apk.read_bytes()).hexdigest()+'\n')
try:
 run('install','-r','-d',a.apk,timeout=180);run('install',a.test_apk,timeout=180)
 installed=run('exec-out','cat',shell('pm','path',pkg).strip().split('package:',1)[1],binary=True,timeout=120)
 assert hashlib.sha256(installed).digest()==hashlib.sha256(a.apk.read_bytes()).digest(),'Installed APK hash mismatch'
 (a.output/'installed-apk-sha256.txt').write_text(hashlib.sha256(installed).hexdigest()+'\n')
 live=a.output/'instrumentation.txt'
 with live.open('w') as out:
  code=subprocess.run(adb+['shell','am','instrument','-w',testpkg+'/org.nonpareil.plus.KeysCopyGateTest'],stdout=out,stderr=subprocess.STDOUT,timeout=600).returncode
 text=live.read_text();print(text,flush=True)
 assert code==0 and 'KEYS COPY GATE PASS' in text and 'emulator clipboard restored' in text,'gate failed'
finally:
 try:(a.output/'artifacts.tar').write_bytes(run('exec-out','run-as',pkg,'tar','-cf','-','cache/final-artifact',binary=True))
 except subprocess.CalledProcessError:pass
 shell('am','force-stop',pkg)
 if shell('pm','list','packages',testpkg).strip():run('uninstall',testpkg)
 run('install','-r','-d',original,timeout=180)
 shell('run-as',pkg,'rm','-rf','files','shared_prefs','cache/final-artifact')
 subprocess.run(adb+['shell',f'run-as {pkg} tar -xf -'],input=backup,check=True,timeout=120)
 for k,v in rotation.items():shell('settings','delete','system',k) if v=='null' else shell('settings','put','system',k,v)
 restored=run('exec-out','run-as',pkg,'tar','-cf','-','files','shared_prefs',binary=True,timeout=120)
 assert inventory(restored)==inventory(backup),'App data restoration mismatch'
 current=run('exec-out','cat',shell('pm','path',pkg).strip().split('package:',1)[1],binary=True,timeout=120)
 assert current==original.read_bytes(),'APK restoration mismatch'
 assert {k:shell('settings','get','system',k).strip() for k in rotation}==rotation,'rotation'
 seq_after=desktop_sequence();(a.output/'desktop-clipboard-sequence-after.txt').write_text(str(seq_after)+'\n')
 print(f'Desktop clipboard sequence before={seq_before} after={seq_after}',flush=True)
 assert seq_before==seq_after,'Desktop clipboard sequence changed'
 print('Original APK/data/rotation restored and byte-verified; app stopped.',flush=True)
