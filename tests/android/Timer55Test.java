/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.*;
import android.content.*;
import android.graphics.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.lang.reflect.*;
import java.nio.file.Files;
import java.util.*;
import java.util.regex.*;

/** On a device: the HP-55 in TIMER, with keys and the switch
 *  tapped on the face, shows both periods in its display, in Copy display and
 *  in Stack and Registers. Build with build_timer55_test.py; run with test_timer55.py. */
public final class Timer55Test extends Instrumentation {
 MainActivity activity; String report="";
 static final int[] DIGIT={82,72,73,74,62,63,64,52,53,54};
 static void check(boolean v,String m){if(!v)throw new AssertionError(m);}
 static Object field(Object o,String name)throws Exception{
  for(Class<?> c=o.getClass();c!=null;c=c.getSuperclass())try{Field f=c.getDeclaredField(name);f.setAccessible(true);return f.get(o);}catch(NoSuchFieldException x){}
  throw new NoSuchFieldException(name);
 }
 void ui(Callable r)throws Exception{Throwable[] t={null};runOnMainSync(()->{try{r.run();}catch(Throwable x){t[0]=x;}});if(t[0]!=null)throw new AssertionError(t[0]);}
 interface Callable{void run()throws Exception;}
 void page(int p)throws Exception{ui(()->{Method m=MainActivity.class.getDeclaredMethod("showPage",int.class);m.setAccessible(true);m.invoke(activity,p);});Thread.sleep(900);waitForIdleSync();}
 static File search(File dir,String name){File[] l=dir.listFiles();if(l==null)return null;for(File f:l){if(f.getName().equals(name)&&f.getParentFile().getName().equals("55-adaptive"))return f;if(f.isDirectory()){File g=search(f,name);if(g!=null)return g;}}return null;}
 void tap(float x,float y){long t=SystemClock.uptimeMillis();
  sendPointerSync(MotionEvent.obtain(t,t,MotionEvent.ACTION_DOWN,x,y,0));SystemClock.sleep(90);
  sendPointerSync(MotionEvent.obtain(t,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,x,y,0));SystemClock.sleep(170);}
 void key(int... codes)throws Exception{
  for(int code:codes){
   float[] at=new float[2];
   ui(()->{View v=(View)field(activity,"view");RectF d=(RectF)field(v,"dst");int[] loc=new int[2];v.getLocationOnScreen(loc);
    File face=search(activity.getFilesDir(),d.width()>d.height()?"55-landscape.face":"55.face");check(face!=null,"face file");
    String text=new String(Files.readAllBytes(face.toPath()),"UTF-8");
    Matcher s=Pattern.compile("(?m)^size\\s+(\\d+)\\s+(\\d+)").matcher(text);check(s.find(),"size");
    Matcher k=Pattern.compile("(?m)^key\\s+"+code+"\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)").matcher(text);check(k.find(),"key "+code);
    at[0]=loc[0]+d.left+(Float.parseFloat(k.group(1))+Float.parseFloat(k.group(3))/2)*d.width()/Float.parseFloat(s.group(1));
    at[1]=loc[1]+d.top+(Float.parseFloat(k.group(2))+Float.parseFloat(k.group(4))/2)*d.height()/Float.parseFloat(s.group(2));});
   tap(at[0],at[1]);
  }
 }
 void number(String s)throws Exception{for(char c:s.toCharArray())key(DIGIT[c-'0']);}
 /** Tap the printed name of a switch position (face statement "switchlabel N P"). */
 void label(int sw,int pos)throws Exception{
  float[] at=new float[2];
  ui(()->{View v=(View)field(activity,"view");RectF d=(RectF)field(v,"dst");int[] loc=new int[2];v.getLocationOnScreen(loc);
   File face=search(activity.getFilesDir(),d.width()>d.height()?"55-landscape.face":"55.face");check(face!=null,"face file");
   String text=new String(Files.readAllBytes(face.toPath()),"UTF-8");
   Matcher s=Pattern.compile("(?m)^size\\s+(\\d+)\\s+(\\d+)").matcher(text);check(s.find(),"size");
   Matcher k=Pattern.compile("(?m)^switchlabel\\s+"+sw+"\\s+"+pos+"\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)").matcher(text);check(k.find(),"switchlabel "+sw+" "+pos);
   at[0]=loc[0]+d.left+(Float.parseFloat(k.group(1))+Float.parseFloat(k.group(3))/2)*d.width()/Float.parseFloat(s.group(1));
   at[1]=loc[1]+d.top+(Float.parseFloat(k.group(2))+Float.parseFloat(k.group(4))/2)*d.height()/Float.parseFloat(s.group(2));});
  tap(at[0],at[1]);Thread.sleep(400);
 }
 String text()throws Exception{String[] r={""};ui(()->{byte[] b=MainActivity.displayText(activity.registerHandle());r[0]=b==null?"":new String(b,"UTF-8");});return r[0];}
 static final Pattern READING=Pattern.compile("^\\s*\\d+\\.\\d\\d\\.\\d\\d {2}\\d\\d$");
 void typeTime(String s)throws Exception{for(char c:s.toCharArray())key(c=='.'?83:DIGIT[c-'0']);}
 String lcd()throws Exception{Thread.sleep(2500);String[] r={""};ui(()->{byte[] b=MainActivity.displayText(activity.registerHandle());r[0]=b==null?"":new String(b,"UTF-8").trim();});return r[0];}
 static void walk(View v,List<View> out){out.add(v);if(v instanceof ViewGroup){ViewGroup g=(ViewGroup)v;for(int i=0;i<g.getChildCount();i++)walk(g.getChildAt(i),out);}}
 List<View> views()throws Exception{List<View> out=new ArrayList<>();ui(()->walk((View)field(activity,"stackValues"),out));return out;}
 View described(String d)throws Exception{for(View v:views())if(d.contentEquals(String.valueOf(v.getContentDescription())))return v;return null;}
 boolean shows(String text)throws Exception{for(View v:views())if(v instanceof TextView&&((TextView)v).getText().toString().equals(text))return true;return false;}
 String element(String name)throws Exception{View v=described("Element "+name);check(v!=null,"element "+name+" shown");String[] r={""};ui(()->r[0]=((TextView)v).getText().toString().trim());return r[0];}
 void tapView(View v)throws Exception{
  ui(()->v.requestRectangleOnScreen(new Rect(0,0,v.getWidth(),v.getHeight()),true));Thread.sleep(700);
  int[] at=new int[2];ui(()->v.getLocationOnScreen(at));tap(at[0]+v.getWidth()/2f,at[1]+v.getHeight()/2f);Thread.sleep(500);
 }
 void shot(String name)throws Exception{Thread.sleep(600);waitForIdleSync();Bitmap b=getUiAutomation().takeScreenshot();
  try(FileOutputStream o=new FileOutputStream(new File(shots(),name+".png"))){b.compress(Bitmap.CompressFormat.PNG,100,o);}}
 File shots(){File d=new File(getTargetContext().getCacheDir(),"timer55-shots");d.mkdirs();return d;}
 /** A landscape keyboard fills the screen and offers Done: tap it where it is. */
 void tapDone()throws Exception{
  android.accessibilityservice.AccessibilityServiceInfo info=getUiAutomation().getServiceInfo();
  info.flags|=android.accessibilityservice.AccessibilityServiceInfo.FLAG_RETRIEVE_INTERACTIVE_WINDOWS;
  getUiAutomation().setServiceInfo(info);
  for(int attempt=0;attempt<20;attempt++,Thread.sleep(250))
   for(android.view.accessibility.AccessibilityWindowInfo w:getUiAutomation().getWindows()){
    android.view.accessibility.AccessibilityNodeInfo root=w.getRoot();if(root==null)continue;
    for(android.view.accessibility.AccessibilityNodeInfo node:root.findAccessibilityNodeInfosByText("Done")){
     if(!"done".equalsIgnoreCase(String.valueOf(node.getText())))continue;
     Rect r=new Rect();node.getBoundsInScreen(r);long t=SystemClock.uptimeMillis();
     for(int action:new int[]{MotionEvent.ACTION_DOWN,MotionEvent.ACTION_UP}){
      MotionEvent e=MotionEvent.obtain(t,SystemClock.uptimeMillis(),action,r.exactCenterX(),r.exactCenterY(),0);
      e.setSource(InputDevice.SOURCE_TOUCHSCREEN);check(getUiAutomation().injectInputEvent(e,true),"Done tap");}
     Thread.sleep(1200);return;
    }
   }
  check(false,"the keyboard's Done button");
 }
 static String squeeze(String s){return s.replaceAll("\\s+"," ").trim();}
 void log(String s){report+=s+"\n";Bundle b=new Bundle();b.putString("stream",s+"\n");sendStatus(0,b);}
 String wanted;
 @Override public void onCreate(Bundle a){super.onCreate(a);wanted=a.getString("orientation","portrait");start();}
 @Override public void onStart(){
  Bundle result=new Bundle();
  try{
   activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).putExtra(MainActivity.EXTRA_MODEL,"55").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
   for(int i=0;i<200&&activity.registerHandle()==0;i++)Thread.sleep(100);
   Thread.sleep(4000);
   /* The first launch after the runner clears the app's files unpacks the calculators; the view exists once that is done. */
   Object built=null;
   for(int i=0;i<300&&built==null;i++){built=field(activity,"view");if(built==null)Thread.sleep(200);}
   log("view after "+(built==null?"60 s: none":"waiting")+"; model="+field(activity,"model")+" skin="+field(activity,"skin"));
   check(built!=null,"the calculator view was never built");
   getUiAutomation().setRotation(wanted.equals("landscape")?android.view.Surface.ROTATION_90:android.view.Surface.ROTATION_0);
   int turned=0;
   for(int i=0;i<60;i++){final int[] o={0};ui(()->o[0]=activity.getResources().getConfiguration().orientation);turned=o[0];if(turned==(wanted.equals("landscape")?2:1))break;Thread.sleep(250);}
   check(turned==(wanted.equals("landscape")?2:1),"the screen is not in "+wanted);log("PASS screen in "+wanted);
   key(44);typeTime("43.170992");    // CLX, then 43 h 17 min 9 s 92 in RUN
   label(1,0);                       // TIMER
   Thread.sleep(1500);String t=text().trim();
   check(t.equals("43.17.09  92"),"the handbook's time shows as "+t);log("PASS 43.170992 shows 43.17.09  92 in TIMER");
   shot("android-timer-handbook");
   label(1,2);key(44);typeTime("99.99");label(1,0);Thread.sleep(1500);
   check(text().trim().equals("0.00.00  00"),"an invalid time shows 0.00.00  00: "+text());log("PASS an invalid time shows 0.00.00  00");
   label(1,2);key(44);label(1,0);key(84);Thread.sleep(3000);key(84);Thread.sleep(1500);
   String shown=text();
   check(READING.matcher(shown).matches()&&shown.indexOf('.')!=shown.lastIndexOf('.')&&!shown.trim().equals("0.00.00  00"),"timer reading: "+shown);
   log("PASS the stopped timer reads "+shown.trim());
   shot("android-timer");
   ui(()->activity.copyDisplay());
   check(shown.equals(activity.lastCopiedDisplay),"Copy display as text: ["+activity.lastCopiedDisplay+"] vs ["+shown+"]");
   int copies=activity.copyCount;ui(()->activity.copyDisplayImage());
   check(activity.copyCount==copies+1&&"image".equals(activity.lastCopyKind),"Copy display as image");
   log("PASS Copy display as text and as image");
   page(MainActivity.PANE_STACK);
   boolean found=false;
   for(View v:views())if(v instanceof TextView&&((TextView)v).getText().toString().trim().equals(shown.trim()))found=true;
   check(found,"the X row of Stack and Registers shows "+shown.trim());
   log("PASS Stack and Registers X row shows "+shown.trim());
   shot("android-timer-stack");
   page(0);
   result.putString("stream",report+"ALL TIMER CHECKS PASS\n");finish(Activity.RESULT_OK,result);
  }catch(Throwable t){StringWriter w=new StringWriter();t.printStackTrace(new PrintWriter(w));try{shot("android-failed");}catch(Throwable x){}result.putString("stream",report+w);finish(Activity.RESULT_CANCELED,result);}
 }
}
