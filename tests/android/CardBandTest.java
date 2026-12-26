/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.res.AssetManager;
import android.graphics.*;
import android.os.Bundle;
import java.io.*;
import java.nio.file.Files;
import java.util.*;

/** Actual Android font/raster adapter plus real loaded stock/alternate geometry.
 * No card load, preference writes or interaction with other app processes.
 * Drawn cards (CardArt holds only the drawing): real pac cards (copied from the APK
 * assets, opened through the card-library JNI) on every geometry at 2x/1x/0.75x. A card with a
 * .vector drawing is switchable and its five columns draw inside the core's A-E cells and the
 * band, with the heading and nothing else beside them; a tap (showText) gives exactly the text
 * band and back; a card without a drawing, or with edited labels, is the text band. Contact
 * PNGs per card go to the app external files dir, card-band-UUID/. */
public final class CardBandTest extends Instrumentation {
 @Override public void onCreate(Bundle args){super.onCreate(args);start();}
 static void check(boolean b,String why){if(!b)throw new AssertionError(why);}
 void copy(String source,File to)throws IOException {
  AssetManager assets=getTargetContext().getAssets();String[] names=assets.list(source);
  if(names.length>0){check(to.mkdirs(),"create isolated model folder");for(String n:names)copy(source+"/"+n,new File(to,n));}
  else try(InputStream in=assets.open(source)){Files.copy(in,to.toPath());}
 }
 static void remove(File p){File[] list=p.listFiles();if(list!=null)for(File c:list)remove(c);p.delete();}
 @Override public void onStart(){
  Bundle result=new Bundle();Throwable[] error={null};
  runOnMainSync(()->{try{exercise();}catch(Throwable t){error[0]=t;}});
  if(error[0]!=null){StringWriter s=new StringWriter();error[0].printStackTrace(new PrintWriter(s));result.putString("stream",s.toString());finish(Activity.RESULT_CANCELED,result);}
  else{result.putString("stream","PASS12 geometries/scales; independent Android glyph raster containment; unchanged bounds/outside-band/default restoration. No program-execution claim.\n"+
   "PASS-ART "+artSummary+"\n"+artLog+"Evidence: "+evidencePath+"\n");finish(Activity.RESULT_OK,result);}
 }
 String artSummary="",evidencePath="";final StringBuilder artLog=new StringBuilder();
 void exercise()throws Exception {
  File sandbox=new File(getTargetContext().getCacheDir(),"card-band-"+UUID.randomUUID());check(sandbox.mkdir(),"private model root");
  File evidence=new File(getTargetContext().getExternalFilesDir(null),"card-band-"+UUID.randomUUID());check(evidence.mkdir(),"evidence root");
  evidencePath=evidence.getPath();
  try{for(String variant:new String[]{"65-adaptive","67-adaptive","97-adaptive"}){
   String model=variant.split("-")[0];File folder=new File(sandbox,"faceplates/"+variant);
   copy("faceplates/"+variant,folder);
   copy("calculators/"+model,new File(sandbox,"calculators/"+model));
   long handle=MainActivity.open(new File(folder,model+".kml").getPath());check(handle!=0,"open "+variant);
   try{
    int width=MainActivity.width(handle),height=MainActivity.height(handle);int[] geometry=MainActivity.cardBandGeometry(handle);check(geometry!=null,"safe geometry "+variant);
    Bitmap skin=Bitmap.createBitmap(width,height,Bitmap.Config.ARGB_8888);MainActivity.render(handle,skin);
    for(float scale:new float[]{1f,.75f}){
     int w=(int)Math.ceil(width*scale)+12,h=(int)Math.ceil(height*scale)+12;
     RectF dst=new RectF(6,6,6+width*scale,6+height*scale),before=new RectF(dst);
     Bitmap base=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);new Canvas(base).drawBitmap(skin,null,dst,new Paint(Paint.FILTER_BITMAP_FLAG));
     Bitmap loaded=base.copy(Bitmap.Config.ARGB_8888,true);CardBand band=new CardBand();
     String[] card={"Long application pac title αβγ requiring ellipsis","ID97-123456789012345678","Absorbance to percent; f: clear","Percent to absorbance","Standard; f: patient ID","Unknown; f: print toggle","Concentration; f: reprint"};
     band.draw(new Canvas(loaded),dst,width,height,geometry,card);check(band.valid,"fit "+variant+scale);check(dst.equals(before),"calculator rectangle changed");
     int[] raw=new int[w*h],drawn=new int[w*h];base.getPixels(raw,0,w,0,0,w,h);loaded.getPixels(drawn,0,w,0,0,w,h);
     for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(x<Math.floor(band.band.left)||x>=Math.ceil(band.band.right)||y<Math.floor(band.band.top)||y>=Math.ceil(band.band.bottom))check(raw[y*w+x]==drawn[y*w+x],"outside band modified");
     StringBuilder all=new StringBuilder();
     for(CardBand.Run run:band.runs){
      all.append(run.text);Bitmap probe=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);Canvas c=new Canvas(probe);Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);p.setColor(Color.WHITE);p.setTypeface(Typeface.DEFAULT);p.setTextSize(run.size);c.drawText(run.text,run.x,run.y,p);
      probe.getPixels(drawn,0,w,0,0,w,h);for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(Color.alpha(drawn[y*w+x])!=0)check(x>=Math.floor(run.cell.left)&&x<Math.ceil(run.cell.right)&&y>=Math.floor(run.cell.top)&&y<Math.ceil(run.cell.bottom),"glyph outside cell: "+run.text);probe.recycle();
     }
     check(all.toString().contains(card[1]),"full ID lost");
     try(FileOutputStream out=new FileOutputStream(new File(evidence,variant+"-"+scale+".png"))){loaded.compress(Bitmap.CompressFormat.PNG,100,out);}
     Bitmap cleared=base.copy(Bitmap.Config.ARGB_8888,true);band.draw(new Canvas(cleared),dst,width,height,geometry,null);check(cleared.sameAs(base),"default pixels not restored");
     String[] edge={"UTF8 αβ","EDGE","","αβ\nγδ","single\nsecond\nthird","   ","longlonglonglonglonglonglong"};
     band.draw(new Canvas(loaded),dst,width,height,geometry,edge);check(band.valid,"empty/UTF8/multiline fit");
     loaded.recycle();cleared.recycle();base.recycle();
    }skin.recycle();
   }finally{MainActivity.close(handle);}
  }
  art(sandbox,evidence);
  }finally{remove(sandbox);}
 }
 /** Catalog sides and the models they load on. Whether a side has art is read from
  * its staged sidecars, never assumed. */
 static final String[][] ART_CARDS={{"cards-hp67-97-clinical","CL01","67 97"},{"cards-hp67-97-clinical","CL02","67 97"},
  {"cards-hp65-stat1","Stat1-03A","65"},{"cards-hp65-standard","STD08A","65"},{"cards-hp67-97-business","BD19A","67 97"}};
 static final float[] ART_SCALES={2f,1f,.75f};
 static final int BLACK=0xFF000000;
 static int px(float origin,int value,float scale){return Math.round(origin+value*scale);}
 static boolean inside(int x,int y,int[] r,int i){return x>=r[i*4]&&x<r[i*4]+r[i*4+2]&&y>=r[i*4+1]&&y<r[i*4+1]+r[i*4+3];}
 void art(File sandbox,File evidence)throws Exception {
  int admitted=0,switched=0,headingFallback=0,unavailable=0;
  HashMap<String,ArrayList<Bitmap>> contact=new HashMap<>();
  HashMap<String,Long> libraries=new HashMap<>();
  try{
  for(String[] c:ART_CARDS){
   File folder=new File(sandbox,"cards/"+c[0]);
   if(!libraries.containsKey(c[0])){copy("cards/"+c[0],folder);long lib=MainActivity.libraryOpen(new File(folder,"manifest.xml").getPath());check(lib!=0,"open library "+c[0]);libraries.put(c[0],lib);}
  }
  for(String variant:new String[]{"65-adaptive","67-adaptive","97-adaptive"}){
   String model=variant.split("-")[0];File folder=new File(sandbox,"faceplates/"+variant);
   long handle=MainActivity.open(new File(folder,model+".kml").getPath());check(handle!=0,"open "+variant);
   try{
    int width=MainActivity.width(handle),height=MainActivity.height(handle);
    int[] geometry=MainActivity.cardBandGeometry(handle);
    // Seven rectangles, optionally followed by four insets or a polygon of at least three points.
    check(geometry!=null&&(geometry.length==28||geometry.length==32||
      (geometry.length>=34&&geometry.length%2==0)),"band geometry "+variant);
    Bitmap skin=Bitmap.createBitmap(width,height,Bitmap.Config.ARGB_8888);MainActivity.render(handle,skin);
    for(String[] c:ART_CARDS){
     if(!Arrays.asList(c[2].split(" ")).contains(model))continue;
     long lib=libraries.get(c[0]);byte[][] data=MainActivity.libraryEntries(lib);int index=-1;
     for(int i=0;i<data.length/10;i++)if(new String(data[i*10+1],"UTF-8").equals(c[1]))index=i;
     check(index>=0,"catalog entry "+c[1]);
     // The heading is what the app shows: the printed name (libraryNames),
     // e.g. "BD1-19A" for the catalog id BD19A.
     String[] names=MainActivity.libraryNames(lib);check(names!=null&&names.length==data.length/10,"libraryNames "+c[0]);
     String printed=names[index];
     if(c[1].equals("BD19A"))check(printed.equals("BD1-19A"),"printed name of BD19A: "+printed);
     if(c[1].equals("CL01"))check(printed.equals("CL1-01"),"printed name of CL01: "+printed);
     String[] card=new String[7];card[0]=new String(data[index*10+2],"UTF-8");card[1]=printed;
     for(int k=0;k<5;k++)card[2+k]=new String(data[index*10+5+k],"UTF-8");
     String path=MainActivity.libraryDataPath(lib,index);check(path!=null&&new File(path).isFile(),"card data path "+c[1]);
     boolean expected=new File(path+".vector").isFile();
     CardArt art=CardArt.load(c[1],path);
     check(expected==(art!=null&&art.hasDrawn()),c[1]+": drawing "+(expected?"present but not loaded":"absent but loaded"));
     try{
     for(float scale:ART_SCALES){
      String name=variant+"-"+scale+"-"+c[1];
      int w=(int)Math.ceil(width*scale)+12,h=(int)Math.ceil(height*scale)+12;
      RectF dst=new RectF(6,6,6+width*scale,6+height*scale);
      Bitmap base=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888);new Canvas(base).drawBitmap(skin,null,dst,new Paint(Paint.FILTER_BITMAP_FLAG));
      // No drawing passed (a card without one, or edited labels): the text band, never switchable.
      Bitmap text=base.copy(Bitmap.Config.ARGB_8888,true);CardBand plain=new CardBand();
      plain.draw(new Canvas(text),dst,width,height,geometry,card,null);check(!plain.art&&plain.valid&&!plain.switchable,"text band "+name);
      Bitmap drawn=base.copy(Bitmap.Config.ARGB_8888,true);CardBand band=new CardBand();
      band.handheld=!"97".equals(model);
      band.draw(new Canvas(drawn),dst,width,height,geometry,card,art);
      float sx=dst.width()/width,sy=dst.height()/height;
      String outcome;
      if(!expected){
       check(!band.switchable&&!band.art&&drawn.sameAs(text),"a card without a drawing is the text band "+name);
       unavailable++;outcome="TEXT (no drawing for this side)";
      }else{
       check(band.switchable,"a card with a drawing is switchable "+name);
       if(band.art){
        Rect r=band.pictureRect;
        check(r.width()==band.picture.getWidth()&&r.height()==band.picture.getHeight(),"picture bounds "+name);
        int[] all=new int[w*h],raw=new int[w*h];
        drawn.getPixels(all,0,w,0,0,w,h);base.getPixels(raw,0,w,0,0,w,h);
        int ink=0;
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
         if(!r.contains(x,y))check(raw[y*w+x]==all[y*w+x],"outside band modified "+name);
         else if(all[y*w+x]!=all[r.top*w+r.left])ink++;
        }
        check(ink>0,"empty card picture "+name);
        String artOutcome="DRAWN complete card "+r.width()+"x"+r.height();
        // A tap on the band (showText): exactly the text band, still switchable; a second tap: the drawing again.
        Bitmap tapped=base.copy(Bitmap.Config.ARGB_8888,true);band.showText=true;band.draw(new Canvas(tapped),dst,width,height,geometry,card,art);
        check(!band.art&&band.valid&&band.switchable&&tapped.sameAs(text),"the switch to text is not the text band "+name);
        Bitmap back=base.copy(Bitmap.Config.ARGB_8888,true);band.showText=false;band.draw(new Canvas(back),dst,width,height,geometry,card,art);
        check(band.art&&band.switchable&&back.sameAs(drawn),"the switch back is not the drawn card "+name);
        tapped.recycle();back.recycle();switched++;
        // Applied label edits: the activity passes no drawing, so the edited labels draw as text.
        String[] edited=card.clone();for(int k=0;k<5;k++)edited[2+k]="Edited "+(char)('A'+k);
        Bitmap mine=base.copy(Bitmap.Config.ARGB_8888,true),expect=base.copy(Bitmap.Config.ARGB_8888,true);
        band.draw(new Canvas(mine),dst,width,height,geometry,edited,null);new CardBand().draw(new Canvas(expect),dst,width,height,geometry,edited,null);
        check(!band.art&&band.valid&&mine.sameAs(expect),"edited labels not drawn as text "+name);mine.recycle();expect.recycle();
        admitted++;outcome=artOutcome;
       }else{
        // The heading, or a column, could not be fitted at this size: the text band.
        check(drawn.sameAs(text),"a drawn card that did not fit fell back to something other than the text band "+name);
        headingFallback++;outcome="TEXT (the drawn card did not fit at this size)";
       }
      }
      artLog.append(name).append(": ").append(outcome).append('\n');
      try(FileOutputStream out=new FileOutputStream(new File(evidence,"art-"+name+".png"))){drawn.compress(Bitmap.CompressFormat.PNG,100,out);}
      // Contact rows: band as drawn above the text band.
      Rect b=new Rect((int)Math.floor(band.band.left),(int)Math.floor(band.band.top),(int)Math.ceil(band.band.right),(int)Math.ceil(band.band.bottom));
      Bitmap row=Bitmap.createBitmap(Math.max(b.width(),220),b.height()*2+20,Bitmap.Config.ARGB_8888);Canvas rc=new Canvas(row);rc.drawColor(Color.rgb(48,48,48));
      Paint label=new Paint(Paint.ANTI_ALIAS_FLAG);label.setColor(Color.YELLOW);label.setTextSize(12);rc.drawText(name+" "+(band.art?"DRAWN":"TEXT"),2,13,label);
      rc.drawBitmap(drawn,b,new Rect(0,16,b.width(),16+b.height()),null);rc.drawBitmap(text,b,new Rect(0,18+b.height(),b.width(),18+2*b.height()),null);
      contact.computeIfAbsent(c[1],x->new ArrayList<>()).add(row);
      drawn.recycle();text.recycle();base.recycle();
     }
     }finally{if(art!=null)art.close();}
    }skin.recycle();
   }finally{MainActivity.close(handle);}
  }
  for(Map.Entry<String,ArrayList<Bitmap>> e:contact.entrySet()){
   int cw=0,ch=0;for(Bitmap r:e.getValue()){cw=Math.max(cw,r.getWidth());ch+=r.getHeight()+4;}
   Bitmap sheet=Bitmap.createBitmap(cw,ch,Bitmap.Config.ARGB_8888);Canvas sc=new Canvas(sheet);sc.drawColor(Color.rgb(24,24,24));int y=0;
   for(Bitmap r:e.getValue()){sc.drawBitmap(r,0,y,null);y+=r.getHeight()+4;r.recycle();}
   try(FileOutputStream out=new FileOutputStream(new File(evidence,"contact-"+e.getKey()+".png"))){sheet.compress(Bitmap.CompressFormat.PNG,100,out);}sheet.recycle();
  }
  }finally{for(long lib:libraries.values())MainActivity.libraryClose(lib);}
  check(admitted>0,"no geometry drew a card");
  artSummary=admitted+" drawn-card placements ("+switched+" with the switch to text and back); "+headingFallback+" text fallbacks and "+unavailable+" sides without a drawing drew the text band";
 }
}
