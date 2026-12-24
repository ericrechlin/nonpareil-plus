/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.RectF;
import android.os.Bundle;
import java.io.File;
import java.io.PrintWriter;
import java.io.StringWriter;

/** Run the production Android card painter over a loaded HP-97 at three zooms. */
public final class Hp97TrayTest extends FinalArtifactTest {
 void trayPixels(String action)throws Exception{
  ui(()->{
   activity.syncInsertedCard();
   long handle=h();
   int width=MainActivity.width(handle),height=MainActivity.height(handle);
   try{
    for(int scale=1;scale<=3;scale++){
     int w=600*scale,hh=533*scale;
     check(MainActivity.setRenderSize(handle,w,hh),"HP-97 render size");
     int[] g=MainActivity.cardBandGeometry(handle);
     check(g!=null&&g.length>=34,"HP-97 authored tray");
     Bitmap frame=Bitmap.createBitmap(w,hh,Bitmap.Config.ARGB_8888);
     MainActivity.render(handle,frame);
     int[][] probes={{g[2]/2,0},{g[2]/2,g[3]-1},{g[2]-2,g[3]/2}};
     int[] empty=new int[probes.length];
     for(int i=0;i<probes.length;i++)empty[i]=frame.getPixel(g[0]+probes[i][0],g[1]+probes[i][1]);
     int cx=g[0]+g[2]/2,cy=g[1]+g[3]/2,center=frame.getPixel(cx,cy);
     if(scale==3&&action.equals("load"))save(frame,"97-3x-empty");
     CardBand layer=new CardBand();
     layer.handheld=false;
     layer.draw(new Canvas(frame),new RectF(0,0,w,hh),w,hh,g,MainActivity.cardSlot(handle),
       (CardArt)field(activity,"cardArt"));
     check(layer.art&&frame.getPixel(cx,cy)!=center,"HP-97 card drawn in the tray");
     for(int i=0;i<probes.length;i++)check(empty[i]==frame.getPixel(g[0]+probes[i][0],g[1]+probes[i][1]),
       "HP-97 tray edge "+i+" at "+scale+"x matches empty");
     if(scale==3)save(frame,"97-3x-"+action);
     frame.recycle();
     log("PASS Android HP-97 "+action+" "+scale+"x band "+g[0]+" "+g[1]+" "+g[2]+" "+g[3]);
    }
   }finally{MainActivity.setRenderSize(handle,width,height);}
  });
 }

 @Override public void onStart(){
  Bundle result=new Bundle();
  try{
   ActivityMonitor monitor=addMonitor(MainActivity.class.getName(),null,false);
   getTargetContext().startActivity(new Intent(getTargetContext(),MainActivity.class)
     .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
   activity=(MainActivity)waitForMonitorWithTimeout(monitor,60000);
   check(activity!=null,"calculator activity started");
   long[] handle={0};
   for(int attempt=0;attempt<startupSeconds*10 && handle[0]==0;attempt++){
    ui(()->handle[0]=h());
    if(handle[0]==0)Thread.sleep(100);
   }
   check(handle[0]!=0,"calculator is ready");
   ui(()->{
    activity.getPreferences(0).edit().putString("skin/97","adaptive").commit();
    check((boolean)call("select",new Class[]{String.class},"97"),"select adaptive HP-97");
   });
   output=new File(activity.getCacheDir(),"hp97-tray");
   check(output.mkdir()||output.isDirectory(),"output folder");
   File state=new File(output,"tray.nst");
   CardLibrary.Entry[] selected={null};
   ui(()->{
    CardLibrary library=(CardLibrary)field(activity,"cardLibrary");
    library.read();
    for(CardLibrary.Entry entry:library.entries)
     if(entry.fields[1].equals("EE1-13A")){selected[0]=entry;break;}
    check(selected[0]!=null,"EE1-13A");
    check(MainActivity.libraryShow(h(),selected[0].collection.handle,selected[0].index),"Show Card");
   });
   trayPixels("show");
   ui(()->{
    check(MainActivity.libraryLoad(h(),selected[0].collection.handle,selected[0].index),"Load Card");
    check(MainActivity.state(h(),state.getPath(),true),"save the HP-97 state");
   });
   trayPixels("load");
   ui(()->{
    check(MainActivity.state(h(),state.getPath(),false),"reopen the HP-97 state");
    activity.releaseCardArt();
   });
   trayPixels("reopen");
   result.putString("stream",log+"HP-97 TRAY CHECKS PASS\n");
   finish(Activity.RESULT_OK,result);
  }catch(Throwable t){
   StringWriter trace=new StringWriter();
   t.printStackTrace(new PrintWriter(trace));
   result.putString("stream",log+trace.toString());
   finish(Activity.RESULT_CANCELED,result);
  }
 }
}
