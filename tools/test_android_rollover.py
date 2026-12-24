#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in isolated Android rollover acceptance. Requires exclusive UI ownership.
Build the helper with build_android_rollover.py first. Backs up and restores
states, preferences, rotation AND the installed APK; never uses an emulator
unless explicitly invoked with --serial. Output contains persistent recovery files.
"""
import argparse,subprocess,time,zipfile,json,re,io,shlex
from pathlib import Path
from PIL import Image
import xml.etree.ElementTree as ET
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial',required=True);p.add_argument('--apk',type=Path,required=True);p.add_argument('--helper',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
adb=['adb','-H','127.0.0.1','-P','5037','-s',a.serial];pkg='org.nonpareil.plus'
def run(*args,binary=False):return subprocess.check_output(adb+list(map(str,args)),text=not binary,timeout=90)
def sh(*args):return run('shell',*args)
def read(path):return run('exec-out','run-as',pkg,'cat',path,binary=True)
def write(path,data):subprocess.run(adb+['shell',f'run-as {pkg} sh -c '+shlex.quote('cat > '+shlex.quote(path))],input=data,check=True,timeout=30)
def ready(model):
 for attempt in range(12):
  sh('uiautomator','dump','/sdcard/np-rollover-ui.xml')
  ns=list(ET.fromstring(sh('cat','/sdcard/np-rollover-ui.xml')).iter('node'))
  # No title bar since 0.14: the overlaid menu button ("Menu") shows a
  # calculator view is up, and the app saves the model it opened.
  up=any(n.get('package')==pkg and n.get('content-desc')=='Menu' for n in ns) and not any('Preparing' in n.get('text','') for n in ns)
  if up and re.search(r'<string name="model">'+re.escape(model)+r'</string>',read('shared_prefs/MainActivity.xml').decode('utf-8','replace')):return
  time.sleep(1)
 raise AssertionError('Calculator did not finish preparing: '+model)

oldapk=sh('pm','path',pkg).strip().removeprefix('package:');originalapk=a.output/'original.apk';originalapk.write_bytes(run('exec-out','cat',oldapk,binary=True))
rotation={k:sh('settings','get','system',k).strip() for k in ('accelerometer_rotation','user_rotation')}
sh('am','force-stop',pkg);original={}
for folder in ('files','shared_prefs'):
 for name in sh('run-as',pkg,'ls',folder).splitlines():
  if folder=='shared_prefs' or name.endswith('.nst'):original[folder+'/'+name]=read(folder+'/'+name)
with zipfile.ZipFile(a.output/'original-state.zip','w') as z:
 for path,data in original.items():z.writestr(path,data)
 z.writestr('rotation.json',json.dumps(rotation))
remote='/data/local/tmp/np-rollover-input.jar'
try:
 print(run('install','-r',a.apk),flush=True);run('push',a.helper,remote)
 sh('settings','put','system','accelerometer_rotation',0);sh('settings','put','system','user_rotation',0)
 sh('run-as',pkg,'rm','-f','files/41cv.nst')
 write('shared_prefs/MainActivity.xml',b'<map><string name="model">41cv</string><string name="skin/41cv">natural</string><float name="speed" value="1.0" /></map>')
 sh('am','start','-W','-n',pkg+'/.MainActivity');ready('41cv')
 def helper(method,*params):
  result=sh('uiautomator','runtest',remote,'/system/framework/android.test.base.jar','-c','org.nonpareil.test.RolloverInput#'+method,*params)
  (a.output/(method+'.log')).write_text(result);print(result,flush=True)
  if 'OK (1 test)' not in result or 'FAILURES' in result:
   (a.output/(method+'-FAIL.png')).write_bytes(run('exec-out','screencap','-p',binary=True))
   sh('uiautomator','dump','/sdcard/np-rollover-ui.xml');(a.output/(method+'-FAIL.xml')).write_text(sh('cat','/sdcard/np-rollover-ui.xml'))
   raise AssertionError(method+' failed')
 helper('testPhysical')
 def coordinates(model,keys):
   # Derive actual uniform artwork transform, matching CalcView.onDraw.
  sh('uiautomator','dump','/sdcard/np-rollover-ui.xml');nodes=list(ET.fromstring(sh('cat','/sdcard/np-rollover-ui.xml')).iter('node'))
  bounds=lambda n:list(map(int,re.findall(r'\d+',n.get('bounds',''))))
  # No action bar since 0.14 (tools/android_chrome.py face_geometry).
  view=next(n for n in nodes if n.get('class')=='android.view.View' and n.get('focusable')=='true')
  data=run('exec-out','screencap','-p',binary=True);(a.output/(model+'-before-touch.png')).write_bytes(data);width,height=Image.open(io.BytesIO(data)).size
  dump=sh('dumpsys','window','windows');m=re.search(r'type=navigationBars.*?insetsSize=Insets\{left=(\d+), top=(\d+), right=(\d+), bottom=(\d+)\}',dump);assert m
  left,_,right,bottom=map(int,m.groups());m=re.search(r'type=statusBars.*?insetsSize=Insets\{left=\d+, top=(\d+)',dump);assert m
  top=max(bounds(view)[1],int(m.group(1)))
  text=re.sub(r'#.*','',read('files/faceplates/'+model+'/'+model+'.kml').decode());image=re.search(r'global\s+.*?\bimage\s+"([^"]+)"',text,re.S).group(1)
  w,h=Image.open(io.BytesIO(read('files/faceplates/'+model+'/'+image))).size
  scale=min((width-left-right)/w,(height-bottom-top)/h)
  # A bitmap face with vertical room sits below the overlaid menu button (46 dp).
  reserve=int(46*int(re.findall(r'(?:Physical|Override) density: (\d+)',sh('wm','density'))[-1])/160+.5)
  if height-bottom-top-h*scale>=reserve:top+=reserve
  left+=(width-left-right-w*scale)/2;top+=(height-bottom-top-h*scale)/2
  params=[]
  for key,name in keys:
   m=re.search(r'button\s+'+str(key)+r'\s+image\s+"([^"]+)"\s+offset\s+(\d+)\s+(\d+)',text);assert m
   file,x,y=m.groups();bw,bh=Image.open(io.BytesIO(read('files/faceplates/'+model+'/'+file))).size
   params+=['-e','x'+name,str(left+(int(x)+bw/2)*scale),'-e','y'+name,str(top+(int(y)+bh/2)*scale)]
  return params
 params=coordinates("41cv",((73,"2"),(74,"3")))
 print('TOUCH_COORDINATES',params,flush=True);helper('testTouch',*params)
 (a.output/'after-touch.png').write_bytes(run('exec-out','screencap','-p',binary=True))
 helper('testLifecycle')
 sh('am','force-stop',pkg);sh('run-as',pkg,'rm','-f','files/15c.nst')
 write('shared_prefs/MainActivity.xml',b'<map><string name="model">15c</string><string name="skin/15c">natural</string><float name="speed" value="1.0" /></map>')
 sh('am','start','-W','-n',pkg+'/.MainActivity');ready('15c')
 helper('testVoyager',*coordinates('15c',((41,'on'),)))
finally:
 sh('am','force-stop',pkg);run('install','-r',originalapk)
 for path,data in original.items():write(path,data)
 for model in ('41cv','15c'):
  if 'files/'+model+'.nst' not in original:sh('run-as',pkg,'rm','-f','files/'+model+'.nst')
 for key,value in rotation.items():
  if value=='null':sh('settings','delete','system',key)
  else:sh('settings','put','system',key,value)
 sh('rm','-f',remote,'/sdcard/np-rollover-ui.xml');print('Original APK/states/preferences/rotation restored; app stopped.',flush=True)
