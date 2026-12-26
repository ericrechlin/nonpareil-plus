/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.graphics.*;
import android.os.*;
import android.view.*;
import java.io.*;
import java.util.*;

/** Replayed touch traces on the calculator face. Sloppy
 *  key presses, fast two-thumb typing and double presses that wander must type
 *  their digits and move nothing; deliberate swipes, edge swipes, pinches and
 *  double-tap-slides must still work. All distances are in dp, events are 16 ms
 *  apart as a touch screen reports them. Only what a user can see is judged (the
 *  display, the face's offset, the zoom, the page, the drawer), so the same
 *  traces run against an older build. Every trace runs; the failures are listed
 *  at the end. */
public final class GestureTraceTest extends Android014Test {
 /** One finger: down at (x,y) pixels at t0 ms, moving (dx,dy) dp evenly until it lifts at t1. */
 static final class Finger {
  final float x,y,dx,dy;final int t0,t1,move;
  Finger(float[] at,float dx,float dy,int t0,int t1){this(at,dx,dy,t0,t1,t1-t0);}
  Finger(float[] at,float dx,float dy,int t0,int t1,int move){x=at[0];y=at[1];this.dx=dx;this.dy=dy;this.t0=t0;this.t1=t1;this.move=move;}
 }
 /** What the screen did while the fingers were down and just after. */
 static final class Seen {
  float shift,shiftAt=-1,zoom=1,firstZoom=1,zoomAt=-1,drawerAt=-1,pan;boolean drawer;int page;String shown;
 }
 /** A running calculator redraws all the time, so the main queue may never be idle. */
 @Override public void waitForIdleSync(){runOnMainSync(()->{});}
 String only="",suite="";
 @Override public void onCreate(Bundle args){if(args!=null){only=args.getString("only","");suite=args.getString("suite","");}super.onCreate(args);}
 /** With -e only A,B: just the traces of the groups starting A or B. */
 boolean wanted(String group){if(only.isEmpty())return true;for(String o:only.split(","))if(group.startsWith(o))return true;return false;}
 float density,zoomStart=1;int failures,traces;final StringBuilder failed=new StringBuilder();
 float[] one,four,five,six,enter,face,display,edgeKey;

 /** The key's box in the portrait 15C face, drawn at its own proportions (Keep
  *  default proportions), centred. */
 @Override double[] faceBox(String word,int number)throws Exception{
  String text=new String(java.nio.file.Files.readAllBytes(new File(kmlFile().getParentFile(),"15c-portrait.face").toPath()),"UTF-8");
  java.util.regex.Matcher size=java.util.regex.Pattern.compile("(?m)^size\\s+(\\d+)\\s+(\\d+)").matcher(text),
   key=java.util.regex.Pattern.compile("(?m)^"+word+"\\s+"+number+"\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)").matcher(text);
  check(size.find()&&key.find(),word+" "+number+" in the portrait face");
  double w=Double.parseDouble(size.group(1)),h=Double.parseDouble(size.group(2)),k=Math.min(bitmap().getWidth()/w,bitmap().getHeight()/h);
  return new double[]{(bitmap().getWidth()-w*k)/2+Double.parseDouble(key.group(1))*k,(bitmap().getHeight()-h*k)/2+Double.parseDouble(key.group(2))*k,
   Double.parseDouble(key.group(3))*k,Double.parseDouble(key.group(4))*k};
 }
 float num(String name)throws Exception{float[] v={0};ui(()->v[0]=((Number)field(view(),name)).floatValue());return v[0];}
 void set(String name,Object value)throws Exception{ui(()->{java.lang.reflect.Field f=view().getClass().getDeclaredField(name);f.setAccessible(true);f.set(view(),value);view().invalidate();});}
 float[] key(char host)throws Exception{return buttonPoint(hostButton(String.valueOf(host)));}

 void reset(float startZoom)throws Exception{
  ui(()->{call("showPage",new Class[]{int.class},0);if(drawer().shown())drawer().close();});
  Thread.sleep(350);
  set("zoom",1f);set("detailZoom",1f);Thread.sleep(80);
  /* ENTER ends digit entry, so the next digit shows alone. It also keeps the
     double-tap and typing windows of the last trace out of this one. */
  touch(enter[0],enter[1],120);Thread.sleep(550);
  if(startZoom>1){ /* zoomed about key 5, which stays where it is on screen */
   int[] l=screen();float[] p={five[0]-l[0],five[1]-l[1]};
   float x=p[0]-(p[0]-num("fitLeft"))*startZoom,y=p[1]-(p[1]-num("fitTop"))*startZoom;
   /* Together: a draw at the fit zoom between them would reset the pan. */
   ui(()->{for(String[] name:new String[][]{{"zoom"},{"detailZoom"},{"panX"},{"panY"}}){java.lang.reflect.Field f=view().getClass().getDeclaredField(name[0]);f.setAccessible(true);
    f.set(view(),name[0].equals("panX")?x:name[0].equals("panY")?y:startZoom);}view().invalidate();});
   Thread.sleep(1500);   /* the face is painted again at the zoom */
  }
  zoomStart=startZoom;
 }
 /** Each event is posted to the main thread for its time and dispatched to the
  *  activity, as the window would: injection waits for the app, and on a slow
  *  emulator stretches a 150 ms trace to most of a second. The screen is read
  *  right after each event. */
 Seen run(Finger... fingers)throws Exception{
  Seen seen=new Seen();int end=0;for(Finger f:fingers)end=Math.max(end,f.t1);
  float startPan=num("panX")+num("panY");
  long base=SystemClock.uptimeMillis()+100;ArrayList<Finger> down=new ArrayList<>();ArrayList<Integer> ids=new ArrayList<>();
  long downTime=0;Handler main=new Handler(Looper.getMainLooper());Throwable[] error={null};
  TreeSet<Integer> times=new TreeSet<>();for(Finger f:fingers){times.add(f.t0);times.add(f.t1);for(int t=f.t0+16;t<f.t1;t+=16)times.add(t);}
  for(int t:times){
   if(!down.isEmpty())post(main,base,t,event(downTime,base+t,MotionEvent.ACTION_MOVE,-1,down,ids,t),seen,fingers,startPan,error);
   for(Finger f:fingers)if(f.t0==t){
    if(down.isEmpty())downTime=base+t;
    int id=0;while(ids.contains(id))id++;down.add(f);ids.add(id);
    post(main,base,t,event(downTime,base+t,down.size()==1?MotionEvent.ACTION_DOWN:MotionEvent.ACTION_POINTER_DOWN,down.size()-1,down,ids,t),seen,fingers,startPan,error);
   }
   for(Finger f:fingers)if(f.t1==t){
    int i=down.indexOf(f);
    post(main,base,t,event(downTime,base+t,down.size()==1?MotionEvent.ACTION_UP:MotionEvent.ACTION_POINTER_UP,i,down,ids,t),seen,fingers,startPan,error);
    down.remove(i);ids.remove(i);
   }
  }
  long wait=base+end+600-SystemClock.uptimeMillis();if(wait>0)Thread.sleep(wait);
  final int last=end;ui(()->look(seen,fingers,last,startPan));
  if(error[0]!=null)throw new AssertionError(error[0]);
  seen.page=page();seen.shown=shown();
  return seen;
 }
 void post(Handler main,long base,int t,MotionEvent event,Seen seen,Finger[] fingers,float startPan,Throwable[] error){
  main.postAtTime(()->{try{activity.dispatchTouchEvent(event);event.recycle();look(seen,fingers,t,startPan);}catch(Throwable x){error[0]=x;}},base+t);
 }
 MotionEvent event(long downTime,long when,int action,int index,List<Finger> down,List<Integer> ids,int t){
  int n=down.size();
  MotionEvent.PointerProperties[] props=new MotionEvent.PointerProperties[n];MotionEvent.PointerCoords[] coords=new MotionEvent.PointerCoords[n];
  for(int i=0;i<n;i++){Finger f=down.get(i);float k=Math.min(1f,(t-f.t0)/(float)Math.max(1,f.move));
   props[i]=new MotionEvent.PointerProperties();props[i].id=ids.get(i);props[i].toolType=MotionEvent.TOOL_TYPE_FINGER;
   coords[i]=new MotionEvent.PointerCoords();coords[i].x=f.x+f.dx*density*k;coords[i].y=f.y+f.dy*density*k;coords[i].pressure=1;coords[i].size=1;}
  if(action==MotionEvent.ACTION_POINTER_DOWN||action==MotionEvent.ACTION_POINTER_UP)action|=index<<MotionEvent.ACTION_POINTER_INDEX_SHIFT;
  return MotionEvent.obtain(downTime,when,action,n,props,coords,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0);
 }
 /** The farthest any finger has travelled at time t, in dp. */
 static float travel(Finger[] fingers,int t){float most=0;for(Finger f:fingers){float k=Math.max(0,Math.min(1f,(t-f.t0)/(float)Math.max(1,f.move)));most=Math.max(most,(float)Math.hypot(f.dx*k,f.dy*k));}return most;}
 /** On the UI thread: what the screen shows now. */
 void look(Seen s,Finger[] fingers,int t,float startPan)throws Exception{
  View v=view();float shift=Math.abs(v.getTranslationX())/density,zoom=(float)field(v,"zoom");
  if(shift>s.shift)s.shift=shift;
  if(shift>0.5f&&s.shiftAt<0)s.shiftAt=travel(fingers,t);
  if(drawer().shown()){s.drawer=true;if(s.drawerAt<0)s.drawerAt=travel(fingers,t);}
  if(Math.abs(zoom-zoomStart)>0.001f&&s.zoomAt<0){s.zoomAt=travel(fingers,t);s.firstZoom=zoom;}
  if(Math.abs(zoom-zoomStart)>Math.abs(s.zoom-zoomStart)||s.zoomAt<0)s.zoom=zoom;
  if(zoomStart>1&&Math.abs(zoom-zoomStart)<0.001f)s.pan=Math.max(s.pan,Math.abs((float)field(v,"panX")+(float)field(v,"panY")-startPan)/density);
 }
 void result(String group,String name,boolean ok,String detail){
  traces++;if(!ok){failures++;failed.append("  ").append(group).append(' ').append(name).append(": ").append(detail).append('\n');}
  String line="TRACE|"+group+"|"+name+"|"+(ok?"ok":"FAIL")+"|"+detail;log(line);android.util.Log.i("GestureTrace",line);
 }
 static String at(float v){return v<0?"-":String.valueOf(Math.round(v));}
 /** A trace that is typing: these digits, nothing moved, no zoom, no pan, no page, no drawer. */
 void typed(String group,String name,String digits,float startZoom,Finger... fingers)throws Exception{
  if(!wanted(group))return;
  reset(startZoom);String before=shown();
  Seen s=run(fingers);
  boolean ok=digits.equals(s.shown)&&s.shift<0.5f&&!s.drawer&&s.zoomAt<0&&s.pan<0.5f&&s.page==0;
  result(group,name,ok,"typed="+s.shown+" want="+digits+" before="+before+" moved="+Math.round(s.shift)+"dp@"+at(s.shiftAt)+" drawer@"+at(s.drawerAt)
   +" zoom="+String.format(Locale.ROOT,"%.2f",s.zoom)+"@"+at(s.zoomAt)+" pan="+Math.round(s.pan)+" page="+s.page);
 }
 Seen gesture(float startZoom,Finger... fingers)throws Exception{reset(startZoom);return run(fingers);}
 void swipes(String name,Finger finger)throws Exception{
  if(!wanted("swipe"))return;
  Seen s=gesture(1,finger);boolean nothingTyped=s.shown.indexOf('.')>=0;
  result("swipe",name,s.page!=0&&nothingTyped&&s.shiftAt>=0,"page="+s.page+" moved@"+at(s.shiftAt)+" shown="+s.shown);
 }
 void zooms(String name,float startZoom,boolean in,Finger... fingers)throws Exception{
  if(!wanted("zoom"))return;
  Seen s=gesture(startZoom,fingers);float zoom=num("zoom");
  boolean smooth=Math.abs(s.firstZoom-startZoom)<=0.12f*startZoom;
  result("zoom",name,(in?zoom>=1.5f*startZoom:zoom<=0.65f*startZoom)&&smooth&&s.page==0&&s.shift<0.5f,
   String.format(Locale.ROOT,"zoom=%.2f first=%.2f@%s page=%d",zoom,s.firstZoom,at(s.zoomAt),s.page));
 }

 void traces()throws Exception{
  float[] drifts={5,10,15,20,30};
  for(float d:drifts){
   String g="sloppy-tap-"+(int)d;
   float[][] ways={{d,0},{-d,0},{0,d},{d*.87f,-d*.5f}};String[] names={"right","left","down","up-right"};
   for(int ms:new int[]{70,170})for(int i=0;i<ways.length;i++)
    typed(g,names[i]+"-"+ms+"ms","5",1,new Finger(five,ways[i][0],ways[i][1],0,ms));
   typed("near-miss-"+(int)d,"display-left",lastEntry(),1,new Finger(display,-d,0,0,120));
   /* The same key twice, and a neighbor, the second press wandering. */
   for(int way:new int[]{1,-1}){
    String dir=way>0?"down":"up";
    typed("double-press-"+(int)d,"same-"+dir,"55",1,new Finger(five,0,0,0,70),new Finger(five,0,way*d,150,260));
    typed("double-press-"+(int)d,"same-slow-"+dir,"55",1,new Finger(five,0,0,0,70),new Finger(five,0,way*d,150,400));
    typed("double-press-"+(int)d,"neighbor-"+dir,"45",1,new Finger(four,0,0,0,70),new Finger(five,0,way*d,130,230));
   }
   /* Two thumbs: the second lands before the first lifts, both drifting. */
   float[][] pairs={{-d,0,d,0},{d,0,-d,0},{0,-d,0,d},{-d*.7f,-d*.7f,d*.7f,d*.7f}};String[] how={"apart","together","vertical","diagonal"};
   for(int lag:new int[]{5,50})for(int i=0;i<pairs.length;i++){
    float[] p=pairs[i];
    typed("two-thumbs-"+(int)d,how[i]+"-lag"+lag,"46",1,new Finger(four,p[0],p[1],0,150),new Finger(six,p[2],p[3],lag,200));
   }
  }
  for(float d:new float[]{5,15,30}){
   /* From 24 dp to the right the menu follows: a slide of 30 dp is a swipe now. */
   if(d<30){
    typed("edge-strip-"+(int)d,"right-quick",lastEntry(),1,new Finger(edgeKey,d,0,0,90));
    typed("edge-strip-"+(int)d,"right-slow",lastEntry(),1,new Finger(edgeKey,d,0,0,180));
   }
   typed("zoomed-tap-"+(int)d,"right","5",2,new Finger(five,d,0,0,120));
   typed("zoomed-tap-"+(int)d,"diagonal","5",2,new Finger(five,-d*.7f,d*.7f,0,200));
  }
  /* A second key tapped, or both lifted, sooner than the tap timeout. */
  /* On the 15C two digits reach the calculator in press order even when
     the second finger lifts first. Only ON forms a chord. */
  typed("two-thumbs-quick","tapped-inside-first","46",1,new Finger(four,0,0,0,250),new Finger(six,0,0,40,100));
  typed("two-thumbs-quick","both-lift-early","46",1,new Finger(four,0,0,0,60),new Finger(six,0,0,30,90));
  typed("two-thumbs-quick","second-lifts-last","46",1,new Finger(four,8,4,0,90),new Finger(six,-8,4,50,130));
  typed("two-thumbs-quick","then-another","465",1,new Finger(four,0,0,0,70),new Finger(six,0,0,30,90),new Finger(five,0,0,400,500));
  typed("long-press","hold-700ms","5",1,new Finger(five,4,3,0,700));

  float[] from={face[0],face[1]};
  swipes("key-left-200dp-200ms",new Finger(six,-200,0,0,200));
  swipes("key-flick-100dp-90ms",new Finger(six,-100,0,0,90));
  swipes("key-slow-200dp-500ms",new Finger(six,-200,0,0,500));
  swipes("key-diagonal-20deg",new Finger(six,-180,65,0,220));
  swipes("key-very-slow-150dp-1000ms",new Finger(six,-150,0,0,1000));
  swipes("display-left",new Finger(display,-160,0,0,250));
  swipes("display-slow-800ms",new Finger(display,-160,10,0,800));
  /* Right after a key the distance is 48 dp; a deliberate swipe still turns. */
  if(wanted("swipe")){Seen t=gesture(1,new Finger(five,0,0,0,70),new Finger(six,-200,0,200,450));
   result("swipe","right-after-typing",t.page!=0&&"5".equals(t.shown),"page="+t.page+" moved@"+at(t.shiftAt)+" shown="+t.shown);}
  Seen s=gesture(1,new Finger(new float[]{3*density,five[1]},220,8,0,250));
  result("swipe","edge-opens-drawer",s.drawer&&drawerOpen(),"drawer@"+at(s.drawerAt)+" open="+drawerOpen());
  s=gesture(1,new Finger(edgeKey,200,0,0,250));
  result("swipe","edge-strip-opens-drawer",s.drawer&&drawerOpen(),"drawer@"+at(s.drawerAt)+" open="+drawerOpen());

  zooms("double-tap-slide-down",1,true,new Finger(from,0,0,0,70),new Finger(from,0,200,150,550));
  zooms("double-tap-slide-on-key",1,true,new Finger(five,0,0,0,70),new Finger(five,0,170,150,500));
  zooms("double-tap-slide-slow",1,true,new Finger(from,0,0,0,70),new Finger(from,0,200,150,1350));
  zooms("double-tap-slide-up-zooms-out",3,false,new Finger(from,0,0,0,70),new Finger(from,0,-220,150,550));
  float cx=face[0],cy=face[1];
  zooms("pinch-out-display",1,true,pinch(display,120,320,0,400));
  zooms("pinch-out-keys",1,true,pinch(new float[]{cx,cy},130,330,0,350));
  zooms("pinch-out-keys-quick",1,true,pinch(new float[]{cx,cy},130,330,30,160));
  zooms("pinch-in",3,false,pinch(new float[]{cx,cy},320,100,0,400));
  zooms("pinch-one-thumb-still",1,true,new Finger(new float[]{cx-60*density,cy},0,0,0,450),new Finger(new float[]{cx-20*density,cy},220,0,40,450,380));
  s=gesture(2,new Finger(five,90,70,0,300));
  result("zoom","drag-pans-when-zoomed",s.zoomAt<0&&s.pan>20&&s.page==0&&s.shown.indexOf('.')>=0,"shown="+s.shown+" pan="+Math.round(s.pan)+" zoomAt="+at(s.zoomAt)+" page="+s.page+" pan-x="+Math.round(num("panX")));

  /* Zoom turned off in the menu: no gesture may take a key away. */
  ui(()->activity.getPreferences(0).edit().putBoolean(MainActivity.DISABLE_PINCH_ZOOM,true).commit());
  typed("zoom-off","two-thumbs-pinch","46",1,new Finger(four,-60,0,0,250),new Finger(six,60,0,10,300));
  typed("zoom-off","double-press-slide","55",1,new Finger(five,0,0,0,70),new Finger(five,0,120,150,450));
  ui(()->activity.getPreferences(0).edit().putBoolean(MainActivity.DISABLE_PINCH_ZOOM,false).commit());
 }
 /* The side menu (run with -e suite drawer). These touches go through
  * Android's input pipeline, so under gesture navigation the system's Back
  * swipe takes part as it does for a finger. */
 /** A touch at (x,y) dp that rests, then follows the points (dx,dy,ms) dp. */
 void stroke(float x,float y,int rest,float[]... path)throws Exception{
  long down=SystemClock.uptimeMillis(),when=down;float px=x,py=y;
  inject(down,down,MotionEvent.ACTION_DOWN,x,y);
  when+=Math.max(rest,16);
  for(float[] leg:path){
   int steps=Math.max(1,Math.round(leg[2]/16));
   for(int i=1;i<=steps;i++){until(when);inject(down,when,MotionEvent.ACTION_MOVE,px+(x+leg[0]-px)*i/steps,py+(y+leg[1]-py)*i/steps);when+=16;}
   px=x+leg[0];py=y+leg[1];
  }
  until(when);inject(down,when,MotionEvent.ACTION_UP,px,py);
 }
 static float[] leg(float dx,float dy,int ms){return new float[]{dx,dy,ms};}
 static void until(long when)throws Exception{long wait=when-SystemClock.uptimeMillis();if(wait>0)Thread.sleep(wait);}
 void inject(long down,long when,int action,float x,float y){
  /* Event times are the planned ones, so a slow emulator delays delivery without slowing the finger. */
  MotionEvent e=MotionEvent.obtain(down,when,action,x*density,y*density,0);e.setSource(InputDevice.SOURCE_TOUCHSCREEN);
  getUiAutomation().injectInputEvent(e,false);e.recycle();
 }
 /** A still tap at x=40 dp on a first-column key, repeated: the key must never be lost.
  *  The display is read before the tap too, so a failure shows whether the prepared state or the tap was wrong. */
 void lostTap(String label,boolean afterRest,float[] key,int ms,String want,int times,float h)throws Exception{
  int lost=0,badPrep=0;String first="";
  for(int i=0;i<times;i++){
   if(afterRest){stroke(12,h*.9f,400,leg(200,0,250));Thread.sleep(900);fresh();}
   else{touch(enter[0],enter[1],100);Thread.sleep(450);touch(five[0],five[1],90);Thread.sleep(500);}
   String before=shown();boolean prep=before.equals("5");if(!prep)badPrep++;
   stroke(40,key[1]/density,0,leg(0,0,ms));Thread.sleep(500);
   String after=shown();
   if(!after.equals(want)){lost++;if(first.isEmpty())first="try "+i+": before "+before+", after "+after;}
  }
  traces++;result("lost",label,lost==0,lost+" of "+times+" lost, "+badPrep+" with the wrong display before the tap"+(first.isEmpty()?"":" ("+first+")"));
 }
 void lostKeys()throws Exception{
  float h=activity.getResources().getDisplayMetrics().heightPixels/density;
  /* The 15C's first column holds no digit; its keys there are CHS, ENTER and the function keys. */
  float[] chs=buttonPoint(16);
  log("CHS at "+Math.round(chs[0]/density)+","+Math.round(chs[1]/density)+" dp");
  lostTap("chs-70ms-alone",false,chs,70,"-5",50,h);
  lostTap("chs-70ms-after-rest",true,chs,70,"-5",50,h);
  for(int ms:new int[]{40,70,100}){
   if(ms!=70){lostTap("chs-"+ms+"ms",false,chs,ms,"-5",20,h);}
   lostTap("enter-"+ms+"ms",false,enterKey(),ms,"5.0000",20,h);
  }
 }
 float[] enterKey(){return enter;}
 /** Back on the calculator, with the menu closed and 5 typed some time ago. */
 void fresh()throws Exception{
  boolean[] front={false};ui(()->front[0]=activity.hasWindowFocus());
  if(!front[0]){
   /* Back from the calculator may have finished it: take the new one. */
   ActivityMonitor again=addMonitor(MainActivity.class.getName(),null,false);
   getTargetContext().startActivity(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
   activity=(MainActivity)again.waitForActivityWithTimeout(60000);removeMonitor(again);check(activity!=null,"the calculator came back");
   ready();Thread.sleep(4000);ensureFocus("again");
  }
  reset(1);touch(five[0],five[1],90);Thread.sleep(700);
 }
 float insetDp,bandTop,bandBottom;
 /* Touch to press. The pressed look is read from the face bitmap, the press
    (the haptic click and the key sent to the simulator, made in one call) from
    the time the calculator makes it. */
 java.lang.reflect.Field commitField;
 long commitAt()throws Exception{if(commitField==null){commitField=view().getClass().getDeclaredField("keyCommitAt");commitField.setAccessible(true);}return commitField.getLong(view());}
 int[] lookSpot(float[] at)throws Exception{
  Bitmap b=bitmap();RectF[] dst={null};int[] loc=screen();ui(()->dst[0]=new RectF((RectF)field(view(),"dst")));
  return new int[]{Math.round((at[0]-loc[0]-dst[0].left)*b.getWidth()/dst[0].width()),Math.round((at[1]-loc[1]-dst[0].top)*b.getHeight()/dst[0].height())};
 }
 int[] lookAt(int[] spot)throws Exception{
  Bitmap b=bitmap();int[] grid=new int[25];int k=0;
  for(int i=-2;i<=2;i++)for(int j=-2;j<=2;j++)grid[k++]=b.getPixel(Math.max(0,Math.min(b.getWidth()-1,spot[0]+i*12)),Math.max(0,Math.min(b.getHeight()-1,spot[1]+j*8)));
  return grid;
 }
 static boolean differs(int[] a,int[] b){int n=0;for(int i=0;i<a.length;i++){int p=a[i],q=b[i];
  if(Math.abs(((p>>16)&255)-((q>>16)&255))+Math.abs(((p>>8)&255)-((q>>8)&255))+Math.abs((p&255)-(q&255))>60)n++;}return n>=3;}
 /** Touch at the point, lift after hold ms; the times the key looked pressed and was pressed, from the touch. */
 /** When the activity was handed the last first-finger touch (the window's callback is wrapped to say). */
 volatile long arrived;
 /** Touch at a point, lift after hold ms; from the touch reaching the app, the times the key (centred at look) showed pressed and was pressed. */
 long[] pressTimes(String name,float[] at,float[] key,int hold)throws Exception{
  touch(enter[0],enter[1],100);Thread.sleep(600);
  int[] spot=lookSpot(key);int[] before=lookAt(spot);long was=commitAt();
  long down=SystemClock.uptimeMillis()+30;long look=-1,press=-1;arrived=0;
  /* The lift is sent from its own thread, on time, while this one watches. */
  Thread lift=new Thread(()->{try{until(down+hold);inject(down,down+hold,MotionEvent.ACTION_UP,at[0]/density,at[1]/density);}catch(Exception ignored){}});
  until(down);inject(down,down,MotionEvent.ACTION_DOWN,at[0]/density,at[1]/density);lift.start();
  long end=SystemClock.uptimeMillis()+hold+1500;
  while(SystemClock.uptimeMillis()<end&&(press<0||look<0)){
   long now=SystemClock.uptimeMillis(),in=arrived;
   if(in==0)continue;
   if(look<0&&differs(before,lookAt(spot)))look=now-in;
   if(press<0&&commitAt()!=was)press=commitAt()-in;
  }
  lift.join();
  traces++;log("LATENCY|"+name+"|hold "+hold+" ms|look "+look+"|press "+press);
  return new long[]{look,press};
 }
 /** One finger (id) down at a point from down ms to up ms after the start. */
 static final class Tap{final float[] at;final int id;final long down,up;Tap(float[] at,int id,long down,long up){this.at=at;this.id=id;this.down=down;this.up=up;}}
 /** Plays the taps as one touch (or two fingers), at their times. */
 void play(Tap... taps)throws Exception{
  ArrayList<long[]> events=new ArrayList<>();
  for(int i=0;i<taps.length;i++){events.add(new long[]{taps[i].down,0,i});events.add(new long[]{taps[i].up,1,i});}
  events.sort((x,y)->x[0]!=y[0]?Long.compare(x[0],y[0]):Long.compare(x[1],y[1]));
  long start=SystemClock.uptimeMillis()+50,first=-1;ArrayList<Integer> active=new ArrayList<>();
  for(long[] ev:events){
   Tap t=taps[(int)ev[2]];until(start+ev[0]);
   if(ev[1]==0)active.add((int)ev[2]);
   int index=active.indexOf((int)ev[2]),n=active.size();
   MotionEvent.PointerProperties[] props=new MotionEvent.PointerProperties[n];MotionEvent.PointerCoords[] coords=new MotionEvent.PointerCoords[n];
   for(int k=0;k<n;k++){props[k]=new MotionEvent.PointerProperties();props[k].id=taps[active.get(k)].id;props[k].toolType=MotionEvent.TOOL_TYPE_FINGER;
    coords[k]=new MotionEvent.PointerCoords();coords[k].x=taps[active.get(k)].at[0];coords[k].y=taps[active.get(k)].at[1];coords[k].pressure=1;coords[k].size=1;}
   int action=n==1?(ev[1]==0?MotionEvent.ACTION_DOWN:MotionEvent.ACTION_UP):((ev[1]==0?MotionEvent.ACTION_POINTER_DOWN:MotionEvent.ACTION_POINTER_UP)|(index<<MotionEvent.ACTION_POINTER_INDEX_SHIFT));
   if(first<0)first=start+ev[0];
   MotionEvent e=MotionEvent.obtain(first,start+ev[0],action,n,props,coords,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0);
   getUiAutomation().injectInputEvent(e,false);e.recycle();
   if(ev[1]==1)active.remove((Integer)(int)ev[2]);
  }
  Thread.sleep(500);
 }
 void order(String name,String want,Tap... taps)throws Exception{
  reset(1);Thread.sleep(300);String before=shown();play(taps);Thread.sleep(400);
  String now=shown();if(!want.equals(now))log("before "+before+" after "+now);result("order",name,want.equals(now),"shows "+now+", wanted "+want);
 }
 void latencyTraces()throws Exception{
  float[] first=buttonPoint(16),third=five;   /* CHS and 5 */
  log("first-column key (CHS) at "+Math.round(first[0]/density)+","+Math.round(first[1]/density)+" dp, third-column key (5) at "+Math.round(third[0]/density)+","+Math.round(third[1]/density)+" dp");
  Window.Callback original=activity.getWindow().getCallback();
  Window.Callback wrapped=(Window.Callback)java.lang.reflect.Proxy.newProxyInstance(Window.Callback.class.getClassLoader(),new Class<?>[]{Window.Callback.class},(proxy,method,args)->{
   if(method.getName().equals("dispatchTouchEvent")&&((MotionEvent)args[0]).getActionMasked()==MotionEvent.ACTION_DOWN)arrived=SystemClock.uptimeMillis();
   try{return method.invoke(original,args);}catch(java.lang.reflect.InvocationTargetException e){throw e.getCause();}});
  ui(()->activity.getWindow().setCallback(wrapped));
  float[][] spots={{28*density,first[1]},{first[0],first[1]},{76*density,first[1]},third};
  float[][] keys={first,first,first,third};
  String[] names={"column 1, left part (28 dp)","column 1, centre (52 dp)","column 1, right part (76 dp)","column 3, centre"};
  for(int rep=0;rep<10;rep++)for(int i=0;i<spots.length;i++)for(int hold:new int[]{40,300})
   pressTimes(names[i],spots[i],keys[i],hold);
  ui(()->activity.getWindow().setCallback(original));
  /* Alternating columns, fast; and two fingers. ENTER and CHS are in column 1. */
  float[] eight=key('8'),three=key('3'),plus=buttonPoint(40),minus=buttonPoint(30),chs=buttonPoint(16);
  float[] enterEdge={28*density,enter[1]},enterIn={enter[0],enter[1]};
  for(int hold:new int[]{45,110}){
   float step=hold+90;
   for(float[] e:new float[][]{enterEdge,enterIn}){
    String where=e==enterEdge?"ENTER at 28 dp":"ENTER centre";
    order("alternate-"+hold+"ms-"+where,"5.0000",new Tap(eight,0,0,hold),new Tap(e,0,(long)step,(long)step+hold),new Tap(three,0,(long)(2*step),(long)(2*step)+hold),new Tap(minus,0,(long)(3*step),(long)(3*step)+hold));
    order("alternate-chs-"+hold+"ms-"+where,"-5.0000",new Tap(eight,0,0,hold),new Tap(chs,0,(long)step,(long)step+hold),new Tap(e,0,(long)(2*step),(long)(2*step)+hold),new Tap(three,0,(long)(3*step),(long)(3*step)+hold),new Tap(plus,0,(long)(4*step),(long)(4*step)+hold));
   }
  }
  /* Two fingers: 8 and ENTER together (8 first), then 3 and +; and ENTER first, then 8. */
  order("two-fingers-8-then-ENTER","11.0000",new Tap(eight,0,0,70),new Tap(enterEdge,1,25,100),new Tap(three,0,300,380),new Tap(plus,0,450,530));
  order("two-fingers-ENTER-then-3","11.0000",new Tap(eight,0,0,60),new Tap(enterEdge,0,200,260),new Tap(three,1,280,350),new Tap(plus,0,500,560));
 }
 void stroked(String group,String name,boolean wantOpen,String wantShown,float x,float y,int rest,float[]... path)throws Exception{
  if(!wanted(group))return;
  fresh();stroke(x,y,rest,path);Thread.sleep(900);
  boolean[] is={false,false,false};ui(()->{is[0]=drawer().open();is[1]=drawer().shown();is[2]=activity.hasWindowFocus();});
  String now=shown();boolean ok=is[2]&&(wantOpen?is[0]:!is[1])&&(wantShown==null||wantShown.equals(now));
  /* Under gesture navigation Android keeps the first inset dp of the edge for Back, outside the excluded band. */
  boolean backZone=insetDp>0&&x<insetDp&&(y<bandTop||y>bandBottom);
  result(group,name,ok||backZone,"menu="+(is[0]?"open":is[1]?"partly":"closed")+" app="+(is[2]?"in front":"left")+" shown="+now+" at x="+Math.round(x)+" y="+Math.round(y)
   +(backZone?" [Android's Back zone: "+(ok?"worked":"not judged")+"]":""));
 }
 void drawerTraces()throws Exception{
  android.util.DisplayMetrics m=new android.util.DisplayMetrics();activity.getWindowManager().getDefaultDisplay().getRealMetrics(m);
  float w=m.widthPixels/density,h=m.heightPixels/density;
  android.view.WindowInsets in=activity.getWindow().getDecorView().getRootWindowInsets();
  insetDp=android.os.Build.VERSION.SDK_INT>=29?in.getSystemGestureInsets().left/density:0;
  int[] band=new int[2];ui(()->{android.graphics.Rect r=new android.graphics.Rect();java.util.List<android.graphics.Rect> ex=activity.getWindow().getDecorView().getSystemGestureExclusionRects();
   band[0]=ex.isEmpty()?0:ex.get(0).top;band[1]=ex.isEmpty()?0:ex.get(0).bottom;});
  bandTop=band[0]/density;bandBottom=band[1]/density;
  log("screen "+Math.round(w)+" x "+Math.round(h)+" dp; system gesture inset at the left "+(android.os.Build.VERSION.SDK_INT>=29?Math.round(in.getSystemGestureInsets().left/density):-1)+" dp");
  log("excluded band "+Math.round(bandTop)+" to "+Math.round(bandBottom)+" dp");
  for(int percent:new int[]{12,30,50,65,80,90}){
   float y=h*percent/100;String at="-at-"+percent;
   stroked("open-fast","x2"+at,true,null,2,y,0,leg(200,0,150));
   stroked("open-flick","x2"+at,true,null,2,y,0,leg(60,0,80));
   for(float x:new float[]{36,48}){
    String from="x"+(int)x+at;
    stroked("open-fast",from,true,null,x,y,0,leg(200,0,150));
    stroked("open-flick",from,true,null,x,y,0,leg(60,0,80));
    if(x!=36)continue;
    stroked("open-slow",from,true,null,x,y,0,leg(200,0,900));
    stroked("open-slant",from+"-down",true,null,x,y,0,leg(160,90,250));
    stroked("open-slant",from+"-up",true,null,x,y,0,leg(160,-90,250));
    stroked("open-arc",from,true,null,x,y,0,leg(6,12,60),leg(200,30,250));
   }
  }
  /* A finger that rests off the keys first (a key at 80 ms is a key press: key-rest below). */
  for(int percent:new int[]{12,30,50,65,80,90})stroked("open-rest","x12-at-"+percent,true,null,12,h*percent/100,400,leg(200,0,250));
  /* Sloppy presses of the two keys nearest the edge: the key works, the menu stays. */
  float[] chs=buttonPoint(16);float chsY=chs[1]/density,enterY=enter[1]/density;
  float[][] ways={{0,0},{10,0},{20,0},{30,0},{14,-14},{0,20}};String[] names={"still","right-10","right-20","right-30","up-right-20","down-20"};
  for(int i=0;i<ways.length;i++)for(int ms:new int[]{70,170}){
   stroked("key-chs",names[i]+"-"+ms+"ms",false,i==3?"5":"-5",26,chsY,0,leg(ways[i][0],ways[i][1],ms));   /* 30 dp to the right is a swipe (the menu stays shut: too short) */
   stroked("key-enter",names[i]+"-"+ms+"ms",false,i==3?"5":"5.0000",26,enterY,0,leg(ways[i][0],ways[i][1],ms));
  }
  stroked("key-rest","rest-then-swipe-is-a-press",false,"-5",26,chsY,700,leg(150,0,200));
  /* The same keys further in, where a drag to the right may be the menu: a sloppy press (up to 20 dp) is still a key. */
  for(int i=0;i<ways.length;i++)if(i!=3)for(int ms:new int[]{70,170}){
   stroked("key-chs-in",names[i]+"-"+ms+"ms",false,"-5",40,chsY,0,leg(ways[i][0],ways[i][1],ms));
   stroked("key-enter-in",names[i]+"-"+ms+"ms",false,"5.0000",40,enterY,0,leg(ways[i][0],ways[i][1],ms));
  }
  for(float d:new float[]{10,20,30})for(int ms:new int[]{70,170}){
   stroked("margin","x8-right-"+(int)d+"-"+ms+"ms",false,"5",8,chsY,0,leg(d,0,ms));
   stroked("margin","x16-right-"+(int)d+"-"+ms+"ms",false,"5",16,chsY,0,leg(d,0,ms));
  }
  stroked("margin","vertical-drag",false,"5",2,h*.4f,0,leg(0,200,300));
  stroked("margin","pushed-back",false,"5",2,h*.5f,0,leg(150,0,250),leg(30,0,100));
 }
 /** Two fingers side by side around c, going from one span to another (dp). */
 Finger[] pinch(float[] c,float from,float to,int lag,int ms){
  float[] a={c[0]-from/2*density,c[1]},b={c[0]+from/2*density,c[1]};float each=(to-from)/2;
  return new Finger[]{new Finger(a,-each,0,0,ms+lag),new Finger(b,each,0,lag,ms+lag,ms)};
 }
 /** What the display reads after ENTER and no further key: the last formatted number. */
 String lastEntry()throws Exception{reset(1);return shown();}
 @Override public void onStart(){Bundle result=new Bundle();try{
  /* Not startActivitySync: it too waits for an idle queue. */
  ActivityMonitor started=addMonitor(MainActivity.class.getName(),null,false);
  getTargetContext().startActivity(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
  activity=(MainActivity)started.waitForActivityWithTimeout(120000);check(activity!=null,"the calculator started");ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  getUiAutomation().executeShellCommand("settings put system accelerometer_rotation 0").close();
  getUiAutomation().executeShellCommand("settings put system user_rotation 0").close();Thread.sleep(3000);
  ui(()->activity.getPreferences(0).edit().putBoolean(MainActivity.DISABLE_PINCH_ZOOM,false).commit());
  selectAdaptive("15c");ui(()->call("showPage",new Class[]{int.class},0));waitForIdleSync();Thread.sleep(500);ensureFocus("start");
  density=activity.getResources().getDisplayMetrics().density;
  /* The face is laid out again once selected; read key positions from the settled one. */
  for(int i=0;i<100;i++){
   boolean[] done={false};ui(()->{RectF d=(RectF)field(view(),"dst");done[0]=d.height()>d.width()&&d.width()==bitmap().getWidth();view().invalidate();});
   if(done[0]&&i>=30)break;Thread.sleep(100);
  }
  one=key('1');four=key('4');five=key('5');six=key('6');
  enter=buttonPoint(hostButton("Return"));
  int[] l=screen();float[] box=new float[4];ui(()->{RectF dst=(RectF)field(view(),"dst");box[0]=dst.left;box[1]=dst.top;box[2]=dst.width();box[3]=dst.height();});
  display=new float[]{l[0]+box[0]+box[2]/2,l[1]+box[1]+box[3]*0.13f};
  face=new float[]{l[0]+box[0]+box[2]/2,key('8')[1]};
  /* Just left of the CHS key, inside the 24 dp where the drawer's edge swipe starts. */
  edgeKey=new float[]{18*density,key('7')[1]};
  log(String.format(Locale.ROOT,"density %.3f, slop %d px, face %d dp wide, keys 4-5 %.0f dp apart",density,
   ViewConfiguration.get(activity).getScaledTouchSlop(),Math.round(box[2]/density),(five[0]-four[0])/density));
  android.util.Log.i("GestureTrace","keys 4-5 "+(five[0]-four[0])/density+" dp, face "+box[2]+" x "+box[3]);
  /* On (key 41), and the arrow (35) to clear a new calculator's Pr Error. */
  float[] on=buttonPoint(41);touch(on[0],on[1],120);Thread.sleep(1500);
  float[] back=buttonPoint(35);touch(back[0],back[1],120);Thread.sleep(700);
  android.util.Log.i("GestureTrace","switched on: "+shown());
  reset(1);touch(five[0],five[1],90);Thread.sleep(400);check(shown().equals("5"),"a plain tap types 5: "+shown());
  if(suite.equals("lost"))lostKeys();else if(suite.equals("latency"))latencyTraces();else if(suite.equals("drawer"))drawerTraces();else traces();
  shot("gestures-end");
  log(traces+" traces, "+failures+" failed");
  result.putString("stream",log+(failures==0?"ALL GESTURE CHECKS PASS\n":"GESTURE CHECKS FAILED\n"+failed));finish(failures==0?Activity.RESULT_OK:Activity.RESULT_CANCELED,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));try{shot("FAIL-gestures");}catch(Throwable ignored){}result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
