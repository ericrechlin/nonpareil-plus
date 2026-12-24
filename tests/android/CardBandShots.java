/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.graphics.RectF;
import android.os.*;
import java.io.*;

/** Live Activity screenshots only; numerical acceptance uses the separate established gate. */
public class CardBandShots extends ReleaseCandidateTest {
 final StringBuilder art=new StringBuilder();
 CardLibrary library()throws Exception{return (CardLibrary)field(activity,"cardLibrary");}
 CardLibrary.Entry entry(String id)throws Exception{CardLibrary.Entry chosen=null;for(CardLibrary.Entry e:library().entries)if(e.fields[1].equals(id))chosen=e;check(chosen!=null,"card "+id);return chosen;}
 void load(String model,String id)throws Exception{
  ui(()->{library().read();library().details(entry(id),()->{});});
  clickText("Load card");if(!model.equals("65")&&!activity.currentModel().equals(model))clickText("HP-"+model);Thread.sleep(1000);
 }
 boolean bandArt()throws Exception{Thread.sleep(300);boolean[] value={false};ui(()->value[0]=((CardBand)field(view(),"cardBand")).art);return value[0];}
 void tapCardBand()throws Exception{
  float[] point=new float[2];
  ui(()->{
   RectF band=((CardBand)field(view(),"cardBand")).band;
   check(band!=null,"card band");
   int[] location=new int[2];view().getLocationOnScreen(location);
   point[0]=location[0]+band.centerX();point[1]=location[1]+band.centerY();
  });
  touch(point[0],point[1],90);
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"card-band-live-shots");check(output.mkdir()||output.isDirectory(),"output");
  ui(()->activity.getPreferences(0).edit().putBoolean("card-art/original",false).commit());
  for(String model:new String[]{"65","67","97"}){
   select(model);running();menu(5,"Soft reset...");clickText("Reset");Thread.sleep(500);
   for(boolean horizontal:new boolean[]{false,true}){rotateTo(horizontal);Thread.sleep(500);ui(()->check(((CardLibrary)field(activity,"cardLibrary")).active(model)==null,"default labels"));shot(model+"-default-"+(horizontal?"landscape":"portrait"));}
   String id=model.equals("65")?"STD08A":"BD19A";
   load(model,id);
   for(boolean horizontal:new boolean[]{true,false}){rotateTo(horizontal);Thread.sleep(500);ui(()->check(((CardLibrary)field(activity,"cardLibrary")).active(model)!=null,"loaded labels"));shot(model+"-"+id+"-loaded-"+(horizontal?"landscape":"portrait"));
    ui(()->art.append(model).append(' ').append(id).append(horizontal?" landscape: ":" portrait: ").append(((CardBand)field(view(),"cardBand")).art?"original art":"text fallback").append('\n'));}
   check(bandArt(),"art starts visible with the legacy preference off");
   tapCardBand();check(!bandArt(),"tap shows the text band");
   shot(model+"-"+id+"-text-portrait");
   tapCardBand();check(bandArt(),"second tap restores the drawing");
  }
  result.putString("stream","PASS12 live default/loaded band screenshots; no numerical execution claim.\n"+art);finish(Activity.RESULT_OK,result);
 }catch(Throwable error){StringWriter trace=new StringWriter();error.printStackTrace(new PrintWriter(trace));result.putString("stream",trace.toString());finish(Activity.RESULT_CANCELED,result);}}
}
