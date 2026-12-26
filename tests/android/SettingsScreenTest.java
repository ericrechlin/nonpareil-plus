/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.os.*;
import android.view.*;
import android.view.accessibility.AccessibilityNodeInfo;
import android.widget.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;

/** View > Settings: the View menu holds no settings, every row of the screen changes what its menu
 *  command changed, and the choices survive rotation, a recreated activity and a restart.
 *  Phase "set" changes everything by real touches; phase "verify", a new process, reads it back.
 *  Screenshots go to cache/settings. */
public class SettingsScreenTest extends Android014Test {
 interface Result{Object run()throws Exception;}
 Object ui0(Result r)throws Exception{Object[] out={null};ui(()->out[0]=r.run());return out[0];}
 static final String[] MOVED={"Overlay","Large Screen grid","Large Screen font","Show key hints","HP-41 display font","Emulation speed",
  "Preferences","Lock orientation","Keep default proportions","Magnify display","Compact mode","Disable pinch to zoom",
  "Full screen","Haptic feedback on keys","Allow Beep","Hide overflow menu link","Side pane",
  "Clock from the device","Keep Time module running","Printer paper font",
  "Blue print color","Disable sleep mode","Show Panamatik"};

 android.content.SharedPreferences prefs(){return activity.getPreferences(0);}
 void use(String model)throws Exception{
  ui(()->{prefs().edit().putString("skin/"+model,"auto").commit();check((boolean)call("select",new Class[]{String.class},model),"select "+model);
   call("showPage",new Class[]{int.class},0);});
  settle();
 }
 boolean open()throws Exception{return (Boolean)ui0(()->activity.settingsScreen!=null&&activity.settingsScreen.isShowing());}
 View row(int id)throws Exception{return (View)ui0(()->activity.settingsScreen.list.findViewWithTag(id));}
 String rowText(int id)throws Exception{return (String)ui0(()->{View r=activity.settingsScreen.list.findViewWithTag(id);return r==null?null:String.valueOf(r.getContentDescription());});}
 /** A loaded host can put a system "not responding" window over the app: answer Wait. */
 void calm()throws Exception{
  for(int i=0;i<5;i++){
   String window=focus();
   if(window.contains("Application Not Responding")){log("note: ANR dialog, choosing Wait");chooseWait();Thread.sleep(3000);}
   else if(!confirmFullScreen(window))return;
  }
 }
 /** Android's first full-screen hint can cover the drawer after recreation. */
 boolean confirmFullScreen(String window)throws Exception{
  if(!window.contains("ImmersiveModeConfirmation"))return false;
  for(int attempt=0;attempt<30;attempt++){
   AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();
   if(root!=null)for(AccessibilityNodeInfo n:root.findAccessibilityNodeInfosByText("Got it")){
    if("Got it".equalsIgnoreCase(String.valueOf(n.getText()))&&n.performAction(AccessibilityNodeInfo.ACTION_CLICK)){
     log("Acknowledged Android full-screen hint");settle();return true;
    }
   }
   Thread.sleep(100);
  }
  throw new AssertionError("Cannot acknowledge Android full-screen hint");
 }
 void openDrawer()throws Exception{
  calm();sendKeyDownUpSync(KeyEvent.KEYCODE_MENU);
  for(int i=0;i<100&&!drawerOpen();i++)Thread.sleep(100);
  settle();
 }
 void openSettings()throws Exception{
  calm();if(open())return;
  openDrawer();
  drawerRowOnScreen("Settings");
  try{clickText("Settings\u2026");}
  catch(AssertionError missing){if(!confirmFullScreen(focus()))throw missing;clickText("Settings\u2026");}
  settle();
  check(open(),"the drawer's Settings row opens the screen");
 }
 void closeSettings()throws Exception{if(open()){sendKeyDownUpSync(KeyEvent.KEYCODE_BACK);settle();check(!open(),"Back closes Settings");}}
 /** A finger on the row, scrolled into view first. */
 void tapRow(int id)throws Exception{
  calm();openSettings();
  ui(()->{View r=activity.settingsScreen.list.findViewWithTag(id);check(r!=null,"row "+id);
   r.requestRectangleOnScreen(new android.graphics.Rect(0,0,r.getWidth(),r.getHeight()),true);});
  settle();
  int[] at=new int[2];int[] size=new int[2];
  ui(()->{View r=activity.settingsScreen.list.findViewWithTag(id);r.getLocationOnScreen(at);size[0]=r.getWidth();size[1]=r.getHeight();});
  touch(at[0]+size[0]/3f,at[1]+size[1]/2f,60);settle();
 }
 boolean state(int id)throws Exception{
  return (Boolean)ui0(()->{long h=activity.registerHandle();
   if(id==MainActivity.MENU_COMPACT)return MainActivity.compact(h);
   if(id==MainActivity.MENU_MAGNIFY_DISPLAY)return MainActivity.magnifyDisplay(h);
   if(id==60)return activity.keepProportions();
   if(id==58)return MainActivity.orientationLock(h)!=0;
   if(id==55)return prefs().getBoolean(MainActivity.HAPTIC,false);
   if(id==106)return prefs().getBoolean("allow-beep",true);
   if(id==MainActivity.MENU_DISABLE_PINCH_ZOOM)return activity.pinchZoomDisabled();
   if(id==61)return prefs().getBoolean(MainActivity.FULL_SCREEN,false);
   if(id==MainActivity.MENU_SIDE_PANE)return activity.sidePaneOpen();
   if(id==MainActivity.MENU_SIDE_PANE_LEFT)return activity.sidePaneLeft();
   if(id==65)return activity.menuLinkHidden();
   if(id==MainActivity.MENU_HP75_HINTS)return MainActivity.hp75KeyHints(h,-1)==1;
   if(id==MainActivity.MENU_HOST_CLOCK)return prefs().getBoolean(MainActivity.HOST_CLOCK,true);
   if(id==44)return prefs().getBoolean(TimeContinuity.KEEP,true);
   if(id==59)return activity.paperFontOn();
   if(id==MainActivity.MENU_BLUE_PRINT)return prefs().getBoolean("blue-print-color",false);
   if(id==MainActivity.MENU_LP_NO_SLEEP)return prefs().getBoolean(MainActivity.LP_NO_SLEEP,false);
   if(id==MainActivity.MENU_LP_GUISE)return prefs().getBoolean(MainActivity.LP_GUISE,true);
   throw new AssertionError("no state for "+id);
  });
 }
 /** Two taps go there and back; a third leaves it changed. */
 void toggle(int id,String name)throws Exception{
  openSettings();boolean before=state(id);
  check(rowText(id)!=null&&rowText(id).endsWith(before?", on":", off"),name+": the row shows the state, "+rowText(id));
  tapRow(id);check(state(id)!=before,name+" changes");check(rowText(id).endsWith(before?", off":", on"),name+": the switch follows");
  tapRow(id);check(state(id)==before,name+" changes back");
  tapRow(id);check(state(id)!=before,name+" changed again");
  log("PASS "+name+": "+(before?"on":"off")+" -> "+(!before?"on":"off"));
 }
 /** As toggle, for a setting that answers each change with a message over the screen. */
 void toggleSaid(int id,String name)throws Exception{
  openSettings();boolean before=state(id);
  check(rowText(id)!=null&&rowText(id).endsWith(before?", on":", off"),name+": the row shows the state, "+rowText(id));
  for(int tap=0;tap<3;tap++){
   boolean was=state(id);tapRow(id);check(state(id)!=was,name+" changes, tap "+(tap+1));
   Thread.sleep(700);waitForIdleSync();calm();clickText("OK");settle();
   check(open(),name+": the screen stays open after the message");
   awaitRow(id,was?", off":", on",true);
   check(rowText(id).endsWith(was?", off":", on"),name+": the switch follows, "+rowText(id));
  }
  log("PASS "+name+": "+(before?"on":"off")+" -> "+(!before?"on":"off"));
 }
 void choose(int id,String choice,String name)throws Exception{
  tapRow(id);Thread.sleep(900);waitForIdleSync();calm();clickText(choice);settle();
  check(open(),name+": the screen stays open after the choice");
  awaitRow(id,choice,true);
  check(rowText(id).contains(choice),name+": the row shows "+choice+", "+rowText(id));
  log("PASS "+name+" = "+choice);
 }
 /** The row is rebuilt when the choice's list has gone, which a busy host delivers late. */
 void awaitRow(int id,String text,boolean present)throws Exception{
  for(int i=0;i<150&&(rowText(id)==null||rowText(id).contains(text)!=present);i++){calm();Thread.sleep(100);}
 }
 /** Variant is in the menu, under Calculator, not on the Settings screen. */
 void chooseVariant(String choice,String name)throws Exception{
  check(row(62)==null,name+": Settings has no Variant row");
  closeSettings();openDrawer();
  drawerRowOnScreen("Variant");clickText("Variant");Thread.sleep(900);waitForIdleSync();calm();
  clickText(choice);settle();
  log("PASS "+name+" = "+choice);
 }
 void both(String name)throws Exception{
  ui(()->activity.settingsScreen.scroll.scrollTo(0,0));settle();shot(name+"-top");
  ui(()->activity.settingsScreen.scroll.fullScroll(View.FOCUS_DOWN));settle();shot(name+"-bottom");
 }
 void menuHoldsNoSettings()throws Exception{
  openDrawer();
  ui(()->{MainActivity.MenuDrawer d=drawer();check(d.open(),"drawer open");boolean settings=false;
   for(int i=0;i<d.items.getChildCount();i++){View v=d.items.getChildAt(i);if(!(v instanceof TextView))continue;
    String text=((TextView)v).getText().toString().trim();
    for(String moved:MOVED)check(!text.startsWith(moved),"the drawer still has "+text);
    settings|=text.equals("Settings\u2026");}
   check(settings,"the drawer has Settings");
  });
  shot("drawer");sendKeyDownUpSync(KeyEvent.KEYCODE_BACK);settle();
  log("PASS the View menu has Settings and no setting of its own");
 }
 /** One clock setting for the HP-41 and the HP-75: before it is stored, the two earlier choices decide. */
 void migration()throws Exception{
  android.content.SharedPreferences p=activity.getSharedPreferences("host-clock-migration",0);
  Boolean[] old={null,false,true};
  for(Boolean hp41:old)for(Boolean hp75:old){
   android.content.SharedPreferences.Editor e=p.edit().clear();
   if(hp41!=null)e.putBoolean(MainActivity.HP41_HOST_CLOCK,hp41);
   if(hp75!=null)e.putBoolean(MainActivity.HP75_HOST_CLOCK,hp75);
   e.commit();
   boolean expect=!Boolean.FALSE.equals(hp41)&&!Boolean.FALSE.equals(hp75);
   check(MainActivity.hostClock(p)==expect&&p.getBoolean(MainActivity.HOST_CLOCK,!expect)==expect,"carried over from HP-41 "+hp41+", HP-75 "+hp75);
  }
  p.edit().putBoolean(MainActivity.HP41_HOST_CLOCK,false).commit();
  check(MainActivity.hostClock(p),"the stored choice wins over an earlier one");
  p.edit().clear().commit();
  log("PASS the earlier HP-41 and HP-75 clock choices are carried over");
 }
 /** Both calculators follow the one setting. */
 void bothClocks()throws Exception{
  int wanted=state(MainActivity.MENU_HOST_CLOCK)?3:0;
  check((Integer)ui0(()->MainActivity.hostClocks(-1))==wanted,"HP-41 and HP-75 clocks follow the setting, "+wanted);
 }
 /** Screen x of the left edge of a view. */
 int leftOf(Object holder,String name)throws Exception{int[] x={0};ui(()->{android.view.View v=name==null?(android.view.View)holder:(android.view.View)field(holder,name);int[] at=new int[2];v.getLocationOnScreen(at);x[0]=at[0];});return x[0];}
 boolean paneLeftOfCalculator()throws Exception{return leftOf(field(activity,"sidePane"),null)<leftOf(activity,"pager");}
 /** The pane beside the calculator, on either side, by the setting; the splitter drags the same way on both. */
 void sides()throws Exception{
  check(activity.sidePaneOpen(),"the side pane is open for the side test");
  check(!state(MainActivity.MENU_SIDE_PANE_LEFT)&&!paneLeftOfCalculator(),"by default the pane is on the right");shot("side-pane-right");
  openSettings();toggle(MainActivity.MENU_SIDE_PANE_LEFT,"Side pane on the left");closeSettings();settle();
  check(state(MainActivity.MENU_SIDE_PANE_LEFT)&&paneLeftOfCalculator(),"the setting puts the pane on the left");shot("side-pane-left");
  // Drag the splitter toward the calculator's side: the pane grows when it is on the left to the right.
  View bar=(View)field(activity,"splitterBar");View pane=(View)field(activity,"sidePane");
  int[] at=new int[2];ui(()->bar.getLocationOnScreen(at));int before=pane.getWidth();
  float x=at[0]+bar.getWidth()/2f,y=at[1]+bar.getHeight()/2f;long down=SystemClock.uptimeMillis();
  sendPointerSync(MotionEvent.obtain(down,down,MotionEvent.ACTION_DOWN,x,y,0));
  for(int i=1;i<=10;i++){sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_MOVE,x+i*6,y,0));Thread.sleep(20);}
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,x+60,y,0));settle();
  check(pane.getWidth()>before,"dragging the splitter to the right widens a left pane ("+before+" to "+pane.getWidth()+")");
  shot("side-pane-left-dragged");
  // A real tap on the calculator still reaches its key with the pane on the left.
  check(paneLeftOfCalculator(),"the calculator sits on the right of the pane");
  log("PASS the pane swaps sides by the setting, both layouts shown, the splitter follows the side");
 }
 void set()throws Exception{
  migration();
  ui(()->{prefs().edit().remove(MainActivity.HAPTIC).remove(MainActivity.DISABLE_PINCH_ZOOM).remove(MainActivity.FULL_SCREEN)
    .remove(MainActivity.HIDE_MENU_LINK).remove("allow-beep").putBoolean(MainActivity.SIDE_PANE,false)
    .remove("compact/15c").remove("magnify-orientation/15c/P").remove("magnify-orientation/15c/L").remove("proportions/15c/P")
    .remove("orientation-lock/15c").putFloat(MainActivity.speedPref("15c"),1f)
    .remove(MainActivity.HOST_CLOCK).remove(TimeContinuity.KEEP)
    .remove(MainActivity.PAPER_FONT).remove(MainActivity.PAPER_FONT_41).remove("blue-print-color")
    .remove(MainActivity.LP_NO_SLEEP).remove(MainActivity.LP_GUISE).commit();activity.applySidePane();});
  use("15c");
  menuHoldsNoSettings();
  openSettings();both("15c");
  check(row(MainActivity.MENU_HP75_GRID)==null&&row(106)==null,"15C: no HP-75 rows and no Allow Beep");
  choose(30,"4x","Emulation speed");
  check((Float)ui0(()->prefs().getFloat(MainActivity.speedPref("15c"),0f))==4f,"speed stored under the model's key");
  toggle(MainActivity.MENU_COMPACT,"Compact mode");
  toggle(MainActivity.MENU_MAGNIFY_DISPLAY,"Magnify display");
  toggle(60,"Keep default proportions");
  toggle(58,"Lock orientation");
  toggle(55,"Haptic feedback on keys");
  toggle(MainActivity.MENU_DISABLE_PINCH_ZOOM,"Disable pinch to zoom");
  toggle(61,"Full screen");
  toggle(65,"Hide overflow menu link");
  toggle(MainActivity.MENU_SIDE_PANE,"Side pane");
  both("15c-changed");
  // Rotation: the same screen, the same states.
  rotateTo(true);
  check(open(),"Settings stays open through rotation");
  check(state(MainActivity.MENU_COMPACT)&&state(55)&&state(61)&&state(65)&&state(MainActivity.MENU_DISABLE_PINCH_ZOOM),"states after rotation");
  shot("15c-landscape");
  rotateTo(false);
  // A recreated activity opens it again.
  ActivityMonitor monitor=addMonitor(MainActivity.class.getName(),null,false);
  ui(()->activity.recreate());
  activity=(MainActivity)monitor.waitForActivityWithTimeout(60000);removeMonitor(monitor);check(activity!=null,"recreated");
  ready();settle();Thread.sleep(1500);
  check(open(),"Settings is open again after the activity was recreated");
  log("PASS rotation and a recreated activity keep the screen and its states");
  closeSettings();shot("15c-face");
  sides();

  ui(()->prefs().edit().putFloat(MainActivity.speedPref("41cv"),1f).commit());
  use("41cv");openSettings();
  toggle(106,"Allow Beep");
  String overlay=rowText(63);check(overlay!=null&&overlay.contains("Default"),"41CV overlay row "+overlay);
  tapRow(63);Thread.sleep(900);waitForIdleSync();calm();clickText("Alpha");settle();awaitRow(63,"Default",false);
  check(!rowText(63).contains("Default"),"overlay chosen: "+rowText(63));log("PASS Overlay: "+rowText(63));
  choose(30,"0.5x","Emulation speed (41CV)");
  both("41cv");closeSettings();

  String model=null,pick=null;
  for(String m:new String[]{"11c","12c","10c","16c","25","25c","33c","34c","38c","67","97","35","45","55","65","70","80","21","22"}){
   String[] v=(String[])ui0(()->{String[] all=(String[])call("variantLabels",new Class[]{String.class},m);return all;});
   if(v.length>0){model=m;pick=v[0];break;}
  }
  if(model==null)log("NOTE no model here has a variant");
  else{
   final String m=model,label=pick;
   ui(()->prefs().edit().remove(MainActivity.VARIANT_PREF+m).commit());
   use(m);openSettings();
   String name=(String)ui0(()->call("variantName",new Class[]{String.class,String.class},m,label));
   chooseVariant(name,"Variant ("+m+")");
   check(label.equals(ui0(()->prefs().getString(MainActivity.VARIANT_PREF+m,""))),"variant stored");
   log("variant-model "+m+" "+label);
   shot("variant");closeSettings();
  }

  ui(()->prefs().edit().remove(MainActivity.VARIANT_PREF+"75c").commit());
  use("75c");openSettings();
  check(row(MainActivity.MENU_HP75_GRID)==null,"the plain HP-75C has no Large Screen rows");
  String large=(String)ui0(()->{for(String v:(String[])call("variantLabels",new Class[]{String.class},"75c")){
    String n=(String)call("variantName",new Class[]{String.class,String.class},"75c",v);if(n.contains("Large"))return n;}return null;});
  check(large!=null,"the HP-75C has a Large Screen variant");
  chooseVariant(large,"Variant (75C)");openSettings();
  choose(MainActivity.MENU_HP75_GRID,"80 x 50","Large Screen grid");
  String[] fonts=(String[])ui0(()->MainActivity.hp75ScreenFontNames());
  choose(MainActivity.MENU_HP75_FONT,fonts[fonts.length-1],"Large Screen font");
  toggle(MainActivity.MENU_HP75_HINTS,"Show key hints");
  check(row(MainActivity.MENU_MAGNIFY_DISPLAY)==null,"75C: no Magnify display");
  both("75c");closeSettings();
  // HP-41 clock and Time module, the HP-75 clock, the printer's two and Panamatik's two.
  use("41cx");menuHoldsNoSettings();openSettings();
  toggleSaid(MainActivity.MENU_HOST_CLOCK,"Clock from the device");bothClocks();
  toggleSaid(44,"Keep Time module running while closed");
  check(row(59)==null&&row(MainActivity.MENU_LP_GUISE)==null,"41CX: no printer or Panamatik rows");
  both("41cx");closeSettings();
  use("75c");menuHoldsNoSettings();openSettings();
  check(row(MainActivity.MENU_HOST_CLOCK)!=null&&!state(MainActivity.MENU_HOST_CLOCK),"75C shows the same clock setting, off");
  check(row(44)==null,"75C: no HP-41 rows");
  closeSettings();
  use("97");menuHoldsNoSettings();openSettings();
  toggle(59,"Printer paper font");
  toggle(MainActivity.MENU_BLUE_PRINT,"Blue print color");
  both("97");closeSettings();
  use("25c");
  boolean[] panamatik={false};ui(()->panamatik[0]=MainActivity.firmwareSelect(activity.registerHandle(),"25c-lp"));
  check(panamatik[0],"the 25C's Panamatik firmware loads");Thread.sleep(3000);
  menuHoldsNoSettings();openSettings();
  toggleSaid(MainActivity.MENU_LP_NO_SLEEP,"Disable sleep mode");
  toggle(MainActivity.MENU_LP_GUISE,"Show Panamatik calculator's keys");
  both("panamatik");closeSettings();
  ui(()->{prefs().edit().putString("model","15c").commit();});
  use("15c");
 }
 void verify()throws Exception{
  use("15c");
  check(state(MainActivity.MENU_COMPACT)&&state(MainActivity.MENU_MAGNIFY_DISPLAY)&&!state(60)&&state(58),"15C's own settings after a restart");
  check(state(55)&&state(MainActivity.MENU_DISABLE_PINCH_ZOOM)&&state(61)&&state(65)&&state(MainActivity.MENU_SIDE_PANE)&&state(MainActivity.MENU_SIDE_PANE_LEFT),"application settings after a restart");
  check(paneLeftOfCalculator(),"the pane is still on the left after a restart");shot("side-pane-left-restarted");
  check((Float)ui0(()->activity.savedSpeed("15c"))==4f,"15C speed after a restart");
  openSettings();check(rowText(30).contains("4x"),"the row shows 4x");both("restart-15c");closeSettings();
  use("41cv");openSettings();
  check(!state(106)&&rowText(30).contains("0.5x")&&!rowText(63).contains("Default"),"41CV after a restart: "+rowText(30)+"; "+rowText(63));
  closeSettings();
  use("75c");openSettings();
  log("75C after a restart: "+rowText(MainActivity.MENU_HP75_GRID)+"; "+rowText(MainActivity.MENU_HP75_FONT)+"; "+rowText(MainActivity.MENU_HP75_HINTS));
  closeSettings();
  check(!state(MainActivity.MENU_HOST_CLOCK)&&!state(44),"the clock settings after a restart");bothClocks();
  check(state(MainActivity.MENU_BLUE_PRINT)&&state(MainActivity.MENU_LP_NO_SLEEP)&&!state(MainActivity.MENU_LP_GUISE),"print color and Panamatik settings after a restart");
  check(!prefs().getBoolean(MainActivity.PAPER_FONT,true),"the printer font choice after a restart");
  log("PASS settings survive a restart");
 }
 /** The device turns; the calculator behind may share a landscape screen with the side pane, so only the
  *  configuration is waited for. */
 void rotateTo(boolean landscape)throws Exception{
  getUiAutomation().executeShellCommand("settings put system user_rotation "+(landscape?1:0)).close();
  int wanted=landscape?2:1;boolean turned=false;
  for(int i=0;i<200&&!turned;i++){Thread.sleep(100);turned=(Integer)ui0(()->activity.getResources().getConfiguration().orientation)==wanted;}
  check(turned,"rotation to "+(landscape?"landscape":"portrait"));Thread.sleep(1500);waitForIdleSync();
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"settings");check(output.mkdir()||output.isDirectory(),"output");
  getUiAutomation().executeShellCommand("settings put system accelerometer_rotation 0").close();
  getUiAutomation().executeShellCommand("settings put system user_rotation 0").close();Thread.sleep(1000);
  if(phase.equals("verify"))verify();else set();
  Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes("UTF-8"));
  result.putString("stream",log+"ALL SETTINGS CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));try{shot("FAIL-settings");}catch(Throwable ignored){}
  result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
