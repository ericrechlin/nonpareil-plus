/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.*;
import android.content.Intent;
import android.graphics.*;
import android.os.*;
import android.view.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;

/** Everything outside the case is transparent, so the theme's background shows past a
 *  rounded corner and not a black rectangle. For each model and orientation the pixel just outside
 *  each corner is read from the face's bitmap (alpha) and from a real screenshot (what the screen
 *  shows there, against the theme's surround). */
public final class FaceCornerTest extends AdaptiveFaceTest {
 final StringBuilder table=new StringBuilder(),bad=new StringBuilder(),black=new StringBuilder();int rounded,checked;
 /** The four corner probes of the face as the view draws it: bitmap x,y and screen x,y. */
 void corners(String what,int surround)throws Exception{
  /* A transient (the first-run hint, a dimmed frame) can sit over the face for a moment: look again before blaming a corner. */
  for(int attempt=0;;attempt++){
   ensureFocus("before the corner probe of "+what);   /* an emulator ANR dialog over the app is answered with Wait */
   Bitmap probe=getUiAutomation().takeScreenshot();check(probe!=null,"screenshot");
   int[] corner=new int[1];boolean[] same={true};
   ui(()->{RectF dst=(RectF)field(view(),"dst");int[] at=new int[2];view().getLocationOnScreen(at);
    for(int i=0;i<4;i++){int sx=Math.max(0,Math.min(probe.getWidth()-1,Math.round(at[0]+dst.left+((i&1)==0?.5f:dst.width()-.5f))));
     int sy=Math.max(0,Math.min(probe.getHeight()-1,Math.round(at[1]+dst.top+((i&2)==0?.5f:dst.height()-.5f))));
     if((probe.getPixel(sx,sy)&0xffffff)!=(surround&0xffffff))same[0]=false;}});
   probe.recycle();
   if(attempt==6&&!same[0])shot("FAIL-"+what.replace(" ","-"));
   if(same[0]||attempt>=6)break;
   Thread.sleep(700);
  }
  Bitmap shot=getUiAutomation().takeScreenshot();check(shot!=null,"screenshot");
  int[][] bm=new int[4][];float[][] sc=new float[4][];
  ui(()->{Bitmap b=bitmap();RectF dst=(RectF)field(view(),"dst");int[] at=new int[2];view().getLocationOnScreen(at);
   int w=b.getWidth(),h=b.getHeight();
   for(int i=0;i<4;i++){int x=(i&1)==0?0:w-1,y=(i&2)==0?0:h-1;
    bm[i]=new int[]{b.getPixel(x,y)};
    sc[i]=new float[]{at[0]+dst.left+(x+.5f)*dst.width()/w,at[1]+dst.top+(y+.5f)*dst.height()/h};}});
  StringBuilder row=new StringBuilder(what);
  for(int i=0;i<4;i++){
   int px=bm[i][0],alpha=px>>>24;
   int sx=Math.max(0,Math.min(shot.getWidth()-1,Math.round(sc[i][0]))),sy=Math.max(0,Math.min(shot.getHeight()-1,Math.round(sc[i][1])));
   int seen=shot.getPixel(sx,sy)&0xffffff;
   row.append(String.format(Locale.ROOT," a%d/%06x",alpha,seen));
   checked++;
   if(alpha<255)rounded++;
   /* A corner the case does not reach is transparent and shows the surround. A square case fills it, opaque. */
   /* A corner the case does not reach is transparent and shows the surround; a square case fills it, opaque. */
   if(alpha<255&&seen!=(surround&0xffffff))bad.append(what+" corner "+i+": transparent but shows "+Integer.toHexString(seen)+"\n");
   if(alpha==255&&(px&0xffffff)==0)black.append(what+" corner "+i+"\n");
  }
  shot.recycle();
  table.append(row).append('\n');
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"face-corner");check(output.mkdir()||output.isDirectory(),"output");
  int surround=activity.getColor(activity.getResources().getIdentifier("calculator_surround","color",activity.getPackageName()));
  boolean night=(activity.getResources().getConfiguration().uiMode&android.content.res.Configuration.UI_MODE_NIGHT_MASK)==android.content.res.Configuration.UI_MODE_NIGHT_YES;
  log("theme "+(night?"dark":"light")+" surround "+Integer.toHexString(surround));
  Thread.sleep(3000);waitForIdleSync();   /* the theme switch has settled */
  for(String[] m:MODELS){
   selectAdaptive(m[0]);Thread.sleep(500);waitForIdleSync();
   String first=activity.getResources().getConfiguration().orientation==2?"landscape":"portrait";
   corners(m[0]+" "+first,surround);
   rotate();Thread.sleep(500);waitForIdleSync();
   String second=activity.getResources().getConfiguration().orientation==2?"landscape":"portrait";
   check(!second.equals(first),m[0]+": rotated");
   corners(m[0]+" "+second,surround);
   rotate();Thread.sleep(300);waitForIdleSync();
   if(m[0].equals("97")||m[0].equals("12c")||m[0].equals("41cv")||m[0].equals("35"))shot("corner-"+m[0]+"-"+(night?"dark":"light"));
  }
  log(table.toString());log("opaque black corners:\n"+black);
  check(bad.length()==0,"corners that are not the surround:\n"+bad);
  check(rounded==checked,"every corner outside the case is transparent: "+rounded+" of "+checked);
  log("PASS corners: "+checked+" probed, "+rounded+" transparent");
  Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes("UTF-8"));
  result.putString("stream",log+"ALL FACE CORNER CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));result.putString("stream",log+""+table+trace.toString());finish(Activity.RESULT_CANCELED,result);}}
}
