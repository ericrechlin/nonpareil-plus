/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.os.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;

/**
 * Android Time-module continuity gate on the real Activity and shipped
 * library, HP-41CX ROM. One phase per instrumentation run; the Python runner
 * sequences phases so that close/reopen really ends and restarts the process.
 * Calculator input goes through the shipped KML host-key path (np_key).
 */
public final class TimeContinuityGateTest extends FinalArtifactTest {
 /* native/platform.c scancodes: F1..F12 are 0x1000+n; BackSpace/Return match 8/13. */
 static final int F2=0x1002,F5=0x1005,RETURN=13,BACKSPACE=8;
 File gate;
 String text()throws Exception{String[] s={null};ui(()->s[0]=FrozenDecoderTest.readText(h()));return s[0];}
 void k(int code)throws Exception{ui(()->MainActivity.key(h(),code,true));Thread.sleep(120);ui(()->MainActivity.key(h(),code,false));Thread.sleep(250);}
 void type(String s)throws Exception{for(char c:s.toCharArray())k(c);}
 /** XEQ by name, then wait until the XEQ prompt has gone (CLA needs over 0.8 s). */
 void xeq(String name)throws Exception{
  k('k');k(F5);type(name.toLowerCase(Locale.ROOT));k(F5);Thread.sleep(800);
  for(int i=0;i<50&&text().contains("XEQ");i++)Thread.sleep(100);
  check(!text().contains("XEQ"),"XEQ "+name+" completed: ["+text()+"]");
 }
 static long reg(long h,String name){
  String[] row=RegisterEditorTest.find(MainActivity.registerSnapshot(h),name,true);
  long v=Long.parseLong(row[2],16),d=0,m=1;while(v!=0){d+=(v&15)*m;m*=10;v>>>=4;}return d;
 }
 /** Clock A in hundredths of a second, read from the Phineas register row. */
 static long clockA(long h){
  String[] row=RegisterEditorTest.find(MainActivity.registerSnapshot(h),"Phineas clock: clock[0]",true);
  long v=Long.parseLong(row[2],16),d=0,m=1;while(v!=0){d+=(v&15)*m;m*=10;v>>>=4;}return d;
 }
 /** Clock A and elapsedRealtime sampled together on the UI thread. */
 long[] sample()throws Exception{long[] r=new long[2];ui(()->{r[0]=clockA(h());r[1]=SystemClock.elapsedRealtime();});return r;}
 boolean resumed()throws Exception{boolean[] r={false};ui(()->r[0]=(boolean)field(activity,"resumed"));return r[0];}
 String decision()throws Exception{String[] r={null};ui(()->r[0]=activity.lastContinuity);return r[0];}
 void freshClock(boolean alarm)throws Exception{
  // Selecting the already-loaded model keeps the live calculator, so switch
  // away first; select() then deletes 41cx.nst and opens a fresh 41CX.
  select("15c");select("41cx");Thread.sleep(1500);
  check(text().contains("MEMORY LOST"),"fresh 41CX shows MEMORY LOST: ["+text()+"]");
  k(BACKSPACE);Thread.sleep(500);
  type("9");xeq("SETIME");
  if(alarm){
   k(F5);type("alarm");k(F5);type("0");k(RETURN);k(RETURN);type("9.02");xeq("XYZALM");xeq("CLA");
   long[] due={0};ui(()->due[0]=reg(h(),"Phineas clock: alarm[0]"));
   check(due[0]%8_640_000L==3_252_000L,"XYZALM set clock A alarm to 9:02:00 ("+due[0]%8_640_000L/100.0+" s)");
  }
  long[] set={0};ui(()->set[0]=clockA(h()));long tod=set[0]%8_640_000L;
  check(tod>=3_240_000L&&tod<3_240_000L+6_000L,"SETIME 9 set clock A to 9:00 (time of day "+tod/100.0+" s)");
  k(F2);Thread.sleep(1000);
  String t=text();
  check(t!=null&&t.trim().isEmpty(),"calculator OFF, blank LCD: ["+t+"]");
  log(String.format(Locale.ROOT,"clock set by SETIME to %.2f s after midnight%s; calculator OFF (blank LCD)",tod/100.0,alarm?", ALARM message alarm due 9:02 via XYZALM":""));
 }
 void home()throws Exception{
  ui(()->activity.lastContinuity=null);
  getUiAutomation().executeShellCommand("input keyevent KEYCODE_HOME").close();
  for(int i=0;i<100&&resumed();i++)Thread.sleep(100);
  check(!resumed(),"Activity left the foreground");
 }
 long front()throws Exception{
  getUiAutomation().executeShellCommand("input keyevent KEYCODE_WAKEUP").close();
  getUiAutomation().executeShellCommand("wm dismiss-keyguard").close();
  long start=SystemClock.elapsedRealtime();
  getTargetContext().startActivity(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_REORDER_TO_FRONT));
  for(int i=0;i<100&&!resumed();i++)Thread.sleep(50);
  check(resumed(),"same Activity instance resumed");
  return SystemClock.elapsedRealtime()-start;
 }
 void within(long clockDelta,long realtimeMs,double toleranceS,String what){
  double error=clockDelta/100.0-realtimeMs/1000.0;
  log(String.format(Locale.ROOT,"%s: clock +%.2f s, elapsedRealtime +%.3f s, error %+.3f s",what,clockDelta/100.0,realtimeMs/1000.0,error));
  check(Math.abs(error)<=toleranceS,what+" error "+error+" s");
 }
 SharedPreferences prefs(){return activity.getPreferences(0);}
 int boot(){return android.provider.Settings.Global.getInt(activity.getContentResolver(),android.provider.Settings.Global.BOOT_COUNT,-1);}
 void writeJson(String name,String json)throws Exception{Files.write(new File(gate,name).toPath(),json.getBytes("UTF-8"));}
 long[] readSaved(String name)throws Exception{String[] p=new String(Files.readAllBytes(new File(gate,name).toPath()),"UTF-8").trim().split(",");return new long[]{Long.parseLong(p[0]),Long.parseLong(p[1])};}

 void background()throws Exception{
  freshClock(true);
  check(!text().contains("ALARM"),"alarm not yet shown");
  home();
  long[] before=sample();log("background start: clock "+before[0]+" (calculator stopped by onPause)");
  long seconds=Long.parseLong(args.getString("seconds","300"));
  Thread.sleep(seconds*1000);
  long latency=front();
  long[] after=sample();String d=decision();log("decision: "+d+"; resume latency "+latency+" ms");
  check(d!=null&&d.contains("source=elapsedRealtime")&&d.contains("reason=background"),"background decision");
  within(after[0]-before[0],after[1]-before[1],1.0,"5-minute background");
  boolean seen=false;String t="";
  for(int i=0;i<50&&!seen;i++){t=text();seen=t.contains("ALARM");if(!seen)Thread.sleep(100);}
  shot("background-alarm");log("LCD after resume ["+t+"]");
  check(seen,"alarm due during background fired on resume");
  log("PASS background: elapsed time forwarded, past-due ALARM shown by the Time ROM");
 }
 void pausedBackground()throws Exception{
  freshClock(false);
  menu(4,"Pause / Resume");ui(()->check(!MainActivity.running(h()),"user paused"));
  long[] before=sample();home();Thread.sleep(60_000);front();
  long[] after=sample();String d=decision();log("decision: "+d);
  check(after[0]==before[0],"paused clock unchanged: "+before[0]+" -> "+after[0]);
  check(d!=null&&d.contains("applied=0.000s")&&d.contains("paused"),"paused decision");
  ui(()->check(!MainActivity.running(h()),"still paused after resume"));
  log("PASS paused background: clock unchanged across "+(after[1]-before[1])+" ms");
  menu(4,"Pause / Resume");long[] r0=sample();Thread.sleep(2000);long[] r1=sample();
  within(r1[0]-r0[0],r1[1]-r0[1],0.5,"after user resume, no hidden jump");
 }
 void close(boolean pausedClose)throws Exception{
  freshClock(false);
  prefs().edit().putBoolean(TimeContinuity.KEEP,true).commit();
  if(pausedClose){menu(4,"Pause / Resume");ui(()->check(!MainActivity.running(h()),"user paused"));}
  long[] at=sample();
  ui(()->activity.finish());
  for(int i=0;i<100&&!activity.isDestroyed();i++)Thread.sleep(100);
  check(activity.isDestroyed(),"Activity destroyed");
  SharedPreferences p=getTargetContext().getSharedPreferences("MainActivity",0);
  check("41cx".equals(p.getString(TimeContinuity.MODEL,null)),"stamp written on close");
  check(p.getBoolean(TimeContinuity.RUNNING,pausedClose)==!pausedClose,"stamp running flag");
  writeJson(pausedClose?"close-paused.txt":"close.txt",at[0]+","+at[1]);
  log("PASS closed "+(pausedClose?"paused ":"")+"at clock "+at[0]+", elapsedRealtime "+at[1]+"; process ends with this run");
 }
 void reopen(boolean pausedClose)throws Exception{
  long[] at=readSaved(pausedClose?"close-paused.txt":"close.txt");
  for(int i=0;i<100&&decision()==null;i++)Thread.sleep(50);
  long[] now=sample();String d=decision();log("decision: "+d);
  check(d!=null,"closed decision present");
  if(!pausedClose){
   check(d.contains("source=elapsedRealtime")&&d.contains("reason=closed"),"closed decision");
   within(now[0]-at[0],now[1]-at[1],1.0,"close/reopen");
   log("PASS reopen: closed interval forwarded");
  }else{
   check(d.contains("applied=0.000s")&&d.contains("paused"),"paused closure not forwarded");
   double clockS=(now[0]-at[0])/100.0,closedS=(now[1]-at[1])/1000.0;
   log(String.format(Locale.ROOT,"paused close/reopen: clock +%.2f s over %.1f s closed (only time since reopen)",clockS,closedS));
   check(closedS>=55&&clockS<10,"paused closure did not advance the clock");
   log("PASS reopen paused: closed interval not forwarded");
  }
 }
 /** Injected stamps exercise the restart (wall-clock) path deterministically. */
 void inject(String label,long wallOffsetMs,boolean keep,double expectS,String expect)throws Exception{
  home();
  long[] before=sample();
  prefs().edit().putString(TimeContinuity.MODEL,"41cx").putLong(TimeContinuity.WALL,System.currentTimeMillis()-wallOffsetMs)
   .putLong(TimeContinuity.REALTIME,0).putInt(TimeContinuity.BOOT,boot()+1000).putLong(TimeContinuity.PROCESS,MainActivity.PROCESS_TOKEN+1)
   .putBoolean(TimeContinuity.RUNNING,true).putBoolean(TimeContinuity.KEEP,keep).commit();
  long latency=front();
  long[] after=sample();String d=decision();long[] cost={0};ui(()->cost[0]=activity.lastContinuityNanos);
  log(label+": "+d+"; continuity work "+cost[0]/1000+" us; resume latency "+latency+" ms");
  check(d!=null&&d.contains(expect),label+" decision");
  check(cost[0]<1_000_000_000L,label+" continuity work under 1 s");
  double got=(after[0]-before[0])/100.0;
  log(String.format(Locale.ROOT,"%s: clock +%.2f s, expected +%.2f s",label,got,expectS));
  check(Math.abs(got-expectS)<=1.0,label+" clock");
  log("PASS "+label);
 }
 void injected()throws Exception{
  freshClock(false);
  final long DAY=86_400_000L;
  inject("simulated 30-day closure (reboot, wall clock)",30*DAY,true,30*86400.0,"source=wall-clock");
  inject("wall clock 1000 days ahead, capped at 400 days",1000*DAY,true,400*86400.0,"capped=true");
  inject("wall clock moved backwards 1 hour",-3_600_000L,true,0,"negative delta ignored");
  inject("closed with keep-running setting off",120_000L,false,0,"keep-running-while-closed is off");
  prefs().edit().putBoolean(TimeContinuity.KEEP,true).commit();
  menu(44,"Keep Time module running while closed");
  check(!prefs().getBoolean(TimeContinuity.KEEP,true),"menu turns setting off");clickText("OK");
  menu(44,"Keep Time module running while closed");
  check(prefs().getBoolean(TimeContinuity.KEEP,false),"menu turns setting on");clickText("OK");
  log("PASS setting menu toggles 'Keep Time module running while closed'");
 }
 Bundle args;
 @Override public void onCreate(Bundle a){args=a==null?new Bundle():a;super.onCreate(a);}
 @Override public void onStart(){Bundle result=new Bundle();try{
  String phase=args.getString("phase","background");
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  gate=new File(activity.getCacheDir(),"time-gate");check(gate.mkdir()||gate.isDirectory(),"gate dir");
  System.load(new File(getContext().getApplicationInfo().nativeLibraryDir,"libfrozendecoder.so").getPath());
  String apk=getTargetContext().getApplicationInfo().sourceDir;File extracted=new File(getTargetContext().getApplicationInfo().nativeLibraryDir,"libnonpareil_android.so");
  String path=extracted.isFile()?extracted.getPath():apk+"!/lib/x86_64/libnonpareil_android.so";check(path.equals(FrozenDecoderTest.bind(path)),"exact installed library mapping");
  /* The continuity the gate tests is for a clock of the user's own (SETIME): "Clock from
     the device" off, or resuming would set the computer's time instead.
     The runner restores the preferences afterwards. */
  activity.getPreferences(0).edit().putBoolean(MainActivity.HOST_CLOCK,false).commit();
  MainActivity.hostClocks(0);
  log("PHASE "+phase+" pid "+android.os.Process.myPid()+" token "+MainActivity.PROCESS_TOKEN);
  switch(phase){
   case "background":background();break;
   case "paused":pausedBackground();break;
   case "close":close(false);break;
   case "reopen":reopen(false);break;
   case "close-paused":close(true);break;
   case "reopen-paused":reopen(true);break;
   case "inject":injected();break;
   default:throw new AssertionError("phase "+phase);
  }
  Files.write(new File(output,"time-"+phase+".txt").toPath(),log.toString().getBytes("UTF-8"));
  result.putString("stream",log+"TIME CONTINUITY PHASE "+phase+" PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
