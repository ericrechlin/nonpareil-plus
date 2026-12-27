/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.content.pm.*;
import android.graphics.*;
import android.os.*;
import android.view.*;
import java.io.*;
import java.util.*;

/** 0.16 on a device.
 *  One menu, the left drawer, opened by a three-dot button at the upper
 *  left as in Emu71Android. The button is measured against five rules (the
 *  face-rules style: measured values in, violations out), and each rule is
 *  shown to catch a planted violation.
 *  Launcher shortcuts: the recent calculators as dynamic shortcuts and
 *  Add to home screen through the launcher's own pin dialog; a shortcut's
 *  intent switches the running calculator.
 *  Haptic feedback on key presses, off by default. */
public final class MenuShortcutHapticTest extends Android014Test {
 /** One measurement of the menu button, in screen pixels. */
 static final class ButtonMeasure implements Cloneable{
  int left,top,w,h,insetLeft,insetTop,tint;double behind;float density;boolean adaptive;
  /** The view had room for the reserve (46 dp above a bitmap face). */
  boolean room;
  /** The 24 dp dots and the drawn face, on screen. */
  Rect icon=new Rect(),face=new Rect();
  ButtonMeasure copy(){try{return (ButtonMeasure)clone();}catch(CloneNotSupportedException e){throw new AssertionError(e);}}
 }
 /** The menu button's rules (Emu71Android's content_main.xml button_menu and
  *  its luminance tint; the face reserve). */
 static List<String> menuButtonRules(ButtonMeasure m){
  List<String> v=new ArrayList<>();
  int dp1=Math.max(1,Math.round(m.density)),dp48=Math.round(48*m.density),dp5=Math.round(5*m.density);
  if(Math.abs(m.left-m.insetLeft)>dp1)v.add("rule 1: not at the left edge (x "+m.left+", left inset "+m.insetLeft+")");
  if(Math.abs(m.top-(m.insetTop+dp5))>dp1)v.add("rule 2: not 5 dp below the top inset (y "+m.top+", want "+(m.insetTop+dp5)+")");
  if(Math.abs(m.w-dp48)>1||Math.abs(m.h-dp48)>1)v.add("rule 3: not 48 dp square ("+m.w+"x"+m.h+", want "+dp48+")");
  if((m.behind<0.5)!=(m.tint==Color.WHITE))v.add(String.format(Locale.ROOT,"rule 4: %s dots on luminance %.2f",m.tint==Color.WHITE?"white":"black",m.behind));
  /* The reserve: a bitmap face with vertical room is placed below the
     dots. Without the room (a face that fills the view, or an adaptive face)
     the dots lie on it, as on Emu71Android, and rule 4's contrast keeps them
     legible. */
  if(!m.adaptive&&m.room&&m.icon.bottom>m.face.top)v.add("rule 5: the dots end at "+m.icon.bottom+", below the face top "+m.face.top+" though the view has room");
  return v;
 }
 /** Turn the device (in place) unless it already is in that orientation. */
 void rotateTo(boolean landscape)throws Exception{RegisterEditorTest.rotateInPlace(this,activity,landscape);Thread.sleep(500);waitForIdleSync();}
 static double luminance(int c){return (0.2126*Color.red(c)+0.7152*Color.green(c)+0.0722*Color.blue(c))/255.0;}
 ButtonMeasure measureButton(String what)throws Exception{
  Thread.sleep(600);waitForIdleSync();
  ButtonMeasure m=new ButtonMeasure();
  ui(()->{View b=(View)field(activity,"menuButton");int[] l=new int[2];b.getLocationOnScreen(l);
   m.left=l[0];m.top=l[1];m.w=b.getWidth();m.h=b.getHeight();m.tint=activity.menuTint;m.density=activity.getResources().getDisplayMetrics().density;
   WindowInsets in=activity.getWindow().getDecorView().getRootWindowInsets();m.insetLeft=in.getSystemWindowInsetLeft();m.insetTop=in.getSystemWindowInsetTop();
   int i24=Math.round(24*m.density);m.icon.set(m.left+(m.w-i24)/2,m.top+(m.h-i24)/2,m.left+(m.w+i24)/2,m.top+(m.h+i24)/2);
   RectF dst=(RectF)field(view(),"dst");int[] v=new int[2];view().getLocationOnScreen(v);
   m.face.set(Math.round(v[0]+dst.left),Math.round(v[1]+dst.top),Math.round(v[0]+dst.right),Math.round(v[1]+dst.bottom));
   m.adaptive=MainActivity.adaptive(h());
   int bottomInset=in.getSystemWindowInsetBottom(),avail=view().getHeight()-m.insetTop-bottomInset;
   m.room=avail-Math.round(dst.height())>=Math.round(46*m.density);});
  // What lies behind the button, from the screen itself: the ring of the
  // 48 dp button outside the 24 dp icon.
  Bitmap s=getUiAutomation().takeScreenshot();check(s!=null,"screenshot");
  int icon=Math.round(24*m.density),cx=m.left+m.w/2,cy=m.top+m.h/2;double sum=0;int n=0;
  for(int y=m.top;y<m.top+m.h;y+=2)for(int x=m.left;x<m.left+m.w;x+=2){
   if(Math.abs(x-cx)<icon/2+2&&Math.abs(y-cy)<icon/2+2)continue;
   if(x<0||y<0||x>=s.getWidth()||y>=s.getHeight())continue;
   sum+=luminance(s.getPixel(x,y));n++;}
  s.recycle();m.behind=n==0?0:sum/n;
  return m;
 }
 void menuButton()throws Exception{
  check(!Arrays.stream(MainActivity.class.getDeclaredFields()).anyMatch(f->f.getName().equals("overflow")||f.getName().equals("overflowPopup")),"no overflow button or popup field left");
  check(!Arrays.stream(MainActivity.class.getDeclaredMethods()).anyMatch(f->f.getName().equals("showOverflow")),"no overflow popup method left");
  ButtonMeasure sample=null;
  for(String model:new String[]{"16c","35","91","15c","65","15c adaptive"})for(boolean landscape:new boolean[]{false,true}){
   if(model.endsWith(" adaptive")){String mm=model.split(" ")[0];startPage0(mm);
    ui(()->{activity.getPreferences(0).edit().putString("skin/"+mm,"adaptive").commit();check((boolean)call("select",new Class[]{String.class},mm),"adaptive "+mm);});waitForIdleSync();}
   else startPage0(model);
   rotateTo(landscape);
   String what=model+" "+(landscape?"landscape":"portrait");
   ButtonMeasure m=measureButton(what);List<String> v=menuButtonRules(m);
   check(v.isEmpty(),what+": menu button rules: "+v);
   log(String.format(Locale.ROOT,"PASS %s: button at %d,%d %dx%d, %s dots on luminance %.2f, %s",what,m.left,m.top,m.w,m.h,m.tint==Color.WHITE?"white":"black",m.behind,
    m.adaptive?"on the adaptive face":m.room?"the face below them at "+m.face.top:"on a face that fills the view"));
   if(sample==null||(!m.adaptive&&m.room))sample=m;
  }
  rotateTo(false);ui(()->activity.getPreferences(0).edit().putString("skin/15c","stock").commit());startPage0("16c");shot("menu-button-16c");
  // Planted violations: each rule must catch its own.
  check(sample!=null,"a measurement");
  ButtonMeasure p=sample.copy();p.left+=Math.round(120*p.density);check(menuButtonRules(p).toString().contains("rule 1"),"planted right-hand button caught");
  p=sample.copy();p.top+=Math.round(20*p.density);check(menuButtonRules(p).toString().contains("rule 2"),"planted low button caught");
  p=sample.copy();p.w=p.h=Math.round(40*p.density);check(menuButtonRules(p).toString().contains("rule 3"),"planted 40 dp button caught");
  p=sample.copy();p.tint=p.tint==Color.WHITE?Color.BLACK:Color.WHITE;check(menuButtonRules(p).toString().contains("rule 4"),"planted wrong tint caught");
  p=sample.copy();p.icon=new Rect(sample.icon);p.face=new Rect(p.icon.left-10,p.icon.top-10,p.icon.right+400,p.icon.bottom+400);p.adaptive=false;p.room=true;
  check(menuButtonRules(p).toString().contains("rule 5"),"planted face over the dots despite the room caught");
  log("PASS: each of the five catches its planted violation");
  // The one menu: the button and the menu key open the drawer.
  int[] b=new int[4];ui(()->{View o=(View)field(activity,"menuButton");int[] l=new int[2];o.getLocationOnScreen(l);b[0]=l[0];b[1]=l[1];b[2]=o.getWidth();b[3]=o.getHeight();});
  touch(b[0]+b[2]/2f,b[1]+b[3]/2f,60);settle();check(drawerOpen(),"the menu button opens the drawer");shot("drawer-from-button");
  sendKeyDownUpSync(KeyEvent.KEYCODE_BACK);settle();check(!drawerShown(),"Back closes it");
  sendKeyDownUpSync(KeyEvent.KEYCODE_MENU);settle();check(drawerOpen(),"the menu key opens the same drawer");
  sendKeyDownUpSync(KeyEvent.KEYCODE_MENU);settle();
  log("PASS: the upper-left button and the menu key open the one menu, the left drawer; no overflow menu");
 }
 int haptics()throws Exception{int[] n={0};ui(()->n[0]=activity.hapticCount);return n[0];}
 boolean hapticPref()throws Exception{boolean[] on={false};ui(()->on[0]=activity.getPreferences(0).getBoolean(MainActivity.HAPTIC,false));return on[0];}
 boolean hapticChecked()throws Exception{boolean[] on={false};ui(()->{Menu m=new android.widget.PopupMenu(activity,view()).getMenu();activity.populateMenu(m,false);activity.prepareMenu(m);on[0]=m.findItem(55).isChecked();});return on[0];}
 String vibrations()throws Exception{
  ParcelFileDescriptor fd=getUiAutomation().executeShellCommand("dumpsys vibrator_manager");StringBuilder out=new StringBuilder();
  try(BufferedReader in=new BufferedReader(new InputStreamReader(new ParcelFileDescriptor.AutoCloseInputStream(fd)))){for(String line;(line=in.readLine())!=null;)out.append(line).append('\n');}
  return out.toString();
 }
 void haptic()throws Exception{
  startPage0("15c");rotateTo(false);
  check(!hapticPref()&&!hapticChecked(),"haptic feedback is off by default");
  int c=haptics();host("1");host("2");Thread.sleep(300);
  check(haptics()==c,"no haptics while off");
  menu(55,"Haptic feedback on keys");Thread.sleep(300);
  check(hapticPref()&&hapticChecked(),"View > Haptic feedback on keys turns it on, ticked");
  c=haptics();host("3");host("4");host("5");Thread.sleep(300);
  check(haptics()==c+3,"one haptic click per key press: "+(haptics()-c));
  int[] d=new int[2];ui(()->{int[] r=MainActivity.displayRect(h());RectF dst=(RectF)field(view(),"dst");int[] l=new int[2];view().getLocationOnScreen(l);
   d[0]=Math.round(l[0]+dst.left+(r[0]+r[2]/2f)*dst.width()/bitmap().getWidth());d[1]=Math.round(l[1]+dst.top+(r[1]+r[3]/2f)*dst.height()/bitmap().getHeight());});
  c=haptics();touch(d[0],d[1],60);Thread.sleep(400);check(haptics()==c,"no haptic click off the keys (the display)");
  String dump=vibrations();int ours=0;for(String line:dump.split("\n"))if(line.contains("org.nonpareil.plus"))ours++;
  check(ours>0,"the vibrator service records Nonpareil's clicks");
  menu(55,"Haptic feedback on keys");Thread.sleep(300);check(!hapticPref()&&!hapticChecked(),"turned off again");
  c=haptics();host("6");Thread.sleep(300);check(haptics()==c,"no haptics once off");
  log("PASS: off by default; View > Haptic feedback on keys gives one click per key press ("+ours+" vibrator records for Nonpareil), none off the keys, none once off");
 }
 /** Click a control in another app's window (the launcher) by its text,
  *  through accessibility: injected touches only reach this app's windows. */
 boolean clickSystem(String text)throws Exception{
  android.accessibilityservice.AccessibilityServiceInfo info=getUiAutomation().getServiceInfo();
  info.flags|=android.accessibilityservice.AccessibilityServiceInfo.FLAG_RETRIEVE_INTERACTIVE_WINDOWS;getUiAutomation().setServiceInfo(info);
  for(int attempt=0;attempt<30;attempt++){
   for(android.view.accessibility.AccessibilityWindowInfo w:getUiAutomation().getWindows()){
    android.view.accessibility.AccessibilityNodeInfo root=w.getRoot();if(root==null)continue;
    for(android.view.accessibility.AccessibilityNodeInfo n:root.findAccessibilityNodeInfosByText(text)){
     if(!text.equalsIgnoreCase(String.valueOf(n.getText()))&&!text.equalsIgnoreCase(String.valueOf(n.getContentDescription())))continue;
     for(android.view.accessibility.AccessibilityNodeInfo c=n;c!=null;c=c.getParent())
      if(c.isClickable())return c.performAction(android.view.accessibility.AccessibilityNodeInfo.ACTION_CLICK);
    }
   }
   Thread.sleep(100);
  }
  return false;
 }
 ShortcutManager shortcutManager(){return getTargetContext().getSystemService(ShortcutManager.class);}
 String model()throws Exception{String[] m={null};ui(()->m[0]=(String)field(activity,"model"));return m[0];}
 void launchShortcut(String target)throws Exception{
  getTargetContext().startActivity(activity.calculatorIntent(target).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
  for(int i=0;i<100&&!target.equals(model());i++)Thread.sleep(100);
  check(target.equals(model()),"shortcut switched the running activity to "+target);
  settle();
 }
 void shortcutWithQuestion()throws Exception{
  startPage0("41cv");
  ui(()->{MainActivity.pause(h(),true);MainActivity.memoryAction(h(),5,0,0,"CV NOTES");});
  startPage0("41cx");
  menu(46,"New HP-41 session");
  android.widget.Button[] keep={null};
  if(Build.VERSION.SDK_INT>=29)ui(()->{
   for(View root:android.view.inspector.WindowInspector.getGlobalWindowViews()){
    android.widget.Button b=root.findViewById(android.R.id.button3);
    if(b!=null&&"Keep modules".contentEquals(b.getText()))keep[0]=b;
   }
   check(keep[0]!=null,"Keep modules offered on the CX");
  });else check(!getUiAutomation().getRootInActiveWindow().findAccessibilityNodeInfosByText("Keep modules").isEmpty(),"CX question");
  sendKeyDownUpSync(KeyEvent.KEYCODE_HOME);settle();
  launchShortcut("41cv");
  boolean[] attached={false};
  ui(()->{
   MainActivity.pause(h(),true);
   check("CV NOTES".equals(MainActivity.memoryAction(h(),7,0,0,null)),"CV work restored");
   if(keep[0]!=null){
    attached[0]=keep[0].isAttachedToWindow();
    keep[0].performClick(); // Even a late button message must not clear the CV.
   }
  });
  if(keep[0]==null)attached[0]=clickSystem("Keep modules");
  settle();
  sendKeyDownUpSync(KeyEvent.KEYCODE_HOME);settle();
  launchShortcut("41cx");launchShortcut("41cv");
  ui(()->{MainActivity.pause(h(),true);
   check("CV NOTES".equals(MainActivity.memoryAction(h(),7,0,0,null)),"CX question erased CV work after Home and reopen");
   check(!attached[0],"CX question stayed open on the CV");
  });
  log("PASS: shortcut closes the old question and a late Keep modules leaves HP-41CV work intact");
 }
 void shortcuts()throws Exception{
  ShortcutManager sm=shortcutManager();check(sm!=null,"ShortcutManager");
  for(String m:new String[]{"15c","41cv","65"}){startPage0(m);Thread.sleep(1200);}
  List<ShortcutInfo> dynamic=new ArrayList<>(sm.getDynamicShortcuts());dynamic.sort(Comparator.comparingInt(ShortcutInfo::getRank));
  List<String> ids=new ArrayList<>(),labels=new ArrayList<>();for(ShortcutInfo s:dynamic){ids.add(s.getId());labels.add(String.valueOf(s.getShortLabel()));}
  check(ids.size()>=3&&ids.subList(0,3).equals(Arrays.asList("calculator-65","calculator-41cv","calculator-15c")),"recent calculators newest first: "+ids);
  check(labels.subList(0,3).equals(Arrays.asList("HP-65","HP-41CV","HP-15C")),"labels "+labels);
  for(ShortcutInfo s:dynamic.subList(0,3)){
   Intent i=s.getIntent();check(i!=null&&s.getId().equals("calculator-"+i.getStringExtra(MainActivity.EXTRA_MODEL)),"shortcut intent "+i);
   File icon=new File(getTargetContext().getFilesDir(),"shortcut-icons/"+i.getStringExtra(MainActivity.EXTRA_MODEL)+".png");
   BitmapFactory.Options o=new BitmapFactory.Options();o.inJustDecodeBounds=true;BitmapFactory.decodeFile(icon.getPath(),o);
   check(o.outWidth==432&&o.outHeight==432,"face icon "+icon+" "+o.outWidth+"x"+o.outHeight);
  }
  log("PASS: dynamic shortcuts "+labels+" (newest first), each opening its calculator, each with its face as the icon");
  // A shortcut, as the launcher starts it: the running calculator switches.
  MainActivity before=activity;Intent launch=new Intent(dynamic.get(1).getIntent()).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
  getTargetContext().startActivity(launch);
  for(int i=0;i<50&&!"41cv".equals(model());i++)Thread.sleep(100);
  check("41cv".equals(model()),"the HP-41CV shortcut opens the HP-41CV: "+model());
  check(activity==before&&!activity.isFinishing(),"the same Activity switched (onNewIntent)");
  shot("shortcut-41cv");
  log("PASS: the HP-41CV shortcut switches the running calculator to the HP-41CV");
  // Add to home screen: the launcher's own pin dialog, then a pinned shortcut.
  check(sm.isRequestPinShortcutSupported(),"the launcher supports pinned shortcuts");
  menu(54,"Add to home screen");Thread.sleep(1500);shot("pin-dialog");
  check(clickSystem("Add to home screen")||clickSystem("Add automatically")||clickSystem("Add"),"the launcher's pin dialog");
  boolean pinned=false;for(int i=0;i<50&&!pinned;i++){for(ShortcutInfo s:sm.getPinnedShortcuts())if(s.getId().equals("calculator-41cv"))pinned=true;if(!pinned)Thread.sleep(100);}
  check(pinned,"HP-41CV pinned: "+sm.getPinnedShortcuts());
  log("PASS: Calculator > Add to home screen pins the HP-41CV through the launcher's dialog");
  // The pinned shortcut on the real home screen opens its calculator.
  startPage0("15c");check("15c".equals(model()),"switched away first");
  sendKeyDownUpSync(KeyEvent.KEYCODE_HOME);Thread.sleep(2000);shot("home-screen");
  check(clickSystem("HP-41CV"),"the HP-41CV shortcut on the home screen");
  for(int i=0;i<60&&!"41cv".equals(model());i++)Thread.sleep(100);
  check("41cv".equals(model()),"the home-screen shortcut opens the HP-41CV: "+model());
  shot("from-home-41cv");
  log("PASS: the pinned HP-41CV on the home screen opens the HP-41CV");
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  getUiAutomation().executeShellCommand("settings put system accelerometer_rotation 0").close();
  if(!phase.equals("question")){menuButton();haptic();shortcuts();}
  shortcutWithQuestion();
  result.putString("stream",log+"ALL MENU SHORTCUT HAPTIC CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));try{shot("FAIL-menu-shortcut-haptic");}catch(Throwable ignored){}result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
