#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in Android layout/skin acceptance using actual taps and native values.
Install the matching APK first; this script never builds or installs APKs.
Requires adb, Pillow, and exclusive ownership of the selected emulator UI.
Backs up app states/preferences and device rotation settings, restoring in finally.
Optional faster hierarchy helper (requires Android SDK + JDK):
  python3 tools/build_android_hierarchy.py --sdk ~/opt/np-android-sdk --output /tmp/fastdump.jar
  python3 tools/test_android_layouts.py --serial emulator-5580 --hierarchy-jar /tmp/fastdump.jar
Use --start-at continuity for the focused live-core skin transaction checks.
Numeric checks read native debugger output, never OCR; unsaved-state checks do
not invoke Save state or background the activity before changing the skin.
"""
import argparse, io, json, re, subprocess, time, zipfile, uuid, shlex, tarfile
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True)
p.add_argument('--hierarchy-jar',type=Path,help='Optional compiled org.nonpareil.test.FastDump UiAutomator helper')
p.add_argument('--output',type=Path,default=Path('build/android-layouts-ui'))
p.add_argument('--start-at',choices=['all','models','install','preparing','continuity','paper'],default='all',help='Resume remaining independent cases after a recorded earlier pass')
# 0.16 packaged set (tools/prepare_models.py): 39 models and 49 skin variants
# (portrait, landscape and adaptive faces, the HP-35 later face).
p.add_argument('--expected-models',type=int,default=39)
p.add_argument('--expected-variants',type=int,default=49)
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
 # Retry the dump: under host load one can be taken mid-transition with no
 # scrollable node (tests/android/test_card_library.py scrollable()).
 global cache
 for attempt in range(4):
  n=next((n for n in nodes() if n.get('scrollable')=='true'),None)
  if n is not None:break
  time.sleep(1);cache=None
 else:
  shot('scroll-failure');raise AssertionError('No scrollable view in 4 hierarchy dumps; visible text: '+str([n.get('text') for n in nodes() if n.get('text')]))
 x,y,r,b=bounds(n)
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
# The 0.14 chrome: menu, inspector, drawer header and face geometry.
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
  # Faces may give a key its rectangle (size/offset) instead of an image.
  for key,body in re.findall(r'button\s+(-?\d+)\s+(.*?)(?=\nbutton|\nswitch|\nscancode|\Z)',self.text,re.S):
   offset=re.search(r'offset\s+(\d+)\s+(\d+)',body);size=re.search(r'size\s+(\d+)\s+(\d+)',body)
   if offset and size and 'image' not in body:self.buttons[int(key)]=(None,*map(int,offset.groups()),*map(int,size.groups()))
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
  if item[0] is None:_,x,y,w,h=item;return self.left+x*self.scale,self.top+y*self.scale,w*self.scale,h*self.scale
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
 # OFF/ON switches move only by a slide across their middle
 #(native/app.c slide_to): OFF is at the start (left, or top), and the
 # half the finger slides into sets OFF or ON. A tap does nothing.
 def slide(self,n,on):
  x,y,w,h=self.region(self.switches[n])
  if w>=h:a0,b0,a1,b1=(x+w*.2,y+h/2,x+w*.8,y+h/2) if on else (x+w*.8,y+h/2,x+w*.2,y+h/2)
  else:a0,b0,a1,b1=(x+w/2,y+h*.2,x+w/2,y+h*.8) if on else (x+w/2,y+h*.8,x+w/2,y+h*.2)
  shell('input','swipe',round(a0),round(b0),round(a1),round(b1),400);time.sleep(.5)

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
 # Auto is the adaptive face; the stock pair (the old Auto) is "stock".
 if stored=='auto':stored='adaptive'
 if stored=='stock':
  w,h=shot('geometry-'+model).size
  desired='landscape' if w>h else 'portrait'
  stored=desired if exists('files/faceplates/'+model+'-'+desired+'/'+model+'.kml') else 'natural'
 base='files/faceplates/'+model
 if stored!='natural':
  imported='files/skins/'+model+'-'+stored
  base=imported if exists(imported+'/'+model+'.kml') else base+'-'+stored
 local=a.output/'assets'/(model+'-'+stored);local.mkdir(parents=True,exist_ok=True)
 if base not in asset_cache:
  # One read avoids dozens of slow adb round trips for individual PNGs.
  data=run('exec-out','run-as',pkg,'tar','-cf','-','-C',base,'.',binary=True)
  with tarfile.open(fileobj=io.BytesIO(data)) as bundle:
   for entry in bundle:
    filename=entry.name.removeprefix('./')
    if not entry.isfile() or '/' in filename or not filename.endswith(('.kml','.png')):continue
    assert filename not in ('.','..')
    (local/filename).write_bytes(bundle.extractfile(entry).read())
  asset_cache.add(base)
 expect_calculator(model,stored)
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
# The skin menu since 1082102e (as tools/test_android_hp01.py maps it): the
# stock pair is "Auto (Horizontal / Vertical; follows rotation)", the stock
# skin alone "Natural (<orientation>)", and a stock layout variant is reached
# with Auto in its orientation. Installed families keep their own entries.
# Since 0.16 Auto is the adaptive face; the stock pair (the old Auto) is
# "Stock pair (Horizontal / Vertical; follows rotation)".
CURRENT_SKIN_LABELS={'Natural (stock skin)':'Natural (','Auto (follow rotation)':'Stock pair (',
                     'landscape':'Stock pair (','portrait':'Stock pair ('}
def skin(label):
 global cache
 menu('Select skin');time.sleep(.5);cache=None
 prefix=CURRENT_SKIN_LABELS.get(label)
 # An installed skin is listed as "<label> — Horizontal" (unpaired) or
 # "<family> (follows rotation)" (MainActivity.chooseSkin/skinTitle).
 if prefix is None and find(label) is None:prefix=next((t for t in (label+' — ',label+' (') if any(n.get('text','').startswith(t) for n in nodes())),None)
 if prefix is None:click(label)
 else:
  n=next((n for n in nodes() if n.get('text','').startswith(prefix)),None)
  assert n is not None,'Missing skin entry '+prefix
  x,y,r,b=bounds(n);tap((x+r)/2,(y+b)/2)
 time.sleep(1)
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
 for key in (8,'2',13,'3','+'):s.host(key)
 numeric(model,5,name)
def unchanged_live_switch(label,name):
 # Establish stale on-disk zero, then prove live five has NOT been saved.
 s=Skin('15c');s.host(8);s.host('0')
 skin('Auto (follow rotation)' if label=='Natural (stock skin)' else 'Natural (stock skin)')
 baseline=read_file('files/15c.nst')
 arithmetic('15c',name+'-before')
 assert read_file('files/15c.nst')==baseline,'Test accidentally saved live value before skin switch'
 skin(label);numeric('15c',5,name+'-after')
 print('PASS unsaved X retained:',label,flush=True)
def failed_switches(include_restore=True):
 # A directory at the state filename makes atomic publication fail without
 # depending on chmod behavior for the app UID. Restore even if assertions fail.
 path='files/15c.nst';saved=read_file(path)
 prior_shown=calculator_shown();prior_skin=pref_value('skin/15c')
 shell('run-as',pkg,'rm',path)
 obstructed.add(path)
 try:
  shell('run-as',pkg,'mkdir',path)
  skin('Auto (follow rotation)')
  assert calculator_shown()==prior_shown,'Failed save published the candidate skin'
  assert pref_value('skin/15c')==prior_skin,'Failed save changed skin preference'
  assert pref_value('model')=='15c'
  numeric('15c',5,'failed-save-retains-five')
 finally:
  shell('run-as',pkg,'rm','-rf',path)
  obstructed.discard(path)
  write_file(path,saved)
 assert read_file(path)==saved,'Failed-save fixture did not restore original state bytes'
 print('PASS failed save abandons skin switch, preserving live X/drawer header/preferences',flush=True)
 if not include_restore:return
 path='files/41cv.nst';saved=read_file(path) if exists(path) else None
 prior_shown=calculator_shown();prior_skin=pref_value('skin/15c')
 try:
  write_file(path,b'<state deliberately-invalid')
  choose('41cv')
  assert 'Cannot restore state' in message_text(),'Missing failed-restore diagnostic'
  click('OK')
  assert calculator_shown()==prior_shown,'Failed restore replaced the current calculator'
  assert pref_value('model')=='15c' and pref_value('skin/15c')==prior_skin
  numeric('15c',5,'failed-restore-retains-five')
 finally:
  if saved is None:shell('run-as',pkg,'rm','-f',path)
  else:write_file(path,saved)
 print('PASS failed candidate restore retains prior model/drawer header/preferences/X',flush=True)
def paper_capture(name):
 menu('Printer paper');assert find('Close') is not None,'Printed paper was lost'
 node=next(n for n in nodes() if n.get('class')=='android.widget.ImageView')
 paper=shot(name).crop(tuple(bounds(node)))
 assert any(max(pixel)<80 for pixel in paper.getdata()),'No paper ink'
 paper.save(a.output/(name+'-crop.png'));click('Close')
 # Ignore near-white compositor rounding on the ImageView fringe; every
 # printed ink pixel must still match exactly at the same dimensions.
 return paper.size,bytes(max(pixel)<128 for pixel in paper.getdata())
def breakpoint_entries(name):
 click('Breakpoint');click('Manage existing')
 assert find('No breakpoints set.') is None,'Breakpoint list was lost'
 entries=[n.get('text') for n in nodes() if n.get('text') and n.get('text').casefold() not in ('breakpoints','close')]
 assert entries,'Expected a breakpoint entry';shot(name);click('Close')
 return entries
def paper_continuity():
 choose('19c');skin('Natural (stock skin)');s=Skin('19c')
 state=ET.fromstring(read_file('files/19c.nst'))
 mode=int(state.find("./ui/switch[@number='2']").get('position'))
 for _ in range((3-mode)%3):s.switch(2)
 menu('Clear printer paper')
 for key in ('0','2',13,'3','+'):s.host(key)
 numeric('19c',5,'continuity-19c-five');s.press(65);time.sleep(.5)
 before=paper_capture('continuity-paper-before')
 menu('Pause / Resume');menu('Show debugger');assert find('Run') is not None
 click('Breakpoint');click('Set')  # Blank address = current PC; no keyboard timing assumptions.
 marks=breakpoint_entries('continuity-breakpoints-before')
 skin('landscape')
 assert find('Run') is not None and find('Step') is not None,'Paused debugger page lost on skin change'
 assert breakpoint_entries('continuity-breakpoints-after')==marks
 numeric('19c',5,'continuity-19c-after')
 assert paper_capture('continuity-paper-after')==before,'Printer ink changed across skin switch'
 print('PASS live skin switch retains X, paused debugger page, breakpoints and exact printer ink',flush=True)
def private_names():return set(shell('run-as',pkg,'ls','files').splitlines())
def saf_zip(path):
 menu('Install calculator or skin…');time.sleep(1)
 # Real DocumentsUI flow, not direct private-file installation.
 if find(path.name) is None:
  for label in ('Show roots','Open navigation drawer'):
   if find(label) is not None:click(label);break
  click('Downloads')
 for _ in range(12):
  if find(path.name) is not None:click(path.name);break
  scroll()
 else:raise AssertionError('SAF file not visible: '+path.name)
 time.sleep(1)
def message_text():return '\n'.join(n.get('text','') for n in nodes())
def build_zip(label,invalid=False):
 directory=pull_skin('15c');kml=(directory/'15c.kml').read_bytes()
 if invalid:kml+=b'\nthis_is_not_a_valid_kml_directive 1\n'
 path=a.output/('np-layout-'+token+('-bad' if invalid else '-good')+'.zip')
 with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED) as z:
  z.writestr('15c-'+label+'.kml',kml)
  for png in directory.glob('*.png'):z.write(png,png.name)
 run('push',path,'/sdcard/Download/'+path.name)
 downloads.append('/sdcard/Download/'+path.name)
 return path

# Check packaged assets, not a mutable files/calculators installation.
apkpath=next(x.removeprefix('package:') for x in shell('pm','path',pkg).splitlines() if x.endswith('/base.apk'))
with zipfile.ZipFile(io.BytesIO(run('exec-out','cat',apkpath,binary=True))) as z:
 kmls=[Path(n) for n in z.namelist() if n.startswith('assets/faceplates/') and n.endswith('.kml')]
 canonical=[n for n in kmls if n.stem==n.parent.name]
 variants=[n for n in kmls if n.stem!=n.parent.name]
 assert len(canonical)==a.expected_models and len(variants)==a.expected_variants,(len(canonical),len(variants))
 (a.output/'packaged-models.json').write_text(json.dumps([str(n) for n in kmls],indent=2))
token=uuid.uuid4().hex[:10];label='uitest-'+token;badlabel='uibad-'+token
original={};downloads=[];rotation={};obstructed=set()
for name in ('accelerometer_rotation','user_rotation'):rotation[name]=shell('settings','get','system',name).strip()
shell('am','force-stop',pkg)
for directory in ('files','shared_prefs'):
 for name in shell('run-as',pkg,'ls',directory).splitlines():
  if (directory=='files' and name.endswith('.nst')) or directory=='shared_prefs':
   path=directory+'/'+name;original[path]=read_file(path)
# A persistent backup lets a human recover even if the host test process dies.
backup=a.output/('original-'+token+'.zip')
with zipfile.ZipFile(backup,'w') as z:
 for path,data in original.items():z.writestr(path,data)
 z.writestr('rotation.json',json.dumps(rotation))
archive='cache/install-bundle.zip';old_archive=read_file(archive) if exists(archive) else None
before_names=private_names();before_prefs=set(shell('run-as',pkg,'ls','shared_prefs').splitlines())
try:
 if a.hierarchy_jar:
  hierarchy_remote='/data/local/tmp/np-layout-'+token+'.jar'
  # Legacy shell launcher sets ANDROID_DATA=/data/local/tmp. UiDevice
  # appends local/tmp to that directory before the supplied basename.
  hierarchy_file='/data/local/tmp/local/tmp/np-layout-'+token+'.xml'
  shell('mkdir','-p','/data/local/tmp/local/tmp')
  run('push',a.hierarchy_jar,hierarchy_remote)
 for model in (('15c','41cv','19c') if a.start_at in ('continuity','paper') else ('15c','41cv')):shell('run-as',pkg,'rm','-f','files/'+model+'.nst')
 rotate(False,'initial-portrait')
 shell('am','start','-W','-n',pkg+'/.MainActivity');app_started=True;wait_ready()
 asset_baseline=asset_metadata();assert asset_baseline['stamp'] is not None,'Missing successful asset extraction stamp'
 (a.output/'asset-baseline.json').write_text(json.dumps(asset_baseline,indent=2))
 if a.start_at=='paper':
  paper_continuity()
 else:
  # Auto after a face locked to one orientation (the 15C's natural Horizontal
  # face) follows the device again: the portrait face in portrait. Rotation is
  # in place, so the lock never moves the system user rotation.
  choose('15c');skin('Auto (follow rotation)');expect_calculator('15c','portrait')
  power_on('15c')
  if a.start_at=='continuity':
   unchanged_live_switch('Natural (stock skin)','continuity-natural-unsaved')
   failed_switches(False)
   paper_continuity()
  elif a.start_at=='all':
   unchanged_live_switch('Natural (stock skin)','natural-unsaved')
   failed_switches()
   skin('Auto (follow rotation)');rotate(True,'15c-auto-landscape');expect_calculator('15c','natural');Skin('15c');numeric('15c',5,'15c-landscape-five')
   rotate(False,'15c-auto-portrait');expect_calculator('15c','portrait');numeric('15c',5,'15c-portrait-five')
   menu('Pause / Resume');menu('Show debugger');assert find('Run') is not None
   rotate(True,'paused-debug-landscape');assert find('Run') is not None and find('Step') is not None
   rotate(False,'paused-debug-portrait');assert find('Run') is not None and find('Step') is not None
   click('Run');assert find('Pause') is not None
   rotate(True,'running-debug-landscape');assert find('Pause') is not None and find('Step') is not None
   rotate(False,'running-debug-portrait');assert find('Pause') is not None and find('Step') is not None
   menu('Show calculator')
   print('PASS Auto rotation + debugger page/pause persistence',flush=True)
  else:
   arithmetic('15c','resume-baseline-five')
 # Switching identities must never write the old calculator into the new model's state.
 if a.start_at not in ('install','preparing','continuity','paper'):
  choose('41cv');skin('Auto (follow rotation)')
  power_on('41cv');fresh=Skin('41cv');fresh.host('9');fresh.host(13)
  numeric('41cv',9,'41cv-live-nine')
  rotate(True,'41cv-auto-landscape');expect_calculator('41cv','landscape');Skin('41cv')
  rotate(False,'41cv-auto-portrait');expect_calculator('41cv','natural');Skin('41cv')
  choose('15c');numeric('15c',5,'15c-after-41cv')
  for model in ('15c','41cv'):
   data=read_file('files/'+model+'.nst');(a.output/(model+'-identity.xml')).write_bytes(data)
   state=ET.fromstring(data);assert Path(state.get('ncd')).name==model+'.ncd',state.attrib
  print('PASS 41cv/15c own model snapshot identity',flush=True)
 if a.start_at not in ('preparing','continuity','paper'):
  skin('Natural (stock skin)');good=build_zip(label);bad=build_zip(badlabel,True)
  saf_zip(good);text=message_text();assert 'installed. Select it from Select skin.' in text,text;click('OK')
  unchanged_live_switch(label,'custom-unsaved');assert pref_value('skin/15c')==label
  # Relaunch to prove the custom selection is persistent.
  shell('input','keyevent',3);time.sleep(.7);shell('am','force-stop',pkg)
  shell('am','start','-W','-n',pkg+'/.MainActivity');app_started=True;wait_ready();expect_calculator('15c',label);assert asset_metadata()==asset_baseline;numeric('15c',5,'custom-relaunch')
  saf_zip(bad);text=message_text();assert 'installed. Select it' not in text and ('reject' in text.lower() or 'error' in text.lower() or 'invalid' in text.lower()),text;click('OK')
  assert not exists('files/skins/15c-'+badlabel)
  assert not {n for n in private_names()-before_names if n.startswith('calc-bundle-')},'Leaked extraction directory'
  numeric('15c',5,'invalid-still-five');arithmetic('15c','invalid-continues')
  print('PASS SAF skin install/persistence/rejection/cleanup',flush=True)
  # Corrupt saved state on a first Activity launch must keep a valid fresh core.
  shell('am','force-stop',pkg);write_file('files/15c.nst',b'<state broken')
  shell('am','start','-W','-n',pkg+'/.MainActivity');app_started=True;wait_ready()
  assert 'Cannot restore state' in message_text();click('OK')
  power_on('15c')
  arithmetic('15c','corrupt-first-launch')
  print('PASS corrupt first-launch state remains usable',flush=True)
 if a.start_at not in ('continuity','paper'):
  # Rotate while the asynchronous copy owns its lock (in place: the Activity
  # waits for the copy with no calculator yet). Only a skin that follows
  # rotation turns:
  # an explicit or unpaired skin (the custom one above) locks its orientation
  # since 1082102e, so use Auto here.
  skin('Auto (follow rotation)')
  menu('Save state');shell('am','force-stop',pkg)
  preference=pref()
  for node in list(preference):
   if node.get('name')=='assets/update':preference.remove(node)
  write_file('shared_prefs/MainActivity.xml',ET.tostring(preference,encoding='utf-8',xml_declaration=True))
  shell('am','start','-W','-n',pkg+'/.MainActivity');app_started=True
  assert 'Preparing calculators' in message_text(),'Did not observe pending asset extraction'
  shot('preparing-before-rotation');asset_baseline=None
  rotate(True,'preparing-rotation')
  assert len([n for n in pref() if n.get('name')=='assets/update'])==1
  asset_baseline=asset_metadata();assert asset_baseline['stamp'] is not None
  numeric('15c',5,'preparing-rotation-five')
  rotate(False,'preparing-warm-return');numeric('15c',5,'preparing-return-five')
  print('PASS rotation during Preparing, one stamp, live X retained, warmed copy unchanged',flush=True)
except BaseException:
 try:shot('FAILURE');(a.output/'failure-ui.txt').write_text(str([n.attrib for n in cache]) if cache is not None else 'Hierarchy unavailable; see failure screenshot and tool error.')
 except Exception:pass
 raise
finally:
 shell('am','force-stop',pkg)
 # Remove only directories this test deliberately created before restoring files.
 for path in obstructed:shell('run-as',pkg,'rm','-rf',path)
 for path,data in original.items():write_file(path,data)
 for model in ('15c','41cv','19c'):
  path='files/'+model+'.nst'
  if path not in original:shell('run-as',pkg,'rm','-f',path)
 for name in set(shell('run-as',pkg,'ls','shared_prefs').splitlines())-before_prefs:shell('run-as',pkg,'rm','-f','shared_prefs/'+name)
 for own in (label,badlabel):shell('run-as',pkg,'rm','-rf','files/skins/15c-'+own)
 for name in private_names()-before_names:
  if name.startswith('calc-bundle-'):shell('run-as',pkg,'rm','-rf','files/'+name)
 if old_archive is None:shell('run-as',pkg,'rm','-f',archive)
 else:write_file(archive,old_archive)
 for path in downloads:shell('rm','-f',path)
 for name,value in rotation.items():
  if value=='null':shell('settings','delete','system',name)
  else:shell('settings','put','system',name,value)
 if hierarchy_remote:shell('rm','-f',hierarchy_remote,hierarchy_file)
 print('Restored saved states/preferences/rotation; app stopped.',flush=True)
