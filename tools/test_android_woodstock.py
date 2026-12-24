#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in real-tap Woodstock acceptance; preserves prior saved states/preferences.
Requires matching APK already installed. Numeric evidence is native register/state
XML and the native segment-decoded inspector, never screenshot OCR.
"""
import argparse, io, json, re, subprocess, time
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True);p.add_argument('--output',type=Path,default=Path('build/android-woodstock'))
p.add_argument('--hierarchy-jar',type=Path,help='Compiled org.nonpareil.test.FastDump helper; plain uiautomator dump never idles on the live debugger page')
p.add_argument('--models',nargs='+',choices=['25c','19c','91','92'],default=['25c','19c','91','92'])
a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
root=Path(__file__).resolve().parents[1];pkg='org.nonpareil.plus'
adb=['adb','-H','127.0.0.1','-P','5037','-s',a.serial]
hierarchy_remote='/data/local/tmp/np-woodstock-fastdump.jar';dump_paths=set()
def run(*args,binary=False):return subprocess.check_output(adb+list(map(str,args)),text=not binary,timeout=50)
cache=None
def shell(*args):
 global cache
 if args and args[0] in ('input','am'):cache=None
 return run('shell',*args)
def nodes():
 global cache
 if cache is not None:return cache
 for attempt in range(4):
  try:
   # A failed dump can leave an old hierarchy behind; never consume that file.
   if a.hierarchy_jar:
    # FastDump (as the other harnesses use) does not wait for an idle UI: the
    # debugger page (the register report since 0.14) refreshes live.
    out=shell('uiautomator','runtest',hierarchy_remote,'/system/framework/android.test.base.jar','-c','org.nonpareil.test.FastDump#testDump','-e','output','np-woodstock-ui.xml')
    path=re.search(r'DUMP_PATH=(\S+)',out).group(1);dump_paths.add(path)
    cache=list(ET.fromstring(shell('cat',path)).iter('node'));return cache
   shell('rm','-f','/sdcard/np-woodstock-ui.xml')
   shell('uiautomator','dump','/sdcard/np-woodstock-ui.xml')
   cache=list(ET.fromstring(shell('cat','/sdcard/np-woodstock-ui.xml')).iter('node'));return cache
  except AttributeError:
   if attempt==3:raise
   time.sleep(1)
  except (subprocess.SubprocessError,ET.ParseError):
   if attempt==3:raise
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
def save(model,name):
 menu('Save state');data=run('exec-out','run-as',pkg,'cat','files/'+model+'.nst',binary=True)
 (a.output/(name+'.xml')).write_bytes(data);return ET.fromstring(data)
def ram(state):return {int(n.get('addr'),16):int(n.get('data'),16) for m in state.iter('memory') if m.get('as')=='ram' for n in m.iter('loc')}
def switchpos(state,number):return int(state.find(f"./ui/switch[@number='{number}']").get('position'))
def numeric(model,want,name):
 text=inspector_text()
 (a.output/(name+'.txt')).write_text(text);shot(name)
 match=re.search(r'\bX\s+"([^"]*)"\s+\(display, rounded\)',text)
 assert match, 'No native segment-decoded X: '+text
 assert float(match.group(1).replace(' ',''))==want,(model,want,match.group(1))
 leave_inspector();return save(model,name)
def face_dir(model):
 """The packaged face the app shows (MainActivity.resolveSkin): the stored
 skin, and for Auto the stock variant for the current orientation when one is
 packaged (the 91 and 92 gained portrait faces), else the natural face."""
 prefs=run('exec-out','run-as',pkg,'cat','shared_prefs/MainActivity.xml',binary=True).decode('utf-8','replace')
 m=re.search(r'<string name="skin/'+re.escape(model)+r'">([^<]*)</string>',prefs)
 stored=m.group(1) if m else 'auto'
 if stored=='natural':return model
 # Auto is the adaptive face; the stock pair (the old Auto) is "stock".
 if stored=='auto':return model+'-adaptive'
 if stored=='stock':
  w,h=shot('orientation-'+model).size
  stored='landscape' if w>h else 'portrait'
 return model+'-'+stored if (root/'build/all-calculators'/(model+'-'+stored)/(model+'.kml')).is_file() else model
# The 0.14 chrome: menu, inspector, drawer header, face geometry.
exec(compile((root/'tools/android_chrome.py').read_text(),'android_chrome','exec'),globals())
class Skin:
 def __init__(self,model):
  self.model=model;self.dir=root/'build/all-calculators'/face_dir(model)
  self.text=re.sub(r'#.*','',(self.dir/(model+'.kml')).read_text())
  image=re.search(r'global\s+.*?\bimage\s+"([^"]+)"',self.text,re.S).group(1)
  self.w,self.h=Image.open(self.dir/image).size
  # No action bar since 0.14: android_chrome.face_geometry places the face.
  ns=nodes();width,height=shot(model+'-front').size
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
  x,y,w,h=self.region(self.buttons[key]);tap(x+w/2,y+h/2)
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
 def lit(self,name):
  body=re.search(r'\ndisplay\s+(.*?\nend)',self.text,re.S).group(1)
  x,y=map(int,re.search(r'offset\s+(\d+)\s+(\d+)',body).groups());w,h=map(int,re.search(r'size\s+(\d+)\s+(\d+)',body).groups())
  im=shot(name);box=(round(self.left+x*self.scale),round(self.top+y*self.scale),round(self.left+(x+w)*self.scale),round(self.top+(y+h)*self.scale))
  # Exact color discrimination distinguishes lit red LEDs from unlit dark red.
  return sum(r>150 and r>g*2 and r>b*2 for r,g,b in im.crop(box).getdata())
available=set(shell('run-as',pkg,'ls','files/faceplates').splitlines())
assert set(a.models)<=available, 'APK assets missing models: '+str(set(a.models)-available)
# Preserve all preexisting saved calculators/preferences; tests never clear app data.
shell('am','force-stop',pkg)
original={}
for directory in ('files','shared_prefs'):
 for name in shell('run-as',pkg,'ls',directory).splitlines():
  if (directory=='files' and name.endswith('.nst')) or directory=='shared_prefs':
   original[directory+'/'+name]=run('exec-out','run-as',pkg,'cat',directory+'/'+name,binary=True)
try:
 if a.hierarchy_jar:run('push',a.hierarchy_jar,hierarchy_remote)
 for model in ('25c','19c','91','92'):shell('run-as',pkg,'rm','-f','files/'+model+'.nst')
 shell('am','start','-W','-n',pkg+'/.MainActivity')
 # The calculator is up once the overlaid menu button exists (no title bar
 # since 0.14); a first launch prepares the calculators first.
 for _ in range(150):
  cache=None
  ns=nodes()
  if any(n.get('package')==pkg and n.get('content-desc')=='Menu' for n in ns) and not any('Preparing calculators' in n.get('text','') for n in ns):break
  time.sleep(1)
 else:raise AssertionError('Calculator Activity did not become ready')
 if '25c' in a.models:
  choose('25c');s=Skin('25c')
  for key in ('7',):s.host(key)
  s.press(23);s.host('0')
  for key in ('2',13,'3','+'):s.host(key)
  before=numeric('25c',5,'25c-arithmetic');memory=ram(before)
  assert memory.get(0)==0x07000000000000,('R0',memory)
  assert s.lit('25c-on')>10
  s.slide(0,False);time.sleep(.5);off=save('25c','25c-off')
  assert switchpos(off,0)==0;assert ram(off)==memory
  assert s.lit('25c-off')==0,'OFF did not blank LED'
  s.slide(0,True);time.sleep(.6);on=save('25c','25c-on-restored')
  assert switchpos(on,0)==1;assert ram(on)==memory
  s.press(24);s.host('0');numeric('25c',7,'25c-recall')
  print('PASS 25C actual STO0=7, arithmetic5, OFF blank, retainedRAM, ON RCL0=7',flush=True)
 for model in (m for m in a.models if m!='25c'):
  choose(model);s=Skin(model);state=save(model,model+'-initial');number=2 if model=='19c' else 1
  for _ in range((3-switchpos(state,number))%3):s.switch(number)
  menu('Clear printer paper')
  for key in ('0','2',13,'3','+'):s.host(key)
  numeric(model,5,model+'-arithmetic')
  menu('Printer paper');assert find('No printer output yet.') is not None,'MAN printed arithmetic unexpectedly';click('OK')
  s.press(65 if model=='19c' else -14);time.sleep(1)
  menu('Printer paper');ns=nodes();assert find('Close') is not None,'PRx produced no paper'
  image=next(n for n in ns if n.get('class')=='android.widget.ImageView');box=bounds(image)
  im=shot(model+'-paper').crop(tuple(box));pixels=list(im.getdata())
  assert sum(max(c)<80 for c in pixels)>5 and sum(min(c)>220 for c in pixels)>5,'Paper lacks visible ink/background'
  (a.output/(model+'-paper-ui.json')).write_text(json.dumps([n.attrib for n in ns],indent=2))
  click('Close');save(model,model+'-printed')
  print('PASS',model,'actual arithmetic5; MAN blank before PRx; PRx paper ink',flush=True)
finally:
 shell('am','force-stop',pkg)
 for path,data in original.items():
  subprocess.run(adb+['shell',f"run-as {pkg} sh -c 'cat > {path}'"],input=data,check=True,timeout=30)
 for model in ('25c','19c','91','92'):
  path='files/'+model+'.nst'
  if path not in original:shell('run-as',pkg,'rm','-f',path)
 if a.hierarchy_jar:
  for path in dump_paths|{hierarchy_remote,'/data/local/tmp/np-woodstock-ui.xml','/data/local/tmp/local/tmp/np-woodstock-ui.xml'}:shell('rm','-f',path)
 shell('rm','-f','/sdcard/np-woodstock-ui.xml')
 print('Restored previous saved states/preferences; app left stopped.',flush=True)
