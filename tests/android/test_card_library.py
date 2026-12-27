#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in Android card library acceptance on an exclusively assigned emulator.
Backs up/restores APK, states, preferences, pacs and rotation. Numeric assertions
use the real native inspector. The 120-entry catalog is a synthetic UI fixture.
"""
import argparse, io, json, re, subprocess, time, zipfile, uuid, shlex, tarfile
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True)
p.add_argument('--apk',type=Path,required=True)
p.add_argument('--jni-jar',type=Path)
p.add_argument('--phase',choices=['full','display','labels','jni','reset'],default='full')
p.add_argument('--hierarchy-jar',type=Path,required=True,help='Optional compiled org.nonpareil.test.FastDump UiAutomator helper')
p.add_argument('--output',type=Path,default=Path('build/android-card-library'))
a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
pkg='org.nonpareil.plus';root=Path(__file__).resolve().parents[2]
adb=['adb','-H','127.0.0.1','-P','5037','-s',a.serial]
def run(*args,binary=False):
 started=time.monotonic()
 try:return subprocess.check_output(adb+list(map(str,args)),text=not binary,timeout=50)
 except subprocess.CalledProcessError as ex:
  if ex.output:print(ex.output.decode(errors='replace') if isinstance(ex.output,bytes) else ex.output,flush=True)
  raise
 finally:
  with (a.output/'adb-timings.jsonl').open('a') as log:
   log.write(json.dumps({'args':list(map(str,args)),'seconds':time.monotonic()-started})+'\n')
cache=None
hierarchy_remote=None
hierarchy_dump_files=set()
hierarchy_file='/sdcard/np-card-ui-'+uuid.uuid4().hex[:8]+'.xml'
def shell(*args):
 global cache
 if args and args[0] in ('input','am'):cache=None
 return run('shell',*args)
def nodes():
 global cache
 if cache is not None:return cache
 # Under host load a dump or its read can fail several times in a row (the
 # 0.17 gate lost card-library-display to one): retry with growing pauses,
 # as scroll() retries, before failing with the last error.
 attempts=5
 for attempt in range(attempts):
  try:
   # A failed dump can leave an old hierarchy behind; never consume that file.
   shell('rm','-f',hierarchy_file)
   if hierarchy_remote:
    result=shell('uiautomator','runtest',hierarchy_remote,'/system/framework/android.test.base.jar','-c','org.nonpareil.test.FastDump#testDump','-e','output',Path(hierarchy_file).name)
    match=re.search(r'DUMP_PATH=(\S+)',result)
    actual=match.group(1) if match else hierarchy_file;hierarchy_dump_files.add(actual)
    cache=list(ET.fromstring(shell('cat',actual)).iter('node'));return cache
   else:shell('uiautomator','dump',hierarchy_file)
   cache=list(ET.fromstring(shell('cat',hierarchy_file)).iter('node'));return cache
  except (subprocess.SubprocessError,ET.ParseError) as why:
   if attempt==attempts-1:raise AssertionError('Hierarchy dump failed %d times; last: %s'%(attempts,why)) from why
   time.sleep(1+attempt)
def bounds(n):return list(map(int,re.findall(r'\d+',n.get('bounds',''))))
def tap(x,y):shell('input','swipe',round(x),round(y),round(x),round(y),100);time.sleep(.35)
def find(label):return next((n for n in nodes() if n.get('text','').casefold()==label.casefold() or n.get('content-desc','').casefold()==label.casefold()),None)
def click(label):
 n=find(label);assert n is not None, 'Missing '+label
 x,y,r,b=bounds(n);tap((x+r)/2,(y+b)/2)
def scrollable(attempts=4):
 """The scrollable view, from a fresh hierarchy dump if needed: under host
 load a stalled swipe (seen at 14 s) can leave a dump taken mid-transition
 with no scrollable node, so retry a few times before failing."""
 global cache
 for attempt in range(attempts):
  n=next((n for n in nodes() if n.get('scrollable')=='true'),None)
  if n is not None:return n
  time.sleep(1);cache=None
 shot('scroll-failure')
 raise AssertionError('No scrollable view in %d hierarchy dumps; visible text: %s'%(attempts,[n.get('text') for n in nodes() if n.get('text')]))
def scroll(up=False):
 n=scrollable();x,y,r,b=bounds(n)
 shell('input','swipe',(x+r)//2,int(y+(b-y)*(.25 if up else .75)),(x+r)//2,int(y+(b-y)*(.75 if up else .25)),800);time.sleep(.3)
# The 0.14 chrome: menu through the overlaid "Menu" button and its
# sections, inspector, drawer header and face geometry.
exec(compile((root/'tools/android_chrome.py').read_text(),'android_chrome','exec'),globals())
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
class Skin:
 def __init__(self,model):
  self.model=model;self.dir=pull_skin(model)
  self.text=re.sub(r'#.*','',(self.dir/(model+'.kml')).read_text())
  image=re.search(r'global\s+.*?\bimage\s+"([^"]+)"',self.text,re.S)
  # An adaptive face has no skin image; the core lays it out at exactly the free area, 1:1.
  self.adaptive=image is None
  if not self.adaptive:self.w,self.h=Image.open(self.dir/image.group(1)).size
  # No action bar since 0.14 (the menu is a drawer and an overlaid button).
  ns=nodes();barheight=0;width,height=shot(self.dir.name+'-front').size
  dump=shell('dumpsys','window','windows')
  m=re.search(r'type=navigationBars.*?insetsSize=Insets\{left=(\d+), top=(\d+), right=(\d+), bottom=(\d+)\}',dump)
  assert m,'Cannot derive navigation insets';left,_,right,bottom=map(int,m.groups())
  status=re.search(r'type=statusBars.*?insetsSize=Insets\{left=\d+, top=(\d+)',dump)
  assert status,'Cannot derive status inset'
  self.status=int(status.group(1))
  view=next(n for n in ns if n.get('class')=='android.view.View' and n.get('focusable')=='true')
  top=max(bounds(view)[1],int(status.group(1))+barheight)
  density=int(re.findall(r'(?:Physical|Override) density: (\d+)',shell('wm','density'))[-1])/160
  if view.get('content-desc','').startswith('Active card labels:'):top+=int(88*density)
  if self.adaptive:self.w,self.h=width-left-right,height-bottom-top
  scale=min((width-left-right)/self.w,(height-bottom-top)/self.h)
  # MainActivity.Calculator.onDraw: a bitmap face with vertical room sits
  # below the overlaid menu button (46 dp), at the same scale.
  reserve=round(46*density)
  if not self.adaptive and height-bottom-top-self.h*scale>=reserve:top+=reserve
  self.scale=scale;self.left=left+(width-left-right-self.w*scale)/2;self.top=top+(height-bottom-top-self.h*scale)/2
  self.buttons={int(k):(file,int(x),int(y)) for k,file,x,y in re.findall(r'button\s+(-?\d+)\s+image\s+"([^"]+)"\s+offset\s+(\d+)\s+(\d+)',self.text)}
  for key,body in re.findall(r'button\s+(-?\d+)\s+(.*?)(?=\nbutton|\nswitch|\nscancode|\Z)',self.text,re.S):
   offset=re.search(r'offset\s+(\d+)\s+(\d+)',body);size=re.search(r'size\s+(\d+)\s+(\d+)',body)
   if offset and size:self.buttons[int(key)]=(None,*map(int,offset.groups()),*map(int,size.groups()))
  self.scans={int(k):int(v) for k,v in re.findall(r'scancode\s+(\d+)\s+map\s+0\s+(-?\d+)',self.text)}
  names={'Return':65293,'BackSpace':65288,'plus':43,'minus':45,'asterisk':42,'slash':47,'period':46}
  for k,v in re.findall(r'scancode\s+"([^"]+)"\s+map\s+0\s+(-?\d+)',self.text):
   code=ord(k) if len(k)==1 else names.get(k)
   if code is not None:self.scans[code]=int(v)
  self.switches={}
  for n,body in re.findall(r'switch\s+(\d+)\s+(.*?)(?=\nswitch|\nbutton|\nscancode)',self.text,re.S):
   off=re.search(r'offset\s+(\d+)\s+(\d+)',body);image=re.search(r'image\s+"([^"]+)"',body)
   if off and image:self.switches[int(n)]=(image.group(1),*map(int,off.groups()))
  if self.adaptive:self.face_geometry()
  print('TRANSFORM',model,self.w,self.h,self.left,self.top,self.scale,flush=True)
 def face_geometry(self):
  """Keys and switches in render pixels from the face the core shows at this size: the face with the
  least aspect-limit violation (ties: the nearer shape), its design size scaled and letterboxed as
  tests/android/AdaptiveFaceTest.tap does (FinalArtifactTest.faceKeyBox)."""
  import math
  W,H=self.w,self.h;r=W/H;best=None
  for name in re.findall(r'face\s+"([^"]+)"',self.text):
   face=(self.dir/name).read_text(encoding='utf-8')
   dw,dh=map(float,re.search(r'(?m)^size\s+(\d+)\s+(\d+)',face).groups())
   amin,amax=map(float,re.search(r'(?m)^aspect\s+([\d.]+)\s+([\d.]+)',face).groups())
   out=amin/r if r<amin else r/amax if r>amax else 1.0
   rank=(out,abs(math.log(r*dh/dw)))
   if best is None or rank<best[0]:best=(rank,face,dw,dh,amin,amax)
  _,face,dw,dh,amin,amax=best
  sx,sy=W/dw,H/dh
  if sx/sy>amax:sx=sy*amax
  elif sx/sy<amin:sy=sx/amin
  ox,oy=(W-dw*sx)/2,(H-dh*sy)/2
  box=lambda x,y,w,h:(None,ox+x*sx,oy+y*sy,w*sx,h*sy)
  self.buttons={int(k):box(*map(float,v)) for k,*v in re.findall(r'(?m)^key\s+(-?\d+)\s+(-?[\d.]+)\s+(-?[\d.]+)\s+([\d.]+)\s+([\d.]+)',face)}
  self.switches={int(k):box(*map(float,v)) for k,*v in re.findall(r'(?m)^switch\s+(\d+)\s+(-?[\d.]+)\s+(-?[\d.]+)\s+([\d.]+)\s+([\d.]+)',face)}
 def region(self,item):
  if item[0] is None:_,x,y,w,h=item
  else:
   file,x,y=item;w,h=Image.open(self.dir/file).size
  return self.left+x*self.scale,self.top+y*self.scale,w*self.scale,h*self.scale
 def press(self,key):
  x,y,w,h=self.region(self.buttons[key])
  assert 0<=x and 0<=y and w>0 and h>0,'Key outside rendered skin'
  tap(x+w/2,y+h/2)
 def host(self,key):
  code=ord(key) if isinstance(key,str) else {13:65293,8:65288}.get(key,key)
  self.press(self.scans[code])
 def card_band(self):
  """The card band on screen (x, y, w, h): tools/layouts.py card_band, the
  formula of the core's np_card_geometry_make, from this face's A-E keys."""
  import sys;sys.path.insert(0,str(root/'tools'));from layouts import card_band
  keys=[]
  for k in range(11,16):
   item=self.buttons[k]
   if item[0] is None:keys.append(tuple(item[1:5]))
   else:keys.append((item[1],item[2])+Image.open(self.dir/item[0]).size)
  x,y,w,h=card_band(self.model,keys)
  assert x>=0 and y>=0 and x+w<=self.w,'Card band outside the face'
  return self.left+x*self.scale,self.top+y*self.scale,w*self.scale,h*self.scale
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
def card_name(code):
 """What the card list shows for a card: its printed
 <name> from the packaged manifests, else its id."""
 with zipfile.ZipFile(a.apk) as apk:
  for path in apk.namelist():
   if path.startswith('assets/cards/') and path.endswith('/manifest.xml'):
    for card in ET.fromstring(apk.read(path)).findall('card'):
     if card.findtext('id')==code:return card.findtext('name') or code
 return code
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
    if entry.isfile() and '/' not in filename and filename.endswith(('.kml','.png','.face')):(local/filename).write_bytes(bundle.extractfile(entry).read())
  asset_cache.add(base)
 return local
def numeric(model,want,name):
 menu('Show debugger');time.sleep(.5);text='\n'.join(n.get('text','') for n in nodes())
 (a.output/(name+'.txt')).write_text(text);shot(name)
 match=re.search(r'^\s*X\s+([+-]?[0-9]+(?:\.[0-9]*)?(?:[eE][+-]?[0-9]+)?)\s+\(register 0x00[34]\)',text,re.M)
 if not match:match=re.search(r'\bX\s+"([0-9 .+-]+)"\s+\(display, rounded\)',text)
 assert match, 'No decoded native X: '+text
 assert float(match.group(1).replace(' ',''))==want,(model,want,match.group(1))
 menu('Show calculator')
app_started=False
asset_baseline=None
rotation_times=[]
def wait_ready():
 """The calculator is up once its view is built: the overlaid menu button
 (content description "Menu") exists only after a calculator opened with a
 native handle, and the title bar these checks once waited for is gone
 ."""
 global cache
 deadline=time.monotonic()+75
 while time.monotonic()<deadline:
  cache=None
  try:
   ns=nodes()
   if any('Cannot restore state' in n.get('text','') for n in ns):return
   ready=any(n.get('package')==pkg and n.get('content-desc')=='Menu' for n in ns)
   if ready and not any('Preparing calculators' in n.get('text','') for n in ns):return
   if any('Preparing calculators' in n.get('text','') for n in ns):shot('preparing-calculators')
  except (subprocess.SubprocessError,ET.ParseError):pass
  time.sleep(.5)
 raise AssertionError('Calculator Activity did not become ready')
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
    rotation_times.append({'case':name,'seconds':time.monotonic()-started})
    (a.output/'rotation-times.json').write_text(json.dumps(rotation_times,indent=2))
   return
 raise AssertionError('Activity did not rotate: '+name)



def pac_of(code):
 """The All models label for the pac holding `code`, from the installed manifests."""
 for d in shell('run-as',pkg,'ls','files/pacs').split():
  for m in ('manifest.xml','labels.xml'):
   if not exists(f'files/pacs/{d}/{m}'):continue
   tree=ET.fromstring(read_file(f'files/pacs/{d}/{m}'))
   card=next((c for c in tree.findall('card') if c.findtext('id')==code),None)
   if card is not None:
    pid=card.findtext('pac');name=next((x.get('name') for x in tree.findall('pac') if x.get('id')==pid and (x.get('name') or '').strip()),pid).strip()
    for prefix in ('HP-67/97 ','HP-65 '):
     if name.startswith(prefix):name=name[len(prefix):];break
    ul="Users' Library Solutions: "
    return 'UL: '+name[len(ul):] if name.startswith(ul) else name
   break
 raise AssertionError('No installed manifest has card '+code)
class Misfire(Exception):pass
def scroll_to(match,what,stray):
 """Scroll the open list until a row's text satisfies match, and tap it. A swipe stalled
 by host load (seen at 14 s) can land as a tap and open something else (stray is visible)."""
 previous=None;unchanged=0
 for swipes in range(400):
  ns=nodes();n=next((n for n in ns if match(n.get('text',''))),None)
  if n is not None:x,y,r,b=bounds(n);tap((x+r)/2,(y+b)/2);return
  if find(stray) is not None:raise Misfire(what)
  view=tuple(n.get('text','') for n in ns if n.get('text'))
  unchanged=unchanged+1 if view and view==previous else 0
  if unchanged>=2:raise AssertionError(f'Missing {what} (end of list after {swipes} swipes)')
  previous=view;scroll()
 raise AssertionError('List search hang guard: '+what)
# The library opens on its pacs (the running calculator's, or all with the box ticked); a pac
# lists its sides. The synthetic fixture exercises pagination only, not pac coverage.
def card_entry(code):
 pac=pac_of(code);name=card_name(code)
 for misfires in range(4):
  menu('Card library');time.sleep(.5)
  box=find('Show pacs for all card calculators')
  if box is not None and box.get('checked')!='true':click('Show pacs for all card calculators');time.sleep(.5)
  try:
   scroll_to(lambda text:text==pac,'pac '+pac,'Back to pacs');time.sleep(.5)
   scroll_to(lambda text:text.startswith(name+' — '),'card '+code,'Load card');return
  except Misfire:
   shot('card-list-misfire-'+str(misfires));shell('input','keyevent','KEYCODE_BACK');time.sleep(.5)
   if find('Back to pacs') is not None:shell('input','keyevent','KEYCODE_BACK');time.sleep(.5)
 raise AssertionError('Card list swipes keep landing as taps')
expected_presentation=None
loaded_card_id=None
def load_card(code,model):
 global expected_presentation,loaded_card_id
 loaded_card_id=code;expected_presentation=None
 # Other phases intentionally create cards and edit labels outside the APK.
 if a.phase=='display':
  # Use packaged metadata as an independent oracle for the new accessibility adapter.
  with zipfile.ZipFile(a.apk) as apk:
   matches=[]
   for path in apk.namelist():
    if path.startswith('assets/cards/') and path.endswith('/manifest.xml'):
     for card in ET.fromstring(apk.read(path)).findall('card'):
      if card.findtext('id')==code:
       labels={n.get('key'):n.text or '' for n in card.findall('label')}
       # The band and its description name the card as printed.
       matches.append([card.findtext('title'),card.findtext('name') or code]+[labels.get(k,'') for k in 'ABCDE'])
   assert len(matches)==1,'Unique packaged card metadata '+code
   expected_presentation=matches[0]
 card_entry(code);click('Load card')
 # On the 67 or 97 the running calculator is the one the card loads for, without asking; only another model
 # gets the Compatible calculator question.
 time.sleep(1)
 if model!='65' and find('Compatible calculator') is not None:click('HP-'+model)
 time.sleep(1)
 shown=calculator_shown()[0];assert shown=='Nonpareil+ - HP-'+model.upper(),shown
def dismiss_message():
 global cache
 cache=None
 if find('OK') is not None:click('OK')
def active_labels():
 description=next((n.get('content-desc') for n in nodes() if n.get('content-desc','').startswith(('Active card labels:','Active card:'))), '')
 if description.startswith('Active card:'):
  if expected_presentation is None:
   marker=', '+card_name(str(loaded_card_id))+', '
   assert marker in description,'Missing full loaded card ID'
   return description+'; A '+description.split(marker,1)[1].removesuffix(']')
  assert expected_presentation is not None,'No independent expected card metadata'
  # Exact title, full ID and all five ordered labels, including empty labels.
  expected='Active card: ['+', '.join(expected_presentation)+']'
  assert description==expected,(description,expected)
  return 'Active card labels: '+'; '.join(k+' '+v for k,v in zip('ABCDE',expected_presentation[2:]))
 return description

token=uuid.uuid4().hex[:8]
original={};rotation={};pacs_before=None
for name in ('accelerometer_rotation','user_rotation'):rotation[name]=shell('settings','get','system',name).strip()
shell('am','force-stop',pkg)
original_apk=a.output/('original-'+token+'.apk')
run('pull',shell('pm','path',pkg).strip().split('package:',1)[1],original_apk)
for directory in ('files','shared_prefs'):
 for name in shell('run-as',pkg,'ls',directory).splitlines():
  if (directory=='files' and name.endswith('.nst')) or directory=='shared_prefs':original[directory+'/'+name]=read_file(directory+'/'+name)
if exists('files/pacs'):pacs_before=run('exec-out','run-as',pkg,'tar','-cf','-','files/pacs',binary=True)
with zipfile.ZipFile(a.output/('original-'+token+'.zip'),'w') as z:
 for name,data in original.items():z.writestr(name,data)
 if pacs_before is not None:z.writestr('pacs.tar',pacs_before)
 z.writestr('rotation.json',json.dumps(rotation))
try:
 (a.output/'tested-apk-sha256.txt').write_text(__import__('hashlib').sha256(a.apk.read_bytes()).hexdigest()+'\n')
 run('install','-r','-d',a.apk)
 hierarchy_remote='/data/local/tmp/np-card-fastdump-'+token+'.jar'
 run('push',a.hierarchy_jar,hierarchy_remote)
 # Clean only test model states, after saving every preexisting state.
 for model in ('65','67','97'):shell('run-as',pkg,'rm','-f','files/'+model+'.nst')
 shell('am','start','-n',pkg+'/.MainActivity');app_started=True;wait_ready()
 if a.jni_jar:
  shell('am','force-stop',pkg)
  jni_remote='/data/local/tmp/np-android-cards-jni-'+token
  shell('mkdir','-p',jni_remote);run('push',a.jni_jar,jni_remote+'/tests.jar');shell('chmod','444',jni_remote+'/tests.jar')
  installed=shell('pm','path',pkg).strip().split('package:',1)[1]
  jni_output='cache/card-jni-'+token
  command=['run-as',pkg,'env','CLASSPATH='+installed+':'+jni_remote+'/tests.jar','LD_LIBRARY_PATH='+installed+'!/lib/x86_64','app_process','/system/bin','org.nonpareil.plus.CardLibraryJniTest','/data/data/'+pkg+'/files','/data/data/'+pkg+'/'+jni_output]
  try:
   result=run('shell',shlex.join(command));(a.output/'jni-results.txt').write_text(result);print(result,flush=True)
  finally:
   shell('run-as',pkg,'rm','-rf',jni_output);shell('rm','-rf',jni_remote)
  shell('am','start','-n',pkg+'/.MainActivity');wait_ready()
 if a.phase=='jni':
  assert a.jni_jar,'--phase jni requires --jni-jar';raise SystemExit(0)
 rotate(False,'initial-portrait')
 choose('65');menu('Emulation speed');click('Maximum')
 load_card('STD08A','65')
 s=Skin('65')
 for key in (84,73,72,73,13,11):s.press(key)
 numeric('65',373.15,'std08a-212F-373.15K')
 assert 'A °K' in active_labels(),active_labels()
 print('PASS actual STD08A 212 F -> 373.15 K',flush=True)
 if a.phase=='reset':
  menu('Soft reset...');click('Reset');assert not active_labels(),'Reset retained stale labels';print('PASS reset clears active labels',flush=True);raise SystemExit(0)
 if a.phase!='labels':
  for model in ('67','97'):
   choose(model)   # A 67/97 card loads for the running model, so run the one under test
   load_card('BD19A',model);s=Skin(model)
   for digits,key in [('12000',11),('13',12),('6.75',13),('0',15)]:
    for digit in digits:s.host(digit)
    s.press(key)
   s.press(14);numeric(model,1920,'bd19a-'+model+'-1920')
   for landscape in (False,True):
    rotate(landscape,model+('-landscape' if landscape else '-portrait'))
    assert active_labels(), 'Labels lost on rotation'
    s=Skin(model)
    # The labels are drawn in the face's own card band (above A-E), which must
    # be wholly on screen below the status bar.
    bx,by,bw,bh=s.card_band()
    assert by>=s.status and by+bh<=shot(model+'-band').height,'Card band off screen '+str((bx,by,bw,bh))
    numeric(model,1920,'bd19a-'+model+'-rotated-'+str(landscape))
   print('PASS BD19A 1920 on HP-'+model+' and both orientations',flush=True)
 if a.phase=='display':raise SystemExit(0)
 # Paused loading must temporarily run the transaction and restore Pause.
 menu('Pause / Resume');load_card('STD08A','65')
 menu('Show debugger');assert find('Run') is not None,'Paused state lost loading another model'
 menu('Show calculator');menu('Pause / Resume')
 for landscape in (False,True):rotate(landscape,'65-labels-'+str(landscape));assert active_labels()
 print('PASS HP-65 labels in both orientations',flush=True)
 menu('Save state');manual='files/saved-states/65.nst';saved_state=read_file(manual);saved_labels=active_labels()
 write_file(manual,b'<invalid/>');menu('Restore state');dismiss_message();assert active_labels()==saved_labels,'Failed restore cleared labels'
 write_file(manual,saved_state);menu('Restore state');assert not active_labels(),'Successful restore retained stale labels'
 load_card('STD08A','65')
 print('PASS successful restore clears labels; failed restore preserves labels',flush=True)
 # Capture an actual ROM/program snapshot after a W/PRGM blank-card write.
 rotate(False,'capture-portrait');s=Skin('65');s.switch(1);menu('Insert blank card');s=Skin('65');s.switch(1)
 menu('Card library');time.sleep(.5);click('Capture returned card')
 editor=next(n for n in nodes() if n.get('class')=='android.widget.EditText');x,y,r,b=bounds(editor);tap((x+r)/2,(y+b)/2)
 shell('input','text','Recorded-STD08A');click('Capture');dismiss_message()
 custom=ET.fromstring(read_file('files/pacs/user-created/labels.xml'))
 captured=custom.findall('card')[-1];code=captured.findtext('id');filename=captured.findtext('file')
 content=read_file('files/pacs/user-created/'+filename);assert b'PROG' in content
 (a.output/'captured.prog').write_bytes(content)
 load_card(code,'65');s=Skin('65')
 for key in (84,73,72,73,13,11):s.press(key)
 numeric('65',373.15,'captured-card-reload-373.15K')
 print('PASS actual returned-card capture, manifest publication and numerical reload',flush=True)
 # Stop before adding isolated synthetic assets, then verify all 120 are reachable.
 shell('am','force-stop',pkg)
 fixture='files/pacs/zz-ui-scroll-'+token;shell('run-as',pkg,'mkdir','-p',fixture)
 tree=ET.Element('library',version='1');ET.SubElement(tree,'pac',id='ui-fixture',name='Synthetic scroll test only')
 for i in range(120):
  card=ET.SubElement(tree,'card',kind='hp65-prog')
  for key,value in [('pac','ui-fixture'),('id','SCROLL%03d'%i),('title','Synthetic scroll fixture %03d'%i),('file','test%03d.prog'%i),('provenance','UI test only; duplicate program fixture')]:ET.SubElement(card,key).text=value
  write_file(fixture+'/test%03d.prog'%i,content)
 write_file(fixture+'/manifest.xml',ET.tostring(tree,encoding='utf-8'))
 shell('am','start','-n',pkg+'/.MainActivity');wait_ready()
 card_entry('SCROLL119');assert find('Load card') is not None
 shot('scroll-120-last-entry');click('Load card');time.sleep(.5)
 print('PASS 120-entry scroll fixture plus multiple real collections',flush=True)
 print('ALL ANDROID CARD LIBRARY CHECKS PASS',flush=True)
finally:
 shell('am','force-stop',pkg)
 run('install','-r','-d',original_apk)
 for directory in ('files','shared_prefs'):
  for name in shell('run-as',pkg,'ls',directory).splitlines():
   path=directory+'/'+name
   if ((directory=='files' and name.endswith('.nst')) or directory=='shared_prefs') and path not in original:shell('run-as',pkg,'rm','-f',path)
 for path,data in original.items():write_file(path,data)
 shell('run-as',pkg,'rm','-rf','files/pacs')
 if pacs_before is not None:
  subprocess.run(adb+['shell',f"run-as {pkg} tar -xf -"],input=pacs_before,check=True,timeout=30)
 for name,value in rotation.items():
  if value=='null':shell('settings','delete','system',name)
  else:shell('settings','put','system',name,value)
 if hierarchy_remote:shell('rm','-f',hierarchy_remote)
 # FastDump writes <ANDROID_DATA>/local/tmp/<name>; uiautomator sets
 # ANDROID_DATA=/data/local/tmp, hence /data/local/tmp/local/tmp on API 35.
 # Remove this run's name in both places too, not only the DUMP_PATHs parsed
 # from runtest output (a run whose output lacked it left its dump behind).
 name=Path(hierarchy_file).name
 for path in hierarchy_dump_files|{'/data/local/tmp/'+name,'/data/local/tmp/local/tmp/'+name}:shell('rm','-f',path)
 shell('rm','-f',hierarchy_file)
 for path,data in original.items():assert read_file(path)==data,'Restore mismatch '+path
 print('Restored original states/preferences/pacs/rotation; app stopped.',flush=True)
