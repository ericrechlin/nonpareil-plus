/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.graphics.*;
import android.os.*;
import android.view.*;
import java.io.*;
import java.nio.file.Files;
import java.util.regex.*;

/** On Android: an OFF/ON switch moves only by a slide
 *  across its middle; a tap on either side does nothing; touching it never
 *  turns the page or opens the drawer; and the same holds after an in-place
 *  rotation to the other face. The HP-35 (a new switch) and the HP-25 (one
 *  that clicked before), each in portrait and landscape; and the adaptive
 *  HP-35 and HP-35-early, whose switch is a face switch, with the position
 *  kept through in-place rotations. */
public final class PowerSwitchTest extends FinalArtifactTest {
 /** The power switch on screen (x, y, w, h). Found with the app's own hit
  *  test (MainActivity.powerSwitchAt, native np_power_switch_at) over the
  *  face, so it is the same for a bitmap face's KML switch and an adaptive
  *  face's "switch" statement at whatever size it is laid out. */
 float[] switchRect()throws Exception{float[] r=new float[4];ui(()->{Bitmap face=bitmap();int w=face.getWidth(),hh=face.getHeight(),x0=w,y0=hh,x1=-1,y1=-1;
  for(int y=0;y<hh;y+=2)for(int x=0;x<w;x+=2)if(MainActivity.powerSwitchAt(h(),x,y)){x0=Math.min(x0,x);y0=Math.min(y0,y);x1=Math.max(x1,x);y1=Math.max(y1,y);}
  check(x1>=0,"no power switch on the face "+kmlFile());
  RectF dst=(RectF)field(view(),"dst");int[] loc=new int[2];view().getLocationOnScreen(loc);float sx=dst.width()/w,sy=dst.height()/hh;
  r[0]=loc[0]+dst.left+x0*sx;r[1]=loc[1]+dst.top+y0*sy;r[2]=(x1-x0+2)*sx;r[3]=(y1-y0+2)*sy;});return r;}
 int position()throws Exception{int[] p={-1};ui(()->{File f=new File(activity.getCacheDir(),"power-switch-probe.nst");check(MainActivity.state(h(),f.getPath(),true),"save state");String xml=new String(Files.readAllBytes(f.toPath()),"UTF-8");f.delete();
  Matcher m=Pattern.compile("<switch\\b[^>]*\\bnumber=\"0\"[^>]*\\bposition=\"(\\d+)\"|<switch\\b[^>]*\\bposition=\"(\\d+)\"[^>]*\\bnumber=\"0\"").matcher(xml);check(m.find(),"switch 0 in saved state");p[0]=Integer.parseInt(m.group(1)!=null?m.group(1):m.group(2));});return p[0];}
 void calm(String what)throws Exception{int[] page={-1};boolean[] drawer={true};ui(()->{page[0]=(int)field(activity,"page");drawer[0]=activity.drawer!=null&&activity.drawer.shown();});check(page[0]==0,what+": the page turned ("+page[0]+")");check(!drawer[0],what+": the drawer opened");}
 void drag(float x0,float y0,float x1,float y1)throws Exception{
  long down=SystemClock.uptimeMillis();
  sendPointerSync(MotionEvent.obtain(down,down,MotionEvent.ACTION_DOWN,x0,y0,0));
  for(int i=1;i<=12;i++){float t=i/12f;sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_MOVE,x0+(x1-x0)*t,y0+(y1-y0)*t,0));Thread.sleep(15);}
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,x1,y1,0));Thread.sleep(500);waitForIdleSync();
 }
 /** Along the switch's length (OFF at the start, left or top): from 20% to 80% (toward ON) or back. */
 void slide(boolean on)throws Exception{float[] r=switchRect();boolean across=r[2]>=r[3];
  float a=on?.2f:.8f,b=on?.8f:.2f;
  if(across)drag(r[0]+r[2]*a,r[1]+r[3]/2,r[0]+r[2]*b,r[1]+r[3]/2);else drag(r[0]+r[2]/2,r[1]+r[3]*a,r[0]+r[2]/2,r[1]+r[3]*b);}
 void tapAt(float fraction)throws Exception{float[] r=switchRect();boolean across=r[2]>=r[3];
  if(across)touch(r[0]+r[2]*fraction,r[1]+r[3]/2,90);else touch(r[0]+r[2]/2,r[1]+r[3]*fraction,90);Thread.sleep(400);waitForIdleSync();}
 void check(String model,String face)throws Exception{
  String what=model+" "+face;int before=position();
  tapAt(.2f);check(position()==before,what+": a tap on the OFF side moved the switch");calm(what+" tap OFF side");
  tapAt(.8f);check(position()==before,what+": a tap on the ON side moved the switch");calm(what+" tap ON side");
  slide(false);int off=position();calm(what+" slide to OFF");
  slide(false);check(position()==off,what+": a second slide to OFF moved it");
  slide(true);int on=position();calm(what+" slide to ON");
  check(on!=off,what+": slides to OFF and to ON give the same position "+on);
  slide(true);check(position()==on,what+": a second slide to ON moved it");
  tapAt(.2f);check(position()==on,what+": a tap after the slides moved it");calm(what+" final tap");
  shot(model+"-"+face+"-on");
  log("PASS "+what+": taps on either side do nothing; slides set OFF ("+off+") and ON ("+on+"); no page turn, no drawer");
 }
 String display()throws Exception{
  String[] text={""};
  ui(()->text[0]=new String(MainActivity.displayText(h()),java.nio.charset.StandardCharsets.ISO_8859_1).trim());
  return text[0];
 }

 void expectDisplay(String pattern,String context)throws Exception{
  String current=display();
  for(int attempt=0;attempt<30&&!current.matches(pattern);attempt++){
   Thread.sleep(100);
   current=display();
  }
  check(current.matches(pattern),context+": LCD shows "+current);
 }

 /** Both register data and program steps must survive a real
  * OFF/ON gesture on the HP-25C. */
 void continuousMemory25C()throws Exception{
  select("25c");
  if(display().isEmpty())slide(true);
  expectDisplay("-?\\d+\\.\\d+","25C is in RUN mode");
  final int store=23, recall=24, runStop=74;
  host("0");press(store);host("3"); // clear the program's destination
  host("7");press(store);host("1"); // 7 STO 1
  control(true,1);
  expectDisplay("00","25C entered PRGM mode");
  host("8");press(store);host("3"); // program: 8 STO 3
  expectDisplay("0[23]\\s.*","25C recorded the program");
  control(true,1);
  expectDisplay("-?\\d+\\.\\d+","25C returned to RUN mode");

  slide(false);
  expectDisplay("","25C powered off");
  calm("25C power off");
  slide(true);
  expectDisplay("-?\\d+\\.\\d+","25C powered on");
  calm("25C power on");
  press(recall);host("1");
  expectDisplay("7\\.00","25C retained R1");
  press(recall);host("3");
  expectDisplay("0\\.00","25C program has not changed R3 yet");
  press(runStop); // R/S runs the saved program
  Thread.sleep(1000);
  press(recall);host("3"); // RCL 3
  expectDisplay("8\\.00","25C retained its keyed program");
  shot("25c-after-off-on");
  log("PASS 224: HP-25C R1 and keyed program survive a real OFF/ON slide");
 }

 @Override public void onStart(){Bundle result=new Bundle();ActivityMonitor monitor=null;try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  monitor=addMonitor(MainActivity.class.getName(),null,false);
  getUiAutomation().executeShellCommand("settings put system accelerometer_rotation 0").close();
  getUiAutomation().executeShellCommand("settings put system user_rotation 0").close();Thread.sleep(1500);
  if("25c-memory".equals(phase)){
   continuousMemory25C();
  }else{
  for(String model:new String[]{"35","25"}){
   select(model);
   RegisterEditorTest.rotateInPlace(this,activity,false);Thread.sleep(500);
   check(model,"portrait");
   check(RegisterEditorTest.rotateInPlace(this,activity,true),model+" in-place rotation to landscape");Thread.sleep(500);
   String skin=(String)field(activity,"skin");check("adaptive".equals(skin),model+": the adaptive face stays after rotation ("+skin+")");   /* Auto opens the adaptive face, which fits either orientation */
   check(model,"landscape");
   RegisterEditorTest.rotateInPlace(this,activity,false);
  }
  // The adaptive HP-35s: switch 0 is a face switch.
  /* 88: the early 35 is firmware of the 35, not a model that can be selected. */
  for(String model:new String[]{"35"}){
   select(model);
   ui(()->{activity.getPreferences(0).edit().putString("skin/"+model,"adaptive").commit();check((boolean)call("select",new Class[]{String.class},model),"select "+model+" adaptive");});
   waitForIdleSync();Thread.sleep(500);
   check("adaptive".equals(field(activity,"skin")),model+": adaptive face");
   RegisterEditorTest.rotateInPlace(this,activity,false);Thread.sleep(500);
   check(model,"adaptive-portrait");
   slide(false);int off=position();
   check(RegisterEditorTest.rotateInPlace(this,activity,true),model+" adaptive in-place rotation to landscape");Thread.sleep(500);
   check("adaptive".equals(field(activity,"skin")),model+": still the adaptive face in landscape");
   check(position()==off,model+" adaptive: OFF ("+off+") did not survive the in-place rotation: "+position());
   shot(model+"-adaptive-landscape-off");
   check(model,"adaptive-landscape");
   int on=position();
   check(RegisterEditorTest.rotateInPlace(this,activity,false),model+" adaptive in-place rotation back to portrait");Thread.sleep(500);
   check(position()==on,model+" adaptive: ON ("+on+") did not survive the rotation back: "+position());
   log("PASS "+model+" adaptive: OFF and ON each survive an in-place rotation (the face re-laid out, same core)");
  }
  }
  check(monitor.getHits()==0,"a second MainActivity was created");
  result.putString("stream",log+"ALL POWER SWITCH CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));try{shot("FAIL-power");}catch(Throwable ignored){}result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}
 finally{if(monitor!=null)removeMonitor(monitor);}}
}
