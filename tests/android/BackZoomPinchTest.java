/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.graphics.*;
import android.os.*;
import android.view.*;
import java.io.*;
import java.util.*;

/** 0.16: the back faceplate as vector art. The back
 *  page fits; a real two-finger pinch zooms; once the gesture settles the
 *  visible part is painted again at the zoom (BackZoomView.renderDetail),
 *  measurably sharper than the scaled fitted paint shown before; a pan
 *  re-sharpens the new part; and at fit a swipe returns to the calculator. */
public final class BackZoomPinchTest extends Android014Test {
 View zoom()throws Exception{View[] z={null};ui(()->{ViewGroup host=(ViewGroup)field(activity,"backView");z[0]=host.getChildAt(0);});return z[0];}
 float f(View z,String name)throws Exception{float[] v={0};ui(()->v[0]=(float)field(z,name));return v[0];}
 Bitmap bmp(View z,String name)throws Exception{Bitmap[] b={null};ui(()->b[0]=(Bitmap)field(z,name));return b[0];}
 /** Share of horizontally or vertically adjacent pixel pairs whose luminance
  *  differs by more than half the range: crisp lines give many, a scaled
  *  bitmap's blurred edges few. */
 static double sharpness(Bitmap b){
  int w=b.getWidth(),h=b.getHeight();int[] p=new int[w*h];b.getPixels(p,0,w,0,0,w,h);int n=0,steps=0;
  for(int y=0;y<h-1;y+=2)for(int x=0;x<w-1;x+=2){double a=l(p[y*w+x]);n+=2;if(Math.abs(a-l(p[y*w+x+1]))>0.5)steps++;if(Math.abs(a-l(p[(y+1)*w+x]))>0.5)steps++;}
  return n==0?0:steps/(double)n;
 }
 static double l(int c){return (0.2126*Color.red(c)+0.7152*Color.green(c)+0.0722*Color.blue(c))/255.0;}
 /** What the view shows of z on screen. */
 Bitmap screen(View z)throws Exception{Thread.sleep(150);int[] r=new int[4];ui(()->{int[] l=new int[2];z.getLocationOnScreen(l);r[0]=l[0];r[1]=l[1];r[2]=z.getWidth();r[3]=z.getHeight();});
  Bitmap s=getUiAutomation().takeScreenshot();check(s!=null,"screenshot");Bitmap c=Bitmap.createBitmap(s,r[0],r[1],Math.min(r[2],s.getWidth()-r[0]),Math.min(r[3],s.getHeight()-r[1]));s.recycle();return c;}
 /** The view's drawing before the settle: the fitted paint scaled to the zoom
  *  (BackZoomView.onDraw's fallback path), rendered here. */
 Bitmap scaledFit(View z)throws Exception{Bitmap[] out={null};ui(()->{
  float scale=(float)field(z,"scale"),sourceScale=(float)field(z,"sourceScale"),posX=(float)field(z,"posX"),posY=(float)field(z,"posY");Bitmap src=(Bitmap)field(z,"source");
  Bitmap b=Bitmap.createBitmap(z.getWidth(),z.getHeight(),Bitmap.Config.ARGB_8888);Canvas c=new Canvas(b);c.drawColor(Color.rgb(30,30,30));
  c.translate(posX,posY);c.scale(scale/sourceScale,scale/sourceScale);c.drawBitmap(src,0,0,new Paint(Paint.FILTER_BITMAP_FLAG));out[0]=b;});return out[0];}
 void pinch(View z,float from,float to)throws Exception{
  int[] l=new int[2];ui(()->z.getLocationOnScreen(l));float cx=l[0]+z.getWidth()/2f,cy=l[1]+z.getHeight()/2f;
  long down=SystemClock.uptimeMillis();
  MotionEvent.PointerProperties[] pp=new MotionEvent.PointerProperties[2];MotionEvent.PointerCoords[] pc=new MotionEvent.PointerCoords[2];
  for(int i=0;i<2;i++){pp[i]=new MotionEvent.PointerProperties();pp[i].id=i;pp[i].toolType=MotionEvent.TOOL_TYPE_FINGER;pc[i]=new MotionEvent.PointerCoords();pc[i].pressure=1;pc[i].size=1;}
  pc[0].x=cx-from/2;pc[0].y=cy;pc[1].x=cx+from/2;pc[1].y=cy;
  sendPointerSync(MotionEvent.obtain(down,down,MotionEvent.ACTION_DOWN,1,pp,pc,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_POINTER_DOWN|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),2,pp,pc,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  for(int s=1;s<=20;s++){float d=from+(to-from)*s/20f;pc[0].x=cx-d/2;pc[1].x=cx+d/2;
   sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_MOVE,2,pp,pc,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));Thread.sleep(12);}
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_POINTER_UP|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),2,pp,pc,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,1,pp,pc,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  Thread.sleep(100);
 }
 void drag(View z,float dx,float dy)throws Exception{int[] l=new int[2];ui(()->z.getLocationOnScreen(l));float x=l[0]+z.getWidth()/2f,y=l[1]+z.getHeight()/2f;swipe(x,y,x+dx,y+dy,15,300);}
 void check(String model)throws Exception{
  startPage0(model);menu(25,"Back label");settle();check(page()==1,model+": back page");
  View z=zoom();float fit=f(z,"minScale");Bitmap src=bmp(z,"source");
  check(f(z,"scale")==fit&&src!=null&&src.getWidth()>100,model+": the back fits ("+(src==null?0:src.getWidth())+" px wide at "+fit+")");
  int pinches=0;while(f(z,"scale")<4*fit&&pinches<4){pinch(z,120,800);pinches++;}
  float zoomed=f(z,"scale");check(zoomed>=4*fit,model+": a pinch zooms to 4x fit or more ("+zoomed/fit+"x)");
  Bitmap blurred=scaledFit(z);Thread.sleep(500);waitForIdleSync();
  Bitmap detail=bmp(z,"detail");
  check(detail!=null&&f(z,"detailScale")==f(z,"scale")&&f(z,"detailX")==f(z,"posX")&&f(z,"detailY")==f(z,"posY"),model+": the visible part painted again at the zoom after the settle");
  Bitmap shown=screen(z);double sharp=sharpness(shown),before=sharpness(blurred);
  check(sharp>before*1.3,String.format(Locale.ROOT,"%s: crisp after the settle (%.4f) vs the scaled fit (%.4f)",model,sharp,before));
  shot("back-"+model+"-zoom-"+Math.round(zoomed/fit)+"x");
  log(String.format(Locale.ROOT,"PASS %s: pinch to %.1fx fit; repainted at the zoom, edge steps %.4f vs %.4f scaled",model,zoomed/fit,sharp,before));
  float px=f(z,"posX"),py=f(z,"posY");drag(z,-250,-180);
  check(f(z,"posX")!=px||f(z,"posY")!=py,model+": the pan moved the label");
  Bitmap blurredPan=scaledFit(z);Thread.sleep(500);waitForIdleSync();
  check(f(z,"detailX")==f(z,"posX")&&f(z,"detailY")==f(z,"posY"),model+": the panned part painted again");
  double sharpPan=sharpness(screen(z)),beforePan=sharpness(blurredPan);
  check(sharpPan>beforePan*1.3,String.format(Locale.ROOT,"%s: crisp after panning (%.4f vs %.4f)",model,sharpPan,beforePan));
  shot("back-"+model+"-panned");
  log(String.format(Locale.ROOT,"PASS %s: pan then settle re-sharpens (%.4f vs %.4f)",model,sharpPan,beforePan));
  for(int i=0;i<6&&f(z,"scale")>fit*1.01f;i++)pinch(z,800,100);
  check(f(z,"scale")<=fit*1.01f,model+": pinched back to fit");
  int[] l=new int[2];ui(()->z.getLocationOnScreen(l));float y=l[1]+z.getHeight()/2f;
  swipe(l[0]+z.getWidth()*0.2f,y,l[0]+z.getWidth()*0.8f,y,12,240);settle();
  check(page()==0,model+": a swipe at fit returns to the calculator (page "+page()+")");
  log("PASS "+model+": back at fit, a swipe returns to the calculator");
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  getUiAutomation().executeShellCommand("settings put system accelerometer_rotation 0").close();
  getUiAutomation().executeShellCommand("settings put system user_rotation 0").close();Thread.sleep(1000);
  for(String m:new String[]{"15c","41cv"})check(m);
  result.putString("stream",log+"ALL BACK ZOOM CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));try{shot("FAIL-back-zoom");}catch(Throwable ignored){}result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
