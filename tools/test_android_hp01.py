#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in installed-APK HP-01 acceptance; actual taps and native saved registers.
Requires exclusive serial ownership. Restores original snapshots/preferences and
rotation; never builds/installs an APK or claims physical-speaker verification.
"""
import argparse,ast,io,json,re,shlex,subprocess,tarfile,time,uuid,zipfile
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True);p.add_argument('--output',type=Path,required=True)
p.add_argument('--hierarchy-jar',type=Path)
p.add_argument('--start-at',choices=['all','lifecycle','inspector'],default='all')
a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
root=Path(__file__).resolve().parents[1];pkg='org.nonpareil.plus'
adb=['adb','-H','127.0.0.1','-P','5037','-s',a.serial]
cache=None;hierarchy_remote=None;hierarchy_file='/sdcard/np-hp01-ui.xml'
asset_cache=set();app_started=False;asset_baseline=None;rotation_times=[]
helpers={'run','shell','nodes','bounds','tap','find','click','scroll','choose','shot','Skin','read_file','exists','write_file','pref','pref_value','pull_skin','skin','wait_ready','rotate','message_text'}
source=ast.parse((root/'tools/test_android_layouts.py').read_text())
selected=[n for n in source.body if isinstance(n,(ast.FunctionDef,ast.ClassDef)) and n.name in helpers]
assert {n.name for n in selected}==helpers
exec(compile(ast.Module(body=selected,type_ignores=[]),'layout-helpers','exec'),globals())
# The 0.14 chrome: menu, inspector, drawer header, face geometry.
exec(compile((root/'tools/android_chrome.py').read_text(),'android_chrome','exec'),globals())
# The Android skin menu changed after this harness was written (1082102e):
# the stock pair is "Auto (Horizontal / Vertical; follows rotation)", the
# stock skin alone "Natural (<orientation>)", and the paired stock layout is
# reached with Auto in the other orientation. Map this harness's labels onto
# that menu; the checks themselves are unchanged.
# Since 0.16 Auto is the adaptive face; the stock pair (the old Auto) is
# "Stock pair (Horizontal / Vertical; follows rotation)".
CURRENT_SKIN_LABELS={'Natural (stock skin)':'Natural (','Auto (follow rotation)':'Stock pair (',
                     'landscape':'Stock pair (','portrait':'Stock pair ('}
def skin(label):
 global cache
 menu('Select skin');time.sleep(.5);cache=None
 prefix=CURRENT_SKIN_LABELS.get(label)
 if prefix is None:click(label)
 else:
  n=next((n for n in nodes() if n.get('text','').startswith(prefix)),None)
  assert n is not None,'Missing skin entry '+prefix
  x,y,r,b=bounds(n);tap((x+r)/2,(y+b)/2)
 time.sleep(1)
keys={'0':15,'1':14,'2':12,'3':11,'4':9,'5':7,'6':6,'7':4,'8':3,'9':1,'+':31,'=':25,':':55,'^':36,'p':59,'c':57,'t':51,'a':38,'s':60,'r':62}
def sequence(s,text):
 for k in text:s.press(keys[k])
def save(name):
 menu('Save state');data=read_file('files/01.nst');(a.output/(name+'.xml')).write_bytes(data)
 return ET.fromstring(data)
def reg(state,name):return int(next(n.get('data') for n in state.iter('reg') if n.get('name')==name),16)
def bcd(v):
 result=0;scale=1
 while v:result+=(v&15)*scale;scale*=10;v>>=4
 return result
def seconds(state,name):
 v=reg(state,name);return bcd((v>>16)&255)*3600+bcd((v>>8)&255)*60+bcd(v&255)
def sw(state):
 v=reg(state,'sw');return bcd((v>>24)&255)*360000+bcd((v>>16)&255)*6000+bcd((v>>8)&255)*100+bcd(v&255)
def five(s,name):
 sequence(s,'cc2+3=');state=save(name)
 assert (reg(state,'dsp')>>12)==0xf5affffff,hex(reg(state,'dsp'))
 shot(name);return state
def inspect(name):
 text=inspector_text();(a.output/(name+'.txt')).write_text(text);shot(name)
 assert '[CPU Cricket]' in text and 'stack[1]' in text and 'sw[0]' in text,text
 if a.start_at=='inspector':assert '[Disassembly]' in text and '=> 0x' in text,text
 leave_inspector()
token=uuid.uuid4().hex[:10];original={};rotation={};before_prefs=set()
for name in ('accelerometer_rotation','user_rotation'):rotation[name]=shell('settings','get','system',name).strip()
shell('am','force-stop',pkg)
for directory in ('files','shared_prefs'):
 for name in shell('run-as',pkg,'ls',directory).splitlines():
  if directory=='shared_prefs':before_prefs.add(name)
  if directory=='shared_prefs' or name.endswith('.nst'):
   path=directory+'/'+name;original[path]=read_file(path)
with zipfile.ZipFile(a.output/('original-'+token+'.zip'),'w') as z:
 for path,data in original.items():z.writestr(path,data)
 z.writestr('rotation.json',json.dumps(rotation))
try:
 if a.hierarchy_jar:
  hierarchy_remote='/data/local/tmp/np-hp01-'+token+'.jar'
  hierarchy_file='/data/local/tmp/local/tmp/np-hp01-'+token+'.xml'
  shell('mkdir','-p','/data/local/tmp/local/tmp');run('push',a.hierarchy_jar,hierarchy_remote)
 shell('run-as',pkg,'rm','-f','files/01.nst')
 rotate(False,'initial-portrait')
 shell('am','start','-W','-n',pkg+'/.MainActivity');app_started=True;wait_ready()
 choose('01');skin('Natural (stock skin)');s=Skin('01')
 if a.start_at=='all':
  five(s,'arithmetic-five');print('PASS actual taps 2+3=5, DSP register',flush=True)
  sequence(s,'cc4:15p^t');state=save('time-set')
  assert 16*3600+15*60<=seconds(state,'cl')<16*3600+16*60,seconds(state,'cl')
  print('PASS time-setting 4:15 PM via CL register',flush=True)
  sequence(s,'srs');first=save('stopwatch-running');assert reg(first,'sw_started')
  time.sleep(2);second=save('stopwatch-advanced');assert sw(second)>=sw(first)+200,(sw(first),sw(second))
  sequence(s,'s');first=save('stopwatch-stopped');assert not reg(first,'sw_started')
  second=save('stopwatch-stable');assert sw(first)==sw(second)
  print('PASS stopwatch start/advance/stop via SW registers',flush=True)
  sequence(s,'cc::30^s');preset=save('countdown-preset');assert sw(preset)==3000 and reg(preset,'sw_decrement') and not reg(preset,'sw_started')
  sequence(s,'s');running=save('countdown-running');assert reg(running,'sw_started') and reg(running,'sw_decrement')
  count=reg(running,'beep_count');remaining=sw(running)/100
  assert 0<remaining<30,remaining
  time.sleep(min(remaining+2,35));expired=save('countdown-expired')
  assert reg(expired,'beep_count')==count+1 and not reg(expired,'sw_decrement') and reg(expired,'sw_started')
  sequence(s,'s');print('PASS timer expires once and counts upward',flush=True)
  # Relative alarm uses the final A as origin. Forty-five seconds leaves time for
  # UI/save tooling; the native firmware suite covers exact boundary timing.
  sequence(s,'t+::45^a');armed=save('alarm-armed');assert reg(armed,'alarm_active')
  remain=(seconds(armed,'al')-seconds(armed,'cl'))%86400
  assert 0<remain<=45,remain
  count=reg(armed,'beep_count');print('Alarm armed; seconds remaining',remain,flush=True)
  time.sleep(min(remain+2,47));fired=save('alarm-fired')
  assert not reg(fired,'alarm_active') and reg(fired,'beep_count')==count+1
  print('PASS relative alarm trigger and automatic disarm',flush=True)
 five(s,'before-rotation');inspect('debugger-stock')
 menu('Show debugger');assert find('Pause') is not None
 text=message_text();(a.output/'debugger-page.txt').write_text(text)
 assert '[DISASSEMBLY]' in text and '=> 0x' in text,text
 shot('debugger-page')
 click('Pause');assert find('Run') is not None
 if a.start_at=='inspector':
  click('Step');assert find('Run') is not None
  click('Run');assert find('Pause') is not None
  shot('final-debugger-controls')
  print('PASS final inspector registers+listing and debugger controls',flush=True)
 else:
  skin('portrait');rotate(True,'landscape-paused');assert find('Run') is not None
  click('Step');assert find('Run') is not None
  click('Run');menu('Show calculator');s=Skin('01');five(s,'portrait-skin-landscape-five')
  skin('Auto (follow rotation)');rotate(False,'portrait-auto');expect_calculator('01','portrait');s=Skin('01')
  five(s,'portrait-auto-five');inspect('debugger-portrait')
  # Lifecycle: use visible atomic snapshot before forcing the process down.
  sequence(s,'srs');before=save('before-restart');assert reg(before,'sw_started')
  shell('input','keyevent','HOME');time.sleep(2)
  saved=ET.fromstring(read_file('files/01.nst'));assert reg(saved,'sw_started')
  shell('am','force-stop',pkg);time.sleep(2);shell('am','start','-W','-n',pkg+'/.MainActivity');wait_ready()
  after=save('after-restart');assert reg(after,'sw_started') and sw(after)>sw(before),(sw(before),sw(after))
  print('PASS orientation, debugger pause/step/run and running-watch restart',flush=True)
 print('PASS HP01 Android '+a.start_at+' phase; physical speaker audibility not asserted.',flush=True)
except BaseException:
 try:shot('FAILURE');(a.output/'failure-ui.txt').write_text(str([n.attrib for n in cache]) if cache is not None else 'No hierarchy')
 except Exception:pass
 raise
finally:
 shell('am','force-stop',pkg)
 for path,data in original.items():write_file(path,data)
 for name in shell('run-as',pkg,'ls','files').splitlines():
  if name.endswith('.nst') and 'files/'+name not in original:shell('run-as',pkg,'rm','-f','files/'+name)
 for name in set(shell('run-as',pkg,'ls','shared_prefs').splitlines())-before_prefs:shell('run-as',pkg,'rm','-f','shared_prefs/'+name)
 for name,value in rotation.items():
  if value=='null':shell('settings','delete','system',name)
  else:shell('settings','put','system',name,value)
 if hierarchy_remote:shell('rm','-f',hierarchy_remote,hierarchy_file)
 print('Restored original states/preferences/rotation; app stopped.',flush=True)
