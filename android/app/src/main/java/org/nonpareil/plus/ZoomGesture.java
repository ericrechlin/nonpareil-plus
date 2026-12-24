/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;
import android.view.MotionEvent;
import android.view.ViewConfiguration;

/** The calculator's two zoom gestures, told apart from typing.
 *  Android's ScaleGestureDetector starts its double-tap-slide after one touch
 *  slop (8 dp) of movement, takes two presses up to 100 dp apart for a double
 *  tap, and starts a pinch after two slops of change in span, so sloppy or
 *  two-thumb typing zoomed. Every distance here is a multiple of the system's
 *  touch slop, and the zoom starts where the gesture is recognized, at the zoom
 *  it had, with no jump.
 *
 *  Double-tap-slide: a short, still tap, then within the system's double-tap
 *  time a second touch within 5 slops (40 dp) of it that slides 6 slops
 *  (48 dp), more than twice as far up or down as sideways. Down zooms in; each
 *  further 80 dp doubles or halves the zoom.
 *
 *  Pinch: the span changes by 8 slops (64 dp) if both fingers went down on
 *  keys, else 6 slops (48 dp), with both fingers moving at least 2 slops each
 *  toward or away from each other; or, with one finger held still, the other
 *  moving 12 slops (96 dp). */
final class ZoomGesture {
 interface Listener {
  /** Whether a key or switch is at these view coordinates. */
  boolean onKey(float x,float y);
  /** A gesture was recognized: it owns the fingers until they all lift. */
  void zoomStarted();
  /** Zoom by this factor, relative to the last call, about (x,y). */
  void zoom(float factor,float x,float y);
 }
 private final Listener listener;
 private final float slop,doubling;
 private final int doubleTapTime=ViewConfiguration.getDoubleTapTimeout();
 ZoomGesture(ViewConfiguration configuration,float density,Listener listener){
  slop=configuration.getScaledTouchSlop();doubling=80*density;this.listener=listener;
 }
 private static final int NONE=0,SLIDE=1,PINCH=2,ENDED=3;
 private int state=NONE;
 /* The last short, still tap, and the touch now down. */
 private boolean tapped,still,secondTap;private float tapX,tapY,downX,downY;private long tapUp;
 private float slid,span;
 /* The two fingers of a possible pinch, as they were when the second landed. */
 private boolean paired;private int a,b;private float ax,ay,bx,by;private boolean bothOnKeys;

 /** A second tap is down that may still become a double-tap-slide. */
 boolean slideCandidate(){return secondTap&&state==NONE;}
 private void pair(MotionEvent e,int skip){
  paired=false;
  if(e.getPointerCount()-(skip<0?0:1)!=2)return;
  int i=skip==0?1:0,j=i+1==skip?i+2:i+1;
  a=e.getPointerId(i);b=e.getPointerId(j);ax=e.getX(i);ay=e.getY(i);bx=e.getX(j);by=e.getY(j);
  bothOnKeys=listener.onKey(ax,ay)&&listener.onKey(bx,by);paired=true;
 }
 void onTouchEvent(MotionEvent e){
  switch(e.getActionMasked()){
   case MotionEvent.ACTION_DOWN:
    state=NONE;paired=false;still=true;downX=e.getX();downY=e.getY();
    secondTap=tapped&&e.getEventTime()-tapUp<=doubleTapTime&&Math.hypot(downX-tapX,downY-tapY)<=5*slop;
    tapped=false;
    break;
   case MotionEvent.ACTION_POINTER_DOWN:
    still=false;secondTap=false;
    if(state==NONE)pair(e,-1);
    break;
   case MotionEvent.ACTION_POINTER_UP:
    if(state==PINCH){
     int id=e.getPointerId(e.getActionIndex());
     if(id==a||id==b)state=ENDED;
    }else if(state==NONE)pair(e,e.getActionIndex());
    break;
   case MotionEvent.ACTION_MOVE:
    if(e.getPointerCount()==1)slide(e);else pinch(e);
    break;
   case MotionEvent.ACTION_UP:
    if(state==NONE&&still&&e.getEventTime()-e.getDownTime()<=doubleTapTime){
     tapped=true;tapUp=e.getEventTime();tapX=downX;tapY=downY;
    }
    state=NONE;secondTap=false;paired=false;
    break;
   case MotionEvent.ACTION_CANCEL:
    state=NONE;secondTap=false;paired=false;tapped=false;
    break;
  }
 }
 private void slide(MotionEvent e){
  float dx=e.getX()-downX,dy=e.getY()-downY;
  if(state==SLIDE){
   listener.zoom((float)Math.pow(2,(dy-slid)/doubling),downX,downY);slid=dy;return;
  }
  if(state!=NONE)return;
  if(Math.hypot(dx,dy)>2*slop)still=false;
  if(!secondTap)return;
  if(Math.abs(dx)>2*slop&&Math.abs(dx)>Math.abs(dy)){secondTap=false;return;}   // going sideways: a swipe
  if(Math.abs(dy)>=6*slop&&Math.abs(dy)>2*Math.abs(dx)){state=SLIDE;slid=dy;listener.zoomStarted();}
 }
 private void pinch(MotionEvent e){
  if(state!=PINCH&&(state!=NONE||!paired))return;
  int i=e.findPointerIndex(a),j=e.findPointerIndex(b);
  if(i<0||j<0)return;
  float now=(float)Math.hypot(e.getX(j)-e.getX(i),e.getY(j)-e.getY(i));
  if(state==PINCH){
   if(span>0&&now>0)listener.zoom(now/span,(e.getX(i)+e.getX(j))/2,(e.getY(i)+e.getY(j))/2);
   span=now;return;
  }
  float start=(float)Math.hypot(bx-ax,by-ay),change=now-start;
  if(start<=0||Math.abs(change)<(bothOnKeys?8:6)*slop)return;
  /* How far each finger went along the line between them, outward positive. */
  float ux=(bx-ax)/start,uy=(by-ay)/start;
  float first=-((e.getX(i)-ax)*ux+(e.getY(i)-ay)*uy),second=(e.getX(j)-bx)*ux+(e.getY(j)-by)*uy;
  boolean both=first*change>0&&second*change>0&&Math.min(Math.abs(first),Math.abs(second))>=2*slop;
  boolean one=Math.hypot(e.getX(i)-ax,e.getY(i)-ay)<2*slop&&second*change>0&&Math.abs(second)>=12*slop
   ||Math.hypot(e.getX(j)-bx,e.getY(j)-by)<2*slop&&first*change>0&&Math.abs(first)>=12*slop;
  if(both||one){state=PINCH;span=now;listener.zoomStarted();}
 }
}
