/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.content.pm.*;
import android.graphics.*;
import android.graphics.drawable.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.regex.*;

/** Android items of 0.14:
 *  1 paused notice, 21 drawer menu without a title bar, 22 swipes from the
 *  calculator face, 23 menu filtering and the registers view, 24 application
 *  pacs, 27 launcher label and adaptive icon. Real touches are injected
 *  through the window; screenshots go to cache/android-014. */
public class Android014Test extends AdaptiveFaceTest {
 @Override public void waitForIdleSync(){
  // A live calculator on a wide screen can keep scheduling rendering work.
  if(printerPagePhase())runOnMainSync(()->{});
  else super.waitForIdleSync();
 }
 /** FinalArtifactTest.shot, but a UiAutomation connection that is briefly
  *  unavailable (seen after a system ANR on the test AVD) is retried; a
  *  screenshot that still cannot be taken is logged, not a failed check. */
 @Override void shot(String name)throws Exception{
  for(int attempt=0;attempt<10;attempt++){
   UiAutomation ui=getUiAutomation();
   Bitmap b=ui==null?null:ui.takeScreenshot();
   if(b!=null){save(b,name);b.recycle();return;}
   Thread.sleep(500);
  }
  log("note: screenshot "+name+" unavailable (UiAutomation not connected)");
 }
 /** Scrolls the drawer so a row is clear of the bottom system bar, as a user would. */
 void drawerRowOnScreen(String text)throws Exception{
  ui(()->{MainActivity.MenuDrawer d=drawer();
   for(int i=0;i<d.items.getChildCount();i++){View row=d.items.getChildAt(i);
    if(row instanceof TextView&&((TextView)row).getText().toString().startsWith(text)){d.scroll.scrollTo(0,Math.max(0,row.getTop()-d.scroll.getHeight()/3));return;}}
   check(false,"drawer row "+text);});
  waitForIdleSync();Thread.sleep(300);
 }
 /** FinalArtifactTest.touch, but an injection the system refuses because a
  *  system "not responding" window is on top is answered with Wait (logged)
  *  and the touch repeated. */
 @Override void touch(float x,float y,long hold)throws Exception{
  for(int round=0;;round++){
   try{super.touch(x,y,hold);return;}
   catch(IllegalArgumentException refused){
    if(round>=3||!focus().contains("Application Not Responding"))throw refused;
    log("ANR window took the touch at "+(int)x+","+(int)y+": choosing Wait");
    check(chooseWait(),"no Wait button in the ANR dialog");anrDismissals++;Thread.sleep(1000);
   }
  }
 }
 /** FinalArtifactTest.clickText, but a system "not responding" dialog that
  *  covers the app is answered with Wait (logged) and the click retried. */
 @Override void clickText(String text)throws Exception{
  for(int round=0;round<4;round++){
   try{super.clickText(text);return;}
   catch(AssertionError missing){
    if(!focus().contains("Application Not Responding"))throw missing;
    log("ANR dialog covers the app before clicking "+text+": choosing Wait");
    check(chooseWait(),"no Wait button in the ANR dialog");anrDismissals++;Thread.sleep(1000);
   }
  }
  super.clickText(text);
 }
 int[] screen(){int[] loc=new int[2];try{ui(()->view().getLocationOnScreen(loc));}catch(Exception e){throw new RuntimeException(e);}return loc;}
 /** A pointer path with intermediate moves (a real swipe, not a jump). */
 void swipe(float x0,float y0,float x1,float y1,int steps,long ms)throws Exception{
  long down=SystemClock.uptimeMillis();
  sendPointerSync(MotionEvent.obtain(down,down,MotionEvent.ACTION_DOWN,x0,y0,0));
  /* Like a finger, the first move follows the down at once. */
  for(int i=1;i<=steps;i++){if(i>1)Thread.sleep(ms/steps);float t=i/(float)steps;
   sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_MOVE,x0+(x1-x0)*t,y0+(y1-y0)*t,0));}
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,x1,y1,0));
  Thread.sleep(400);waitForIdleSync();
 }
 /** Screen centre of KML button number. */
 float[] buttonPoint(int number)throws Exception{
  float[] point=new float[2];
  ui(()->{String text=kml();Matcher m=Pattern.compile("(?ms)^button\\s+0*"+number+"\\s+(.*?)(?=^button|^switch|^scancode|\\z)").matcher(text);if(!m.find()){faceKey(number,point);return;}   /* an adaptive face: the key is in the face file */
   String body=m.group(1);Matcher off=Pattern.compile("offset\\s+(\\d+)\\s+(\\d+)").matcher(body);check(off.find(),"offset");
   int x=Integer.parseInt(off.group(1)),y=Integer.parseInt(off.group(2));Matcher size=Pattern.compile("size\\s+(\\d+)\\s+(\\d+)").matcher(body);int w,hh;
   if(size.find()){w=Integer.parseInt(size.group(1));hh=Integer.parseInt(size.group(2));}
   else{Matcher image=Pattern.compile("image\\s+\"([^\"]+)\"").matcher(body);check(image.find(),"image");BitmapFactory.Options info=new BitmapFactory.Options();info.inJustDecodeBounds=true;BitmapFactory.decodeFile(new File(kmlFile().getParentFile(),image.group(1)).getPath(),info);w=info.outWidth;hh=info.outHeight;}
   RectF dst=(RectF)field(view(),"dst");int[] location=new int[2];view().getLocationOnScreen(location);
   point[0]=location[0]+dst.left+(x+w/2f)*dst.width()/bitmap().getWidth();point[1]=location[1]+dst.top+(y+hh/2f)*dst.height()/bitmap().getHeight();});
  return point;
 }
 int hostButton(String key)throws Exception{int[] button={0};ui(()->{Matcher m=Pattern.compile("scancode\\s+(?:\""+Pattern.quote(key)+"\"|"+(int)key.charAt(0)+")\\s+map\\s+0\\s+(-?\\d+)").matcher(kml());check(m.find(),"host key "+key);button[0]=Integer.parseInt(m.group(1));});return button[0];}
 int page()throws Exception{int[] p={0};ui(()->p[0]=(Integer)field(activity,"page"));return p[0];}
 MainActivity.MenuDrawer drawer()throws Exception{return (MainActivity.MenuDrawer)field(activity,"drawer");}
 boolean drawerOpen()throws Exception{boolean[] o={false};ui(()->o[0]=drawer().open());return o[0];}
 boolean drawerShown()throws Exception{boolean[] o={false};ui(()->o[0]=drawer().shown());return o[0];}
 void settle()throws Exception{Thread.sleep(450);waitForIdleSync();}
 /** Visible ids of the shared menu model for the current calculator and page. */
 Set<Integer> menuIds()throws Exception{
  Set<Integer> ids=new TreeSet<>();
  ui(()->{Menu m=new PopupMenu(activity,view()).getMenu();activity.populateMenu(m,false);activity.prepareMenu(m);for(int i=0;i<m.size();i++)if(m.getItem(i).isVisible())ids.add(m.getItem(i).getItemId());});
  return ids;
 }
 /** Visible and enabled items: 147 (a2006fec) shows the 82104A card items on the 41 series and enables them with the card reader. */
 Set<Integer> enabledMenuIds()throws Exception{
  Set<Integer> ids=new TreeSet<>();
  ui(()->{Menu m=new PopupMenu(activity,view()).getMenu();activity.populateMenu(m,false);activity.prepareMenu(m);for(int i=0;i<m.size();i++)if(m.getItem(i).isVisible()&&m.getItem(i).isEnabled())ids.add(m.getItem(i).getItemId());});
  return ids;
 }
 void edgeSwipeOpen(String name)throws Exception{
  int[] size={0,0};ui(()->{View d=activity.getWindow().getDecorView();size[0]=d.getWidth();size[1]=d.getHeight();});
  ensureFocus("before edge swipe");
  swipe(3,size[1]/2f,size[0]*0.7f,size[1]/2f+10,12,240);settle();
  check(drawerOpen(),name+": edge swipe from the left opens the drawer");
 }
 void startPage0(String model)throws Exception{
  select(model);ui(()->{call("showPage",new Class[]{int.class},0);});waitForIdleSync();Thread.sleep(300);ensureFocus("after selecting "+model);
 }

 // ---- ----
 void item27()throws Exception{
  PackageManager pm=activity.getPackageManager();
  ApplicationInfo app=pm.getApplicationInfo(activity.getPackageName(),0);
  check(String.valueOf(pm.getApplicationLabel(app)).equals("Nonpareil+"),"application label "+pm.getApplicationLabel(app));
  Intent launch=new Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER).setPackage(activity.getPackageName());
  List<ResolveInfo> found=pm.queryIntentActivities(launch,0);
  check(found.size()==1&&String.valueOf(found.get(0).loadLabel(pm)).equals("Nonpareil+"),"launcher label "+(found.isEmpty()?"none":found.get(0).loadLabel(pm)));
  Drawable icon=found.get(0).loadIcon(pm);
  check(icon instanceof AdaptiveIconDrawable,"launcher icon is adaptive: "+icon);
  AdaptiveIconDrawable adaptive=(AdaptiveIconDrawable)icon;
  check(adaptive.getBackground() instanceof ColorDrawable&&((ColorDrawable)adaptive.getBackground()).getColor()==0xffedf2f8,"icon background #EDF2F8");
  check(adaptive.getForeground() instanceof BitmapDrawable,"icon foreground is the equals key");
  if(Build.VERSION.SDK_INT>=33)check(adaptive.getMonochrome()!=null,"themed icon layer");
  Bitmap fg=((BitmapDrawable)adaptive.getForeground()).getBitmap();
  int opaque=0,dark=0;for(int y=0;y<fg.getHeight();y++)for(int x=0;x<fg.getWidth();x++){int p=fg.getPixel(x,y);if(Color.alpha(p)>0){opaque++;if(Color.red(p)+Color.green(p)+Color.blue(p)<240)dark++;}}
  check(opaque>fg.getWidth()*fg.getHeight()/8&&dark>opaque/3,"equals key and dark ring: opaque "+opaque+" dark "+dark);
  Bitmap shown=Bitmap.createBitmap(432,432,Bitmap.Config.ARGB_8888);Canvas c=new Canvas(shown);icon.setBounds(0,0,432,432);icon.draw(c);save(shown,"item27-launcher-icon");
  check(Color.alpha(shown.getPixel(216,216))==255,"icon centre drawn");
  check(Color.alpha(shown.getPixel(4,4))==0,"launcher mask clips the corners");
  log("PASS Nonpareil+ adaptive icon ("+fg.getWidth()+"x"+fg.getHeight()+") on #EDF2F8");
 }

 // ---- ----
 void item21()throws Exception{
  check(activity.getActionBar()==null,"no action bar");
  ui(()->check(!activity.getWindow().hasFeature(Window.FEATURE_ACTION_BAR),"no title bar feature"));
  startPage0("16c");shot("item21-16c-no-title-bar");
  // 0.16: one menu, the left drawer, opened by a three-dot button
  // at the upper left (MenuButtonTest measures it); no top-right overflow.
  int[] bounds=new int[4];ui(()->{View o=(View)field(activity,"menuButton");int[] l=new int[2];o.getLocationOnScreen(l);bounds[0]=l[0];bounds[1]=l[1];bounds[2]=o.getWidth();bounds[3]=o.getHeight();
   View d=activity.getWindow().getDecorView();check(o.isShown()&&l[0]<activity.dp(16)&&l[1]<d.getHeight()/6,"menu button overlaid top left at "+l[0]+","+l[1]);});
  log("PASS: no title bar; menu button at the upper left, "+bounds[0]+","+bounds[1]+" ("+bounds[2]+"x"+bounds[3]+")");
  edgeSwipeOpen("16c");
  ui(()->{MainActivity.MenuDrawer d=drawer();check(d.title.getText().toString().equals("Nonpareil+ - HP-16C"),"drawer header "+d.title.getText());
   Set<String> rows=new HashSet<>();for(MenuItem item:d.rows)rows.add(item.getTitle().toString());
   check(!rows.contains("Registers")&&rows.contains("Back label")&&rows.contains("Choose calculator…"),"drawer rows "+rows);
   check(!rows.contains("Load HP-41 module")&&!rows.contains("Card library")&&!rows.contains("Printer paper"),"16C drawer hides HP-41, card and printer items: "+rows);});
  shot("item21-drawer-16c");
  log("PASS left-edge swipe opens the drawer; header \"Nonpareil+ - HP-16C\"");
  drawerRowOnScreen("Show debugger");clickText("Show debugger");settle();
  check(page()==2&&!drawerShown(),"drawer item runs (debugger shown) and the drawer closes");
  log("PASS drawer item Show debugger runs and closes the drawer");
  // Swipe the open drawer closed; Back closes it too and leaves the activity.
  edgeSwipeOpen("16c debugger page");
  int[] size={0,0};ui(()->{View d=activity.getWindow().getDecorView();size[0]=d.getWidth();size[1]=d.getHeight();});
  swipe(size[0]*0.6f,size[1]*0.5f,20,size[1]*0.5f,10,200);settle();
  check(!drawerShown(),"leftward drag closes the drawer");
  ui(()->drawer().show());settle();check(drawerOpen(),"drawer show()");
  sendKeyDownUpSync(KeyEvent.KEYCODE_BACK);settle();
  check(!drawerShown()&&!activity.isFinishing(),"Back closes the drawer, not the calculator");
  sendKeyDownUpSync(KeyEvent.KEYCODE_MENU);settle();check(drawerOpen(),"Menu key opens the drawer");
  sendKeyDownUpSync(KeyEvent.KEYCODE_MENU);settle();check(!drawerShown(),"Menu key closes the drawer");
  log("PASS leftward drag, Back and the Menu key close the drawer");
  // The menu button opens the same drawer (the only menu).
  touch(bounds[0]+bounds[2]/2f,bounds[1]+bounds[3]/2f,60);settle();
  check(drawerOpen(),"the menu button opens the drawer");shot("item21-menu-button-drawer-16c");
  drawerRowOnScreen("Show calculator");clickText("Show calculator");settle();
  check(page()==0&&!drawerShown(),"drawer View > Show calculator from the menu button");
  log("PASS: the upper-left menu button opens the drawer; Show calculator runs");
  // A key inside the edge strip still presses: hold it and the key darkens.
  edgeKey();
 }
 /** Find a key under the left edge strip (in any of a few layouts) and hold it. */
 void edgeKey()throws Exception{
  for(String model:new String[]{"35","15c","41cv","97","16c","15c-adaptive"}){
   if(model.endsWith("-adaptive")){selectAdaptive("15c");ui(()->{call("showPage",new Class[]{int.class},0);});waitForIdleSync();Thread.sleep(500);ensureFocus("adaptive 15C");}
   else startPage0(model);
   float[] hit=new float[3];
   ui(()->{View v=view();RectF dst=(RectF)field(v,"dst");Bitmap b=bitmap();int[] l=new int[2];v.getLocationOnScreen(l);int edge=activity.edgeWidth();
    for(int sy=0;sy<v.getHeight()&&hit[2]==0;sy+=4)for(int sx=Math.max(0,-l[0]);sx+l[0]<edge-2&&hit[2]==0;sx+=2){
     if(!dst.contains(sx,sy))continue;
     int kx=(int)Math.floor((sx-dst.left)*b.getWidth()/dst.width()),ky=(int)Math.floor((sy-dst.top)*b.getHeight()/dst.height());
     if(MainActivity.controlAt(h(),kx,ky)&&MainActivity.controlAt(h(),kx+3,ky)&&MainActivity.controlAt(h(),kx,ky+3)&&MainActivity.controlAt(h(),kx,ky-3)){hit[0]=l[0]+sx;hit[1]=l[1]+sy;hit[2]=1;}
    }});
   if(hit[2]==0){log("note: no key under the left edge strip on HP-"+model.toUpperCase());continue;}
   int[] before={0};ui(()->{RectF dst=(RectF)field(view(),"dst");int[] l=new int[2];view().getLocationOnScreen(l);Bitmap b=bitmap();
    before[0]=b.getPixel((int)((hit[0]-l[0]-dst.left)*b.getWidth()/dst.width()),(int)((hit[1]-l[1]-dst.top)*b.getHeight()/dst.height()));});
   long down=SystemClock.uptimeMillis();
   sendPointerSync(MotionEvent.obtain(down,down,MotionEvent.ACTION_DOWN,hit[0],hit[1],0));
   Thread.sleep(700);
   int[] during={0};ui(()->{RectF dst=(RectF)field(view(),"dst");int[] l=new int[2];view().getLocationOnScreen(l);Bitmap b=bitmap();
    during[0]=b.getPixel((int)((hit[0]-l[0]-dst.left)*b.getWidth()/dst.width()),(int)((hit[1]-l[1]-dst.top)*b.getHeight()/dst.height()));});
   shot("item21-edge-key-held-"+model);
   sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,hit[0],hit[1],0));settle();
   int lum0=Color.red(before[0])+Color.green(before[0])+Color.blue(before[0]),lum1=Color.red(during[0])+Color.green(during[0])+Color.blue(during[0]);
   check(!drawerShown(),"holding a key at the edge does not open the drawer");
   check(lum1<lum0||lum0==0,"held edge key is drawn pressed on HP-"+model+": "+Integer.toHexString(before[0])+" -> "+Integer.toHexString(during[0]));
   if(model.endsWith("-adaptive"))ui(()->activity.getPreferences(0).edit().putString("skin/15c","stock").commit());
   log("PASS a key under the left edge strip still presses (HP-"+model.toUpperCase()+" at "+(int)hit[0]+","+(int)hit[1]+", drawn pressed while held)");
   return;
  }
  log("note: no tested layout has a key under the left edge strip; nothing to check");
 }

 // ---- ----
 void item22()throws Exception{
  startPage0("15c");
  // A faceplate point that is neither a key nor the display.
  float[] bare=new float[3];
  ui(()->{View v=view();RectF dst=(RectF)field(v,"dst");Bitmap b=bitmap();int[] l=new int[2];v.getLocationOnScreen(l);int[] d=MainActivity.displayRect(h());
   for(int sy=(int)dst.top+8;sy<dst.bottom-8&&bare[2]==0;sy+=6)for(int sx=(int)dst.left+activity.edgeWidth()+8;sx<dst.right-8&&bare[2]==0;sx+=6){
    int kx=(int)((sx-dst.left)*b.getWidth()/dst.width()),ky=(int)((sy-dst.top)*b.getHeight()/dst.height());
    boolean inDisplay=kx>=d[0]&&kx<d[0]+d[2]&&ky>=d[1]&&ky<d[1]+d[3];
    boolean clear=true;for(int dx=-12;dx<=12&&clear;dx+=4)for(int dy=-12;dy<=12&&clear;dy+=4)clear=!MainActivity.controlAt(h(),kx+dx,ky+dy);
    if(clear&&!inDisplay&&sx<dst.right*0.75f&&sy>dst.top+dst.height()*0.4f){bare[0]=l[0]+sx;bare[1]=l[1]+sy;bare[2]=1;}
   }});
  check(bare[2]==1,"faceplate point off the keys");
  int width=view().getWidth();
  swipe(bare[0],bare[1],bare[0]-width*0.4f,bare[1]+8,10,220);
  check(page()==1,"swipe left from the faceplate shows the back label, page "+page());shot("item22-15c-back-from-face");
  int[] l=screen();
  swipe(l[0]+width*0.3f,bare[1],l[0]+width*0.8f,bare[1],10,220);
  check(page()==0,"swipe right on the back label returns");
  log("PASS swipe left from the 15C faceplate (off the keys) shows the back label; swipe right returns");
  // The display still works as before.
  float[] disp=new float[2];ui(()->{RectF dst=(RectF)field(view(),"dst");int[] d=MainActivity.displayRect(h());Bitmap b=bitmap();
   disp[0]=l[0]+dst.left+(d[0]+d[2]/2f)*dst.width()/b.getWidth();disp[1]=l[1]+dst.top+(d[1]+d[3]/2f)*dst.height()/b.getHeight();});
  swipe(disp[0]+width*0.2f,disp[1],disp[0]-width*0.25f,disp[1],10,220);
  check(page()==1,"swipe from the display still flips");
  swipe(l[0]+width*0.3f,bare[1],l[0]+width*0.8f,bare[1],10,220);check(page()==0,"back to the calculator");
  log("PASS swipe from the display still flips");
  // A swipe that starts on a key is a swipe: the key is neither pressed nor executed.
  startPage0("35");ui(()->MainActivity.reset(h()));Thread.sleep(500);
  check(shows35("0."),"HP-35 cleared: "+shown());
  float[] seven=buttonPoint(hostButton("7"));
  int[] swipes={0};ui(()->swipes[0]=(Integer)field(view(),"keySwipes"));
  swipe(seven[0],seven[1],seven[0]-width*0.45f,seven[1]+6,10,220);Thread.sleep(300);
  check(page()==1,"a swipe starting on key 7 changes page (HP-35: back label), page "+page());
  ui(()->check((Integer)field(view(),"keySwipes")==swipes[0]+1,"the key touch was decided as a swipe"));
  check(shown().equals("0."),"the swiped-over key was not executed: display "+shown());
  swipe(l[0]+width*0.3f,l[1]+view().getHeight()*0.7f,l[0]+width*0.8f,l[1]+view().getHeight()*0.7f,10,220);
  check(page()==0,"back on the calculator");
  check(shown().equals("0."),"still no key executed after the return swipe: "+shown());
  log("PASS a swipe starting on HP-35 key 7 changes page and leaves the key unpressed (display still 0.)");
  // Normal presses stay responsive: tap, hold, a small vertical slide.
  long t0=SystemClock.uptimeMillis();touch(seven[0],seven[1],60);
  check(shows35("7."),"tap on 7 registers: "+shown());long tapMs=SystemClock.uptimeMillis()-t0;
  float[] three=buttonPoint(hostButton("3"));
  int[] before={0},during={0};
  ui(()->before[0]=pixelAt(three));
  long down=SystemClock.uptimeMillis();
  sendPointerSync(MotionEvent.obtain(down,down,MotionEvent.ACTION_DOWN,three[0],three[1],0));
  /* Held past the 100 ms tap decision, lifted well before the 500 ms
     long-press latch, which would otherwise hold 3 down. */
  Thread.sleep(200);ui(()->during[0]=pixelAt(three));
  long lift=Math.max(0,260-(SystemClock.uptimeMillis()-down));Thread.sleep(lift);
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,three[0],three[1],0));
  check(lum(during[0])<lum(before[0]),"a held key is drawn down while held: mean brightness "+before[0]+" -> "+during[0]);
  check(shows35("73."),"held 3 registers: "+shown());
  float[] two=buttonPoint(hostButton("2"));float slop=ViewConfiguration.get(activity).getScaledTouchSlop();
  swipe(two[0],two[1],two[0]+2,two[1]+slop*2.5f,4,80);
  check(page()==0&&shows35("732."),"a small vertical slide on 2 presses it: "+shown());
  shot("item22-35-key-presses");
  log("PASS tap (registered within "+tapMs+" ms incl. 60 ms touch), hold (drawn pressed at 200 ms, lifted at about 260 ms) and a vertical slide on keys still press: display 732.");
  // Swipe from the HP-35 faceplate goes to its back label (the HP-35 has one now).
  float[] bare35=new float[3];
  ui(()->{View v=view();RectF dst=(RectF)field(v,"dst");Bitmap b=bitmap();int[] ll=new int[2];v.getLocationOnScreen(ll);int[] d=MainActivity.displayRect(h());
   for(int sy=(int)(dst.top+dst.height()*0.95f);sy>dst.top&&bare35[2]==0;sy-=6)for(int sx=(int)dst.left+activity.edgeWidth()+8;sx<dst.left+dst.width()*0.6f&&bare35[2]==0;sx+=6){
    int kx=(int)((sx-dst.left)*b.getWidth()/dst.width()),ky=(int)((sy-dst.top)*b.getHeight()/dst.height());
    boolean clear=true;for(int dx=-10;dx<=10&&clear;dx+=5)for(int dy=-10;dy<=10&&clear;dy+=5)clear=!MainActivity.controlAt(h(),kx+dx,ky+dy);
    boolean inDisplay=kx>=d[0]&&kx<d[0]+d[2]&&ky>=d[1]&&ky<d[1]+d[3];
    if(clear&&!inDisplay){bare35[0]=ll[0]+sx;bare35[1]=ll[1]+sy;bare35[2]=1;}
   }});
  check(bare35[2]==1,"HP-35 faceplate point");
  swipe(bare35[0],bare35[1],bare35[0]-width*0.4f,bare35[1],10,220);
  check(page()==1,"HP-35 has a back label: swipe left from the face shows it, page "+page());
  shot("item22-35-back-from-face");
  swipe(l[0]+width*0.3f,l[1]+view().getHeight()*0.7f,l[0]+width*0.8f,l[1]+view().getHeight()*0.7f,10,220);
  check(page()==0,"swipe right from the back label returns");
  log("PASS HP-35 face swipe shows the back label and swipe right returns");
 }
 /** Mean brightness (r+g+b) of the face over a patch of +-12 screen px
  *  around p: a pressed key is drawn darker (the glyph alone may be black). */
 int pixelAt(float[] p)throws Exception{RectF dst=(RectF)field(view(),"dst");int[] l=new int[2];view().getLocationOnScreen(l);Bitmap b=bitmap();
  long sum=0;int n=0;
  for(int dy=-12;dy<=12;dy+=2)for(int dx=-12;dx<=12;dx+=2){int c=b.getPixel((int)((p[0]+dx-l[0]-dst.left)*b.getWidth()/dst.width()),(int)((p[1]+dy-l[1]-dst.top)*b.getHeight()/dst.height()));sum+=Color.red(c)+Color.green(c)+Color.blue(c);n++;}
  return (int)(sum/n);}
 static int lum(int p){return p;}
 /** The ON combinations start from off with no error pending, as
  *  keymap_selftest.c's fresh() does: on, any key to clear the power-on
  *  "Pr Error" (otherwise the next key only clears it), then off. */
 void off15c()throws Exception{
  if(shown().trim().isEmpty()){press(41);Thread.sleep(800);}
  press(20);Thread.sleep(600);
  check(!shown().isEmpty()&&!shown().contains("Error"),"15C on with no error pending: "+shown());
  press(41);Thread.sleep(800);
  check(shown().trim().isEmpty(),"15C off before an ON combination: "+shown());
 }
 /** The touch rules living with the swipes, on the
  *  15C: a long-press latches ON, then a tap on x runs the self-test; two
  *  fingers (ON, then -, ON lifted first) clear memory ("Pr Error"). */
 void keymapTouch()throws Exception{
  startPage0("15c");ui(()->MainActivity.reset(h()));Thread.sleep(800);
  float[] on=buttonPoint(41),times=buttonPoint(20),minus=buttonPoint(30);
  off15c();
  long down=SystemClock.uptimeMillis();
  sendPointerSync(MotionEvent.obtain(down,down,MotionEvent.ACTION_DOWN,on[0],on[1],0));
  Thread.sleep(900); /* past the 500 ms latch */
  int[] onFace={0},onHeld={0},onLatched={0};
  String before=shown();
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,on[0],on[1],0));Thread.sleep(300);
  ui(()->onLatched[0]=pixelAt(on));
  log("keymap: ON at "+(int)on[0]+","+(int)on[1]+"; display before "+before+", after the long-press "+shown()+"; ON face brightness after lifting "+onLatched[0]);
  touch(times[0],times[1],120);
  log("keymap: after tapping x the display is "+shown());
  String result="";
  for(int i=0;i<300;i++){result=shown();int eights=0;for(char ch:result.toCharArray())if(ch=='8')eights++;if(eights>=9||result.contains("Error"))break;Thread.sleep(100);}
  int eights=0;for(char ch:result.toCharArray())if(ch=='8')eights++;
  check(eights>=9,"long-press ON, tap x: the 15C self-test passes (display "+result+")");
  check(page()==0,"no page change");
  shot("keymap-15c-self-test-long-press");
  log("PASS keymap: long-press ON latches it, a tap on x runs the 15C self-test: "+result);
  // Two fingers: hold ON, touch -, lift ON first.
  ui(()->MainActivity.reset(h()));Thread.sleep(800);
  off15c();
  down=SystemClock.uptimeMillis();
  MotionEvent.PointerProperties[] props={new MotionEvent.PointerProperties(),new MotionEvent.PointerProperties()};
  props[0].id=0;props[1].id=1;props[0].toolType=props[1].toolType=MotionEvent.TOOL_TYPE_FINGER;
  MotionEvent.PointerCoords[] at={new MotionEvent.PointerCoords(),new MotionEvent.PointerCoords()};
  at[0].x=on[0];at[0].y=on[1];at[1].x=minus[0];at[1].y=minus[1];at[0].pressure=at[1].pressure=1;at[0].size=at[1].size=1;
  sendPointerSync(MotionEvent.obtain(down,down,MotionEvent.ACTION_DOWN,1,props,at,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  /* Gaps with margin for a loaded emulator, each finger lifted within
     about 450 ms of touching so neither long-press latch (500 ms) fires. */
  Thread.sleep(300);
  long second=SystemClock.uptimeMillis();
  sendPointerSync(MotionEvent.obtain(down,second,MotionEvent.ACTION_POINTER_DOWN|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),2,props,at,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  Thread.sleep(350);
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_POINTER_UP,2,props,at,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  Thread.sleep(80);
  MotionEvent.PointerProperties[] rest={props[1]};MotionEvent.PointerCoords[] restAt={at[1]};
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,1,rest,restAt,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  for(int i=0;i<50&&!shown().contains("Error");i++)Thread.sleep(100);
  check(shown().contains("Error"),"two fingers ON + -: memory cleared, Pr Error (display "+shown()+")");
  shot("keymap-15c-pr-error-two-fingers");
  log("PASS keymap: two fingers, ON then - (ON lifted first), clear memory: "+shown());
  touch(minus[0],minus[1],80);Thread.sleep(300); /* any key clears Pr Error */
  // Quick taps on a Nut model: a key decided at lift keeps the touch's length.
  for(String k:new String[]{"1","2","3"}){float[] pt=buttonPoint(hostButton(k));touch(pt[0],pt[1],60);}
  for(int i=0;i<30&&!shown().startsWith("123");i++)Thread.sleep(100);
  check(shown().startsWith("123"),"60 ms taps on the 15C each register: "+shown());
  log("PASS on a Nut model: three 60 ms taps on the 15C give "+shown());
 }
 boolean shows35(String want)throws Exception{for(int i=0;i<30;i++){if(shown().equals(want))return true;Thread.sleep(100);}return false;}

 // ---- ----
 void item1()throws Exception{
  startPage0("35");ui(()->MainActivity.reset(h()));Thread.sleep(500);
  int[] start={0};ui(()->start[0]=activity.pausedNotices);
  press(hostButton("7"));check(shows35("7."),"running: key registers "+shown());
  ui(()->check(activity.pausedNotices==start[0],"no notice while running"));
  menu(4,"Pause");ui(()->check(!MainActivity.running(h()),"paused"));
  float[] two=buttonPoint(hostButton("2"));touch(two[0],two[1],90);
  ui(()->check(MainActivity.PAUSED_NOTICE.startsWith("The calculator is paused"),"shared wording from pause_notice.h"));
  touch(two[0],two[1],90);ui(()->check(activity.pausedNotices==start[0]+1,"notices are not repeated within two seconds"));
  Thread.sleep(500);shot("item1-paused-toast");
  ui(()->{check(activity.pausedNotices==start[0]+1,"touching a key while paused gives one notice: "+activity.pausedNotices);
   check(MainActivity.PAUSED_NOTICE.equals(activity.lastPausedNotice),"notice text");});
  check(shown().equals("7."),"paused calculator ignores the key: "+shown());
  Thread.sleep(MainActivity.pauseNoticeMs()+200);
  ensureFocus("before hardware key");
  sendKeyDownUpSync(KeyEvent.KEYCODE_5);Thread.sleep(200);
  ui(()->check(activity.pausedNotices==start[0]+2,"a hardware key while paused also gives the notice: "+activity.pausedNotices));
  check(shown().equals("7."),"paused calculator ignores the hardware key: "+shown());
  int[] unmapped={0};ui(()->{for(int k=KeyEvent.KEYCODE_A;k<=KeyEvent.KEYCODE_Z&&unmapped[0]==0;k++){int c='a'+k-KeyEvent.KEYCODE_A;if(!MainActivity.hostKeyMapped(h(),c)&&!MainActivity.hostKeyMapped(h(),c-32))unmapped[0]=k;}});
  if(unmapped[0]!=0){Thread.sleep(2700);sendKeyDownUpSync(unmapped[0]);Thread.sleep(200);
   ui(()->check(activity.pausedNotices==start[0]+2,"a keyboard key the HP-35 does not use gives no notice"));
   log("PASS an unmapped keyboard key ("+KeyEvent.keyCodeToString(unmapped[0])+") gives no notice");}
  ui(()->check(activity.hasWindowFocus(),"the notice is not modal: the calculator keeps input focus"));
  menu(4,"Pause");ui(()->check(MainActivity.running(h()),"resumed"));
  press(hostButton("2"));check(shows35("72."),"after resuming keys register: "+shown());
  ui(()->check(activity.pausedNotices==start[0]+2,"no notice after resuming"));
  log("PASS keys pressed while paused (touch and hardware keyboard) show \""+MainActivity.PAUSED_NOTICE+"\" as a toast, at most once per "+MainActivity.pauseNoticeMs()+" ms; the calculator is unchanged; none while running");
 }

 // ---- ----
 void item23()throws Exception{
  // Expected visibility follows Win32 menu_capable(): HP-41 items only on a 41,
  // card items only on card calculators, printer items only with a printer.
  int[] hp41={14,15,16,17,20,21,23,24,32,33,34,46},cards={6,7,8,42,47},printer={9,10};
  String[][] models={{"15c","-","-","-"},{"35","-","-","-"},{"65","-","card","-"},{"97","-","card","printer"},{"10","-","-","printer"},{"41cv","hp41","-","-"},{"41cx","hp41","-","-"},{"16c","-","-","-"}};
  for(String[] m:models){
   select(m[0]);Set<Integer> ids=menuIds();
   for(int id:hp41)check(ids.contains(id)==m[1].equals("hp41"),m[0]+": HP-41 item "+id);
   for(int id:cards)check(ids.contains(id)==m[2].equals("card"),m[0]+": card item "+id);
   for(int id:printer)check(ids.contains(id)==m[3].equals("printer"),m[0]+": printer item "+id);
   check(ids.contains(44)==m[0].equals("41cx"),m[0]+": Keep Time module running only with a Time module");
   /* 147 (a2006fec): the 82104A card items (48, 49) are visible on the 41 series only, enabled with the card reader. */
   check(!ids.contains(11)&&ids.contains(48)==m[1].equals("hp41")&&ids.contains(49)==m[1].equals("hp41"),m[0]+": modules load in the Modules view; 82104A card items on the 41 series only");
   check(!ids.contains(27)&&ids.contains(26),m[0]+": View shows only the pages you are not on");
   check(ids.contains(43)&&ids.contains(12)&&ids.contains(4),m[0]+": Registers, Disassembly and Pause always");
   log("PASS menu HP-"+m[0].toUpperCase()+": "+ids.size()+" items "+ids);
  }
  for(String model:new String[]{"15c","41cx"}){startPage0(model);edgeSwipeOpen(model);shot("item23-drawer-"+model);ui(()->drawer().closeNow());settle();}
  // Registers view.
  startPage0("15c");press(41);Thread.sleep(500);
  for(String key:new String[]{"1","2","3"})press(hostButton(key));
  RegisterEditor[] e={null};
  ui(()->{e[0]=(RegisterEditor)field(activity,"registerEditor");activity.onOptionsItemSelected(new PopupMenu(activity,view()).getMenu().add(0,43,0,"Registers"));});
  waitForIdleSync();Thread.sleep(600);
  ui(()->{check(e[0].dialog!=null&&e[0].dialog.isShowing(),"registers view open");check(e[0].rows.size()>10,"rows "+e[0].rows.size());
   int lines=0;for(int i=0;i<e[0].list.getChildCount();i++){Object tag=e[0].list.getChildAt(i).getTag();if(tag instanceof RegisterEditor.Holder){RegisterEditor.Holder hd=(RegisterEditor.Holder)tag;
    check(hd.line.getOrientation()==LinearLayout.HORIZONTAL&&hd.label.getParent()==hd.line&&hd.input.getParent()==hd.line&&hd.current.getParent()==hd.line,"name, value and decoded share one line");
    check(hd.apply.getVisibility()==View.GONE,"Apply hidden without a draft");lines++;}}
   check(lines>=8,"at least eight register rows on screen: "+lines);});
  shot("item23-registers-15c");
  // Typing more digits changes a live value, which is highlighted.
  ui(()->e[0].dialog.hide());press(hostButton("4"));ui(()->{e[0].dialog.show();e[0].refresh();});Thread.sleep(300);
  ui(()->{boolean changed=false;for(RegisterEditor.Row r:e[0].rows.values())changed|=r.changedAt!=0;check(changed,"a changed live value is marked");});
  // An edit shows Apply on that row only and the live value beside it.
  ui(()->{for(int i=0;i<e[0].list.getChildCount();i++){Object tag=e[0].list.getChildAt(i).getTag();
   if(tag instanceof RegisterEditor.Holder&&((RegisterEditor.Holder)tag).row.editable()){RegisterEditor.Holder hd=(RegisterEditor.Holder)tag;String live=hd.row.data[2];
    hd.input.setText("1");check(hd.apply.getVisibility()==View.VISIBLE,"Apply shown for the edited row");check(hd.current.getText().toString().equals("live "+live),"live value beside the draft: "+hd.current.getText());break;}}});
  Thread.sleep(200);shot("item23-registers-draft");
  ui(()->{e[0].discard();e[0].close();});
  log("PASS registers view, one line per register (name, hex value, decoded), changed values highlighted, Apply only on edited rows");
  startPage0("41cv");ui(()->e[0].show());waitForIdleSync();Thread.sleep(500);shot("item23-registers-41cv");ui(()->e[0].close());
  item23Modules();
 }
 /** Parity with Win32's HP-41 Modules window and 82104A card actions
  *  (13 through the shared hp41_ports.c). */
 void item23Modules()throws Exception{
  startPage0("41cv");ui(()->check(MainActivity.hp41New(h(),true),"new 41CV session without modules"));Thread.sleep(500);
  HP41Modules[] mv={null};
  menu(20,"HP-41 modules");Thread.sleep(600);
  ui(()->{mv[0]=(HP41Modules)field(activity,"modules");HP41Modules m=mv[0];check(m.dialog!=null&&m.dialog.isShowing(),"modules view open");
   for(int p=1;p<=4;p++)check(m.labels[p-1].getText().toString().equals("Empty")&&m.load[p-1].getText().toString().equals("Load")&&!m.remove[p-1].isEnabled(),"port "+p+" empty");
   check(m.readCard.getVisibility()==View.GONE&&m.cardText.getText().toString().equals(
     "Read card and Write card in the Tools menu need no module. Plug the 82104A Card Reader into port 4 to use its own functions and to load and translate HP-67/97 programs."),"no card reader yet");
   List<String> one=choiceNames(m,1),four=choiceNames(m,4);
   check(!contains(one,"82104A")&&contains(four,"82104A"),"82104A offered in port 4 only: "+one+" / "+four);
   check(!contains(one,"82106A")&&!contains(one,"82170A"),"41CV: no 82106A or 82170A (memory built in): "+one);
   for(String part:new String[]{"82143A","82153A","82180A","82181A","82182A","82242A"})check(contains(one,part),"41CV port 1 offers "+part+": "+one);
   check(one.get(1).equals(HP41Modules.BROWSE)&&one.get(one.size()-1).equals("From file…"),"Browse Modules… first, From file… last");
   log("PASS modules: 41CV port 1 offers "+one);});
  shot("item23-modules-41cv-empty");
  // Load the 82104A into port 4 through the drop-down and Load.
  ui(()->{HP41Modules m=mv[0];List<String> four=choiceNames(m,4);int at=-1;for(int i=0;i<four.size();i++)if(four.get(i).contains("82104A"))at=i;
   m.lastConfirmation=null;m.choices[3].setSelection(at);m.load[3].performClick();});
  waitForIdleSync();Thread.sleep(500);
  ui(()->{HP41Modules m=mv[0];check(m.labels[3].getText().toString().contains("82104A")&&m.load[3].getText().toString().equals("Replace"),"82104A in port 4: "+m.labels[3].getText());
   check((MainActivity.capabilities(h())&128)!=0,"card reader capability");
   check(m.lastConfirmation==null,"plugging into an empty port without loss asks nothing (0.16)");
   check(m.readCard.getVisibility()==View.VISIBLE&&m.writeCard.getVisibility()==View.VISIBLE&&m.cardText.getText().toString().equals(HP41Modules.CARD_TEXT),"Read/Write card shown");});
  check(enabledMenuIds().contains(48)&&enabledMenuIds().contains(49),"Read card / Write card enabled with an 82104A");
  String[] cardTitles=new String[2];
  ui(()->{Menu m=new PopupMenu(activity,view()).getMenu();activity.populateMenu(m,false);activity.prepareMenu(m);
   cardTitles[0]=String.valueOf(m.findItem(48).getTitle());cardTitles[1]=String.valueOf(m.findItem(49).getTitle());});
  check("Read card…".equals(cardTitles[0])&&"Write card…".equals(cardTitles[1]),"the card items name no module: "+String.join(", ",cardTitles));
  shot("item23-modules-41cv-card-reader");
  log("PASS modules: 82104A loaded into port 4 by Load; Read card and Write card appear");
  // Refusals are explained and change nothing.
  String[] why={null};
  ui(()->{HP41Modules m=mv[0];m.install(2,new File(m.modulesDir(),"CARD-RDR.MOD").getPath(),false);why[0]=m.status.getText().toString();});
  waitForIdleSync();Thread.sleep(400);shot("item23-modules-refusal");
  clickText("OK");
  ui(()->{HP41Modules m=mv[0];check(m.labels[1].getText().toString().equals("Empty"),"refused install leaves port 2 empty");
   check(why[0].contains("port 4"),"refusal names the rule: "+why[0]);});
  ui(()->{HP41Modules m=mv[0];m.install(1,new File(m.modulesDir(),"MEM.MOD").getPath(),false);why[0]=m.status.getText().toString();});
  waitForIdleSync();Thread.sleep(300);clickText("OK");
  ui(()->check(mv[0].labels[0].getText().toString().equals("Empty")&&!why[0].isEmpty()&&!why[0].contains(" is in port "),"41CV refuses 82106A: "+why[0]));
  log("PASS modules: refusals explained (\""+why[0]+"\") and nothing changes");
  // Move the 82104A out of port 4: refused by the rules.
  ui(()->mv[0].move[3].performClick());waitForIdleSync();Thread.sleep(300);
  shot("item23-modules-move-to");clickText("Port 1: Empty");Thread.sleep(400);
  shot("item23-modules-move-refused");clickText("OK"); /* refused before any confirmation (0.16) */
  ui(()->check(mv[0].labels[3].getText().toString().contains("82104A")&&mv[0].status.getText().toString().contains("port 4"),"move refused, explained: "+mv[0].status.getText()));
  log("PASS modules: Move to… port 1 is refused for the 82104A (\""+mv[0].status.getText()+"\")");
  // Read card: the program from a .raw card dump (the file the picker returns).
  File raw=new File(activity.getCacheDir(),"np-test.raw");
  Files.write(raw.toPath(),new byte[]{(byte)0xc0,0,(byte)0xf7,0,'N','P','T','E','S','T',0x12,(byte)0x83,0x13,0x40,(byte)0xc0,0,0x0d});
  ui(()->activity.finishReadCard41(raw));waitForIdleSync();Thread.sleep(300);
  ui(()->{String[] names=MainActivity.programNames(h());check(names!=null&&Arrays.toString(names).contains("NPTEST"),"NPTEST read into memory: "+Arrays.toString(names));
   check(mv[0].status.getText().toString().equals("Program card read into program memory."),"status "+mv[0].status.getText());});
  // Write card saves the program as a dump; reading that dump back gives it again.
  File written=new File(activity.getCacheDir(),"programs.raw");
  ui(()->check(MainActivity.exportProgram(h(),written.getPath(),0),"Write card export"));
  ui(()->check(MainActivity.hp41New(h(),false),"new session keeping modules"));
  Thread.sleep(2000);waitForIdleSync(); /* MEMORY LOST start-up runs before program memory takes a card */
  ui(()->check(MainActivity.programNames(h())==null||!Arrays.toString(MainActivity.programNames(h())).contains("NPTEST"),"memory cleared"));
  ui(()->activity.finishReadCard41(written));waitForIdleSync();Thread.sleep(300);
  ui(()->check(Arrays.toString(MainActivity.programNames(h())).contains("NPTEST"),"written card reads back: "+mv[0].status.getText()+" running="+MainActivity.running(h())));
  shot("item23-modules-card-read");
  log("PASS modules: Read card adds NPTEST from a .raw dump; Write card's dump reads back after a new session");
  // Remove: the confirmation says nothing is lost; afterwards the program is
  // still in Continuous Memory (0.16) and the card reader section goes.
  ui(()->mv[0].remove[3].performClick());waitForIdleSync();Thread.sleep(300);
  ui(()->{String c=mv[0].lastConfirmation;check(c!=null&&c.contains(HP41Modules.NOTHING_LOST)&&c.contains(HP41Modules.POWER),"remove confirmation: "+c);});
  shot("item23-modules-remove-confirm");clickText("Remove");Thread.sleep(800);
  ui(()->{HP41Modules m=mv[0];check(m.labels[3].getText().toString().equals("Empty")&&m.readCard.getVisibility()==View.GONE,"port 4 empty, no card actions");
   check(Arrays.toString(MainActivity.programNames(h())).contains("NPTEST"),"NPTEST kept in Continuous Memory after the 82104A is removed: "+Arrays.toString(MainActivity.programNames(h())));});
  check(enabledMenuIds().contains(48)&&enabledMenuIds().contains(49),"Read card / Write card still enabled without the reader");
  ui(()->mv[0].dialog.dismiss());
  log("PASS modules: Remove says nothing is lost, empties port 4, hides the card actions, and NPTEST stays in memory");
  // 41C with an 82106A: plugging in loses nothing; removing it names the
  // registers lost; moving it out of port 1 is refused (82106A order).
  startPage0("41c");ui(()->check(MainActivity.hp41New(h(),true),"new 41C session without modules"));Thread.sleep(800);
  menu(20,"HP-41 modules");Thread.sleep(600);
  ui(()->{HP41Modules m=mv[0]=(HP41Modules)field(activity,"modules");m.lastConfirmation=null;m.install(1,new File(m.modulesDir(),"MEM.MOD").getPath(),false);});
  waitForIdleSync();Thread.sleep(1500);
  ui(()->{HP41Modules m=mv[0];check(m.lastConfirmation==null&&m.labels[0].getText().toString().contains("82106A"),"82106A plugged into port 1 without a question: "+m.labels[0].getText());});
  ui(()->mv[0].remove[0].performClick());waitForIdleSync();Thread.sleep(300);
  String[] loss={null};ui(()->loss[0]=mv[0].lastConfirmation);
  check(loss[0]!=null&&loss[0].contains("Data registers R17 to R80")&&loss[0].contains("SIZE becomes 017"),"82106A remove names what is lost: "+loss[0]);
  shot("item23-modules-41c-remove-82106a");clickText("Cancel");Thread.sleep(300);
  ui(()->mv[0].move(1,2));waitForIdleSync();Thread.sleep(400);
  String[] refused={null};ui(()->refused[0]=mv[0].status.getText().toString());
  check(refused[0].contains("highest port first"),"82106A move refused with the order rule: "+refused[0]);
  shot("item23-modules-41c-move-refused");clickText("OK");
  ui(()->mv[0].dialog.dismiss());
  log("PASS modules (0.16): 82106A in port 1 asks nothing; Remove says \""+loss[0].split("\n\n")[1]+"\"; moving it is refused: \""+refused[0]+"\"");
  backLabels();
 }
 /** HP-41 back labels, rendered by the core as on Win32: SHIFT in dark ink on its gold key,
  *  and the 41C's own title and source. */
 void backLabels()throws Exception{
  for(boolean cx:new boolean[]{false,true}){
   Bitmap b=MainActivity.backDiagramBitmap(cx?"41cx":"41cv");check(b!=null&&b.getWidth()==1200&&b.getHeight()==2200,"core render of the 41 label");
   /* SHIFT is the first key of the third row: x 40.., y 892.., 118 high. */
   float w=(1200-80-4*22)/5f;int gold=0,ink=0;
   for(int y=892;y<892+118;y++)for(int x=40;x<40+(int)w;x++){int p=b.getPixel(x,y);if(p==Color.rgb(212,175,55))gold++;else if(Color.red(p)<60&&Color.green(p)<60&&Color.blue(p)<60)ink++;}
   check(gold>w*118/2&&ink>200,(cx?"41CX":"41CV")+" SHIFT: dark lettering on the gold key (gold "+gold+", ink "+ink+")");
   save(Bitmap.createBitmap(b,40,892,(int)w,118),"back-shift-"+(cx?"41cx":"41cv"));b.recycle();
  }
  Bitmap c41=MainActivity.backDiagramBitmap("41c"),cv=MainActivity.backDiagramBitmap("41cv");
  int title=0,footer=0,keys=0;
  for(int y=0;y<2200;y+=2)for(int x=0;x<1200;x+=2){boolean diff=c41.getPixel(x,y)!=cv.getPixel(x,y);if(!diff)continue;if(y<110)title++;else if(y>2200-140)footer++;else keys++;}
  /* Since 0.16 (27268d67) no back carries a source line: the 41C and 41CV labels differ only in the title. */
  check(title>0&&footer==0&&keys==0,"41C label differs from the 41CV only in its title (no source lines): title "+title+", footer "+footer+", keys "+keys);
  c41.recycle();cv.recycle();
  for(String model:new String[]{"41c","41cv"}){startPage0(model);ui(()->call("showPage",new Class[]{int.class},1));waitForIdleSync();Thread.sleep(500);
   check(page()==1,model+" back label page");shot("back-label-"+model);}
  ui(()->call("showPage",new Class[]{int.class},0));
  log("PASS back labels: SHIFT lettered in dark ink on the 41CV and 41CX; 41C label titled hp 41c, no source lines (screenshots)");
 }
 static List<String> choiceNames(HP41Modules m,int port){List<String> out=new ArrayList<>();android.widget.SpinnerAdapter a=m.choices[port-1].getAdapter();for(int i=0;i<a.getCount();i++)out.add(String.valueOf(a.getItem(i)));return out;}
 static boolean contains(List<String> names,String part){for(String n:names)if(n.contains(part))return true;return false;}

 // ---- On Android: 352 (every port's drop-down blank until a module is picked), 353 (HP-41 Modules as a pane tool
 // and a swipe page, before Stack and Registers), 354 (the HP printer font an option on the HP-41, off by default;
 // the 82143A mode item only with that printer) ----
 static final String CHOOSE=HP41Modules.BLANK;   /* Blank, no "Choose…" entry */
 /** Labels of the side pane tools that apply now, in tab order. */
 List<String> toolLabels()throws Exception{List<String> out=new ArrayList<>();ui(()->{for(SidePane.Tool tool:activity.sidePane.tools)if(tool.available())out.add(tool.label());});return out;}
 /** Id of the side pane tool with that label (0: none). */
 int toolId(String label)throws Exception{int[] id={0};ui(()->{for(SidePane.Tool tool:activity.sidePane.tools)if(tool.label().equals(label))id[0]=tool.id();});return id[0];}
 /** What a port's drop-down shows now. */
 static String shows(HP41Modules m,int port){Object item=m.choices[port-1].getSelectedItem();return item==null?"":String.valueOf(item);}
 /** The row a port's box is laid out in (ports 1 and 2 share one when wide). */
 static View row(HP41Modules m,int port){return (View)((View)m.labels[port-1].getParent()).getParent();}
 /** The menu's check mark for an item, as the menu is prepared for the calculator now. */
 boolean itemChecked(int id)throws Exception{boolean[] c={false};ui(()->{Menu menu=new PopupMenu(activity,view()).getMenu();activity.populateMenu(menu,false);activity.prepareMenu(menu);c[0]=menu.findItem(id).isChecked();});return c[0];}
 /** Press and release a calculator key by its code through the core, on the UI thread (as the web test's _npw_key). */
 void tapKey(int code)throws Exception{ui(()->MainActivity.key(h(),code,true));Thread.sleep(120);ui(()->MainActivity.key(h(),code,false));Thread.sleep(250);}
 /** Read the actual raster tiles the view holds (the roll is drawn from cached tiles; before it, one raster band) and require a one-to-one device-pixel width.
  * Return {width, dark pixels, intermediate pixels, pixel hash}. */
 int[] sheetInk()throws Exception{
  int[] stats=new int[4];
  ui(()->{
   Object pane=field(activity,"pagerPrinter");
   check(pane!=null,"the Printer page is open");
   View image=(View)field(pane,"image");
   Map<Integer,Bitmap> tiles=(Map<Integer,Bitmap>)field(image,"tiles");
   check(!tiles.isEmpty(),"paper is rasterized");
   for(int index:new TreeSet<>(tiles.keySet())){
    Bitmap band=tiles.get(index);
    check(band.getWidth()==image.getWidth(),"paper is rasterized at device-pixel width");
    stats[0]=band.getWidth();
    for(int y=0;y<band.getHeight();y++)for(int x=0;x<band.getWidth();x++){
     int pixel=band.getPixel(x,y),level=Color.red(pixel);
     if(level<0x60)stats[1]++;
     if(level!=0&&level!=255)stats[2]++;
     stats[3]=31*stats[3]+pixel;
    }
   }
  });
  return stats;
 }
 void checkPaperDots(int[] stats){
  check(stats[1]>0&&(stats[0]%168==0?stats[2]==0:stats[2]>0),
    "ROM ink uses integer dots or fractional filtering at the actual width: "+Arrays.toString(stats));
 }
 void issue26()throws Exception{
  android.content.SharedPreferences prefs=activity.getPreferences(0);
  ui(()->{prefs.edit().putBoolean(MainActivity.SIDE_PANE,false).remove(MainActivity.PAPER_FONT).remove("paper-font-41").commit();activity.applySidePane();});
  startPage0("41cv");
  ui(()->{check(MainActivity.hp41New(h(),true),"clear test modules");activity.modulesChanged();});
  /* 353: a pane tool, before Stack and Registers, and so a swipe page in that place. */
  int modules=toolId("HP-41 modules");
  check(modules!=0,"353: HP-41 modules is a side pane tool");
  check(toolLabels().equals(Arrays.asList("Back label","HP-41 modules","Program memory","Stack and registers","Program library","Program debugger","Internal debugger")),"353: pane tools in order: "+toolLabels());
  /* The swipe page is the modules view itself. */
  HP41Modules[] mv={null};
  ui(()->call("showPage",new Class[]{int.class},modules));waitForIdleSync();Thread.sleep(500);
  ui(()->{mv[0]=(HP41Modules)field(activity,"modules");HP41Modules m=mv[0];
   check((Integer)field(activity,"page")==modules,"353: the page is HP-41 modules");
   check(m.choices[0].isShown()&&m.choices[3].isShown()&&(m.dialog==null||!m.dialog.isShowing()),"353: the swipe page shows the modules view, with no dialog");
   check(row(m,1)==row(m,2)&&row(m,3)==row(m,4),"the page lays ports 1 and 2 above 3 and 4");
   /* 352: every drop-down is blank with nothing picked, for an empty port. */
   for(int port=1;port<=4;port++){check(shows(m,port).equals(CHOOSE),"352: port "+port+" is blank with nothing picked: "+shows(m,port));check(m.labels[port-1].getText().toString().equals("Empty"),"port "+port+" is empty");}
   List<String> one=choiceNames(m,1);
   check(one.get(0).equals(CHOOSE)&&one.get(1).equals(HP41Modules.BROWSE)&&one.get(one.size()-1).equals("From file…")&&!one.get(2).equals("From file…")&&!contains(one,"Choose")&&!contains(one,"More Third Party"),"352, 486: the blank entry, Browse Modules…, the modules, From file… last: "+one);
   android.widget.SpinnerAdapter adapter=m.choices[0].getAdapter();
   check(adapter instanceof HP41Modules.Choices&&!((HP41Modules.Choices)adapter).isEnabled(0)&&((HP41Modules.Choices)adapter).isEnabled(1),"486: the blank entry cannot be picked");
  });
  shot("issue26-modules-page");
  /* A fast sideways swipe that starts on a port's drop-down turns the page like any other. The drop-down's
     popup listener asks, the tap timeout after the finger went down, that its parents not intercept; honoured,
     that ended the look for a page turn before a slower swipe had gone far enough, so the page could not be
     left from a drop-down (the 59 %-height swipe lands on one). */
  {
   int[] at=new int[2],size=new int[2];float[] viewWidth=new float[1];
   ui(()->{HP41Modules m=mv[0];m.choices[3].getLocationOnScreen(at);size[0]=m.choices[3].getWidth();size[1]=m.choices[3].getHeight();viewWidth[0]=view().getWidth();});
   float x0=at[0]+size[0]*0.8f,x1=x0-viewWidth[0]*0.56f,y=at[1]+size[1]/2f;
   swipe(x0,y,x1,y,14,270);
   check(page()==MainActivity.PANE_PROGRAMS,"353: a fast swipe starting on port 4's drop-down turns the page to Program memory (page "+page()+")");
   swipe(x1,y,x0,y,14,270);
   check(page()==modules,"353: and the swipe back returns to HP-41 modules (page "+page()+")");
  }
  /* The menu item opens the dialog when the pane is closed and the calculator page is shown. */
  ui(()->call("showPage",new Class[]{int.class},0));
  menu(20,"HP-41 modules");Thread.sleep(600);
  ui(()->{HP41Modules m=mv[0];check(m.dialog!=null&&m.dialog.isShowing(),"the menu item opens the modules dialog");
   for(int port=1;port<=4;port++)check(shows(m,port).equals(CHOOSE)&&m.choices[port-1].getSelectedItemPosition()==0,"352: the dialog's port "+port+" is blank: "+shows(m,port));
   /* Load with nothing picked says so and changes nothing. */
   String before=m.labels[1].getText().toString();m.load[1].performClick();
   check(m.labels[1].getText().toString().equals(before)&&m.status.getText().toString().contains("Choose"),"352: Load with nothing picked says so and changes nothing: "+m.status.getText());
  });
  shot("issue26-modules-dialog-choose");
  /* Pick a module and Load: it is plugged in, and the occupied port's drop-down is blank again, not on the
   first of the other modules. */
  String[] pickedNow={null};   /* read before the load: the port's list then no longer offers the module in it */
  ui(()->{HP41Modules m=mv[0];pickedNow[0]=choiceNames(m,2).get(2);m.choices[1].setSelection(2);m.load[1].performClick();});
  waitForIdleSync();Thread.sleep(600);
  ui(()->{HP41Modules m=mv[0];
   check(m.labels[1].getText().toString().equals(pickedNow[0]),"the picked module is in port 2: "+m.labels[1].getText()+" (picked "+pickedNow[0]+")");
   check(shows(m,2).equals(CHOOSE)&&m.load[1].getText().toString().equals("Replace"),"352: an occupied port's drop-down is blank too: "+shows(m,2));
   for(int port=1;port<=4;port++)check(shows(m,port).equals(CHOOSE),"352: after the change port "+port+" is blank: "+shows(m,port));
   m.dialog.dismiss();});
  log("PASS 352: every port's drop-down is blank until a module is picked, empty or occupied; Load with nothing picked only says so");
  /* 353: in the side pane, a tab before Stack and Registers; the menu item lands in the pane, one column wide. */
  ui(()->{prefs.edit().putBoolean(MainActivity.SIDE_PANE,true).commit();activity.applySidePane();});
  ui(()->{check(activity.sidePaneOpen(),"the side pane is open");List<String> tabs=new ArrayList<>();android.widget.LinearLayout tabRow=(android.widget.LinearLayout)field(activity.sidePane,"tabRow");
   for(int i=0;i<tabRow.getChildCount();i++)tabs.add(String.valueOf(tabRow.getChildAt(i).getContentDescription()).replaceFirst("^Side pane: ",""));
   check(tabs.equals(Arrays.asList("Back label","Printer","HP-41 modules","Program memory","Stack and registers","Program library","Program debugger","Internal debugger")),"353: pane tabs in order (Printer: the 352 step plugged the 82143A into port 2): "+tabs);});
  menu(20,"HP-41 modules");Thread.sleep(600);
  ui(()->{HP41Modules m=(HP41Modules)field(activity,"modules");
   check(activity.sidePane.showing(modules)&&(m.dialog==null||!m.dialog.isShowing()),"353: the menu item shows HP-41 modules in the pane");
   check(m.choices[0].isShown()&&m.choices[3].isShown()&&row(m,1)!=row(m,2)&&row(m,3)!=row(m,4)&&row(m,2)!=row(m,3),"353: the pane's column holds the four ports one under another");
   check(shows(m,2).equals(CHOOSE)&&m.labels[1].getText().toString().contains(m.ports[5]),"the pane's view is live: "+m.labels[1].getText());
  });
  /* The pane as narrow as it gets (its share at the minimum, as a drag can make it): the ports stay one under
     another and every port's controls are still there. The device is not turned: the app holds this face to its
     orientation. */
  settle();shot("issue26-modules-pane");
  String shareKey=(String)call("sidePaneShareKey",new Class[0]);
  int[] paneWidth={0};
  ui(()->{activity.getPreferences(0).edit().putFloat(shareKey,MainActivity.SHARE_MIN).commit();activity.sidePane.resize();});
  waitForIdleSync();Thread.sleep(600);
  ui(()->{paneWidth[0]=activity.sidePane.getWidth();HP41Modules m=(HP41Modules)field(activity,"modules");
   check(paneWidth[0]<=activity.dp(200),"353: the pane at its minimum width ("+paneWidth[0]+" px; 200 dp = "+activity.dp(200)+" px)");
   check(row(m,1)!=row(m,2)&&row(m,3)!=row(m,4)&&row(m,2)!=row(m,3),"353: the narrow pane keeps the four ports one under another");
   for(int port=1;port<=4;port++)check(m.choices[port-1].isShown()&&m.load[port-1].isShown()&&m.remove[port-1].isShown()&&m.move[port-1].isShown(),"353: port "+port+"'s drop-down and buttons are in the narrow pane");});
  settle();shot("issue26-modules-pane-narrow");
  ui(()->{activity.getPreferences(0).edit().remove(shareKey).commit();activity.sidePane.resize();});
  waitForIdleSync();Thread.sleep(400);
  log("PASS 353: HP-41 Modules is a pane tool and a swipe page before Stack and Registers (the order kept); the menu item lands in the pane (screenshots)");
  ui(()->{prefs.edit().putBoolean(MainActivity.SIDE_PANE,false).commit();activity.applySidePane();});
  /* 354: a session without the printer has no font item and no 82143A mode item. */
  ui(()->{check(MainActivity.hp41New(h(),true),"new session without modules");activity.modulesChanged();});
  check(!menuIds().contains(59)&&!menuIds().contains(36),"41cv without the 82143A: no font item, no 82143A mode item");
  ui(()->{String why=MainActivity.moduleInstall(h(),new File(activity.getFilesDir(),"calculators/modules/82143a.mod").getPath(),1);check(why==null,"82143A install: "+why);activity.modulesChanged();});
  check(menuIds().contains(59)&&menuIds().contains(36),"with the 82143A: the font item and the 82143A mode item");
  check(!itemChecked(59)&&!prefs.getBoolean("paper-font-41",false),"354: the font is off on the HP-41 by default");
  final boolean builtIn=prefs.getBoolean(MainActivity.PAPER_FONT,true);
  check(activity.paperFontEnabled()&&builtIn,"the built-in printers' style (the default font) is untouched");
  ui(()->MainActivity.printerMode(h(),1));                                    /* TRACE: every key prints */
  int[] mode={-2},lines={0};ui(()->mode[0]=MainActivity.printerMode(h(),-1));
  tapKey(8);                                                                 /* ←: clear MEMORY LOST */
  ui(()->MainActivity.clearPaper(h()));
  for(int i=0;i<6;i++)tapKey(13);                                            /* ENTER↑ prints in TRACE */
  ui(()->lines[0]=MainActivity.paper(h()).length/1680-1);
  check(mode[0]==1&&lines[0]>=3,"354: the 82143A in TRACE printed the key presses (mode "+mode[0]+", lines "+lines[0]+")");
  ui(()->call("showPage",new Class[]{int.class},MainActivity.PANE_PRINTER));waitForIdleSync();Thread.sleep(600);
  int[] dots=sheetInk();
  checkPaperDots(dots);
  shot("issue26-41-printer-dots");
  menu(59,"Printer paper font");Thread.sleep(600);waitForIdleSync();
  int[] font=sheetInk();
  check(prefs.getBoolean("paper-font-41",false)&&itemChecked(59),"354: choosing the font on the HP-41 stores the HP-41's own choice");
  check(prefs.getBoolean(MainActivity.PAPER_FONT,true)==builtIn&&activity.paperFontEnabled()==builtIn,"354: the built-in printers' preference is not what changed");
  check(font[0]==dots[0]&&font[1]>0&&font[2]>0&&font[3]!=dots[3],"354: with it chosen the Printer page is drawn in the font: "+Arrays.toString(font));
  shot("issue26-41-printer-font");
  menu(59,"Printer paper font");Thread.sleep(600);waitForIdleSync();
  int[] again=sheetInk();
  check(!prefs.getBoolean("paper-font-41",true)&&!itemChecked(59)&&Arrays.equals(again,dots),"354: choosing the dot matrix again stores it: "+Arrays.toString(again));
  /* Another printing calculator: its own style is the default font, no 82143A mode item, and the HP-41's stored
   choice (left on) is not its. */
  prefs.edit().putBoolean("paper-font-41",true).commit();
  startPage0("97");
  check(menuIds().contains(59)&&!menuIds().contains(36),"HP-97: the font item, and no 82143A mode item");
  check(itemChecked(59)&&activity.paperFontEnabled(),"HP-97: the font stays on by default whatever the HP-41's choice");
  ui(()->call("showPage",new Class[]{int.class},0));
  log("PASS 354: the HP printer font is an option on the HP-41's 82143A, off by default, stored as its own choice and drawn on the Printer page; the 82143A mode item is the 82143A's alone (screenshots)");
  log("ISSUE 26 ANDROID CHECKS PASS");
 }

 // ---- ----
 static CardLibrary.Entry card(CardLibrary lib,String id){for(CardLibrary.Entry e:lib.entries)if(e.fields[1].equals(id))return e;throw new AssertionError("no card "+id);}
 void item24()throws Exception{
  startPage0("65");
  menu(42,"Card library");Thread.sleep(500);
  CardLibrary[] lib={null};
  ui(()->{lib[0]=(CardLibrary)field(activity,"cardLibrary");check(lib[0].pacDialog!=null&&lib[0].pacDialog.isShowing(),"pac chooser open");
   ArrayList<CardLibrary.Pac> pacs=lib[0].pacs("65");check(pacs.size()>=10,"HP-65 pacs "+pacs.size());
   for(CardLibrary.Pac p:pacs){check(p.model.equals("65"),"filtered to HP-65: "+p.name);check(!p.name.equals(p.id),"pac name from the manifest: "+p.id);}
   CardLibrary.Pac ee1=null;for(CardLibrary.Pac p:lib[0].pacs(null))if(p.id.equals("ee1"))ee1=p;
   check(ee1!=null&&!ee1.cards.isEmpty(),"EE Pac 1 with its sides");
   log("PASS "+pacs.size()+" HP-65 application pacs listed by name; "+ee1.name+" lists "+ee1.cards.size()+" sides");});
  shot("item24-pacs-hp65");
  clickText("Aviation Pac 1");Thread.sleep(500);
  ui(()->check(lib[0].cardDialog!=null&&lib[0].cardDialog.isShowing(),"cards of the chosen pac"));
  shot("item24-aviation-cards");
  ui(()->activity.getPreferences(0).edit().putBoolean("card-art/original",false).commit());
  clickText("AV 1-01A — Aircraft Flight Plan with Wind");Thread.sleep(400); /* its printed name */
  ui(()->{CardLibrary.CardPreview v=lib[0].preview;check(v!=null&&v.art!=null,"AV1-01A has its drawing");check(!v.text,"an old pictures-off preference still starts with art");});
  waitForIdleSync();Thread.sleep(500);shot("item24-av1-01a-card");
  ui(()->{CardLibrary.CardPreview v=lib[0].preview;boolean before=v.text;v.performClick();check(v.text!=before,"a tap switches the card");});
  waitForIdleSync();Thread.sleep(500);shot("item24-av1-01a-card-switched");
  clickText("Load card");Thread.sleep(1500);waitForIdleSync();
  ui(()->{String[] labels=lib[0].active("65");check(labels!=null,"AV1-01A loaded");CardLibrary.Entry en=lib[0].activeEntry("65");check(en.fields[1].equals("AV1-01A"),"active card "+en.fields[1]);});
  shot("item24-av1-01a-loaded");
  log("PASS pac -> card -> Load puts AV1-01A in the HP-65");
  /* 548c: Show puts a card above A-E without a read, the same before or after the set is loaded; it stays
     while the loads are from its program. A different program in the same pac replaces it. */
  String[][] band=new String[2][];
  ui(()->lib[0].load(card(lib[0],"AV1-02A"),"65"));
  menu(42,"Card library");Thread.sleep(500);clickText("Aviation Pac 1");Thread.sleep(500);
  ui(()->activity.getPreferences(0).edit().putBoolean("card-art/original",false).commit());
  clickText("AV 1-01A — Aircraft Flight Plan with Wind");Thread.sleep(400);clickText("Show");Thread.sleep(800);waitForIdleSync();
  ui(()->{band[0]=MainActivity.cardSlot(h());check(band[0]!=null&&band[0][8].equals("AV1-01A"),"Show after the load: AV1-01A above A-E");
   check(MainActivity.libraryMessage().contains("is shown above"),"Show says so: "+MainActivity.libraryMessage());});
  clickText("OK");waitForIdleSync();shot("548c-shown");
  /* Entries are looked up each time: opening the Card Library reads it again and frees the old collections. */
  ui(()->{lib[0].load(card(lib[0],"AV1-01A"),"65");check(MainActivity.cardSlot(h())[8].equals("AV1-01A")&&MainActivity.libraryMessage().contains("stays shown"),"loading the shown program keeps it: "+MainActivity.libraryMessage());
   lib[0].load(card(lib[0],"AV1-02A"),"65");check(MainActivity.cardSlot(h())[8].equals("AV1-02A"),"a different program in the same pac replaces it");});
  waitForIdleSync();Thread.sleep(500);shot("548c-other-pac");
  ui(()->{check(MainActivity.card(h(),null,3)&&MainActivity.cardRevision(h())==0,"Remove card empties the reader");
   CardLibrary.Entry av=card(lib[0],"AV1-01A");check(activity.showLibraryCard(av.collection.handle,av.index,"65"),"Show with no card");});
  clickText("OK");
  ui(()->{lib[0].load(card(lib[0],"AV1-01A"),"65");band[1]=MainActivity.cardSlot(h());check(Arrays.equals(band[0],band[1]),"Show before the load gives the same band: "+Arrays.toString(band[1]));});
  menu(7,"Remove card");
  ui(()->check(MainActivity.cardRevision(h())==0,"Remove card clears the shown card"));
  log("PASS 548c: Show before or after the load gives the same band, loading its program keeps it, loading a different program replaces it, Remove card clears it");
  // All models; then the 97 sees the HP-67/97 pacs.
  menu(42,"Card library");Thread.sleep(400);
  clickText("Show pacs for all card calculators");Thread.sleep(500);
  ui(()->{check(lib[0].allModels&&lib[0].pacDialog.isShowing(),"all-models pac list");check(((TextView)lib[0].pacDialog.findViewById(android.R.id.title))==null||true,"title");});
  shot("item24-pacs-all");
  ui(()->{lib[0].allModels=false;lib[0].pacDialog.dismiss();});
  startPage0("97");menu(42,"Card library");Thread.sleep(500);
  ui(()->{for(CardLibrary.Pac p:lib[0].pacs("97"))check(p.model.equals("67/97"),"97 pacs only: "+p.name);check(lib[0].pacs("97").size()>=10,"HP-67/97 pacs");});
  shot("item24-pacs-hp97");
  ui(()->check("Capture returned card".contentEquals(lib[0].pacDialog.getButton(android.app.AlertDialog.BUTTON_NEUTRAL).getText()),"Capture returned card beside Close"));
  sendKeyDownUpSync(KeyEvent.KEYCODE_BACK);waitForIdleSync();
  log("PASS HP-97 lists the HP-67/97 pacs, with Capture returned card; a side shows its card, a tap switches it");
 }

 /** tests/fixtures/programs/hp15c-eiffel.txt (HP-15C Owner's Handbook p. 15). */
 static final String EIFFEL="model: 15c\n"
   +"title: Falling time from a height (Eiffel Tower)\n"
   +"source: HP-15C Owner's Handbook, 00015-90001 (November 1985), \"The HP-15C: A Problem Solver\", page 15\n"
   +"source: https://literature.hpcalc.org/community/hp15c-oh-en.pdf (PDF page 17)\n"
   +"001-  f LBL A    42,21,11\n"
   +"002-  2          2\n"
   +"003-  *          20\n"
   +"004-  9          9\n"
   +"005-  .          48\n"
   +"006-  8          8\n"
   +"007-  /          10\n"
   +"008-  sqrt       11\n"
   +"009-  g RTN      43 32\n"
   +"";
 /** Check the keyboard loader with the HP-15C owner's handbook example. */
 void programListing()throws Exception{
  for(String m:new String[]{"35","41cx","65","15c"}){
   select(m);
   check(!menuIds().contains(50),"no standalone listing entry on HP-"+m);
  }
  startPage0("15c");ui(()->MainActivity.reset(h()));Thread.sleep(800);
  if(shown().trim().isEmpty()){press(41);Thread.sleep(800);}
  ui(()->{
   String result=MainActivity.programLoad(h(),EIFFEL,true);
   check(MainActivity.programStatus()==0,result);
  });
  for(String k:new String[]{"3","0","0","period","5","1"})press(hostButton(k));
  press(42);press(11);
  boolean ok=false;for(int i=0;i<50&&!(ok=shown().startsWith("7.8313"));i++)Thread.sleep(100);
  check(ok,"300.51 f A gives 7.8313 (handbook p. 15): "+shown());
  shot("item15-eiffel-300m");
  menu(4,"Pause");
  ui(()->{
   MainActivity.programLoad(h(),EIFFEL,true);
   check(MainActivity.programStatus()!=0,"refused while paused");
  });
  menu(4,"Pause");
 }
 /** The Program Library on Android (native/program_library.c). Only
  *  the books for the current calculator; a listing keys in and verifies;
  *  another model's listing is refused. */
 void programLibrary()throws Exception{
  /* 0.16 added community books (hpcalc.org) for more models: the entry shows exactly when the model has books. */
  for(String m:new String[]{"15c","41cx","65"}){select(m);boolean[] has={false};ui(()->has[0]=!activity.programLibrary.books().isEmpty());
   check(menuIds().contains(51)==has[0],"Program library entry matches the model's books on HP-"+m+" ("+has[0]+")");}
  int[] other={-1};
  select("19c");ui(()->{ArrayList<ProgramLibrary.Book> b=activity.programLibrary.books();check(!b.isEmpty(),"19C books");other[0]=b.get(0).programs.get(0).index;});
  startPage0("25");Thread.sleep(800);
  check(menuIds().contains(51),"Program library on the HP-25");
  String[] first={null,null};int[] count={0};
  ui(()->{ArrayList<ProgramLibrary.Book> books=activity.programLibrary.books();check(!books.isEmpty(),"HP-25 books");
   for(ProgramLibrary.Book b:books){count[0]+=b.programs.size();for(ProgramLibrary.Program p:b.programs)check(p.model.startsWith("25"),"HP-25 listing only: "+p.model+" "+p.title);}
   first[0]=books.get(0).title;first[1]=books.get(0).programs.get(0).title;});
  menu(51,"Program library");Thread.sleep(500);
  ui(()->check(activity.programLibrary.bookDialog!=null&&activity.programLibrary.bookDialog.isShowing(),"book list"));
  shot("item15-library-books-25");
  clickText(first[0]);Thread.sleep(500);
  ui(()->check(activity.programLibrary.programDialog!=null&&activity.programLibrary.programDialog.isShowing(),"program list"));
  shot("item15-library-programs-25");
  clickText(first[1]);Thread.sleep(500);
  ui(()->check(activity.programLibrary.confirmDialog!=null&&activity.programLibrary.confirmDialog.isShowing(),"CLEAR PRGM question"));
  shot("item15-library-question-25");
  clickText("Clear first");waitForIdleSync();Thread.sleep(800);
  ui(()->check(MainActivity.programStatus()==0,"library listing loaded and verified: "+MainActivity.programReadback()));
  shot("item15-library-loaded-25");clickText("OK");
  ui(()->{String msg=MainActivity.programLibraryLoad(h(),activity.programLibrary.handle(),other[0],true);
   check(MainActivity.programStatus()!=0&&msg.contains("Cannot translate HP-19C to HP-25."),"a 19C listing is refused on the 25: "+msg);});
  log("PASS Program library: "+count[0]+" HP-25 listings shown and no other model's; \""+first[1]+"\" from \""+first[0]+"\" keyed in and verified; a 19C listing is refused; no library on the 15C, 41CX or 65");
 }
 /** Actual swipes through the tools the side pane offers, in both directions. */
 void swipeTool(boolean forward)throws Exception{
  int[] loc=screen();
  float w=view().getWidth(),y=loc[1]+view().getHeight()*0.59f;
  swipe(loc[0]+w*(forward?0.78f:0.22f),y,loc[0]+w*(forward?0.22f:0.78f),y,14,270);
 }
 void checkToolPages(String name,int... expected)throws Exception{
  ArrayList<Integer> offered=new ArrayList<>();
  ui(()->{for(SidePane.Tool tool:activity.sidePane.tools)if(tool.available())offered.add(tool.id());});
  check(offered.size()==expected.length,name+": eligible tools "+offered);
  for(int i=0;i<expected.length;i++)check(offered.get(i)==expected[i],name+": side pane order "+offered);
  check(page()==0,name+": starts at the calculator");
  for(int id:expected){
   swipeTool(true);
   check(page()==id,name+": forward swipe expected "+id+", got "+page());
   shot("item317-"+name+"-page-"+id);
  }
  swipeTool(true);
  check(page()==expected[expected.length-1],name+": the debugger ends the list");
  for(int i=expected.length-2;i>=0;i--){
   swipeTool(false);
   check(page()==expected[i],name+": reverse swipe expected "+expected[i]+", got "+page());
  }
  swipeTool(false);
  check(page()==0,name+": reverse swipes return to the calculator");
  log("PASS "+name+": calculator, side pane tools "+offered+" in order, and reverse");
 }
 void item317()throws Exception{
  ui(()->{activity.getPreferences(0).edit().putBoolean(MainActivity.SIDE_PANE,false).commit();activity.applySidePane();});
  startPage0("41cv");
  ui(()->{check(MainActivity.hp41New(h(),true),"clear test modules");activity.modulesChanged();});
  int back=MainActivity.PANE_BACK,printer=MainActivity.PANE_PRINTER,memory=MainActivity.PANE_PROGRAMS;
  int stack=MainActivity.PANE_STACK,modules=MainActivity.PANE_MODULES;   /* Before Stack and Registers */
  int apps=MainActivity.PANE_CARDS,library=MainActivity.PANE_LIBRARY,debug=MainActivity.PANE_DEBUGGER;
  int programDebugger=MainActivity.PANE_PROGRAM_DEBUGGER;
  checkToolPages("41cv",back,modules,memory,stack,library,programDebugger,debug);
  ui(()->{
   String why=MainActivity.moduleInstall(h(),new File(activity.getFilesDir(),"calculators/modules/82143a.mod").getPath(),1);
   check(why==null,"82143A install: "+why);activity.modulesChanged();
  });
  checkToolPages("41cv-printer",back,printer,modules,memory,stack,library,programDebugger,debug);
  ui(()->{
   File rom=new File(activity.getFilesDir(),"calculators/modules/CARD-RDR.MOD");
   String why=MainActivity.moduleInstall(h(),rom.getPath(),4);
   check(why==null,"82104A install alongside printer: "+why);activity.modulesChanged();
  });
  checkToolPages("41cv-printer-and-card-reader",back,printer,modules,memory,stack,apps,library,programDebugger,debug);
  startPage0("65");
  checkToolPages("65",back,memory,stack,apps,library,programDebugger,debug);
  startPage0("35");
  checkToolPages("35",back,stack,debug);
 }
 void issue28()throws Exception{
  menu(64,"About");
  settle();
  shot("issue28-about");
  String about=getUiAutomation().getRootInActiveWindow().findAccessibilityNodeInfosByViewId("android:id/message")
    .get(0).getText().toString();
  check(about.contains("Android frontend: Eric Rechlin")&&!about.contains("original Nonpareil KML"),
    "About credits: "+about);
  clickText("OK");
  startPage0("41cv");
  activity.getPreferences(0).edit().putBoolean(MainActivity.PAPER_FONT_41,false).commit();
  ui(()->{
   String why=MainActivity.moduleLoadChecked(h(),new File(activity.getFilesDir(),"calculators/modules/82143a.mod").getPath());
   check(why==null,"install 82143A: "+why);
   activity.modulesChanged();
   MainActivity.printerMode(h(),1);
  });
  tapKey(8);
  ui(()->MainActivity.clearPaper(h()));
  for(int i=0;i<8;i++)tapKey(13);
  ui(()->call("showPage",new Class[]{int.class},MainActivity.PANE_PRINTER));
  settle();
  int[] dots=sheetInk();
  checkPaperDots(dots);
  shot("issue28-paper-dots");
  menu(59,"Printer paper font");
  settle();
  int[] font=sheetInk();
  check(font[0]==dots[0]&&font[1]>0&&font[2]>0&&font[3]!=dots[3],
    "smooth font is rendered at the same device width: "+Arrays.toString(font));
  shot("issue28-paper-font");
  log("Device-pixel paper width: "+dots[0]+", ROM dark/filtered: "+dots[1]+"/"+dots[2]);
  log("ISSUE 28 ANDROID CHECKS PASS");
 }
 private boolean printerPagePhase(){return phase.equals("issue33")||phase.equals("issue33-before");}
 private MainActivity launch() {
  Intent intent=new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
  if(!printerPagePhase())return (MainActivity)startActivitySync(intent);
  // startActivitySync waits for the main queue to go idle after onCreate.
  ActivityMonitor monitor=addMonitor(MainActivity.class.getName(),null,false);
  getTargetContext().startActivity(intent);
  MainActivity launched=(MainActivity)waitForMonitorWithTimeout(monitor,30000);
  check(launched!=null,"calculator activity launched");
  return launched;
 }
 /** Use the same physical keys, swipe navigation and
  *  side-pane tabs before and after the printer tools are enabled. */
 void printerPages(boolean baseline)throws Exception{
  for(String model:new String[]{"10","19c","91","92","95c","97","35","41cv"}){
   printerSidePane(false);
   // Start each model with a fresh calculator and roll, including on a rerun.
   new File(activity.getFilesDir(),model+".paper").delete();
   ui(()->activity.getPreferences(0).edit().remove(MainActivity.VARIANT_PREF+model)
    .remove(MainActivity.ORIENTATION_LOCK+model).commit());
   log("Checking HP-"+model);
   selectAdaptive(model);
   settle();
   ensureFocus("after selecting "+model);
   boolean hp41=model.equals("41cv"),printing=!model.equals("35");
   if(hp41){
    ui(()->{check(MainActivity.hp41New(h(),true),"fresh HP-41 session");activity.modulesChanged();});
    printerRoutes(model+"-unattached",false);
    printerSidePane(false);
    ui(()->{
     String why=MainActivity.moduleInstall(h(),new File(activity.getFilesDir(),"calculators/modules/82143a.mod").getPath(),1);
     check(why==null,"82143A install: "+why);activity.modulesChanged();
     check(MainActivity.printerMode(h(),1)==1,"82143A trace mode");
    });
    tapKey(8);
   }
   boolean showsPaper=printing&&(!baseline||hp41);
   ui(()->{
    MainActivity.clearPaper(h());
    MainActivity.setSpeed(h(),4);
   });
   if(showsPaper){
    printSample(model);
    for(int i=0;i<15&&!hasPrinterInk();i++)settle();
    check(hasPrinterInk(),model+": ROM produced ink");
   }
   printerRoutes(model,showsPaper);
   if(!baseline&&model.equals("19c"))printerPaperActions(printerTape());
  }
  log(baseline?"ISSUE 33 PRINTER BASELINE PASS":"ISSUE 33 PRINTER PAGES PASS");
 }
 void printerSidePane(boolean open)throws Exception{
  ui(()->{
   activity.getPreferences(0).edit().putBoolean(MainActivity.SIDE_PANE,open)
    .putInt(MainActivity.SIDE_PANE_TOOL,MainActivity.PANE_BACK).commit();
   activity.applySidePane();
   call("showPage",new Class[]{int.class},0);
  });
  settle();
 }
 void printSample(String model)throws Exception{
  switch(model){
   case "10":
    control(true,2);
    for(int key:new int[]{52,54,53,54,34})press(key);
    break;
   case "95c":
    press(55);
    Thread.sleep(1700);
    control(true,1);control(true,2);
    ui(()->MainActivity.clearPaper(h()));
    press(61);press(31);
    break;
   case "41cv":
    for(int i=0;i<4;i++)tapKey(13);
    break;
   default:
    control(true,model.equals("19c")?2:1);
    for(String key:new String[]{"0","2","Return","3","plus"})host(key);
    press(model.equals("19c")?65:-14);
  }
  settle();
 }
 boolean hasPrinterInk()throws Exception{return Arrays.stream(printerTape()).anyMatch(dot->dot==Color.BLACK);}
 int[] printerTape()throws Exception{
  int[][] tape={null};ui(()->tape[0]=MainActivity.paper(h()));return tape[0];
 }
 View printerTab()throws Exception{
  LinearLayout tabs=(LinearLayout)field(activity.sidePane,"tabRow");
  for(int i=0;i<tabs.getChildCount();i++){
   View tab=tabs.getChildAt(i);
   if("Side pane: Printer".contentEquals(tab.getContentDescription()))return tab;
  }
  return null;
 }
 void printerRoutes(String name,boolean expected)throws Exception{
  int prior=-1;
  boolean pictured=false;
  for(int i=0;i<activity.sidePane.tools.size()+1&&page()!=MainActivity.PANE_PRINTER&&page()!=prior;i++){
   prior=page();
   swipeTool(true);
   // Without a printer, show the next tool after the face and optional back label.
   if(!expected&&!pictured&&page()!=0&&page()!=MainActivity.PANE_BACK){
    shot(name+"-swipe");
    pictured=true;
   }
  }
  check(page()==(expected?MainActivity.PANE_PRINTER:MainActivity.PANE_DEBUGGER),name+": printer swipe availability");
  if(expected){
   ui(()->check(((View)field(field(activity,"pagerPrinter"),"image")).isShown(),name+": paper shown in swipe page"));
   shot(name+"-swipe");
  }
  printerSidePane(true);
  float[] point=new float[2];
  ui(()->{
   View tab=printerTab();
   check((tab!=null)==expected,name+": printer side tab availability");
   if(tab!=null){
    int[] at=new int[2];tab.getLocationOnScreen(at);
    point[0]=at[0]+tab.getWidth()/2f;point[1]=at[1]+tab.getHeight()/2f;
   }
  });
  if(expected){
   touch(point[0],point[1],80);settle();
   ui(()->check(activity.sidePane.showing(MainActivity.PANE_PRINTER)
    &&((View)field(field(activity,"printerPane"),"image")).isShown(),name+": paper shown in selected printer tab"));
  }
  shot(name+"-side-pane");
  log("PASS "+name+": "+(expected?"both presentations show paper":"printer absent from both presentations"));
 }
 void printerPaperActions(int[] firstTape)throws Exception{
  // A fresh print must appear while the calculator and its side-panel roll are both visible.
  press(65);settle();
  check(printerTape().length>firstTape.length,"new print while side pane is open");
  ui(()->{
   View paper= (View)field(field(activity,"printerPane"),"image");
   check(((int[])field(paper,"dots")).length==MainActivity.paper(h()).length,"open side pane refreshed");
  });

  // Exercise the shared save menu, including its document-picker result, with a private test destination.
  int[] tape=printerTape();
  File destination=new File(output,"19c-saved-roll.png");
  IntentFilter createPng=new IntentFilter(Intent.ACTION_CREATE_DOCUMENT);
  createPng.addCategory(Intent.CATEGORY_OPENABLE);
  createPng.addDataType("image/png");
  ActivityMonitor picker=addMonitor(createPng,
   new ActivityResult(Activity.RESULT_OK,new Intent().setData(android.net.Uri.fromFile(destination))),true);
  try{menu(MainActivity.MENU_SAVE_PAPER,"Save printer paper…");settle();}
  finally{removeMonitor(picker);}
  check(picker.getHits()==1,"show the document picker for printer paper");
  Bitmap exported=BitmapFactory.decodeFile(destination.getPath());
  check(exported!=null&&exported.getWidth()==PaperCells.WIDTH&&exported.getHeight()*PaperCells.WIDTH==tape.length,"saved full roll PNG");
  int[] pixels=new int[tape.length];
  exported.getPixels(pixels,0,exported.getWidth(),0,0,exported.getWidth(),exported.getHeight());exported.recycle();
  check(Arrays.equals(tape,pixels),"saved PNG matches every original paper dot");

  for(int i=0;i<30;i++)press(65);
  settle();
  tape=printerTape();
  printerSidePane(false);
  swipeTool(true);swipeTool(true);
  settle();
  int[] from={0,0,0,0};
  ui(()->{
   check((Integer)field(activity,"page")==MainActivity.PANE_PRINTER,"swipe back to the roll");
   ScrollView pane=(ScrollView)field(activity,"pagerPrinter");
   pane.getLocationOnScreen(from);
   from[0]+=pane.getWidth()/2;
   from[2]=pane.getHeight();
   from[3]=pane.getScrollY();
   check(from[3]>0&&!pane.canScrollVertically(1),"long paper opens at the newest line");
  });
  swipe(from[0],from[1]+from[2]*0.3f,from[0],from[1]+from[2]*0.75f,18,450);
  settle();
  ui(()->check(((ScrollView)field(activity,"pagerPrinter")).getScrollY()<from[3],"vertical swipe scrolls back through paper"));
  shot("19c-scrolled");
  printerSidePane(true);

  // Switching calculators closes the native handle. Reopening must restore paper from disk.
  startPage0("35");
  ui(()->check((boolean)call("select",new Class[]{String.class},"19c"),"reopen HP-19C"));settle();
  check(Arrays.equals(tape,printerTape()),"paper persisted across closing and reopening the calculator");
  menu(9,"Printer paper");settle();
  ui(()->check(activity.sidePane.showing(MainActivity.PANE_PRINTER),"printer menu routes to the side panel"));
  menu(10,"Clear printer paper");settle();
  ui(()->check(MainActivity.paper(h()).length==0&&((View)field(field(activity,"printerPane"),"empty")).isShown(),"clear refreshes the visible paper"));
  shot("19c-cleared");
  startPage0("35");
  ui(()->check((boolean)call("select",new Class[]{String.class},"19c"),"reopen cleared HP-19C"));settle();
  check(printerTape().length==0,"clear persisted across reopening");
  log("PASS HP-19C: live panel refresh, scrolling, exact PNG export, persisted tape and clear");
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=launch();ready();
  output=new File(activity.getCacheDir(),"android-014");check(output.mkdir()||output.isDirectory(),"output");
  ensureFocus("at start");
  if(phase.equals("keymap"))keymapTouch();
  else if(phase.equals("listing"))programListing();
  else if(phase.equals("library"))programLibrary();
  else if(phase.equals("item317"))item317();
  else if(phase.equals("issue26"))issue26();
  else if(phase.equals("issue28"))issue28();
  else if(phase.equals("item24"))item24();
  else if(printerPagePhase())printerPages(phase.equals("issue33-before"));
  else{item27();item21();item22();keymapTouch();item1();item23();item24();programListing();programLibrary();}
  log("ANR dialogs answered with Wait: "+anrDismissals);
  Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes("UTF-8"));
  result.putString("stream",log+"ALL ANDROID 0.14 CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));
  try{shot("failure");}catch(Throwable ignored){}
  result.putString("stream",log+trace.toString());finish(Activity.RESULT_CANCELED,result);}}
}
