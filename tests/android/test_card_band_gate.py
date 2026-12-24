#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run on an exclusively assigned emulator; restore APK, states, prefs, pacs, rotation."""
import argparse, subprocess, pathlib, json, io, tarfile, hashlib, shlex, fcntl, re
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True)
p.add_argument('--catalog-sides',type=int,default=488)
p.add_argument('--shots-apk',type=pathlib.Path,required=True)
p.add_argument('--shots',type=pathlib.Path,required=True)
p.add_argument('--apk',type=pathlib.Path,required=True)
p.add_argument('--test-apk',type=pathlib.Path,required=True)
p.add_argument('--output',type=pathlib.Path,required=True)
a=p.parse_args();assert a.apk.is_file() and a.test_apk.is_file(),'Build app/test APKs before device changes';a.output.mkdir(parents=True,exist_ok=True)
adb=['adb','-H','127.0.0.1','-P','5037','-s',a.serial];pkg='org.nonpareil.plus';testpkg='org.nonpareil.cardbandtests';shotpkg='org.nonpareil.cardbandshots'
lock = open('/tmp/np-android-rc-%s.lock' % a.serial, 'w')   # one run per emulator; the serial is the --serial argument
fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
def run(*args,binary=False):return subprocess.check_output(adb+list(map(str,args)),text=not binary,timeout=600 if 'instrument' in args else 60)
def shell(*args):return run('shell',*args)
def inventory(data):
 with tarfile.open(fileobj=io.BytesIO(data)) as tar:return {m.name:tar.extractfile(m).read() for m in tar.getmembers() if m.isfile()}
assert not shell('pm','list','packages',testpkg).strip(),'Preserve existing test package'
assert not shell('pm','list','packages',shotpkg).strip(),'Preserve existing screenshot package'
shell('am','force-stop',pkg)
rotation={k:shell('settings','get','system',k).strip() for k in ('accelerometer_rotation','user_rotation')}
(a.output/'rotation.json').write_text(json.dumps(rotation))
original=a.output/'original.apk';run('pull',shell('pm','path',pkg).strip().split('package:',1)[1],original)
# Full files/prefs backup also preserves calculator assets installed by previous tests.
backup=run('exec-out','run-as',pkg,'tar','-cf','-','files','shared_prefs',binary=True)
(a.output/'data.tar').write_bytes(backup)
(a.output/'tested-apk-sha256.txt').write_text(hashlib.sha256(a.apk.read_bytes()).hexdigest()+'\n')
external='/sdcard/Android/data/'+pkg
external_exists=subprocess.run(adb+['shell','test','-d',external]).returncode==0
external_backup=run('exec-out','tar','-cf','-','-C',external,'.',binary=True) if external_exists else None
if external_backup is not None:(a.output/'external.tar').write_bytes(external_backup)
def capture_tar(data,folder):
 folder.mkdir(parents=True,exist_ok=True)
 with tarfile.open(fileobj=io.BytesIO(data)) as tar:
  for member in tar:
   if member.isfile() and member.name.endswith('.png'):
    (folder/pathlib.Path(member.name).name).write_bytes(tar.extractfile(member).read())
try:
 run('install','-r','-d',a.apk);run('install',a.test_apk)
 installed=run('exec-out','cat',shell('pm','path',pkg).strip().split('package:',1)[1],binary=True)
 assert installed==a.apk.read_bytes(),'Installed APK mismatch'
 raster=shell('am','instrument','-w',testpkg+'/org.nonpareil.plus.CardBandTest')
 (a.output/'raster.txt').write_text(raster);print(raster,flush=True)
 external_after=run('exec-out','tar','-cf','-','-C',external,'.',binary=True)
 (a.output/'raster-evidence.tar').write_bytes(external_after)
 capture_tar(external_after,a.shots/'raster')
 shell('am','force-stop',pkg);run('uninstall',testpkg)
 command=['python3','tests/android/test_card_library.py','--serial',a.serial,'--apk',str(a.apk),
  '--hierarchy-jar','build/android-card-hierarchy.jar','--phase','display','--output',str(a.output/'accepted')]
 accepted=subprocess.run(command,timeout=1800)
 (a.output/'accepted-exit.txt').write_text(str(accepted.returncode)+'\n')
 run('install',a.shots_apk)
 shots=shell('am','instrument','-w',shotpkg+'/org.nonpareil.plus.CardBandShots')
 (a.output/'shots.txt').write_text(shots);print(shots,flush=True)
 data=run('exec-out','run-as',pkg,'tar','-cf','-','cache/card-band-live-shots',binary=True)
 (a.output/'live-shots.tar').write_bytes(data);capture_tar(data,a.shots)
 shell('run-as',pkg,'rm','-rf','cache/card-band-live-shots')
 (a.output/'summary.json').write_text(json.dumps({'raster_pass': 'PASS12 geometries/scales' in raster,
  'art_pass':'PASS-ART' in raster,
  'accepted_exit':accepted.returncode,'live_shots_pass':'PASS12 live' in shots,
  'apk_sha256':hashlib.sha256(a.apk.read_bytes()).hexdigest(),
  'test_apk_sha256':hashlib.sha256(a.test_apk.read_bytes()).hexdigest()},indent=2)+'\n')
 assert 'PASS12 geometries/scales' in raster and 'PASS-ART' in raster and accepted.returncode==0 and 'PASS12 live' in shots,'Card-band gate failure; see artifacts'

finally:
 (a.output/'logcat.txt').write_text(run('logcat','-d','-t','2000'))
 shell('am','force-stop',pkg)
 if shell('pm','list','packages',shotpkg).strip():run('uninstall',shotpkg)
 if shell('pm','list','packages',testpkg).strip():run('uninstall',testpkg)
 run('install','-r','-d',original)
 shell('run-as',pkg,'rm','-rf','files','shared_prefs')
 subprocess.run(adb+['shell',f'run-as {pkg} tar -xf -'],input=backup,check=True,timeout=60)
 for k,v in rotation.items():shell('settings','delete','system',k) if v=='null' else shell('settings','put','system',k,v)
 restored=run('exec-out','run-as',pkg,'tar','-cf','-','files','shared_prefs',binary=True)
 assert inventory(restored)==inventory(backup),'App data restoration mismatch'
 current=run('exec-out','cat',shell('pm','path',pkg).strip().split('package:',1)[1],binary=True)
 assert current==original.read_bytes(),'APK restoration mismatch'
 assert {k:shell('settings','get','system',k).strip() for k in rotation} == rotation, 'Rotation restoration mismatch'
 (a.output/'restoration.json').write_text(json.dumps({'apk_sha256':hashlib.sha256(current).hexdigest(),'restored_files':len(inventory(restored)),'file_bytes_identical':True,'rotation':rotation},indent=2)+'\n')
 shell('rm','-rf',external)
 if external_backup is not None:
  shell('mkdir','-p',external)
  subprocess.run(adb+['shell',f'tar -xf - -C {external}'],input=external_backup,check=True,timeout=60)
  assert inventory(run('exec-out','tar','-cf','-','-C',external,'.',binary=True))==inventory(external_backup),'External file restore mismatch'
 else:assert subprocess.run(adb+['shell','test','-e',external]).returncode!=0,'External directory not removed'
 (a.output/'external-restoration.json').write_text(json.dumps({'existed_before':external_exists,'restored_exactly':True})+'\n')
 print('Original APK/data/rotation/external files restored and byte-verified; app stopped.',flush=True)
