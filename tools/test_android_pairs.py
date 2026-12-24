#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in real Android orientation-pair/keypad/capability acceptance.
Install the matching APK first. Requires exclusive emulator UI ownership,
adb, Pillow, and the FastDump helper built by build_android_hierarchy.py.
Backs up states/preferences/rotation and restores them in finally. Numeric
results come from native inspector values, never screenshot OCR.
"""
import argparse, io, json, re, subprocess, time, zipfile, uuid, shlex, tarfile
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True)
p.add_argument('--hierarchy-jar',type=Path,required=True,help='Optional compiled org.nonpareil.test.FastDump UiAutomator helper')
p.add_argument('--output',type=Path,default=Path('build/android-pairs-ui'))
a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
pkg='org.nonpareil.plus';root=Path(__file__).resolve().parents[1]
adb=['adb','-H','127.0.0.1','-P','5037','-s',a.serial]
def run(*args,binary=False):
 started=time.monotonic()
 try:return subprocess.check_output(adb+list(map(str,args)),text=not binary,timeout=50)
 finally:
  with (a.output/'adb-timings.jsonl').open('a') as log:
   log.write(json.dumps({'args':list(map(str,args)),'seconds':time.monotonic()-started})+'\n')
cache=None
hierarchy_remote=None
hierarchy_file='/sdcard/np-layout-ui.xml'
def shell(*args):
 global cache
 if args and args[0] in ('input','am'):cache=None
 return run('shell',*args)
def nodes():
 global cache
 if cache is not None:return cache
 for attempt in range(2):
  try:
   # A failed dump can leave an old hierarchy behind; never consume that file.
   shell('rm','-f',hierarchy_file)
   if hierarchy_remote:
    shell('uiautomator','runtest',hierarchy_remote,'/system/framework/android.test.base.jar','-c','org.nonpareil.test.FastDump#testDump','-e','output',Path(hierarchy_file).name)
   else:shell('uiautomator','dump',hierarchy_file)
   cache=list(ET.fromstring(shell('cat',hierarchy_file)).iter('node'));return cache
  except (subprocess.SubprocessError,ET.ParseError):
   if attempt==1:raise
   time.sleep(1)
def bounds(n):return list(map(int,re.findall(r'\d+',n.get('bounds',''))))
def tap(x,y):shell('input','tap',round(x),round(y));time.sleep(.35)
def find(label):return next((n for n in nodes() if n.get('text','').casefold()==label.casefold() or n.get('content-desc','').casefold()==label.casefold()),None)
def click(label):
 n=find(label);assert n is not None, 'Missing '+label
 x,y,r,b=bounds(n);tap((x+r)/2,(y+b)/2)
def scroll(up=False):
 ns=nodes();n=next(n for n in ns if n.get('scrollable')=='true');x,y,r,b=bounds(n)
 # Half the list per swipe, slowly: an edge-to-edge 300 ms swipe flings
 # the 39-model calculator list past its target (seen: 35 never shown).
 shell('input','swipe',(x+r)//2,int(y+(b-y)*(.25 if up else .75)),(x+r)//2,int(y+(b-y)*(.75 if up else .25)),800);time.sleep(.3)
def choose(model):
 menu('Choose calculator…')
 for _ in range(15):
  if find(model) is not None:click(model);time.sleep(1);stock_pair();return  # Auto is the adaptive face
  visible=[n.get('text') for n in nodes() if re.fullmatch(r'[0-9]+[a-z]*(?:-[a-z0-9]+)?',n.get('text',''))]
  scroll(bool(visible and model<min(visible)))
 raise AssertionError('Calculator absent '+model)
def shot(name):
 data=run('exec-out','screencap','-p',binary=True);(a.output/(name+'.png')).write_bytes(data)
 return Image.open(io.BytesIO(data)).convert('RGB')
# The 0.14 chrome: menu, inspector, drawer header, face geometry.
exec(compile((root/'tools/android_chrome.py').read_text(),'android_chrome','exec'),globals())
class Skin:
 def __init__(self,model):
  self.model=model;self.dir=pull_skin(model)
  self.text=re.sub(r'#.*','',(self.dir/(model+'.kml')).read_text())
  image=re.search(r'global\s+.*?\bimage\s+"([^"]+)"',self.text,re.S).group(1)
  self.w,self.h=Image.open(self.dir/image).size
  # No action bar since 0.14: android_chrome.face_geometry places the face.
  ns=nodes();width,height=shot(self.dir.name+'-front').size
  dump=shell('dumpsys','window','windows')
  m=re.search(r'type=navigationBars.*?insetsSize=Insets\{left=(\d+), top=(\d+), right=(\d+), bottom=(\d+)\}',dump)
  assert m,'Cannot derive navigation insets';left,_,right,bottom=map(int,m.groups())
  status=re.search(r'type=statusBars.*?insetsSize=Insets\{left=\d+, top=(\d+)',dump)
  assert status,'Cannot derive status inset'
  self.scale,self.left,self.top=face_geometry(ns,width,height,left,right,bottom,int(status.group(1)),self.w,self.h)
  self.buttons={int(k):(file,int(x),int(y)) for k,file,x,y in re.findall(r'button\s+(-?\d+)\s+image\s+"([^"]+)"\s+offset\s+(\d+)\s+(\d+)',self.text)}
  self.scans={int(k):int(v) for k,v in re.findall(r'scancode\s+(\d+)\s+map\s+0\s+(-?\d+)',self.text)}
  names={'Return':65293,'BackSpace':65288,'plus':43,'minus':45,'asterisk':42,'slash':47,'period':46}
  for k,v in re.findall(r'scancode\s+"([^"]+)"\s+map\s+0\s+(-?\d+)',self.text):
   code=ord(k) if len(k)==1 else names.get(k)
   if code is not None:self.scans[code]=int(v)
  self.switches={}
  for n,body in re.findall(r'switch\s+(\d+)\s+(.*?)(?=\nswitch|\nbutton|\nscancode)',self.text,re.S):
   off=re.search(r'offset\s+(\d+)\s+(\d+)',body);image=re.search(r'image\s+"([^"]+)"',body)
   if off and image:self.switches[int(n)]=(image.group(1),*map(int,off.groups()))
  print('TRANSFORM',model,self.w,self.h,self.left,self.top,self.scale,flush=True)
 def region(self,item):
  file,x,y=item;w,h=Image.open(self.dir/file).size
  return self.left+x*self.scale,self.top+y*self.scale,w*self.scale,h*self.scale
 def press(self,key):
  x,y,w,h=self.region(self.buttons[key])
  assert 0<=x and 0<=y and w>0 and h>0,'Key outside rendered skin'
  tap(x+w/2,y+h/2)
 def host(self,key):
  code=ord(key) if isinstance(key,str) else {13:65293,8:65288}.get(key,key)
  self.press(self.scans[code])
 def switch(self,n):
  x,y,w,h=self.region(self.switches[n]);tap(x+w/2,y+h/2)

def read_file(path):
 return run('exec-out','run-as',pkg,'cat',path,binary=True)
def exists(path):
 return shell('run-as',pkg,'sh','-c',shlex.quote('test -e '+shlex.quote(path)+' && echo yes || true')).strip()=='yes'
def write_file(path,data):
 subprocess.run(adb+['shell',f"run-as {pkg} sh -c {shlex.quote('cat > '+shlex.quote(path))}"],input=data,check=True,timeout=30)
def pref():
 return ET.fromstring(read_file('shared_prefs/MainActivity.xml'))
def pref_value(name):
 return next((n.get('value',n.text) for n in pref() if n.get('name')==name),None)
asset_cache=set()
def pull_skin(model):
 stored=pref_value('skin/'+model) or 'auto'
 horizontal=shot('geometry-'+model).width>shot('geometry-'+model).height
 direction='horizontal' if horizontal else 'vertical'
 # Auto is the adaptive face; the stock pair (the old Auto) is "stock".
 if stored=='auto':label='adaptive'
 elif stored=='natural':label='natural'
 elif stored=='stock' or stored in ('portrait','landscape','horizontal','vertical'):
  candidate='landscape' if horizontal else 'portrait'
  label=candidate if exists('files/faceplates/'+model+'-'+candidate+'/'+model+'.kml') else 'natural'
 else:
  family=re.sub(r'-(horizontal|vertical|landscape|portrait)$','',stored)
  label=next((family+'-'+suffix for suffix in (direction,'landscape' if horizontal else 'portrait') if exists('files/skins/'+model+'-'+family+'-'+suffix+'/'+model+'.kml')),stored)
 base='files/faceplates/'+model if label=='natural' else 'files/faceplates/'+model+'-'+label
 if exists('files/skins/'+model+'-'+label+'/'+model+'.kml'):base='files/skins/'+model+'-'+label
 local=a.output/'assets'/(model+'-'+label);local.mkdir(parents=True,exist_ok=True)
 if base not in asset_cache:
  data=run('exec-out','run-as',pkg,'tar','-cf','-','-C',base,'.',binary=True)
  with tarfile.open(fileobj=io.BytesIO(data)) as bundle:
   for entry in bundle:
    filename=entry.name.removeprefix('./')
    if entry.isfile() and '/' not in filename and filename.endswith(('.kml','.png')):(local/filename).write_bytes(bundle.extractfile(entry).read())
  asset_cache.add(base)
 return local
def numeric(model,want,name):
 text=inspector_text()
 (a.output/(name+'.txt')).write_text(text);shot(name)
 match=re.search(r'^\s*X\s+([+-]?[0-9]+(?:\.[0-9]*)?(?:[eE][+-]?[0-9]+)?)\s+\(register 0x00[34]\)',text,re.M)
 if not match:match=re.search(r'\bX\s+"([0-9 .+-]+)"\s+\(display, rounded\)',text)
 assert match, 'No decoded native X: '+text
 assert float(match.group(1).replace(' ',''))==want,(model,want,match.group(1))
 leave_inspector()
def power_on(model):
 text=inspector_text()
 (a.output/(model+'-power-before.txt')).write_text(text)
 enabled=re.findall(r'\benable\[0\]\s*=\s*(0|1)\b',text)
 assert enabled,'Cannot query native display enable'
 leave_inspector();s=Skin(model)
 if enabled[-1]=='0':s.press(41 if model=='15c' else 1)
 s.host(8)
def skin(label):
 menu('Select skin');click(label);time.sleep(1)
app_started=False
asset_baseline=None
rotation_times=[]
def wait_ready():
 global cache
 deadline=time.monotonic()+75
 while time.monotonic()<deadline:
  cache=None
  try:
   ns=nodes()
   if any('Cannot restore state' in n.get('text','') for n in ns):return
   # No title bar since 0.14: the overlaid menu button ("Menu") exists
   # once a calculator view is built with a native handle.
   if any(n.get('package')==pkg and n.get('content-desc')=='Menu' for n in ns) and not any('Preparing calculators' in n.get('text','') for n in ns):return
   if any('Preparing calculators' in n.get('text','') for n in ns):shot('preparing-calculators')
  except (subprocess.SubprocessError,ET.ParseError):pass
  time.sleep(.5)
 raise AssertionError('Calculator Activity did not become ready')
def asset_metadata():
 return {'stamp':pref_value('assets/update'),'mtimes':shell('run-as',pkg,'stat','-c','%Y',
   'files/faceplates/15c/15c.kml','files/faceplates/41cv/41cv.kml').splitlines()}
def rotate(landscape,name):
 global cache
 started=time.monotonic()
 shell('settings','put','system','accelerometer_rotation','0')
 shell('settings','put','system','user_rotation','1' if landscape else '0')
 for _ in range(15):
  time.sleep(.5);cache=None;w,h=shot(name).size
  if (w>h)==landscape:
   if app_started:
    wait_ready();shot(name)
    if asset_baseline is not None:assert asset_metadata()==asset_baseline,'Rotation recopied warmed packaged assets'
    rotation_times.append({'case':name,'seconds':time.monotonic()-started})
    (a.output/'rotation-times.json').write_text(json.dumps(rotation_times,indent=2))
   return
 raise AssertionError('Activity did not rotate: '+name)
def arithmetic(model,name):
 s=Skin(model)
 if 65288 in s.scans:s.host(8)
 for key in ('2',13,'3','+'):s.host(key)
 numeric(model,5,name)

def saf_zip(path):
 menu('Install calculator or skin…');time.sleep(1)
 if find(path.name) is None:
  for label in ('Show roots','Open navigation drawer'):
   if find(label) is not None:click(label);break
  click('Downloads')
 for _ in range(15):
  if find(path.name) is not None:click(path.name);break
  scroll()
 else:raise AssertionError('SAF file missing '+path.name)
 time.sleep(1)

token=uuid.uuid4().hex[:8];family='pair'+token;single='solo'+token
original={};rotation={};own_paths=[];downloads=[];models=['35','41cv','15c','65','97','01','21']
for name in ('accelerometer_rotation','user_rotation'):rotation[name]=shell('settings','get','system',name).strip()
apk_path=shell('pm','path',pkg).strip().split('package:',1)[1]
apk_hash=shell('sha256sum',apk_path).split()[0]
print('Installed APK SHA256',apk_hash,flush=True)
(a.output/'apk-sha256.txt').write_text(apk_hash+'\n')
shell('am','force-stop',pkg)
for directory in ('files','shared_prefs'):
 for name in shell('run-as',pkg,'ls',directory).splitlines():
  if (directory=='files' and name.endswith('.nst')) or directory=='shared_prefs':original[directory+'/'+name]=read_file(directory+'/'+name)
archive_cache='cache/install-bundle.zip'
old_archive=read_file(archive_cache) if exists(archive_cache) else None
with zipfile.ZipFile(a.output/('original-'+token+'.zip'),'w') as z:
 for path,data in original.items():z.writestr(path,data)
 z.writestr('rotation.json',json.dumps(rotation))
try:
 hierarchy_remote='/data/local/tmp/np-pairs-'+token+'.jar';hierarchy_file='/data/local/tmp/local/tmp/np-pairs-'+token+'.xml'
 shell('mkdir','-p','/data/local/tmp/local/tmp');run('push',a.hierarchy_jar,hierarchy_remote)
 for model in models:shell('run-as',pkg,'rm','-f','files/'+model+'.nst')
 preferences=ET.fromstring(original.get('shared_prefs/MainActivity.xml',b'<map/>'))
 for node in list(preferences):
  if node.get('name','').startswith('skin/') or node.get('name')=='model':preferences.remove(node)
 ET.SubElement(preferences,'string',name='model').text='35'
 write_file('shared_prefs/MainActivity.xml',ET.tostring(preferences))
 shell('am','start','-W','-n',pkg+'/.MainActivity');app_started=True;wait_ready()
 for model in ['35','41cv']:
  choose(model);rotate(True,model+'-horizontal');arithmetic(model,model+'-five-horizontal')
  rotate(False,model+'-vertical');numeric(model,5,model+'-five-after-rotation')
  rotate(True,model+'-horizontal-again');numeric(model,5,model+'-five-return')
  print('PASS',model,'actual keypad arithmetic and rotation retains5',flush=True)
 # Pause and pager survive both directions.
 menu('Pause / Resume');menu('Show debugger');assert find('Run') is not None
 rotate(False,'paused-debugger-portrait');assert find('Run') is not None and find('Step') is not None
 rotate(True,'paused-debugger-landscape');assert find('Run') is not None
 menu('Show calculator');menu('Pause / Resume')
 print('PASS pause/debugger page survives rotation',flush=True)
 # Real SAF installation of a declared family and an unpaired skin.
 choose('15c');power_on('15c');rotate(True,'15c-stock-source')
 stock=pull_skin('15c');rotate(False,'15c-variant-source');vertical=pull_skin('15c')
 for label,source in [(family+'-horizontal',stock),(family+'-vertical',vertical),(single,stock)]:
  archive=a.output/(label+'.zip')
  with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED) as z:
   for file in source.iterdir():
    if file.suffix=='.png':z.write(file,file.name)
   text=(source/'15c.kml').read_text();z.writestr('15c-'+label+'.kml',text)
  remote='/sdcard/Download/'+archive.name;run('push',archive,remote);downloads.append(remote)
  own_paths.append('files/skins/15c-'+label)
  saf_zip(archive);assert any('installed' in n.get('text','') for n in nodes());click('OK')
 skin(family+' (follows rotation)');arithmetic('15c','custom-pair-five')
 rotate(True,'custom-pair-horizontal');numeric('15c',5,'custom-pair-retains-five')
 rotate(False,'custom-pair-vertical');numeric('15c',5,'custom-pair-return-five')
 skin(single+' — Horizontal');time.sleep(2)
 assert shot('unpaired-horizontal').width>shot('unpaired-horizontal').height
 shell('settings','put','system','user_rotation','0');time.sleep(2)
 assert shot('unpaired-locked').width>shot('unpaired-locked').height
 numeric('15c',5,'unpaired-retains-five')
 print('PASS SAF custom family follows pair; unpaired locks Horizontal; live5 retained',flush=True)
 # Explicit Natural locks stock orientation.
 skin('Natural (Horizontal)');time.sleep(2)
 assert shot('natural-horizontal').width>shot('natural-horizontal').height
 menu('Emulation speed');click('Maximum');assert float(pref_value('speed'))==0
 menu('Emulation speed');click('1x (normal)')
 print('PASS Maximum selector and Natural orientation',flush=True)
 expected={'15c':(False,False,False),'41cv':(True,False,False),'65':(False,True,False),'97':(False,True,True),'01':(False,False,False),'21':(False,False,False)}
 for model,(hp41,card,printer) in expected.items():
  choose(model);entries=all_menu();(a.output/(model+'-menu.json')).write_text(json.dumps(sorted(entries),indent=2))
  # The HP-41 module loader is "HP-41 modules" since 0.14.
  assert ('HP-41 modules' in entries)==hp41,(model,entries)
  assert ('Insert card' in entries)==card,(model,entries)
  assert ('Printer paper' in entries)==printer,(model,entries)
  print('PASS capability menu',model,flush=True)
 print('ALL ANDROID ORIENTATION PAIR CHECKS PASS',flush=True)
except Exception:
 try:shot('failure')
 except Exception:pass
 raise
finally:
 shell('am','force-stop',pkg)
 for path,data in original.items():write_file(path,data)
 for model in models:
  if 'files/'+model+'.nst' not in original:shell('run-as',pkg,'rm','-f','files/'+model+'.nst')
 if old_archive is None:shell('run-as',pkg,'rm','-f',archive_cache)
 else:write_file(archive_cache,old_archive)
 for path in own_paths:shell('run-as',pkg,'rm','-rf',path)
 for path in downloads:shell('rm','-f',path)
 for name,value in rotation.items():
  if value=='null':shell('settings','delete','system',name)
  else:shell('settings','put','system',name,value)
 shell('rm','-f',hierarchy_remote,hierarchy_file)
 print('Restored original states/preferences/rotation; app stopped.',flush=True)
