/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.test;

import android.os.SystemClock;
import android.view.InputDevice;
import android.view.InputEvent;
import android.view.KeyEvent;
import android.view.MotionEvent;
import com.android.uiautomator.core.Configurator;
import com.android.uiautomator.core.UiObject;
import com.android.uiautomator.core.UiScrollable;
import com.android.uiautomator.core.UiSelector;
import com.android.uiautomator.testrunner.UiAutomatorTestCase;
import java.lang.reflect.Method;
import java.util.regex.Pattern;

/** Opt-in shell acceptance, on an already running HP-41 calculator. */
public final class RolloverInput extends UiAutomatorTestCase {
 private Object manager; private Method inject;
 @Override protected void setUp() throws Exception {
  super.setUp();
  Configurator.getInstance().setWaitForIdleTimeout(200).setWaitForSelectorTimeout(2000);
  Class<?> cls;
  try { cls=Class.forName("android.hardware.input.InputManagerGlobal"); }
  catch(ClassNotFoundException ex){cls=Class.forName("android.hardware.input.InputManager");}
  Method instance=cls.getDeclaredMethod("getInstance");instance.setAccessible(true);
  manager=instance.invoke(null);
  UiObject calculator=new UiObject(new UiSelector().className("android.view.View").focusable(true));
  assertTrue("Calculator view lacks keyboard focus",calculator.exists()&&calculator.isFocused());
  inject=cls.getMethod("injectInputEvent",InputEvent.class,int.class);inject.setAccessible(true);
 }
 private void send(InputEvent e)throws Exception{
  assertTrue("Input injection rejected",(Boolean)inject.invoke(manager,e,2));
 }
 private void key(int code,boolean down,int repeat,long start)throws Exception{
  send(new KeyEvent(start,SystemClock.uptimeMillis(),down?KeyEvent.ACTION_DOWN:KeyEvent.ACTION_UP,
   code,repeat,0,-1,0,0,InputDevice.SOURCE_KEYBOARD));
 }
 private void tap(int code)throws Exception{
  long t=SystemClock.uptimeMillis();key(code,true,0,t);SystemClock.sleep(180);key(code,false,0,t);SystemClock.sleep(400);
 }
 private void clear()throws Exception{tap(KeyEvent.KEYCODE_DEL);tap(KeyEvent.KEYCODE_DEL);tap(KeyEvent.KEYCODE_0);}
 /** X on the page Stack and registers, after ENTER. */
 private void expect(int number)throws Exception{
  tap(KeyEvent.KEYCODE_ENTER);menu("Stack and registers");
  UiObject x=new UiObject(new UiSelector().className("android.widget.TextView").textMatches("X:?"));
  assertTrue("X missing in Stack and registers",x.waitForExists(10000));
  String text=x.getFromParent(new UiSelector().className("android.widget.EditText")).getText().trim();
  System.out.println("ROLLOVER_X="+text);
  assertEquals((double)number,Double.parseDouble(text.replace(" ","")),0.0);
  getUiDevice().pressBack();SystemClock.sleep(700);
  assertFalse("The calculator is not back",x.exists());
 }
 /** An item of the menu: the drawer at the left, one list with section headings. */
 private void menu(String item)throws Exception{
  UiObject button=new UiObject(new UiSelector().description("Menu"));
  assertTrue("Menu button missing",button.waitForExists(5000));button.click();
  UiSelector row=new UiSelector().textMatches("\\s*"+Pattern.quote(item)+"(  .*)?");
  UiObject entry=new UiObject(row);
  UiScrollable list=new UiScrollable(new UiSelector().scrollable(true));
  for(int i=0;i<8&&!entry.waitForExists(1000);i++)list.scrollForward();
  assertTrue("Menu item missing: "+item,entry.exists());entry.click();
 }
 public void testPhysical()throws Exception{
  clear();long t=SystemClock.uptimeMillis();
  try {
   key(KeyEvent.KEYCODE_2,true,0,t);SystemClock.sleep(250);
   key(KeyEvent.KEYCODE_3,true,0,t);SystemClock.sleep(100);
   key(KeyEvent.KEYCODE_3,false,0,t);SystemClock.sleep(100);
   key(KeyEvent.KEYCODE_2,false,0,t);SystemClock.sleep(250);
  } finally {key(KeyEvent.KEYCODE_2,false,0,t);key(KeyEvent.KEYCODE_3,false,0,t);}
  expect(23); // The press of B ended A: both arrive, whichever is let go first.
  clear();t=SystemClock.uptimeMillis();
  try {
   key(KeyEvent.KEYCODE_2,true,0,t);SystemClock.sleep(250);
   key(KeyEvent.KEYCODE_3,true,0,t);SystemClock.sleep(100);
   key(KeyEvent.KEYCODE_9,false,0,t); // unrelated release must not release B
   key(KeyEvent.KEYCODE_2,true,1,t); // host repeat must not relatch A
   key(KeyEvent.KEYCODE_2,false,0,t);SystemClock.sleep(150);
   key(KeyEvent.KEYCODE_3,false,0,t);SystemClock.sleep(250);
  } finally {key(KeyEvent.KEYCODE_2,false,0,t);key(KeyEvent.KEYCODE_3,false,0,t);}
  expect(23);
 }
 public void testLifecycle()throws Exception{
  clear();long t=SystemClock.uptimeMillis();key(KeyEvent.KEYCODE_2,true,0,t);SystemClock.sleep(250);
  getUiDevice().pressHome();SystemClock.sleep(500);
  Process launch=Runtime.getRuntime().exec(new String[]{"/system/bin/am","start","-W","-n","org.nonpareil.plus/.MainActivity"});
  assertEquals(0,launch.waitFor());SystemClock.sleep(700);
  key(KeyEvent.KEYCODE_2,false,0,t);tap(KeyEvent.KEYCODE_3);expect(23);
 }
 public void testVoyager()throws Exception{
  float[] xy={Float.parseFloat(getParams().getString("xon")),Float.parseFloat(getParams().getString("yon")),0,0};
  long t=SystemClock.uptimeMillis();touch(MotionEvent.ACTION_DOWN,1,0,t,xy);SystemClock.sleep(250);touch(MotionEvent.ACTION_UP,1,0,t,xy);SystemClock.sleep(500);
  clear();tap(KeyEvent.KEYCODE_2);tap(KeyEvent.KEYCODE_ENTER);tap(KeyEvent.KEYCODE_3);tap(KeyEvent.KEYCODE_PLUS);expect(5);
 }
 private void touch(int action,int count,int firstId,long start,float[] xy)throws Exception{
  MotionEvent.PointerProperties[] p=new MotionEvent.PointerProperties[count];
  MotionEvent.PointerCoords[] c=new MotionEvent.PointerCoords[count];
  for(int i=0;i<count;i++){
   p[i]=new MotionEvent.PointerProperties();p[i].id=firstId+i;p[i].toolType=MotionEvent.TOOL_TYPE_FINGER;
   c[i]=new MotionEvent.PointerCoords();c[i].x=xy[(firstId+i)*2];c[i].y=xy[(firstId+i)*2+1];c[i].pressure=1;c[i].size=1;
  }
  MotionEvent event=MotionEvent.obtain(start,SystemClock.uptimeMillis(),action,count,p,c,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0);
  try{send(event);}finally{event.recycle();}
 }
 public void testTouch()throws Exception{
  float[] xy=new float[4];String[] names={"x2","y2","x3","y3"};
  for(int i=0;i<4;i++)xy[i]=Float.parseFloat(getParams().getString(names[i]));
  clear();long t=SystemClock.uptimeMillis();boolean ended=false;
  try{
   touch(MotionEvent.ACTION_DOWN,1,0,t,xy);SystemClock.sleep(250);
   touch(MotionEvent.ACTION_POINTER_DOWN|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),2,0,t,xy);SystemClock.sleep(100);
   touch(MotionEvent.ACTION_POINTER_UP,2,0,t,xy);SystemClock.sleep(150);
   touch(MotionEvent.ACTION_UP,1,1,t,xy);ended=true;SystemClock.sleep(250);
  }finally{if(!ended){try{touch(MotionEvent.ACTION_CANCEL,1,1,t,xy);}catch(Throwable ignored){}}}
  expect(23);
  clear();t=SystemClock.uptimeMillis();
  touch(MotionEvent.ACTION_DOWN,1,0,t,xy);SystemClock.sleep(250);
  touch(MotionEvent.ACTION_CANCEL,1,0,t,xy);SystemClock.sleep(150);
  tap(KeyEvent.KEYCODE_3);expect(23);
 }
}
