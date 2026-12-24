/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.graphics.*;
import android.os.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;

/** Exact shipped-library/native-state and real Activity paused-rotation gate. */
public final class PausedDisplayRepairTest extends FinalArtifactTest {
 // A running Maximum-speed Choreographer need not leave the UI queue idle.
 // Dispatch the real menu action synchronously; never wait for global idleness.
 @Override void menu(int id,String title)throws Exception{ui(()->{android.widget.PopupMenu menu=new android.widget.PopupMenu(activity,view());activity.onOptionsItemSelected(menu.getMenu().add(0,id,0,title));});Thread.sleep(200);}
 String text(long handle){return FrozenDecoderTest.readText(handle);}
 Map<String,String> words(long handle){Map<String,String> values=new TreeMap<>();String[][] rows=MainActivity.registerSnapshot(handle);check(rows!=null,"register snapshot");for(int i=1;i<rows.length;i++)if(!rows[i][5].equals("2"))values.put(rows[i][1],rows[i][2]);return values;}
 void value(String expected)throws Exception{ui(()->{String t=text(h());check(t!=null&&Double.parseDouble(t.replace("A","").replace(" ",""))==Double.parseDouble(expected),"display expected "+expected+" got ["+t+"]");});}
 void arithmetic(String model,String first,String second)throws Exception{if(model.equals("10")){host("f");host("c");}else host("0");host(first);host(model.equals("10")?"plus":"Return");host(second);host("plus");Thread.sleep(200);}
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  System.load(new File(getContext().getApplicationInfo().nativeLibraryDir,"libfrozendecoder.so").getPath());String apk=getTargetContext().getApplicationInfo().sourceDir;File extracted=new File(getTargetContext().getApplicationInfo().nativeLibraryDir,"libnonpareil_android.so");String path=extracted.isFile()?extracted.getPath():apk+"!/lib/x86_64/libnonpareil_android.so";check(path.equals(FrozenDecoderTest.bind(path)),"exact installed library mapping");log("MAPPED_LIBRARY "+path);
  select("15c");
  for(String model:new String[]{"35","25","31e","10"}){
   if(model.equals("35")){select("35");menu(30,"Emulation speed");clickText("Maximum");ui(()->check(activity.getPreferences(0).getFloat(MainActivity.speedPref("35"),-1)==0,"real Maximum selector"));arithmetic(model,"2","3");value("5");menu(4,"Pause / Resume");log("PASS exact HP35 setup: real Maximum, physical2 ENTER3 +=5, Pause");}else{select(model);arithmetic(model,"2","3");value("5");menu(4,"Pause / Resume");}
   value("5");final String[] savedText={null};final Map<String,String>[] saved=new Map[]{null};File state=new File(output,model+"-paused.nst");final File[] kml={null};
   ui(()->{check(!MainActivity.running(h()),"paused before save");savedText[0]=text(h());saved[0]=words(h());kml[0]=kmlFile();check(MainActivity.state(h(),state.getPath(),true),"save paused state");Files.write(new File(output,model+"-before.txt").toPath(),MainActivity.inspect(h(),false).getBytes("UTF-8"));});shot(model+"-before");
   ui(()->{long fresh=MainActivity.open(kml[0].getPath());check(fresh!=0,"fresh open");try{MainActivity.pause(fresh,true);check(MainActivity.state(fresh,state.getPath(),false),"fresh paused restore");check(!MainActivity.running(fresh),"fresh auto-resumed");check(savedText[0].equals(text(fresh)),"fresh rendered display changed");check(saved[0].equals(words(fresh)),"fresh CPU words changed");Bitmap image=Bitmap.createBitmap(MainActivity.width(fresh),MainActivity.height(fresh),Bitmap.Config.ARGB_8888);MainActivity.render(fresh,image);save(image,model+"-fresh-restored-native");image.recycle();}finally{MainActivity.close(fresh);}});log("PASS "+model+" fresh paused restore: exact display and CPU words");
   log("BEGIN "+model+" old-buffer physical arithmetic");menu(4,"Pause / Resume");log("RESUMED "+model+" for old-buffer fixture");arithmetic(model,"4","3");value("7");menu(4,"Pause / Resume");shot(model+"-old-buffer-7");
   ui(()->{check(!MainActivity.running(h()),"old buffer paused");check(!savedText[0].equals(text(h())),"old-buffer fixture differs");check(MainActivity.state(h(),state.getPath(),false),"old-buffer restore");check(!MainActivity.running(h()),"old-buffer auto-resumed");check(savedText[0].equals(text(h())),"stale visible frame retained");check(saved[0].equals(words(h())),"old-buffer CPU words changed");});Thread.sleep(100);shot(model+"-old-buffer-restored-5");log("PASS "+model+" old-buffer paused restore: 7 replaced by5, exact CPU words");
   {
    check(RegisterEditorTest.rotateInPlace(this,activity,null),"in-place system rotation");ready();Thread.sleep(200);
    ui(()->{check(!MainActivity.running(h()),"rotation auto-resumed");check(savedText[0].equals(text(h())),"rotation blank or changed display: ["+text(h())+"]");check(saved[0].equals(words(h())),"rotation CPU words changed");Files.write(new File(output,model+"-after.txt").toPath(),MainActivity.inspect(h(),false).getBytes("UTF-8"));});value("5");shot(model+"-paused-rotated-5");log("PASS "+model+" actual paused in-place system rotation: nonblank5, exact CPU words, pause unchanged");
   }
  }
  Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes("UTF-8"));result.putString("stream",log+"ALL PAUSED DISPLAY REPAIR CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
