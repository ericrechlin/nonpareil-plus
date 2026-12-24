/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.graphics.*;
import android.os.*;
import android.view.*;
import android.widget.*;
import java.io.*;

/** Back faceplates on Android. Every model with a back
 *  (drawn by the core; since 0.16 none is a photograph) offers View > Back label
 *  (sentence case, like the rest of the Android menu),
 *  a toggle; models without one do not. A sideways swipe across the display
 *  shows it, and a one-time hint says so. */
public final class BackFaceplateTest extends FinalArtifactTest {
 static final String[] WITH_BACK={"41c","41cv","41cx","10c","11c","12c","15c","16c"};
 static final String[] WITHOUT_BACK={"25","97"};   // The 35 and 65 have vector backs; the 25 and 97 have none
 /** View > Back label in the menu the app builds now: {visible, checked, title}. */
 Object[] item()throws Exception{Object[][] r={null};ui(()->{Menu m=new PopupMenu(activity,view()).getMenu();activity.populateMenu(m,false);activity.prepareMenu(m);MenuItem i=m.findItem(25);r[0]=new Object[]{i.isVisible(),i.isChecked(),String.valueOf(i.getTitle())};});return r[0];}
 int page()throws Exception{int[] p={0};ui(()->p[0]=(int)field(activity,"page"));return p[0];}
 boolean hasBack()throws Exception{boolean[] b={false};ui(()->b[0]=(boolean)field(activity,"hasBack"));return b[0];}
 TextView hint()throws Exception{TextView[] t={null};ui(()->t[0]=activity.backHintView);return t[0];}
 /** The back page's image size, from the zoom view's bitmap. */
 int[] backImage()throws Exception{int[] r={0,0};ui(()->{View host=(View)field(activity,"backView");check(host.getVisibility()==View.VISIBLE,"back page visible");View zoom=((ViewGroup)host).getChildCount()>0?((ViewGroup)host).getChildAt(0):host;Bitmap b=(Bitmap)field(zoom,"source");check(b!=null,"back image");r[0]=b.getWidth();r[1]=b.getHeight();});return r;}
 /** A horizontal swipe across the middle of the calculator's display (no key starts there). */
 void swipe(boolean left)throws Exception{
  float[] p=new float[4];
  ui(()->{int[] r=MainActivity.displayRect(h());RectF dst=(RectF)field(view(),"dst");int[] loc=new int[2];view().getLocationOnScreen(loc);
   float sx=dst.width()/bitmap().getWidth(),sy=dst.height()/bitmap().getHeight();
   float cy=loc[1]+dst.top+(r[1]+r[3]/2f)*sy,x0=loc[0]+dst.left+(r[0]+r[2]*0.15f)*sx,x1=loc[0]+dst.left+(r[0]+r[2]*0.85f)*sx;
   p[0]=left?x1:x0;p[1]=cy;p[2]=left?x0:x1;p[3]=cy;});
  swipeScreen(p[0],p[1],p[2],p[3]);
 }
 void swipeScreen(float x0,float y0,float x1,float y1)throws Exception{
  long down=SystemClock.uptimeMillis();
  sendPointerSync(MotionEvent.obtain(down,down,MotionEvent.ACTION_DOWN,x0,y0,0));
  for(int i=1;i<=10;i++){float t=i/10f;sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_MOVE,x0+(x1-x0)*t,y0+(y1-y0)*t,0));Thread.sleep(15);}
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,x1,y1,0));
  Thread.sleep(400);waitForIdleSync();
 }
 /** Leftward swipe on the back page itself (its own swipe handler), to return. */
 void swipeBack()throws Exception{
  float[] p=new float[4];
  ui(()->{View host=(View)field(activity,"backView");int[] loc=new int[2];host.getLocationOnScreen(loc);float y=loc[1]+host.getHeight()/2f;p[0]=loc[0]+host.getWidth()*0.2f;p[1]=y;p[2]=loc[0]+host.getWidth()*0.8f;p[3]=y;});
  swipeScreen(p[0],p[1],p[2],p[3]);
 }
 /** The screen, scaled to 54x96 RGB samples. */
 int[] screen()throws Exception{Thread.sleep(500);waitForIdleSync();Bitmap b=getUiAutomation().takeScreenshot();check(b!=null,"screenshot");Bitmap small=Bitmap.createScaledBitmap(b,54,96,true);int[] px=new int[54*96];small.getPixels(px,0,54,0,0,54,96);b.recycle();small.recycle();return px;}
 /** Fraction of samples that changed clearly between two screens. */
 static double changed(int[] a,int[] b){int n=0;for(int i=0;i<a.length;i++){int d=Math.abs(Color.red(a[i])-Color.red(b[i]))+Math.abs(Color.green(a[i])-Color.green(b[i]))+Math.abs(Color.blue(a[i])-Color.blue(b[i]));if(d>60)n++;}return n/(double)a.length;}
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  getUiAutomation().executeShellCommand("settings put system accelerometer_rotation 0").close();
  getUiAutomation().executeShellCommand("settings put system user_rotation 0").close();
  // Start from a model without a back and a fresh hint preference.
  ui(()->activity.getPreferences(0).edit().remove(MainActivity.BACK_HINT).commit());
  for(String model:WITHOUT_BACK){
   select(model);Object[] i=item();
   check(!hasBack()&&!(boolean)i[0],model+": no back, so no Back label entry");
   check(hint()==null,model+": no back hint without a back");
   log("PASS "+model+": no back faceplate, no menu entry, no hint");
  }
  boolean first=true;
  for(String model:WITH_BACK){
   select(model);Thread.sleep(300);
   check(hasBack(),model+": has a back");
   Object[] i=item();check((boolean)i[0]&&!(boolean)i[1]&&"Back label".equals(i[2]),model+": View > Back label visible, unchecked: "+i[0]+" "+i[1]+" "+i[2]);
   TextView h=hint();
   if(first){
    check(h!=null&&h.getParent()!=null&&h.getVisibility()==View.VISIBLE,model+": one-time back hint shown");
    check(!h.isClickable()&&!h.isFocusable()&&!h.isLongClickable(),"hint takes no touches");
    check(String.valueOf(h.getText()).contains("Swipe sideways")&&String.valueOf(h.getText()).contains("View \u203a Back label"),"hint text: "+h.getText());
    boolean[] stored={false};ui(()->stored[0]=activity.getPreferences(0).getBoolean(MainActivity.BACK_HINT,false));check(stored[0],"hint remembered");
    shot("hint-"+model);log("PASS "+model+": one-time hint \""+String.valueOf(h.getText()).replace('\n',' ')+"\", takes no touches");
    first=false;
   }else check(h==null,model+": hint shown only once");
   int[] front=screen();
   menu(25,"Back label");
   check(page()==1,model+": Back label shows the back page");
   double diff=changed(front,screen());check(diff>0.3,model+": the screen shows the back, not the front ("+Math.round(diff*100)+"% changed)");
   int[] size=backImage();check(size[0]>100&&size[1]>100,model+": back image "+size[0]+"x"+size[1]);
   Object[] on=item();check((boolean)on[0]&&(boolean)on[1],model+": Back label checked while shown");
   shot("back-"+model);
   menu(25,"Back label");check(page()==0,model+": Back label again returns to the calculator");
   double again=changed(front,screen());check(again<0.15,model+": the front again ("+Math.round(again*100)+"% different)");
   log("PASS "+model+": View > Back label toggles the back ("+size[0]+"x"+size[1]+", "+Math.round(diff*100)+"% of the screen changed) and back");
  }
  // The swipe, on a Voyager back (15C) and an HP-41 one (41CV).
  for(String model:new String[]{"15c","41cv"}){
   select(model);Thread.sleep(300);check(page()==0,model+": calculator page");
   swipe(true);check(page()==1,model+": a leftward swipe across the display shows the back");shot("swipe-"+model);
   swipeBack();check(page()==0,model+": a rightward swipe on the back returns to the calculator");
   log("PASS "+model+": sideways swipe to the back faceplate and back");
  }
  result.putString("stream",log+"ALL BACK FACEPLATE CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));try{shot("FAIL-back");}catch(Throwable ignored){}result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
