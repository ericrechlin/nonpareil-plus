/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.*;
import android.content.*;
import android.graphics.*;
import android.os.*;
import android.view.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.regex.*;

/** RC UI gate: real MotionEvent touches, Activity rotations, shipped JNI/ROM. */
public class ReleaseCandidateTest extends FinalArtifactTest {
 int passed=0,failed=0;
 int catalogSides=488;
 @Override public void onCreate(Bundle args){if(args!=null){catalogSides=Integer.parseInt(args.getString("catalogSides","488"));}super.onCreate(args);}
 boolean cardPacing=false;
 @Override void press(int key)throws Exception{
  super.press(key);
  if(cardPacing){Thread.sleep(1000);ui(()->Files.write(new File(output,"card-key-trace.txt").toPath(),
   (field(activity,"model")+" key="+key+"\n"+MainActivity.inspect(h(),false)+"\n").getBytes("UTF-8"),
   StandardOpenOption.CREATE,StandardOpenOption.APPEND));}
 }

 // Maximum continuously redraws: global message-queue idle is not guaranteed.
 // A main-thread barrier orders prior UI work without waiting for animation to stop.
 @Override public void waitForIdleSync(){runOnMainSync(()->{});}

 void gate(String name,Action action)throws Exception {
  try{action.run();passed++;log("RC PASS "+name);}
  catch(Throwable error){failed++;StringWriter trace=new StringWriter();error.printStackTrace(new PrintWriter(trace));log("RC FAIL "+name+"\n"+trace);try{shot("FAIL-"+name);}catch(Throwable ignored){} }
 }
 void running()throws Exception{boolean[] value={false};ui(()->value[0]=MainActivity.running(h()));if(!value[0])menu(4,"Pause / Resume");}
 void rotateTo(boolean landscape)throws Exception {
  int desired=landscape?2:1;
  if(activity.getResources().getConfiguration().orientation==desired)return;
  // In place: the same Activity and native core take the new orientation.
  check(RegisterEditorTest.rotateInPlace(this,activity,landscape),"in-place rotation");
  ready();Thread.sleep(500);
  check(activity.getResources().getConfiguration().orientation==desired,"requested actual orientation");
 }
 void numeric(double expected)throws Exception {
  ui(()->{String report=MainActivity.inspect(h(),false);Matcher m=Pattern.compile("(?m)^\\s*X\\s+([+-]?[0-9]+(?:\\.[0-9]*)?(?:[eE][+-]?[0-9]+)?)\\s+\\(register 0x00[34]\\)").matcher(report);
   if(!m.find()){m=Pattern.compile("X\\s+\"([0-9 .+-]+)\"\\s+\\(display, rounded\\)").matcher(report);check(m.find(),"decoded X: "+report);}
   check(Double.parseDouble(m.group(1).replace(" ",""))==expected,"expected "+expected+": "+report);
   Files.write(new File(output,field(activity,"model")+"-last-registers.txt").toPath(),report.getBytes("UTF-8"));});
 }
 int[] keyRect(int key)throws Exception{
  String text=kml();Matcher m=Pattern.compile("(?ms)^button\\s+0*"+key+"\\s+(.*?)(?=^button|^switch|^scancode|\\z)").matcher(text);if(!m.find()){double[] k=faceKeyBox(key);return new int[]{(int)Math.round(k[0]),(int)Math.round(k[1]),(int)Math.round(k[2]),(int)Math.round(k[3])};}String body=m.group(1);
  Matcher off=Pattern.compile("offset\\s+(\\d+)\\s+(\\d+)").matcher(body);check(off.find(),"offset");int x=Integer.parseInt(off.group(1)),y=Integer.parseInt(off.group(2));
  Matcher size=Pattern.compile("size\\s+(\\d+)\\s+(\\d+)").matcher(body);int w,hh;
  if(size.find()){w=Integer.parseInt(size.group(1));hh=Integer.parseInt(size.group(2));}else{Matcher image=Pattern.compile("image\\s+\"([^\"]+)\"").matcher(body);check(image.find(),"key image");BitmapFactory.Options info=new BitmapFactory.Options();info.inJustDecodeBounds=true;BitmapFactory.decodeFile(new File(kmlFile().getParentFile(),image.group(1)).getPath(),info);w=info.outWidth;hh=info.outHeight;}
  return new int[]{x,y,w,hh};
 }
 void geometry(String model)throws Exception{
  ui(()->{
   check(bitmap().getWidth()>bitmap().getHeight(),model+" horizontal canvas");
   if(model.equals("41cv")){
    int[] r=MainActivity.displayRect(h()),left=keyRect(41),right=keyRect(81);
    check(r[2]>=4*r[3],"wide LCD (the adaptive 41 draws it at its own proportion): "+r[2]+"x"+r[3]);
    check(Math.abs((left[1]+left[3])-(right[1]+right[3]))<=1,"41 bank key bottoms align (to a pixel: an adaptive face rounds each key's edges to whole pixels)");
    check(r[1]+r[3]<keyRect(51)[1],"LCD above right bank");
   }
   if(model.equals("65")||model.equals("67")||model.equals("97")){
    int[] first=keyRect(11);for(int i=12;i<=15;i++){int[] r=keyRect(i);check(r[1]==first[1]&&r[2]==first[2]&&r[3]==first[3],"A-E row geometry");}
    if(model.equals("65")){
     // The card band and the A-E row come from the face's own KML (no skin
     // constants): the core's band (np_card_geometry_make, the formula of
     // tools/layouts.py card_band) must exist, clear of every key, switch and
     // the LCD, and sit one card gap above the A-E row; HP-65 unit 60.
     int[] band=MainActivity.cardBandGeometry(h());
     check(band!=null,"65 card band fits above A-E without overlapping keys or the LCD");
     // Np_card_geometry_make_face: the band keeps its bottom, one gap above A-E, and shrinks in height only, when the
     // stretched face's display or switches overlap it, so its height is at most the formula's and at least the core's 16 px.
     // The core sizes the band from the bank's mean pitch (native/card_presentation.c, 4e2d7e96), not the first gap.
     int pitch=(keyRect(15)[0]-first[0]+2)/4,unit=60,gap=Math.max(1,(4*pitch+unit/2)/unit),height=(57*pitch+unit/2)/unit;
     check(band[3]<=height+1&&band[3]>=16&&Math.abs(band[1]+band[3]+gap-first[1])<=1,"65 card band "+band[1]+"+"+band[3]+" and gap "+gap+" above A-E at "+first[1]);
     int[] lcd=MainActivity.displayRect(h());check(lcd[0]+lcd[2]<=band[0]||band[0]+band[2]<=lcd[0]||lcd[1]+lcd[3]<=band[1]||band[1]+band[3]<=lcd[1],"65 card band clear of the LCD (the adaptive landscape face may place it beside)");
     // Default legends drawn in the band (no card loaded).
     int white=0;Bitmap b=bitmap();for(int y=band[1];y<band[1]+band[3];y++)for(int x=band[0];x<band[0]+band[2];x++){int c=b.getPixel(x,y);if(Color.red(c)>170&&Color.green(c)>170&&Color.blue(c)>170)white++;}
     check(white>100,"65 primary-verified default legends rendered in the card band: "+white+" light pixels");
    }
   }
  });shot(model+"-horizontal");
 }
 void arithmetic(String model)throws Exception{
  select(model);running();rotateTo(true);running();
  if(model.equals("16c")){
   // Same physical DEC/entry workflow as the accepted integer gate.
   int[] ink={0};ui(()->{int[] r=MainActivity.displayRect(h());for(int yy=r[1];yy<r[1]+r[3];yy++)for(int xx=r[0];xx<r[0]+r[2];xx++)if((bitmap().getPixel(xx,yy)&0xffffff)==0)ink[0]++;});if(ink[0]<10)press(41);press(35);press(24);press(43);press(35);press(38);press(36);press(39);press(40);press(36);y(5);
  }else{
   if(model.equals("15c"))press(41);
   for(String key:new String[]{"0","2","Return","3","plus"})host(key);
   numeric(5);
  }
  shot(model+"-arithmetic-five");
 }
 void pauseRotate(String model)throws Exception{
  menu(4,"Pause / Resume");ui(()->check(!MainActivity.running(h()),"paused before rotation"));
  rotateTo(false);ui(()->check(!MainActivity.running(h()),"pause retained portrait"));
  if(model.equals("16c"))y(5);else numeric(5);shot(model+"-paused-portrait");
  rotateTo(true);ui(()->check(!MainActivity.running(h()),"pause retained landscape"));
  if(model.equals("16c"))y(5);else numeric(5);shot(model+"-paused-landscape");running();
 }
 void card(String id,String model,double result)throws Exception{
  select(model);running();rotateTo(true);running();
  // Match the established card UI gate: program subroutines must finish
  // between automated touches. Maximum changes clock pacing, never the oracle.
  menu(30,"Emulation speed");clickText("Maximum");Thread.sleep(500);
  ui(()->check(activity.getPreferences(0).getFloat(MainActivity.speedPref(model),-1)==0,"card pacing Maximum"));
  CardLibrary[] library={null};CardLibrary.Entry[] entry={null};
  ui(()->{library[0]=(CardLibrary)field(activity,"cardLibrary");library[0].read();check(library[0].entries.size()==catalogSides,"expected catalog sides "+catalogSides+", found "+library[0].entries.size());for(CardLibrary.Entry e:library[0].entries)if(e.fields[1].equals(id))entry[0]=e;check(entry[0]!=null,"card "+id);});
  menu(42,"Card library");shot(model+"-488-side-library");clickText("Close");
  // Opening the library re-reads it (CardLibrary.showPacs), closing the native
  // collections the entry above came from: take the entry from the fresh read.
  ui(()->{entry[0]=null;for(CardLibrary.Entry e:library[0].entries)if(e.fields[1].equals(id))entry[0]=e;check(entry[0]!=null,"card "+id+" after the library opened");library[0].details(entry[0],()->{});});clickText("Load card");if(!model.equals("65")&&!activity.currentModel().equals(model))clickText("HP-"+model);
  Thread.sleep(2000);running();cardPacing=true;
  if(model.equals("65")){for(int k:new int[]{84,73,72,73,13,11})press(k);}
  else{String[] inputs={"12000","13","6.75","0"};int[] keys={11,12,13,15};for(int i=0;i<inputs.length;i++){for(char c:inputs[i].toCharArray())host(c=='.'?"period":String.valueOf(c));press(keys[i]);}press(14);}
  Thread.sleep(2000);cardPacing=false;numeric(result);ui(()->check(library[0].active(model)!=null,"active labels"));shot(id+"-"+model+"-landscape");
  rotateTo(false);numeric(result);ui(()->check(((CardLibrary)field(activity,"cardLibrary")).active(model)!=null,"rotated active labels"));shot(id+"-"+model+"-portrait");
  rotateTo(true);numeric(result);
 }
 void editor()throws Exception{
  select("41cv");running();menu(43,"Edit CPU and chip registers");Thread.sleep(500);
  ui(()->{RegisterEditor e=(RegisterEditor)field(activity,"registerEditor");check(e.dialog!=null&&e.dialog.isShowing(),"editor visible");check(MainActivity.running(h()),"editor remains running");check(e.rows.size()>0,"live register rows");});
  shot("41cv-running-register-editor");ui(()->((RegisterEditor)field(activity,"registerEditor")).close());
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  if(!phase.equals("cards"))for(String model:new String[]{"35","41cv","15c","16c","65","67","97"}){
   gate(model+"-arithmetic",()->arithmetic(model));gate(model+"-geometry",()->geometry(model));gate(model+"-pause-rotation",()->pauseRotate(model));
  }
  gate("STD08A-65-373.15",()->card("STD08A","65",373.15));
  gate("BD19A-67-1920",()->card("BD19A","67",1920));
  gate("BD19A-97-1920",()->card("BD19A","97",1920));
  if(!phase.equals("cards")){gate("register-editor-running",()->editor());}
  String summary="RC SUMMARY passed="+passed+" failed="+failed;
  log(summary);Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes("UTF-8"));result.putString("stream",log+"RC GATE COMPLETE\n");finish(failed==0?Activity.RESULT_OK:Activity.RESULT_CANCELED,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));result.putString("stream",log+trace.toString());finish(Activity.RESULT_CANCELED,result);}}
}
