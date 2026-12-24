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

/** On a device: keys are tapped on the face, the matrix
 *  grids are read from the views, and an element is edited and recalled.
 *  Build with build_matrices_test.py; run with test_matrices.py. */
public final class MatricesTest extends Instrumentation {
 MainActivity activity; String report="";
 static final int[] DIGIT={47,37,38,39,27,28,29,17,18,19};
 static void check(boolean v,String m){if(!v)throw new AssertionError(m);}
 static Object field(Object o,String name)throws Exception{
  for(Class<?> c=o.getClass();c!=null;c=c.getSuperclass())try{Field f=c.getDeclaredField(name);f.setAccessible(true);return f.get(o);}catch(NoSuchFieldException x){}
  throw new NoSuchFieldException(name);
 }
 void ui(Callable r)throws Exception{Throwable[] t={null};runOnMainSync(()->{try{r.run();}catch(Throwable x){t[0]=x;}});if(t[0]!=null)throw new AssertionError(t[0]);}
 interface Callable{void run()throws Exception;}
 void page(int p)throws Exception{ui(()->{Method m=MainActivity.class.getDeclaredMethod("showPage",int.class);m.setAccessible(true);m.invoke(activity,p);});Thread.sleep(900);waitForIdleSync();}
 static File search(File dir,String name){File[] l=dir.listFiles();if(l==null)return null;for(File f:l){if(f.getName().equals(name)&&f.getParentFile().getName().equals("15c-adaptive"))return f;if(f.isDirectory()){File g=search(f,name);if(g!=null)return g;}}return null;}
 void tap(float x,float y){long t=SystemClock.uptimeMillis();
  sendPointerSync(MotionEvent.obtain(t,t,MotionEvent.ACTION_DOWN,x,y,0));SystemClock.sleep(90);
  sendPointerSync(MotionEvent.obtain(t,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,x,y,0));SystemClock.sleep(170);}
 void key(int... codes)throws Exception{
  for(int code:codes){
   float[] at=new float[2];
   ui(()->{View v=(View)field(activity,"view");RectF d=(RectF)field(v,"dst");int[] loc=new int[2];v.getLocationOnScreen(loc);
    File face=search(activity.getFilesDir(),d.width()>d.height()?"15c.face":"15c-portrait.face");check(face!=null,"face file");
    String text=new String(Files.readAllBytes(face.toPath()),"UTF-8");
    Matcher s=Pattern.compile("(?m)^size\\s+(\\d+)\\s+(\\d+)").matcher(text);check(s.find(),"size");
    Matcher k=Pattern.compile("(?m)^key\\s+"+code+"\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)").matcher(text);check(k.find(),"key "+code);
    at[0]=loc[0]+d.left+(Float.parseFloat(k.group(1))+Float.parseFloat(k.group(3))/2)*d.width()/Float.parseFloat(s.group(1));
    at[1]=loc[1]+d.top+(Float.parseFloat(k.group(2))+Float.parseFloat(k.group(4))/2)*d.height()/Float.parseFloat(s.group(2));});
   tap(at[0],at[1]);
  }
 }
 void number(String s)throws Exception{for(char c:s.toCharArray())key(DIGIT[c-'0']);}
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
 File shots(){File d=new File(getTargetContext().getCacheDir(),"matrices-shots");d.mkdirs();return d;}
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
   activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).putExtra(MainActivity.EXTRA_MODEL,"15c").addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
   for(int i=0;i<200&&activity.registerHandle()==0;i++)Thread.sleep(100);
   Thread.sleep(4000);
   getUiAutomation().setRotation(wanted.equals("landscape")?android.view.Surface.ROTATION_90:android.view.Surface.ROTATION_0);
   int turned=0;
   for(int i=0;i<60;i++){final int[] o={0};ui(()->o[0]=activity.getResources().getConfiguration().orientation);turned=o[0];if(turned==(wanted.equals("landscape")?2:1))break;Thread.sleep(250);}
   check(turned==(wanted.equals("landscape")?2:1),"the screen is not in "+wanted);log("PASS screen in "+wanted);
   key(41,35);
   page(MainActivity.PANE_STACK);
   check(!shows("Matrices"),"no section without a matrix");log("PASS no Matrices section at first");
   page(0);
   number("2");key(36);number("3");key(42,23,11);key(42,16,37);key(42,45);
   for(char c='1';c<='6';c++){number(""+c);key(44,11);}
   number("2");key(36);number("2");key(42,23,12);key(42,16,37);
   for(char c='1';c<='4';c++){number(""+c);key(44,12);}
   key(42,45);
   key(45,16,11);check(squeeze(lcd()).equals("A 2 3"),"RCL MATRIX A shows "+lcd());
   page(MainActivity.PANE_STACK);
   check(shows("Matrix A, 2×3, RESULT")&&shows("Matrix B, 2×2"),"titles");
   String[] names={"a1,1","a1,2","a1,3","a2,1","a2,2","a2,3","b1,1","b1,2","b2,1","b2,2"};
   String[] wanted={"1","2","3","4","5","6","1","2","3","4"};
   for(int i=0;i<names.length;i++)check(element(names[i]).equals(wanted[i]+".0000"),names[i]+" is "+element(names[i]));
   log("PASS A 2x3 and B 2x2 show what was keyed");
   View cell=described("Element a2,3");tapView(cell);shot("android-matrices");
   EditText edit=(EditText)described("Selected element's value");check(edit!=null&&edit.isEnabled(),"element box");
   tapView(edit);ui(()->edit.selectAll());Thread.sleep(800);
   sendStringSync("-1.234567891E-12");waitForIdleSync();Thread.sleep(800);
   String[] typed={""};ui(()->typed[0]=edit.getText()+" shown="+edit.isShown()+" focus="+edit.hasFocus());log("typed: "+typed[0]);
   check(typed[0].startsWith("-1.234567891E-12 shown=true"),"typed into the visible box");
   Button[] set={null};for(View v:views())if(v instanceof Button&&((Button)v).getText().toString().equals("Set")&&v.getParent()==edit.getParent())set[0]=(Button)v;
   check(set[0]!=null,"Set button");shot("android-matrices-edit");
   if(activity.getResources().getConfiguration().orientation==2){
    tapDone();log("PASS landscape Done sets");
   }else{
    tapView(set[0]);
    /* A hardware Enter sets too. */
    String was=element("a1,1");tapView(described("Element a1,1"));tapView(edit);ui(()->edit.selectAll());
    sendStringSync("9");sendKeyDownUpSync(KeyEvent.KEYCODE_ENTER);waitForIdleSync();Thread.sleep(800);
    check(element("a1,1").equals("9.0000"),"Enter sets: "+element("a1,1"));log("PASS hardware Enter sets (was "+was+")");
    tapView(described("Element a2,3"));
   }
   String screen=element("a2,3");log("a2,3 after Set: "+screen);
   page(0);
   number("2");key(44,47);number("3");key(44,37);key(45,11);
   String shown=lcd();log("RCL A shows: "+shown);
   check(squeeze(shown).equals(squeeze(screen))&&shown.startsWith("-1.2346"),"read back "+shown+" / "+screen);
   log("PASS edit read back with RCL A");
   key(42,26,12);key(45,16,12);key(42,16,19);lcd();
   page(MainActivity.PANE_STACK);
   check(shows("Matrix B, 2×2, LU decomposed (B--), RESULT"),"LU title");log("PASS LU title");
   View b11=described("Element b1,1");tapView(b11);shot("android-matrices-lu");
   page(0);key(42,16,47);lcd();page(MainActivity.PANE_STACK);
   check(!shows("Matrices"),"MATRIX 0 removes the section");log("PASS MATRIX 0 removes the section");
   page(0);number("1");key(42,23,24);number("8");key(36);number("8");key(42,23,15);lcd();page(MainActivity.PANE_STACK);
   View last=described("Element e8,8");check(last!=null,"8x8");tapView(last);shot("android-matrices-8x8");
   log("PASS 8x8 last element reached by scrolling");
   result.putString("stream",report+"ALL MATRIX CHECKS PASS\n");finish(Activity.RESULT_OK,result);
  }catch(Throwable t){StringWriter w=new StringWriter();t.printStackTrace(new PrintWriter(w));try{shot("android-failed");}catch(Throwable x){}result.putString("stream",report+w);finish(Activity.RESULT_CANCELED,result);}
 }
}
