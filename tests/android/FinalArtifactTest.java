/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.graphics.*;
import android.os.*;
import android.view.*;
import java.io.*;
import java.lang.reflect.*;
import java.nio.file.*;
import java.util.*;
import java.util.regex.*;

/** Combined frozen-APK gate. Touch input and normal Activity rendering/timing. */
public class FinalArtifactTest extends Instrumentation {
 MainActivity activity;File output;String phase="full";
 /* Startup wait for the calculator (instrumentation argument startup_seconds, default 300 s). The
    readiness poll returns as soon as the calculator is up, so a long limit costs nothing on a fast
    device; the 0.15 gate lost whole runs to a 30 s limit on a heavily loaded host. */
 int startupSeconds=300;StringBuilder log=new StringBuilder();
 interface Action{void run()throws Exception;}
 static void check(boolean b,String m){if(!b)throw new AssertionError(m);}
 void ui(Action action)throws Exception{Throwable[] error={null};runOnMainSync(()->{try{action.run();}catch(Throwable t){error[0]=t;}});if(error[0]!=null)throw new AssertionError(error[0]);}
 Object field(Object o,String name)throws Exception{Field f=o.getClass().getDeclaredField(name);f.setAccessible(true);return f.get(o);}
 Object call(String name,Class<?>[] types,Object...args)throws Exception{Method m=MainActivity.class.getDeclaredMethod(name,types);m.setAccessible(true);return m.invoke(activity,args);}
 long h(){return activity.registerHandle();}
 View view()throws Exception{return (View)field(activity,"view");}
 Bitmap bitmap()throws Exception{return (Bitmap)field(view(),"bitmap");}
 String kml()throws Exception{return new String(Files.readAllBytes(((File)call("resolveKml",new Class[]{String.class,String.class},field(activity,"model"),field(activity,"skin"))).toPath()),"UTF-8").replaceAll("(?m)#.*","");}
 File kmlFile()throws Exception{return (File)call("resolveKml",new Class[]{String.class,String.class},field(activity,"model"),field(activity,"skin"));}
 void ready()throws Exception{for(int i=0;i<startupSeconds*10;i++){boolean[] ok={false};ui(()->ok[0]=h()!=0);if(ok[0]){waitForIdleSync();return;}Thread.sleep(100);}throw new AssertionError("startup timeout");}
 void select(String model)throws Exception{ui(()->{new File(activity.getFilesDir(),model+".nst").delete();activity.getPreferences(0).edit().putString("skin/"+model,"stock").putFloat(MainActivity.speedPref(model),1f).commit();check((boolean)call("select",new Class[]{String.class},model),"select "+model);});Thread.sleep(600);waitForIdleSync();}
 void touch(float x,float y,long hold)throws Exception{long now=SystemClock.uptimeMillis();sendPointerSync(MotionEvent.obtain(now,now,MotionEvent.ACTION_DOWN,x,y,0));Thread.sleep(hold);sendPointerSync(MotionEvent.obtain(now,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,x,y,0));Thread.sleep(220);}
 void press(int number)throws Exception{control(false,number);}
 /** An adaptive face has no button blocks in its KML (every model is adaptive): a key's box in bitmap
     pixels comes from the face file the core shows at the bitmap's size, by AdaptiveFaceTest's formula (design
     size scaled, aspect limits letterboxed). Runs on the UI thread, as control() does. */
 double[] faceKeyBox(int number)throws Exception{return faceBox("key",number);}
 double[] faceBox(String word,int number)throws Exception{
  Matcher names=Pattern.compile("face\\s+\"([^\"]+)\"").matcher(kml());int W=bitmap().getWidth(),H=bitmap().getHeight();
  double r=(double)W/H,bestOut=1e9,bestLog=1e9;double[] best=null;
  /* native/face.c np_face_pick: of a portrait and a landscape face, the window's shape picks, not whichever's aspect
     limits reach furthest (the HP-10's landscape face takes 0.45-2.2, so a portrait window fits it too). */
  List<String> list=new ArrayList<>();while(names.find())list.add(names.group(1));
  boolean[] land=new boolean[list.size()];int lands=0;
  for(int i=0;i<land.length;i++){Matcher sz=Pattern.compile("(?m)^size\\s+(\\d+)\\s+(\\d+)").matcher(new String(Files.readAllBytes(new File(kmlFile().getParentFile(),list.get(i)).toPath()),"UTF-8"));if(sz.find()){land[i]=Integer.parseInt(sz.group(1))>=Integer.parseInt(sz.group(2));if(land[i])lands++;}}
  boolean byShape=list.size()==2&&lands==1&&W!=H;
  /* An orientation lock holds its face whatever the window's shape
   * (native np_set_render_size picks the locked face), so the box must come
   * from the locked face, letterboxed into the window as the core does it. */
  char lock=(char)MainActivity.orientationLock(h());
  for(int fi=0;fi<list.size();fi++){
   if(lock!=0&&list.size()==2&&lands==1&&land[fi]!=(lock=='L'))continue;
   if(lock==0&&byShape&&land[fi]!=(W>H))continue;
   String face=new String(Files.readAllBytes(new File(kmlFile().getParentFile(),list.get(fi)).toPath()),"UTF-8");
   Matcher size=Pattern.compile("(?m)^size\\s+(\\d+)\\s+(\\d+)").matcher(face),asp=Pattern.compile("(?m)^aspect\\s+([\\d.]+)\\s+([\\d.]+)").matcher(face);
   if(!size.find())continue;
   double fa=Double.parseDouble(size.group(1))/Double.parseDouble(size.group(2)),fmin,fmax;
   if(asp.find()){fmin=Double.parseDouble(asp.group(1));fmax=Double.parseDouble(asp.group(2));}
   /* 0.94 faces: `aspect free` stretches, unless Keep default proportions (on by default) holds the face's own shape. */
   else if(Pattern.compile("(?m)^aspect\\s+free\\b").matcher(face).find()){boolean keep=activity.keepProportions();fmin=keep?fa:1e-6;fmax=keep?fa:1e6;}
   else continue;
   Matcher key=Pattern.compile("(?m)^"+word+"\\s+"+number+"\\s+(-?[\\d.]+)\\s+(-?[\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)").matcher(face);
   if(!key.find())continue;
   double dw=Double.parseDouble(size.group(1)),dh=Double.parseDouble(size.group(2)),amin=fmin,amax=fmax;
   double out=r<amin?amin/r:r>amax?r/amax:1,lg=Math.abs(Math.log(r*dh/dw));
   if(out<bestOut||(out==bestOut&&lg<bestLog)){bestOut=out;bestLog=lg;best=new double[]{dw,dh,amin,amax,Double.parseDouble(key.group(1)),Double.parseDouble(key.group(2)),Double.parseDouble(key.group(3)),Double.parseDouble(key.group(4))};}
  }
  check(best!=null,word+" "+number+": no face of the skin has it");
  double sx=W/best[0],sy=H/best[1];
  /* The limits are on the stretch (sx/sy), as in np_face; a face holding its own shape does not stretch. */
  double lo=best[2]==best[3]?1:best[2],hi=best[2]==best[3]?1:best[3];
  if(sx/sy>hi)sx=sy*hi;else if(sx/sy<lo)sy=sx/lo;
  double ox=(W-best[0]*sx)/2,oy=(H-best[1]*sy)/2;
  return new double[]{ox+best[4]*sx,oy+best[5]*sy,best[6]*sx,best[7]*sy};
 }
 void faceKey(int number,float[] point)throws Exception{faceKey("key",number,point);}
 void faceKey(String word,int number,float[] point)throws Exception{
  double[] k=faceBox(word,number);RectF dst=(RectF)field(view(),"dst");int[] location=new int[2];view().getLocationOnScreen(location);
  point[0]=(float)(location[0]+dst.left+k[0]+k[2]/2);point[1]=(float)(location[1]+dst.top+k[1]+k[3]/2);
 }
 void control(boolean sw,int number)throws Exception{float[] point=new float[2];ui(()->{String text=kml();Matcher m=Pattern.compile("(?ms)^"+(sw?"switch":"button")+"\\s+0*"+number+"\\s+(.*?)(?=^button|^switch|^scancode|\\z)").matcher(text);if(!m.find()){faceKey(sw?"switch":"key",number,point);return;}String body=m.group(1);Matcher off=Pattern.compile("offset\\s+(\\d+)\\s+(\\d+)").matcher(body);check(off.find(),"offset");int x=Integer.parseInt(off.group(1)),y=Integer.parseInt(off.group(2));Matcher size=Pattern.compile("size\\s+(\\d+)\\s+(\\d+)").matcher(body);int w,hh;if(size.find()){w=Integer.parseInt(size.group(1));hh=Integer.parseInt(size.group(2));}else{Matcher image=Pattern.compile("image\\s+\"([^\"]+)\"").matcher(body);check(image.find(),"image");BitmapFactory.Options info=new BitmapFactory.Options();info.inJustDecodeBounds=true;BitmapFactory.decodeFile(new File(kmlFile().getParentFile(),image.group(1)).getPath(),info);w=info.outWidth;hh=info.outHeight;}RectF dst=(RectF)field(view(),"dst");int[] location=new int[2];view().getLocationOnScreen(location);point[0]=location[0]+dst.left+(x+w/2f)*dst.width()/bitmap().getWidth();point[1]=location[1]+dst.top+(y+hh/2f)*dst.height()/bitmap().getHeight();});touch(point[0],point[1],90);}
 void host(String key)throws Exception{int[] button={0};ui(()->{int code=key.length()==1?key.charAt(0):key.equals("Return")?65293:key.equals("plus")?43:65288;Matcher m=Pattern.compile("scancode\\s+(?:\""+Pattern.quote(key)+"\"|"+code+")\\s+map\\s+0\\s+(-?\\d+)").matcher(kml());check(m.find(),"host key "+key);button[0]=Integer.parseInt(m.group(1));});press(button[0]);}
 void save(Bitmap b,String name)throws Exception{try(OutputStream out=new FileOutputStream(new File(output,name+".png"))){check(b.compress(Bitmap.CompressFormat.PNG,100,out),"png");}}
 void shot(String name)throws Exception{Bitmap b=getUiAutomation().takeScreenshot();check(b!=null,"screenshot");save(b,name);b.recycle();}
 void y(long wanted)throws Exception{ui(()->{String[] row=RegisterEditorTest.find(MainActivity.registerSnapshot(h()),"Y",true);check(Long.parseUnsignedLong(row[2],16)==wanted,"integer Y expected "+wanted+" got "+row[2]);});}
 void log(String text){log.append(text).append('\n');Bundle progress=new Bundle();progress.putString("stream",text+"\n");sendStatus(0,progress);}
 @Override public void onCreate(Bundle args){super.onCreate(args);if(args!=null){phase=args.getString("phase","full");startupSeconds=Integer.parseInt(args.getString("startup_seconds","300"));}start();}
 void clickText(String text)throws Exception{for(int attempt=0;attempt<30;attempt++){android.view.accessibility.AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();if(root!=null)for(android.view.accessibility.AccessibilityNodeInfo n:root.findAccessibilityNodeInfosByText(text))if(text.equalsIgnoreCase(String.valueOf(n.getText()))){android.graphics.Rect rect=new android.graphics.Rect();n.getBoundsInScreen(rect);touch(rect.centerX(),rect.centerY(),60);return;}Thread.sleep(100);}throw new AssertionError("Missing UI text "+text);}

 void menu(int id,String title)throws Exception{ui(()->{android.widget.PopupMenu menu=new android.widget.PopupMenu(activity,view());activity.onOptionsItemSelected(menu.getMenu().add(0,id,0,title));});waitForIdleSync();}
}
