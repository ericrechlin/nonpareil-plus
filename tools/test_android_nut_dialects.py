#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Actual Android spinner dialect acceptance; same stock words, paused fixed PCs.
Uses --serial, --hierarchy-jar, --output from the shared UI harness prelude.
Only test setup modifies saved PC/decoder state; ROM bytes remain untouched.
Original model states, preferences and rotation are restored in finally.
"""
from pathlib import Path
# Reuse UI geometry/ADB helpers without executing the pairs test's test body.
helper=Path(__file__).with_name('test_android_pairs.py').read_text()
assert '\ntoken=uuid' in helper
exec(compile(helper.split('\ntoken=uuid',1)[0],str(Path(__file__).with_name('test_android_pairs.py')),'exec'))
from nut_dialect_fixtures import CASES,LABELS,validate_rom,position_state,check_listing
original={};rotation={};token=uuid.uuid4().hex[:8];records=[]
for name in ('accelerometer_rotation','user_rotation'):rotation[name]=shell('settings','get','system',name).strip()
shell('am','force-stop',pkg)
for directory in ('files','shared_prefs'):
 for name in shell('run-as',pkg,'ls',directory).splitlines():
  if (directory=='files' and name.endswith('.nst')) or directory=='shared_prefs':original[directory+'/'+name]=read_file(directory+'/'+name)
with zipfile.ZipFile(a.output/('original-'+token+'.zip'),'w') as z:
 for path,data in original.items():z.writestr(path,data)
 z.writestr('rotation.json',json.dumps(rotation))
try:
 apk=shell('pm','path',pkg).strip().split('package:',1)[1];print('APK SHA256',shell('sha256sum',apk).split()[0],flush=True)
 hierarchy_remote='/data/local/tmp/np-nut-'+token+'.jar';hierarchy_file='/data/local/tmp/local/tmp/np-nut-'+token+'.xml'
 shell('mkdir','-p','/data/local/tmp/local/tmp');run('push',a.hierarchy_jar,hierarchy_remote)
 for model in CASES:shell('run-as',pkg,'rm','-f','files/'+model+'.nst')
 prefs=ET.fromstring(original.get('shared_prefs/MainActivity.xml',b'<map/>'))
 for node in list(prefs):
  if node.get('name') in ('model','skin/41cv','skin/16c'):prefs.remove(node)
 ET.SubElement(prefs,'string',name='model').text='41cv'
 write_file('shared_prefs/MainActivity.xml',ET.tostring(prefs))
 shell('settings','put','system','accelerometer_rotation','0');shell('settings','put','system','user_rotation','1')
 shell('am','start','-W','-n',pkg+'/.MainActivity');app_started=True;wait_ready()
 for model,cases in CASES.items():
  choose(model);menu('Pause / Resume');menu('Show debugger');assert find('Run') is not None
  validate_rom(root/'android/app/src/main/assets/calculators'/model/(model+'.ncd'),model)
  menu('Save state');baseline=read_file('files/'+model+'.nst').decode()
  for address,word in cases:
   assert find('Run') is not None,'Must remain paused before fixture restore'
   write_file('files/'+model+'.nst',position_state(baseline,address).encode())
   menu('Restore state');time.sleep(.3);cache=None
   for dialect in [1,2,3,0]:
    assert find('Run') is not None,'Fixture must never execute'
    click('Disassembly dialect');click(LABELS[dialect]);time.sleep(.3);cache=None
    text='\n'.join(n.get('text','') for n in nodes())
    row=check_listing(text,model,address,word,dialect)
    records.append([model,address,word,dialect,row]);print('PASS',model,dialect,row,flush=True)
    (a.output/f'{model}-{address:04x}-{dialect}.txt').write_text(text)
    shot(f'{model}-{address:04x}-{dialect}')
  # Never resume a forced PC. Model replacement closes the paused fixture.
 print('PASS actual Android spinner selections:',len(records),flush=True)
 (a.output/'rows.json').write_text(json.dumps(records,indent=2))
except Exception:
 try:shot('failure')
 except Exception:pass
 raise
finally:
 shell('am','force-stop',pkg)
 for path,data in original.items():write_file(path,data)
 for model in CASES:
  if 'files/'+model+'.nst' not in original:shell('run-as',pkg,'rm','-f','files/'+model+'.nst')
 for name,value in rotation.items():
  if value=='null':shell('settings','delete','system',name)
  else:shell('settings','put','system',name,value)
 if hierarchy_remote:shell('rm','-f',hierarchy_remote,hierarchy_file)
 print('Original states/preferences/rotation restored; app stopped.',flush=True)
