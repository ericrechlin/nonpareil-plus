/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.*;
import android.content.*;
import android.os.Bundle;
import java.io.*;
import java.lang.reflect.Field;
import java.nio.file.Files;
import java.util.*;

/** Instrumentation of real Android JNI, editor controls and draft lifecycle. */
public final class RegisterEditorTest extends Instrumentation {
 static void check(boolean value,String message){if(!value)throw new AssertionError(message);}
 static StringBuilder evidence=new StringBuilder();
 /** Rotation without recreating the Activity (manifest configChanges). Shared
  *  by every gate, since every gate APK compiles this file. Turns the system
  *  rotation to landscape (true), portrait (false) or the other orientation
  *  (null); waits until this same Activity reports it, has handled the
  *  configuration change and has laid its calculator out at the new shape;
  *  then checks that no new MainActivity was created and that the native
  *  core is the one it had. Returns false if already in that orientation. */
 static boolean rotateInPlace(Instrumentation inst,MainActivity activity,Boolean landscape)throws Exception{
  Field viewField=MainActivity.class.getDeclaredField("view");viewField.setAccessible(true);
  final int[] before={0},changes={0};final long[] handle={0};
  inst.runOnMainSync(()->{before[0]=activity.getResources().getConfiguration().orientation;changes[0]=activity.configurationChanges;handle[0]=activity.registerHandle();});
  int desired=landscape==null?(before[0]==2?1:2):(landscape?2:1);
  if(before[0]==desired)return false;
  ActivityMonitor monitor=inst.addMonitor(MainActivity.class.getName(),null,false);
  try{
   inst.getUiAutomation().executeShellCommand("settings put system accelerometer_rotation 0").close();
   inst.getUiAutomation().executeShellCommand("settings put system user_rotation "+(desired==2?1:0)).close();
   final boolean[] done={false};
   for(int attempt=0;attempt<200&&!done[0];attempt++){
    inst.runOnMainSync(()->{try{android.view.View v=(android.view.View)viewField.get(activity);
     done[0]=activity.getResources().getConfiguration().orientation==desired&&activity.configurationChanges>changes[0]
      &&v!=null&&v.getWidth()>0&&(v.getWidth()>v.getHeight())==(desired==2)&&!v.isLayoutRequested();}catch(IllegalAccessException ex){throw new AssertionError(ex);}});
    if(!done[0])Thread.sleep(100);
   }
   check(done[0],"in-place rotation to "+(desired==2?"landscape":"portrait"));
   inst.waitForIdleSync();
   check(monitor.getHits()==0,"rotation created a new Activity");
   inst.runOnMainSync(()->{check(!activity.isDestroyed()&&!activity.isFinishing(),"rotated Activity destroyed");check(activity.registerHandle()==handle[0],"rotation replaced the native core");});
   return true;
  }finally{inst.removeMonitor(monitor);}
 }
 @Override public void onCreate(Bundle args){super.onCreate(args);start();}
 @Override public void onStart(){
  Bundle result=new Bundle();final Throwable[] failure={null};
  try{
   MainActivity activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
   awaitReady(activity);
   runOnMainSync(()->{try{exercise(activity);}catch(Throwable t){failure[0]=t;}});
   if(failure[0]!=null)throw new AssertionError(failure[0]);
   ui(activity);
   rotate(activity);
   result.putString("stream",evidence+"ALL REGISTER CHECKS PASS\n");finish(Activity.RESULT_OK,result);
  }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));result.putString("stream",evidence+trace.toString());finish(Activity.RESULT_CANCELED,result);}
 }
 static String[] find(String[][] snapshot,String name,boolean exact){for(int i=1;i<snapshot.length;i++)if(exact?snapshot[i][1].equals(name):snapshot[i][1].contains(name))return snapshot[i];throw new AssertionError("Missing "+name);}
 static String value(long h,int row){return MainActivity.registerSnapshot(h)[row+1][2];}
 static String apply(long h,String[][] snapshot,String[] row,String value){return MainActivity.registerApply(h,snapshot[0][0],new int[]{Integer.parseInt(row[0])},new String[]{value});}
 static void advance(long h){for(int i=0;i<20;i++)MainActivity.tick(h,.1);}
 static void key(long h,int key){MainActivity.key(h,key,true);MainActivity.tick(h,.02);MainActivity.key(h,key,false);MainActivity.tick(h,.05);}
 static void exercise(MainActivity activity)throws Exception {
  File sandbox=new File(activity.getCacheDir(),"register-test-"+UUID.randomUUID());check(sandbox.mkdir(),"sandbox");
  try{
   for(String model:new String[]{"41cv","15c","35","25","31e","01","10"}){
    long h=MainActivity.open(new File(activity.getFilesDir(),"calculators/"+model+"-adaptive/"+model+".kml").getPath());check(h!=0,"open "+model);
    try{
     MainActivity.setSpeed(h,8);advance(h);String[][] snapshot=MainActivity.registerSnapshot(h);
     String[] row=find(snapshot,model.equals("01")?": frozen_start_us[0]":": a[0]",false);int id=Integer.parseInt(row[0]);String original=row[2];
     check(MainActivity.open(new File(sandbox,"missing.kml").getPath())==0,"failed model fixture");check(snapshot[0][0].equals(MainActivity.registerSnapshot(h)[0][0]),"failed model changed identity");
     boolean running=MainActivity.running(h);check(apply(h,snapshot,row,"123")==null,"running write");check(MainActivity.running(h)==running,"write changed run flag");check(value(h,id).matches("0*123"),"exact live write");
     MainActivity.pause(h,true);String exact=model.equals("01")?"0020000000000001":"1";check(apply(h,snapshot,row,exact)==null,"paused write");check(!MainActivity.running(h),"paused changed");
     File state=new File(sandbox,model+".nst");check(MainActivity.state(h,state.getPath(),true),"state save");check(apply(h,snapshot,row,"2")==null,"second write");
     File invalid=new File(sandbox,"invalid.nst");Files.write(invalid.toPath(),"<invalid/>".getBytes("UTF-8"));check(!MainActivity.state(h,invalid.getPath(),false),"reject bad state");check(snapshot[0][0].equals(MainActivity.registerSnapshot(h)[0][0]),"failed state invalidated identity");
     check(MainActivity.state(h,state.getPath(),false),"state restore");check(!snapshot[0][0].equals(MainActivity.registerSnapshot(h)[0][0]),"state identity not invalidated");check(value(h,id).replaceFirst("^0+","").equals(exact.replaceFirst("^0+","")),"state exact roundtrip");check(apply(h,snapshot,row,"3")!=null,"stale write accepted");
     snapshot=MainActivity.registerSnapshot(h);
     for(String bad:new String[]{"","-1","+1"," 1","1 ","0x","G","10000000000000000"}){String before=value(h,id);check(apply(h,snapshot,row,bad)!=null,"accepted "+bad);check(value(h,id).equals(before),"failed write changed value");check(!MainActivity.running(h),"failed write resumed");}
     check(apply(h,snapshot,row,original)==null,"restore CPU register");
     boolean algebraic=model.equals("01")||model.equals("10");if(!algebraic){check(snapshot[1][1].equals("T")&&snapshot[2][1].equals("Z")&&snapshot[3][1].equals("Y"),"stack order");}else check(snapshot[1][1].contains("algebraic"),"invented RPN stack");
     find(snapshot,"(return)",false);
     for(String[] r:snapshot)if(r.length==12&&r[7].equals("0"))check(apply(h,snapshot,r,"1")!=null,"read-only accepted");
     MainActivity.pause(h,false);advance(h);
     if(model.equals("15c")){MainActivity.pointer(h,29,315,true);advance(h);MainActivity.pointer(h,29,315,false);advance(h);}
     int[] keys=model.equals("01")?new int[]{'c','7','*','6','='}:model.equals("10")?new int[]{'c','2','+','3','+'}:new int[]{8,'0',8,'2',13,'3','+'};
     for(int k:keys)key(h,k);
     String report=MainActivity.inspect(h,false);String display;
     if(model.equals("41cv")||model.equals("15c")){java.util.regex.Matcher match=java.util.regex.Pattern.compile("(?m)^\\s*X\\s+([^\\r\\n]+)").matcher(report);check(match.find(),report);display=match.group(1).split("  ",2)[0].trim();}else display=find(MainActivity.registerSnapshot(h),algebraic?"Display":"display",false)[2].trim();evidence.append("ARITHMETIC ").append(model).append(' ').append(display).append('\n');
     check(Double.parseDouble(display.replace("A", "").replace(" ", ""))==(model.equals("01")?42:5),"arithmetic display "+model+": "+display);
     check(MainActivity.running(h),"arithmetic paused");
     MainActivity.reset(h);check(!snapshot[0][0].equals(MainActivity.registerSnapshot(h)[0][0]),"reset identity");
     evidence.append("PASS ").append(model).append(" JNI live/paused exact writes, validation, stack, state/reset identity\n");
    }finally{MainActivity.close(h);}
   }
   long h=MainActivity.open(new File(activity.getFilesDir(),"calculators/97-adaptive/97.kml").getPath());check(h!=0,"97");try{
    MainActivity.pause(h,true);String[][] s=MainActivity.registerSnapshot(h);String[] t=find(s,"T",true),pick=find(s,": key_head[0]",false);String before=t[2];
    check(MainActivity.registerApply(h,s[0][0],new int[]{Integer.parseInt(t[0]),Integer.parseInt(pick[0])},new String[]{"123","7"})!=null,"PICK batch accepted");check(value(h,Integer.parseInt(t[0])).equals(before),"PICK partial write");
   }finally{MainActivity.close(h);}
  }finally{File[] files=sandbox.listFiles();if(files!=null)for(File file:files)file.delete();sandbox.delete();}
 }
 void awaitReady(MainActivity activity)throws Exception {boolean[] ready={false};for(int attempt=0;attempt<300&&!ready[0];attempt++){runOnMainSync(()->ready[0]=activity.registerHandle()!=0);if(!ready[0])Thread.sleep(100);}check(ready[0],"Activity startup ready");waitForIdleSync();}
 void rotate(MainActivity activity)throws Exception {
  Field field=MainActivity.class.getDeclaredField("registerEditor");field.setAccessible(true);
  onUi(()->{RegisterEditor editor=(RegisterEditor)field.get(activity);editor.show();for(RegisterEditor.Row row:editor.rows.values())if(row.editable()){row.draft="ABCD";break;}check(editor.dirty(),"rotation fixture");});
  for(int action:new int[]{1,3,5,20}){
   onUi(()->{android.widget.PopupMenu menu=new android.widget.PopupMenu(activity,new android.view.View(activity));android.view.MenuItem item=menu.getMenu().add(0,action,0,"transition test");check(activity.onOptionsItemSelected(item),"menu transition handled");RegisterEditor editor=(RegisterEditor)field.get(activity);check(editor.guardDialog!=null&&editor.guardDialog.isShowing(),"missing actual menu draft guard "+action);editor.guardDialog.getButton(AlertDialog.BUTTON_NEUTRAL).performClick();});
   onUi(()->check(((RegisterEditor)field.get(activity)).dirty(),"menu Cancel lost draft"));
  }
  // Rotation happens in place: the same core, so the open editor keeps its
  // window and drafts, and they are not stale (Apply stays valid).
  check(rotateInPlace(this,activity,null),"rotation fixture orientation");
  onUi(()->{RegisterEditor editor=(RegisterEditor)field.get(activity);check(editor.dirty()&&!editor.stale,"in-place rotation draft/identity");check(editor.dialog!=null&&editor.dialog.isShowing(),"editor in-place rotation visibility");boolean found=false;for(RegisterEditor.Row row:editor.rows.values())if("ABCD".equals(row.draft))found=true;check(found,"in-place rotation exact draft");});
  evidence.append("PASS in-place rotation keeps the editor open with its draft, not stale\n");
  // Recreation (process death, configuration changes not handled in place)
  // restores the drafts from the saved instance state and refuses to apply
  // them to a core that may differ.
  ActivityMonitor monitor=addMonitor(MainActivity.class.getName(),null,false);
  try{
   runOnMainSync(activity::recreate);
   MainActivity recreated=(MainActivity)monitor.waitForActivityWithTimeout(10000);check(recreated!=null&&recreated!=activity,"actual recreation");awaitReady(recreated);
   onUi(()->{RegisterEditor editor=(RegisterEditor)field.get(recreated);check(editor.dirty()&&editor.stale,"recreation draft/identity");check(editor.dialog!=null&&editor.dialog.isShowing(),"editor recreation visibility");boolean found=false;for(RegisterEditor.Row row:editor.rows.values())if("ABCD".equals(row.draft))found=true;check(found,"recreation exact draft");check(!editor.applyPending(),"recreation stale Apply");editor.discard();editor.close();});
   evidence.append("PASS recreation preserves draft text and rejects stale Apply\n");
  }finally{removeMonitor(monitor);}
 }
 interface Checked {void run() throws Exception;}
 void onUi(Checked action)throws Exception {final Throwable[] error={null};runOnMainSync(()->{try{action.run();}catch(Throwable t){error[0]=t;}});waitForIdleSync();if(error[0]!=null)throw new AssertionError(error[0]);}
 void ui(MainActivity activity)throws Exception {
  Field handle=MainActivity.class.getDeclaredField("handle");handle.setAccessible(true);long original=handle.getLong(activity);
  long h=MainActivity.open(new File(activity.getFilesDir(),"calculators/41cv-adaptive/41cv.kml").getPath());check(h!=0,"UI model");onUi(()->handle.setLong(activity,h));
  RegisterEditor editor=new RegisterEditor(activity,null);
  final int[] proceeds={0};
  try{onUi(()->{
   MainActivity.pause(h,true);editor.show();RegisterEditor.Row row=editor.rows.values().iterator().next();String old=row.data[2];
   RegisterEditor.Holder holder=editor.new Holder();holder.bind(row);holder.input.requestFocus();holder.input.setText("123");editor.refresh();check(holder.input.getText().toString().equals("123"),"focused draft overwritten");check(row.draft.equals("123"),"missing draft");
   check(MainActivity.registerApply(h,editor.generation,new int[]{row.id()},new String[]{"456"})==null,"live change fixture");editor.refresh();holder.update();check(row.data[2].matches("0*456")&&holder.input.getText().toString().equals("123"),"live/draft separation");
   editor.filter="no matching register";editor.filterRows();check(editor.visible.isEmpty(),"filter");editor.copy();ClipboardManager cb=(ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);String copied=cb.getPrimaryClip().getItemAt(0).getText().toString();check(copied.contains("T =")&&copied.contains("(return)"),"Copy omitted hidden rows");check(row.draft.equals("123"),"Copy lost draft");
   editor.filter="";editor.filterRows();check(editor.applyPending(),"apply draft");check(value(h,row.id()).matches("0*123"),"UI apply value");check(!MainActivity.running(h),"UI auto resume");
   row.draft="456";editor.resolve("test cancel",()->proceeds[0]++);editor.guardDialog.getButton(AlertDialog.BUTTON_NEUTRAL).performClick();check(proceeds[0]==0&&editor.dirty(),"Cancel lost draft or proceeded");
   });onUi(()->{RegisterEditor.Row row=editor.rows.values().iterator().next();
   editor.resolve("test apply",()->proceeds[0]++);editor.guardDialog.getButton(AlertDialog.BUTTON_POSITIVE).performClick();check(proceeds[0]==1&&!editor.dirty()&&value(h,row.id()).matches("0*456"),"guard Apply");
   });onUi(()->{RegisterEditor.Row row=editor.rows.values().iterator().next();
   row.draft="GG";editor.resolve("test invalid",()->proceeds[0]++);editor.guardDialog.getButton(AlertDialog.BUTTON_POSITIVE).performClick();check(proceeds[0]==1&&editor.guardDialog.isShowing()&&editor.dirty(),"invalid guard proceeded");editor.guardDialog.getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
   });onUi(()->{check(proceeds[0]==2&&!editor.dirty(),"guard Discard");RegisterEditor.Row row=editor.rows.values().iterator().next();row.draft="ABCD";String saved=editor.save();RegisterEditor restored=new RegisterEditor(activity,saved);check(restored.stale&&restored.dirty(),"recreation lost draft identity");restored.refresh();check(restored.stale&&restored.rows.values().iterator().next().draft.equals("ABCD"),"stale draft rebound");check(!restored.applyPending(),"recreated draft applied");restored.discard();check(!restored.stale&&!restored.dirty(),"stale discard");restored.close();
   MainActivity.reset(h);editor.refresh();check(editor.stale&&editor.dirty(),"reset dropped pending input");editor.discard();check(!editor.stale,"discard failed");
   File mod=new File(activity.getCacheDir(),"register-hepax-"+UUID.randomUUID()+".mod");
   byte[] bytes=new byte[729+4*5188];System.arraycopy(new byte[]{'M','O','D','1',0},0,bytes,0,5);bytes[691]=7;bytes[696]=4;
   for(int i=0;i<4;i++){int offset=729+i*5188;bytes[offset+29]=0x4f;bytes[offset+30]=1;bytes[offset+31]=(byte)(i+1);bytes[offset+32]=1;bytes[offset+36]=(byte)(i+1);}Files.write(mod.toPath(),bytes);
   try{
    String token=editor.generation;check(!MainActivity.module(h,mod.getPath()+"missing"),"failed module load");check(token.equals(MainActivity.registerSnapshot(h)[0][0]),"failed module invalidated");
    check(MainActivity.module(h,mod.getPath()),"HEPAX fixture load");editor.refresh();check(!token.equals(editor.generation),"module identity");RegisterEditor.Row reloc=null;for(RegisterEditor.Row r:editor.rows.values())if(r.data[1].contains("HEPAX: rom_page[0]"))reloc=r;check(reloc!=null,"HEPAX row");
    row=editor.rows.values().iterator().next();String before=row.data[2];row.draft="123";String move=reloc.data[2].matches("0*7")?"6":"7";reloc.draft=move;check(!editor.applyPending(),"mixed HEPAX batch accepted");check(value(h,row.id()).equals(before),"mixed HEPAX partial write");editor.applyOne(reloc,move);check(value(h,row.id()).equals(before)&&editor.dirty(),"HEPAX per-row bypassed pending guard");row.draft=null;token=editor.generation;editor.applyOne(reloc,move);check(!editor.dirty()&&!token.equals(editor.generation),"HEPAX separate identity");
    token=editor.generation;check(MainActivity.moduleRemove(h,1),"module removal");editor.refresh();check(!token.equals(editor.generation),"remove identity");
    evidence.append("PASS HEPAX mixed and per-row guards, separate Apply, module success/failure identities\n");
   }finally{mod.delete();}
   MainActivity.pause(h,false);editor.refresh();editor.copy();editor.discard();check(MainActivity.running(h),"UI auto pause");
   evidence.append("PASS editor controls: focused draft, filter, full Copy, Apply/Discard/Cancel, invalid guard, recreation stale protection, reset, run/pause\n");
  });}finally{onUi(()->{editor.close();handle.setLong(activity,original);MainActivity.close(h);});}
 }
}
