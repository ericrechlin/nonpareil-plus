/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.content.res.AssetManager;
import android.graphics.*;
import android.os.*;
import java.io.*;
import java.util.*;

/** 0.16 step 1 on Android: models are listed by their adaptive
 *  folders and open the adaptive face by default, with no dependence on a
 *  stock folder. Run on an APK built without stock folders
 *  (tests/android/build_stockless_apk.py) and on the normal one:
 *  - the models are exactly those with calculators/<id>-adaptive/<id>.kml;
 *  - each one opens its adaptive face under Auto (no skin stored), from its
 *    adaptive folder, drawn (not blank);
 *  - "natural" and "stock" open the stock face where the package has it and
 *    fall back to the adaptive face where it has not. */
public final class StocklessTest extends FinalArtifactTest {
 String skin()throws Exception{String[] s={null};ui(()->s[0]=(String)field(activity,"skin"));return s[0];}
 void open(String m,String stored)throws Exception{
  ui(()->{new File(activity.getFilesDir(),m+".nst").delete();
   SharedPreferences.Editor e=activity.getPreferences(0).edit();if(stored==null)e.remove("skin/"+m);else e.putString("skin/"+m,stored);e.commit();
   check((boolean)call("select",new Class[]{String.class},m),"select "+m+" "+stored);});
  Thread.sleep(300);waitForIdleSync();
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  AssetManager assets=getTargetContext().getAssets();
  TreeSet<String> adaptive=new TreeSet<>(),stock=new TreeSet<>();
  for(String dir:assets.list("calculators")){
   String id=MainActivity.modelOfFolder(dir);
   try(InputStream in=assets.open("calculators/"+dir+"/"+id+".kml")){(dir.endsWith("-adaptive")?adaptive:stock).add(id);}catch(IOException notModel){}
  }
  boolean stockless=stock.isEmpty();
  log("APK assets: "+adaptive.size()+" adaptive folders, "+stock.size()+" stock folders"+(stockless?" (stockless package)":""));
  String[] models;{String[][] m={null};ui(()->m[0]=(String[])field(activity,"models"));models=m[0];}
  check(new TreeSet<>(Arrays.asList(models)).equals(stockless?adaptive:new TreeSet<String>(){{addAll(adaptive);addAll(stock);}}),
   "models listed by folder: "+Arrays.toString(models)+" vs adaptive "+adaptive);
  log("PASS the model list is the "+models.length+" models found by folder"+(stockless?", every one from its adaptive folder":""));
  for(String m:adaptive){
   open(m,null);
   check("adaptive".equals(skin()),m+": Auto opens the adaptive face, not "+skin());
   File kml=(File)call("resolveKml",new Class[]{String.class,String.class},m,"adaptive");
   check(kml.getPath().endsWith("calculators/"+m+"-adaptive/"+m+".kml")&&kml.isFile(),m+": from its adaptive folder: "+kml);
   boolean[] drawn={false};ui(()->{check(MainActivity.adaptive(h()),m+": adaptive core");Bitmap b=bitmap();int[] px=new int[b.getWidth()];
    for(int y=b.getHeight()/4;y<b.getHeight()*3/4&&!drawn[0];y+=b.getHeight()/8){b.getPixels(px,0,b.getWidth(),0,y,b.getWidth(),1);for(int x=1;x<px.length;x++)if(px[x]!=px[0]){drawn[0]=true;break;}}});
   check(drawn[0],m+": the adaptive face is drawn");
   for(String stored:new String[]{"natural","stock"}){
    open(m,stored);
    boolean has=stock.contains(m);
    check(has?!"adaptive".equals(skin()):"adaptive".equals(skin()),m+": "+stored+" opens "+skin()+(has?" (want the stock face)":" (want the adaptive face, no stock folder)"));
   }
   open(m,null);
  }
  log("PASS all "+adaptive.size()+" models open their adaptive face under Auto, from calculators/<id>-adaptive; "
   +(stockless?"natural and stock fall back to it (no stock folders)":"natural and stock open the stock faces"));
  result.putString("stream",log+"ALL STOCKLESS CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));try{shot("FAIL-stockless");}catch(Throwable ignored){}result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
