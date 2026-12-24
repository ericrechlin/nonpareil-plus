/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.os.Bundle;
import android.widget.Button;
import java.io.File;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/** On the Android debug APK: an HP-41 program whose name is already in program memory is
 *  asked about. The HP-41 takes two programs of one name but runs only the last. On the HP-41CV: the first load
 *  is the usual Import question; the second names the program as already there and offers Replace, Keep both
 *  and Cancel (a screenshot of the dialog is kept); Cancel changes nothing, Keep both adds a second copy
 *  (so the memory then has no room for a third), Replace takes the old ones out and leaves one even then. */
public final class DuplicateNamesTest extends FinalArtifactTest {
 private ProgramLibrary.Program program;
 private ProgramLibrary.Book book;

 private int programs()throws Exception{
  final int[] n={0};
  ui(()->{String[] list=MainActivity.progmemCatalog(h());n[0]=list==null?0:list.length;});
  return n[0];
 }
 private Button show()throws Exception{
  ui(()->activity.programLibrary.confirm(book,program));
  waitForIdleSync();Thread.sleep(500);
  final Button[] pick={null};
  ui(()->{AlertDialog d=activity.programLibrary.confirmDialog;check(d!=null&&d.isShowing(),"a dialog is up");pick[0]=d.getButton(AlertDialog.BUTTON_POSITIVE);});
  return pick[0];
 }
 private void press(int which,String name)throws Exception{
  ui(()->{Button b=activity.programLibrary.confirmDialog.getButton(which);
   check(b!=null&&b.getText().toString().equals(name),"button "+name+": "+(b==null?"missing":b.getText()));b.performClick();});
  waitForIdleSync();Thread.sleep(500);
 }

 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"duplicate-names");check(output.mkdir()||output.isDirectory(),"output");
  select("41cv");
  for(int attempt=0;attempt<100&&program==null;attempt++){   // the room is measured about a second after the calculator opens
   final ProgramLibrary.Program[] got={null};final ProgramLibrary.Book[] in={null};
   ui(()->{for(ProgramLibrary.Book b:activity.programLibrary.books())for(ProgramLibrary.Program p:b.programs)
    if(got[0]==null&&p.format.equals("hp41")&&p.room>=0&&p.lacking==0&&p.bytes>0&&p.bytes<150){got[0]=p;in[0]=b;}});
   program=got[0];book=in[0];
   if(program==null)Thread.sleep(200);
  }
  check(program!=null,"a small HP-41 program");
  int before=programs();

  Button first=show();
  check(first.getText().toString().equals("Import"),"first load asks the usual question: "+first.getText());
  press(AlertDialog.BUTTON_POSITIVE,"Import");
  int one=programs();
  check(one==before+1,"first load adds the program: "+before+" -> "+one);

  show();
  ui(()->{String message=MainActivity.programLibraryDuplicates(h(),activity.programLibrary.handle(),program.index);
   check(!message.isEmpty()&&message.startsWith("\""),"the name is reported: "+message);
   TextViewHolder.text=((android.widget.TextView)activity.programLibrary.confirmDialog.findViewById(android.R.id.message)).getText().toString();});
  check(TextViewHolder.text.contains("already in program memory")&&TextViewHolder.text.contains("only one of two programs"),"the question: "+TextViewHolder.text);
  check(activity.programLibrary.confirmDialog.getButton(AlertDialog.BUTTON_NEUTRAL).getText().toString().equals("Keep both"),"Keep both");
  Thread.sleep(800);shot("637-android-replace-dialog");
  press(AlertDialog.BUTTON_NEGATIVE,"Cancel");
  check(programs()==one,"Cancel changes nothing: "+programs());

  show();press(AlertDialog.BUTTON_NEUTRAL,"Keep both");
  check(programs()==one+1,"Keep both adds a second copy: "+programs());
  final int[] lacking={0};
  ui(()->{for(ProgramLibrary.Book b:activity.programLibrary.books())for(ProgramLibrary.Program p:b.programs)
   if(p.index==program.index)lacking[0]=p.lacking;});
  check(lacking[0]>0,"no room for a third copy: lacking "+lacking[0]);

  show();press(AlertDialog.BUTTON_POSITIVE,"Replace");
  check(programs()==before+1,"Replace leaves one copy: "+programs()+" (before "+before+")");
  log("PASS 637: Replace / Keep both / Cancel on the HP-41CV, with the screenshot");
  Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes(StandardCharsets.UTF_8));
  result.putString("stream",log+"ALL DUPLICATE NAME CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));
  try{shot("failure");}catch(Throwable ignored){}
  result.putString("stream",log+trace.toString());finish(Activity.RESULT_CANCELED,result);}}

 private static final class TextViewHolder{static String text="";}
}
