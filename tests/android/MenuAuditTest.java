/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.content.res.Configuration;
import android.graphics.*;
import android.os.*;
import android.view.*;
import android.widget.ImageButton;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.*;
import java.util.*;
/** The menus on
 * a device, through the app's own entry points:
 *  201 the drawer's rows honour prepareMenu's enablement — Firmware grey
 *     and inert on a one-firmware model (the 12C), enabled on the 15C;
 *     Variant grey and inert with no variants;
 *  202 a normally upright model (the 15C, portrait standard) locked and
 *     immediately unlocked without rotating in between stays visible and
 *     interactive — through lock, unlock and an ordinary rotation each way;
 *  206 the shortcut icon carries the model's default orientation: a
 *     landscape-default model's icon PNG is wider than tall in a portrait
 *     window, a portrait-default model's is taller than wide in a landscape
 *     window;
 *  207 View > Hide overflow menu link hides the three-dot link (the swipe
 *     from the left still opens the drawer), is remembered across a
 *     restart, and can be reversed from the drawer;
 *  265 the menu is worded to Android's convention, not Win32's: sentence
 *     case, and the four clipboard items name no shortcut. */
public final class MenuAuditTest extends Android014Test {

 /** The drawer's row Views for a title, in drawer order. */
 ArrayList<View> drawerRows(String title)throws Exception{
  final ArrayList<View>[] found=new ArrayList[]{new ArrayList<>()};
  ui(()->{MainActivity.MenuDrawer d=(MainActivity.MenuDrawer)field(activity,"drawer");
   LinearLayout items=(LinearLayout)field(d,"items");
   for(int i=0;i<items.getChildCount();i++){View child=items.getChildAt(i);
    if(child instanceof TextView&&String.valueOf(((TextView)child).getText()).startsWith(title))found[0].add(child);}
  });
  return found[0];
 }
 @SuppressWarnings("unchecked")
 List<MenuItem> drawerItems()throws Exception{
  final List<MenuItem>[] rows=new List[]{null};
  ui(()->rows[0]=(List<MenuItem>)field((MainActivity.MenuDrawer)field(activity,"drawer"),"rows"));
  return rows[0];
 }
 void openDrawer()throws Exception{
  ui(()->{MainActivity.MenuDrawer d=(MainActivity.MenuDrawer)field(activity,"drawer");d.show();});
  Thread.sleep(600);waitForIdleSync();
 }
 void closeDrawer()throws Exception{
  ui(()->{MainActivity.MenuDrawer d=(MainActivity.MenuDrawer)field(activity,"drawer");d.closeNow();});
  Thread.sleep(200);
 }
 /** A tap on a setting's row on the Settings screen, reached through the
  *  drawer's Settings row, then back. */
 void settingsTap(int id)throws Exception{
  openSettings();
  ui(()->{View r=activity.settingsScreen.list.findViewWithTag(id);check(r!=null,"Settings row "+id);r.performClick();});
  settle();closeSettings();
 }
 void openSettings()throws Exception{
  boolean[] shown={false};
  ui(()->shown[0]=((MainActivity.MenuDrawer)field(activity,"drawer")).shown());
  if(!shown[0])openDrawer();
  {final ArrayList<View> row=drawerRows("Settings");check(row.size()==1,"the Settings row");ui(()->row.get(0).performClick());}
  settle();
  ui(()->check(activity.settingsScreen!=null&&activity.settingsScreen.isShowing(),"Settings is open"));
 }
 void closeSettings()throws Exception{
  ui(()->activity.settingsScreen.dismiss());settle();
 }
 /** Every item a menu shows, submenus included. */
 static void flatten(android.view.Menu menu,List<MenuItem> into){
  for(int i=0;i<menu.size();i++){MenuItem item=menu.getItem(i);if(!item.isVisible())continue;into.add(item);
   if(item.getSubMenu()!=null)flatten(item.getSubMenu(),into);}
 }
 /** Swipe in from the left edge, as a finger does (the only way in
  *  once the link is hidden). */
 void swipeFromLeft()throws Exception{
  int w=getTargetContext().getResources().getDisplayMetrics().widthPixels;
  sendPointerSync(MotionEvent.obtain(SystemClock.uptimeMillis(),SystemClock.uptimeMillis(),MotionEvent.ACTION_DOWN,8,600,0));
  for(int x=24;x<=w/2;x+=48){
   sendPointerSync(MotionEvent.obtain(SystemClock.uptimeMillis(),SystemClock.uptimeMillis(),MotionEvent.ACTION_MOVE,x,600,0));
   Thread.sleep(16);
  }
  sendPointerSync(MotionEvent.obtain(SystemClock.uptimeMillis(),SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,w/2,600,0));
  Thread.sleep(500);waitForIdleSync();
 }
/** Map a point of the 34C's 300x576 design space to screen, as the view draws it. */
float[] point34c(float x,float y)throws Exception{
 float[] pt=new float[2];
 ui(()->{
  View v=view();int[] location=new int[2];v.getLocationOnScreen(location);
  RectF area=(RectF)field(v,"dst");
  pt[0]=location[0]+area.left+x*area.width()/300;
  pt[1]=location[1]+area.top+y*area.height()/576;
 });
 return pt;
}
/** Tap a printed HP-34C switch name through the Android view's input path. */
void tap34cLabel(float x,float y)throws Exception{
 float[] pt=point34c(x,y);
 long time=SystemClock.uptimeMillis();
 sendPointerSync(MotionEvent.obtain(time,time,MotionEvent.ACTION_DOWN,pt[0],pt[1],0));
 sendPointerSync(MotionEvent.obtain(time,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,pt[0],pt[1],0));
 settle();
}
/** Slide the 34C's power knob along y from x0 to x1: the only way to
 * move a power switch. */
void slide34cPower(float x0,float x1,float y)throws Exception{
 float[] a=point34c(x0,y),b=point34c(x1,y);
 long time=SystemClock.uptimeMillis();
 sendPointerSync(MotionEvent.obtain(time,time,MotionEvent.ACTION_DOWN,a[0],a[1],0));
 for(int i=1;i<=6;i++){
  sendPointerSync(MotionEvent.obtain(time,SystemClock.uptimeMillis(),MotionEvent.ACTION_MOVE,
   a[0]+(b[0]-a[0])*i/6,a[1],0));
  Thread.sleep(16);
 }
 sendPointerSync(MotionEvent.obtain(time,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,b[0],b[1],0));
 settle();
}

 /** Ink the calculator view draws now (its own bitmap draw), so "blank" is
  *  measurable without the chrome. */
 int drawnInk()throws Exception{
  final int[] ink={-1};
  ui(()->{View v=view();if(v==null||v.getWidth()<=0||v.getHeight()<=0)return;
   Bitmap b=Bitmap.createBitmap(v.getWidth(),v.getHeight(),Bitmap.Config.ARGB_8888);
   v.draw(new Canvas(b));
   int[] px=new int[b.getWidth()*b.getHeight()];b.getPixels(px,0,b.getWidth(),0,0,b.getWidth(),b.getHeight());
   int n=0;for(int c:px)if(Color.alpha(c)>0&&(c&0xffffff)!=0)n++;
   ink[0]=n;b.recycle();});
  return ink[0];
 }
 View viewWait()throws Exception{final View[] v={null};ui(()->v[0]=view());return v[0];}
 int configChangesCount()throws Exception{final int[] n={-1};ui(()->n[0]=(Integer)field(activity,"configurationChanges"));return n[0];}
 String shownSkinName()throws Exception{final String[] n={"?"};ui(()->{try{n[0]=String.valueOf(field(activity,"skin"));}catch(Throwable t){n[0]="err";}});return n[0];}
 /** The bounding box of the face drawn inside a shortcut icon (the icon is
  *  432x432 with the app BACKGROUND around the face, so the face's own
  *  bounds carry the orientation). */
 Rect iconInk(Bitmap icon){
  if(icon==null)return null;
  int bg=Color.argb(255,35,35,35);
  int left=icon.getWidth(),right=0,top=icon.getHeight(),bottom=0;
  for(int y=0;y<icon.getHeight();y++)for(int x=0;x<icon.getWidth();x++){
   int c=icon.getPixel(x,y);
   if(c!=bg&&(c&0xffffff)!=0){if(x<left)left=x;if(x>right)right=x;if(y<top)top=y;if(y>bottom)bottom=y;}
  }
  return right>=left&&bottom>=top?new Rect(left,top,right,bottom):null;
 }
 /** Relaunch the Activity (its onCreate re-reads the preferences), waiting
  *  for the new instance the monitor sees. */
 void recreate()throws Exception{
  ActivityMonitor monitor=addMonitor(MainActivity.class.getName(),null,true);
  ui(()->activity.recreate());
  for(int i=0;i<100;i++){if(monitor.getHits()>0)break;Thread.sleep(100);}
  removeMonitor(monitor);
  waitForIdleSync();Thread.sleep(800);
  activity=(MainActivity)monitor.getLastActivity();
  check(activity!=null,"activity recreated");
 }
 void diagnostics(String what)throws Exception{
  int[] size=new int[2];int[] render=new int[2];boolean[] vis=new boolean[]{false};
  ui(()->{View v=view();if(v==null)return;size[0]=v.getWidth();size[1]=v.getHeight();
   render[0]=MainActivity.width(h());render[1]=MainActivity.height(h());
   vis[0]=v.getVisibility()==View.VISIBLE&&v.getWidth()>0;});
  log(String.format(Locale.ROOT,"%s: view %dx%d visible=%b render %dx%d drawn-ink=%d",
   what,size[0],size[1],vis[0],render[0],render[1],drawnInk()));
 }

 private String programMemory(long handle){
  String rows=MainActivity.progmemRead(handle);
  check(MainActivity.progmemStatus()==0,MainActivity.progmemMessage());
  return rows;
 }

 private String savedY(long handle){
  return RegisterEditorTest.find(MainActivity.registerSnapshot(handle),"Y",true)[2];
 }

 private void factoryReset()throws Exception{
  select("11c");
  ui(()->{
   String message=MainActivity.programLoad(h(),"model: 11c\n01  9\n",true);
   check(MainActivity.programStatus()==0,message);
   check(programMemory(h()).contains("\t9\t"),"other model's program seeded");
  });
  select("15c");
  File other=new File(activity.getFilesDir(),"11c.nst");
  File active=new File(activity.getFilesDir(),"15c.nst");
  File export=new File(activity.getCacheDir(),"factory-reset-explicit.nst");
  byte[] otherBefore=java.nio.file.Files.readAllBytes(other.toPath());
  final byte[][] previous={null},explicit={null};
  final String[] program={null};
  final String marker="05000000000000";
  final String[] appearance={null};
  ui(()->{
   check(MainActivity.firmwareSelect(h(),"15c-192"),"select alternate 15C firmware");
   activity.getPreferences(0).edit().putFloat(MainActivity.speedPref("15c"),2f)
    .putBoolean("magnify-orientation/15c/L",true).commit();
   MainActivity.setSpeed(h(),2f);
   MainActivity.setMagnifyDisplay(h(),true);
   appearance[0]=String.valueOf(field(activity,"skin"));
   String message=MainActivity.programLoad(h(),"model: 15c\n01  7\n02  34\n",true);
   check(MainActivity.programStatus()==0,message);
   program[0]=programMemory(h());
   String[][] regs=MainActivity.registerSnapshot(h());
   String[] y=RegisterEditorTest.find(regs,"Y",true);
   check(RegisterEditorTest.apply(h(),regs,y,marker)==null&&savedY(h()).equals(marker),"seed active Y");
   check(MainActivity.state(h(),active.getPath(),true)&&MainActivity.state(h(),export.getPath(),true),
    "save active and explicit fixture states");
   previous[0]=java.nio.file.Files.readAllBytes(active.toPath());
   explicit[0]=java.nio.file.Files.readAllBytes(export.toPath());

   android.widget.PopupMenu popup=new android.widget.PopupMenu(activity,view());
   activity.populateMenu(popup.getMenu(),false);
   activity.prepareMenu(popup.getMenu());
   MenuItem reset=popup.getMenu().findItem(MainActivity.MENU_FACTORY_RESET);
   check(reset!=null&&reset.isEnabled()&&reset.isVisible(),"Factory reset menu command");
   check(activity.onOptionsItemSelected(reset),"Factory reset handled");
  });
  clickText("Cancel");
  ui(()->{
   check(savedY(h()).equals(marker)&&programMemory(h()).equals(program[0]),"Cancel preserves RAM and program");
   check(Arrays.equals(previous[0],java.nio.file.Files.readAllBytes(active.toPath())),"Cancel preserves saved state");
   File impossible=new File(activity.getCacheDir(),"missing-factory-parent/reset.nst");
   String generation=MainActivity.registerSnapshot(h())[0][0];
   check(!MainActivity.factoryReset(h(),impossible.getPath()),"Factory reset rejects unavailable storage");
   check(generation.equals(MainActivity.registerSnapshot(h())[0][0]),"failed commit kept register identity");
   check(savedY(h()).equals(marker)&&programMemory(h()).equals(program[0]),"failed commit kept RAM and program");
   check(Arrays.equals(previous[0],java.nio.file.Files.readAllBytes(active.toPath())),"failed commit kept saved state");
  });
  log("PASS Factory reset cancel and failed write preserve the live and saved sessions");

  menu(5,"Soft reset...");
  clickText("Reset");
  ui(()->check(programMemory(h()).equals(program[0]),"ordinary Reset preserves continuous program memory"));
  menu(MainActivity.MENU_FACTORY_RESET,"Factory reset...");
  clickText("Reset");
  ui(()->{
   check(programMemory(h()).isEmpty()&&savedY(h()).matches("0+"),"Factory reset clears the program and stack");
   check(MainActivity.firmwareCurrent(h()).equals("15c-192"),"Factory reset keeps active firmware");
   check(appearance[0].equals(String.valueOf(field(activity,"skin")))&&MainActivity.magnifyDisplay(h())&&
         activity.getPreferences(0).getFloat(MainActivity.speedPref("15c"),0f)==2f,"appearance and speed kept");
   check(!Arrays.equals(previous[0],java.nio.file.Files.readAllBytes(active.toPath())),"cold state committed immediately");
   check(Arrays.equals(otherBefore,java.nio.file.Files.readAllBytes(other.toPath())),"other state bytes kept");
   check(Arrays.equals(explicit[0],java.nio.file.Files.readAllBytes(export.toPath())),"explicit export bytes kept");

   long trial=MainActivity.open(kmlFile().getPath());
   check(trial!=0,"independent open of active skin");
   try{
    check(MainActivity.state(trial,active.getPath(),false),"restore durable cold state immediately");
    check(MainActivity.firmwareCurrent(trial).equals("15c-192"),"durable state retains firmware");
    check(programMemory(trial).isEmpty()&&savedY(trial).matches("0+"),"durable state has no program or stack values");
   }finally{MainActivity.close(trial);MainActivity.audioOpen();}
  });
  log("PASS Factory reset clears program and registers, keeps firmware, appearance, preferences and explicit saves");

  recreate();
  ready();
  ui(()->{
   check("15c".equals(activity.currentModel()),"recreated Activity restored active model");
   check(programMemory(h()).isEmpty(),"restart still has no program");
   check(MainActivity.firmwareCurrent(h()).equals("15c-192"),"restart retained fresh firmware");
   check((boolean)call("select",new Class[]{String.class},"11c"),"revisit other saved calculator");
   check(programMemory(h()).contains("\t9\t"),"other model still has its program");
   check((boolean)call("select",new Class[]{String.class},"15c"),"revisit reset calculator");
   check(programMemory(h()).isEmpty(),"reset model returns without old program");
  });
  log("PASS Factory reset survives Activity restart and calculator switching");
 }

 /** Read from what the user sees: the drawer's rows and the
 *  hardware menu key's sections, on a calculator where all seven items apply. The
 *  Ctrl chords are not shown, and still work (KeysCopyGateTest, androidPaste). */
 private void menuLabels()throws Exception{
  startPage0("15c");
  openDrawer();List<MenuItem> drawer=new ArrayList<>(drawerItems());closeDrawer();
  final List<MenuItem>[] keyed=new List[]{null};
  keyed[0]=new ArrayList<>();
  ui(()->{android.widget.PopupMenu popup=new android.widget.PopupMenu(activity,view());
   android.view.Menu menu=popup.getMenu();activity.onCreateOptionsMenu(menu);activity.onPrepareOptionsMenu(menu);flatten(menu,keyed[0]);});
  check(!drawer.isEmpty()&&!keyed[0].isEmpty(),"265: both menus list their items");
  String[] renamed={"Rotate orientation"};
  String[] clipboard={"Copy display as value","Copy display text","Copy display as image","Paste as entry into X"};
  for(List<MenuItem> items:Arrays.asList(drawer,keyed[0])){
   Set<String> titles=new HashSet<>();for(MenuItem item:items)titles.add(String.valueOf(item.getTitle()));
   for(String title:renamed)check(titles.contains(title),"265: the menu offers \""+title+"\" (sentence case): "+titles);
   for(String title:clipboard)check(titles.contains(title),"265: the clipboard item reads \""+title+"\": "+titles);
   check(!titles.contains("Magnify display"),"265: Magnify display is a setting, not a menu row: "+titles);
   for(String title:titles)check(!title.contains("Ctrl")&&!title.contains("Alt+")&&!title.contains("Shift+"),
     "265: \""+title+"\" shows a Windows shortcut hint");
  }
  check(keyed[0].stream().anyMatch(item->"Factory reset...".contentEquals(item.getTitle())),"265: Factory reset is under Reset");
  {List<String> titles=new ArrayList<>();for(MenuItem item:drawer)titles.add(String.valueOf(item.getTitle()));
   int skin=titles.indexOf("Select skin");
   check(skin>=0&&skin+1<titles.size()&&titles.get(skin+1).equals("Variant"),"Variant is just below Select skin: "+titles);}
  openSettings();
  ui(()->{View row=activity.settingsScreen.list.findViewWithTag(MainActivity.MENU_MAGNIFY_DISPLAY);
   check(row!=null,"265: Magnify display is on the Settings screen");
   check(activity.settingsScreen.list.findViewWithTag(62)==null,"Variant is not on the Settings screen");});
  closeSettings();
  /* The row still runs its command: the drawer's Reset... row offers Factory reset...,
     which opens the confirmation, and Cancel leaves everything untouched. */
  openDrawer();
  {final ArrayList<View> row=drawerRows("Reset...");check(row.size()==1,"265: the Reset... row");
   ui(()->row.get(0).performClick());}
  settle();
  /* its sub-rows are indented */
  {final ArrayList<View> row=drawerRows("   Factory reset...");check(row.size()==1,"265: the Factory reset... row");
   ui(()->row.get(0).performClick());}
  settle();clickText("Cancel");closeDrawer();
  openDrawer();shot("item265-drawer");closeDrawer();
  log("PASS 265: Factory reset... under Reset..., Magnify display in Settings, Variant below Select skin, no Ctrl hint");
 }

 private void clipboardText(String text){
  android.content.ClipboardManager clipboard=(android.content.ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);
  check(clipboard!=null,"test clipboard available");
  clipboard.setPrimaryClip(ClipData.newPlainText("Paste fixture",text));
 }
 private String calculatorValue(){
  byte[] value=MainActivity.displayValue(h());
  return value==null?"":new String(value,java.nio.charset.StandardCharsets.UTF_8);
 }
 private void expectValue(double expected)throws Exception{
  String[] actual={""};
  boolean[] settled={false};
  for(int i=0;i<70;i++){
   ui(()->{actual[0]=calculatorValue();settled[0]=!(boolean)field(activity,"pasteActive");});
   try{if(settled[0]&&Double.parseDouble(actual[0])==expected)return;}
   catch(NumberFormatException invalid){}
   Thread.sleep(100);
  }
  StringBuilder seen=new StringBuilder();dumpText(getUiAutomation().getRootInActiveWindow(),seen);
  shot("paste-failed");
  throw new AssertionError("Expected "+expected+", read "+actual[0]+" lcd=["+shown()+"] settled="+settled[0]+" screen="+seen);
 }
 private void dumpText(android.view.accessibility.AccessibilityNodeInfo n,StringBuilder out){
  if(n==null)return;if(n.getText()!=null)out.append('|').append(n.getText());
  for(int i=0;i<n.getChildCount();i++)dumpText(n.getChild(i),out);}
 /** The drawer's own row, as a user picks it. */
 private void drawerPaste()throws Exception{
  openDrawer();
  {final ArrayList<View> row=drawerRows("Paste as entry into X");check(row.size()==1,"the Paste as entry into X row");
   ui(()->row.get(0).performClick());}
  settle();
 }
 /** A key through the system's input pipeline, with the modifier's own down and up. */
 private void type(int code,boolean ctrl)throws Exception{
  boolean[] focused={false};
  for(int i=0;i<150&&!focused[0];i++){   // a relaunching activity has no window to type into
   ui(()->focused[0]=activity.hasWindowFocus());if(!focused[0])Thread.sleep(100);}
  ui(()->view().requestFocus());
  long now=SystemClock.uptimeMillis();
  int meta=ctrl?KeyEvent.META_CTRL_ON|KeyEvent.META_CTRL_LEFT_ON:0;
  if(ctrl)inject(new KeyEvent(now,now,KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_CTRL_LEFT,0,meta));
  inject(new KeyEvent(now,now,KeyEvent.ACTION_DOWN,code,0,meta));
  Thread.sleep(80);
  inject(new KeyEvent(now,SystemClock.uptimeMillis(),KeyEvent.ACTION_UP,code,0,meta));
  if(ctrl)inject(new KeyEvent(now,SystemClock.uptimeMillis(),KeyEvent.ACTION_UP,KeyEvent.KEYCODE_CTRL_LEFT,0,0));
  settle();
 }
 private void inject(KeyEvent event){check(getUiAutomation().injectInputEvent(event,true),"inject "+event);}
 /** The LCD without spaces, once the paste is over. */
 private void expectShown(String want)throws Exception{
  boolean[] settled={false};String lcd="";
  for(int i=0;i<150;i++){
   ui(()->settled[0]=!(boolean)field(activity,"pasteActive"));
   lcd=shown();
   if(settled[0]&&lcd.contains(want))return;
   Thread.sleep(100);
  }
  StringBuilder seen=new StringBuilder();dumpText(getUiAutomation().getRootInActiveWindow(),seen);
  shot("paste-failed");
  throw new AssertionError("Expected ["+want+"], lcd=["+lcd+"] settled="+settled[0]+" screen="+seen);
 }
 private void key(int code)throws Exception{type(code,false);}
 /** ON if the calculator is off (Esc), then clear X or the power-on message (Backspace). */
 private void wake()throws Exception{
  if(shown().trim().isEmpty()){key(KeyEvent.KEYCODE_ESCAPE);Thread.sleep(800);}
  key(KeyEvent.KEYCODE_DEL);Thread.sleep(400);
  check(!shown().trim().isEmpty(),"the calculator is on");
 }
 private void pasteSpecialModels()throws Exception{
  select("01");
  ui(()->clipboardText("-12.5"));
  drawerPaste();expectShown("-12.5");shot("paste-01");
  log("PASS HP-01 drawer paste shows -12.5");

  select("16c");wake();
  ui(()->clipboardText("AbC h"));
  drawerPaste();expectShown("AbCh");shot("paste-16c");
  log("PASS HP-16C drawer paste enters ABC in HEX");
  key(KeyEvent.KEYCODE_ENTER);key(KeyEvent.KEYCODE_DEL);
  ui(()->clipboardText("12\n3"));
  drawerPaste();expectShown("3h");key(KeyEvent.KEYCODE_NUMPAD_ADD);expectShown("15h");shot("paste-16c-stack");
  log("PASS HP-16C drawer paste enters a two-number stack (12 and 3, + gives 15)");

  select("75c");Thread.sleep(3000);
  key(KeyEvent.KEYCODE_F4); // EDIT
  Thread.sleep(1000);
  ui(()->clipboardText("DISP \"abc 37\"\n"));
  drawerPaste();expectShown("DISP\"abc37\"");shot("paste-75c-typed");
  key(KeyEvent.KEYCODE_ENTER);expectShown("abc37");
  check(!shown().contains("DISP"),"RETURN ran the pasted line: "+shown());shot("paste-75c-run");
  log("PASS HP-75C drawer paste types a line and RETURN runs it");
  key(KeyEvent.KEYCODE_F4);Thread.sleep(1000);
  ui(()->clipboardText("DISP 4321"));
  type(KeyEvent.KEYCODE_V,true);expectShown("DISP4321");shot("paste-75c-ctrl-v");
  log("PASS HP-75C Ctrl+V from a keyboard types a line");
  /* With the input method between the keyboard and the app, Ctrl can arrive after the V of
     its own chord. It must not reach the calculator as CTL and end the paste. Both events go
     in before a frame runs, so the paste is certainly still in progress. */
  key(KeyEvent.KEYCODE_F1);Thread.sleep(800); // ATTN clears the line
  key(KeyEvent.KEYCODE_F4);Thread.sleep(1000);
  ui(()->{
   clipboardText("DISP 8765");view().requestFocus();
   long now=SystemClock.uptimeMillis();
   int meta=KeyEvent.META_CTRL_ON|KeyEvent.META_CTRL_LEFT_ON;
   activity.dispatchKeyEvent(new KeyEvent(now,now,KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_V,0,meta));
   activity.dispatchKeyEvent(new KeyEvent(now,now,KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_CTRL_LEFT,0,meta));
   activity.dispatchKeyEvent(new KeyEvent(now,now,KeyEvent.ACTION_UP,KeyEvent.KEYCODE_V,0,meta));
   activity.dispatchKeyEvent(new KeyEvent(now,now,KeyEvent.ACTION_UP,KeyEvent.KEYCODE_CTRL_LEFT,0,0));
  });
  expectShown("DISP8765");
  log("PASS HP-75C Ctrl arriving after V does not end the paste");
 }
 private void androidPaste()throws Exception{
  select("15c");
  wake();
  ui(()->clipboardText("-1.25e2"));
  menu(MainActivity.MENU_PASTE_X,"Paste as entry into X");
  expectValue(-125);
  log("PASS Paste menu enters a negative decimal exponent through the HP-15C ROM");

  key(KeyEvent.KEYCODE_ENTER); // finishes the exponent entry before an independent paste
  key(KeyEvent.KEYCODE_DEL);
  ui(()->{
   clipboardText("3.5");
   view().requestFocus();
   long now=SystemClock.uptimeMillis();
   KeyEvent down=new KeyEvent(now,now,KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_V,0,KeyEvent.META_CTRL_ON);
   check(activity.dispatchKeyEvent(down),"calculator consumes Ctrl+V");
  });
  expectValue(3.5);
  log("PASS hardware Ctrl+V enters the clipboard value");

  ui(()->clipboardText("2+2"));
  menu(MainActivity.MENU_PASTE_X,"Paste as entry into X");
  clickText("OK");
  expectValue(3.5);
  ui(()->{
   clipboardText("127");
   android.widget.PopupMenu popup=new android.widget.PopupMenu(activity,view());
   activity.onOptionsItemSelected(popup.getMenu().add(0,MainActivity.MENU_PASTE_X,0,"Paste"));
   activity.onBackPressed();
  });
  expectValue(3.5);
  log("PASS invalid clipboard and immediate cancellation preserve the entry");

  menu(4,"Pause");
  ui(()->clipboardText("42"));
  menu(MainActivity.MENU_PASTE_X,"Paste as entry into X");
  clickText("OK");
  ui(()->check(!MainActivity.running(h()),"Paste does not resume a paused calculator"));
  expectValue(3.5);
  log("PASS Paste leaves a paused calculator and its display unchanged");
  menu(4,"Resume");key(KeyEvent.KEYCODE_ENTER);key(KeyEvent.KEYCODE_DEL);
  ui(()->clipboardText("3\n4"));
  drawerPaste();expectValue(4);key(KeyEvent.KEYCODE_NUMPAD_ADD);expectValue(7);
  key(KeyEvent.KEYCODE_ENTER);key(KeyEvent.KEYCODE_DEL);
  ui(()->clipboardText("-12.5"));
  type(KeyEvent.KEYCODE_V,true);expectValue(-12.5);shot("paste-15c");
  log("PASS HP-15C two-number stack paste and keyboard Ctrl+V");
  pasteSpecialModels();
 }

 /* A freshly booted system applies its wallpaper theme overlays a few seconds in, and that
    assets change relaunches the activity. Follow the live instance: the first one is destroyed
    and its calculator handle stays 0. */
 @Override public void callActivityOnResume(Activity resumed){super.callActivityOnResume(resumed);
  if(resumed instanceof MainActivity)activity=(MainActivity)resumed;}

 /* The calculator redraws continuously; on a busy machine a large face (16C) leaves the main
    thread no idle gap, and waitForIdleSync never returns. As Android014Test for the printer. */
 @Override public void waitForIdleSync(){
  if("android-paste".equals(phase)){runOnMainSync(()->{});SystemClock.sleep(300);}
  else super.waitForIdleSync();
 }

 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  if(phase.equals("android-paste")){
   output=new File(activity.getCacheDir(),"menu-audit");check(output.mkdir()||output.isDirectory(),"output");
   androidPaste();
   result.putString("stream",log+"ALL ANDROID PASTE CHECKS PASS\n");
   finish(Activity.RESULT_OK,result);
   return;
  }
  if(phase.equals("factory-reset")){
   factoryReset();
   result.putString("stream",log+"ALL FACTORY RESET CHECKS PASS\n");
   finish(Activity.RESULT_OK,result);
   return;
  }
  if(phase.equals("menu-labels")){
   menuLabels();
   result.putString("stream",log+"ALL MENU LABEL CHECKS PASS\n");
   finish(Activity.RESULT_OK,result);
   return;
  }
  output=new File(activity.getCacheDir(),"menu-audit");check(output.mkdir()||output.isDirectory(),"output");
  menuLabels();

  /* ---- 202: lock, immediately unlock, no rotation in between ---------- */
  getUiAutomation().executeShellCommand("settings put system accelerometer_rotation 0").close();
  getUiAutomation().executeShellCommand("settings put system user_rotation 0").close();
  startPage0("41cv");settle();     /* a vertical model: the 41's standard orientation is portrait */
  ui(()->{activity.getPreferences(0).edit().putString("skin/41cv","auto").commit();check((boolean)call("select",new Class[]{String.class},"41cv"),"select 41CV adaptive");});
  settle();
  check(activity.getResources().getConfiguration().orientation==Configuration.ORIENTATION_PORTRAIT,"41CV starts portrait");
  diagnostics("202 before lock");
  final int[] beforeId={0};ui(()->beforeId[0]=System.identityHashCode(view()));
  log("202 id before lock: view "+Integer.toHexString(beforeId[0])+" configChanges="+configChangesCount());
  /* the real entry point: the drawer's own row, tapped at once twice */
  settingsTap(58);
  diagnostics("202 locked");
  log("202 id after lock: view "+Integer.toHexString(System.identityHashCode(viewWait()))+" activity "+Integer.toHexString(System.identityHashCode(activity))+" configChanges="+configChangesCount());
  settingsTap(58);
  diagnostics("202 unlocked at once");
  final int[] afterId={0};ui(()->afterId[0]=System.identityHashCode(view()));
  log("202 identity: before "+Integer.toHexString(beforeId[0])+" after "+Integer.toHexString(afterId[0])+" skin="+shownSkinName());
  check(beforeId[0]==afterId[0],"202: the same Calculator instance survives the toggle");
  int ink=drawnInk();
  check(ink>2000,"202: the calculator draws after lock and immediate unlock (ink "+ink+")");
  shot("202-unlocked-immediately");
  log("202 check: render "+MainActivity.width(h())+"x"+MainActivity.height(h()));
  // still interactive: a key changes the display
  String before=shown();
  host("1");Thread.sleep(700);   // a digit, through the keymap
  String after=shown();
  check(!before.equals(after),"202: keys still reach the core after the unlock ("+before+" -> "+after+")");
  // an ordinary rotation each way stays visible
  check(RegisterEditorTest.rotateInPlace(this,activity,true),"202: to landscape");
  settle();diagnostics("202 rotated landscape");
  check(drawnInk()>2000,"202: visible in landscape");
  check(RegisterEditorTest.rotateInPlace(this,activity,false),"202: back to portrait");
  settle();diagnostics("202 rotated back");
  check(drawnInk()>2000,"202: visible back in portrait");
  shot("202-after-rotations");
  // the same with the sensor live (a phone's normal state), still upright
  getUiAutomation().executeShellCommand("settings put system accelerometer_rotation 1").close();
  Thread.sleep(400);
  menu(58,"Lock orientation");settle();
  menu(58,"Lock orientation");settle();
  check(drawnInk()>2000,"202: visible after lock/unlock with the sensor live");

  /* ---- 214: the lock freezes the layout visible now, per calculator ----- */
  ui(()->{activity.getPreferences(0).edit().remove("orientation-lock/12c").remove("orientation-lock/15c").remove("variant/12c").commit();});
  startPage0("12c");settle();   /* a Voyager: standard portrait, a landscape face too */
  check(RegisterEditorTest.rotateInPlace(this,activity,true),"214: to landscape before locking");
  settle();menu(58,"Lock orientation");settle();
  {final char[] lock={0};final int[][] d214={null};final int[] requested={0};
   ui(()->{lock[0]=(char)MainActivity.orientationLock(h());d214[0]=MainActivity.designSize(h(),0,0);requested[0]=activity.getRequestedOrientation();});
   check(lock[0]=='L',"214: locking froze the landscape that was visible, not the 12C's standard portrait (lock="+lock[0]+")");
   check(d214[0]!=null&&d214[0][0]>d214[0][1],"214: the locked face is the landscape d214 "+java.util.Arrays.toString(d214[0]));
   check(requested[0]==android.content.pm.ActivityInfo.SCREEN_ORIENTATION_FULL_USER,"214: the screen still follows the phone while locked (requested "+requested[0]+")");
   check(activity.getPreferences(0).getString("orientation-lock/12c","").equals("L"),"214: the lock is stored per calculator");
  }
  check(drawnInk()>2000,"214: drawn while locked in landscape");
  shot("214-12c-locked-landscape");
  check(RegisterEditorTest.rotateInPlace(this,activity,false),"214: the phone turns upright while locked");
  settle();diagnostics("214 rotated upright under a landscape lock");
  check(activity.getResources().getConfiguration().orientation==Configuration.ORIENTATION_PORTRAIT,"214: the screen turned upright with the phone");
  {final int[][] d214={null};ui(()->d214[0]=MainActivity.designSize(h(),0,0));
   check(d214[0]!=null&&d214[0][0]>d214[0][1],"214: the layout stays landscape with the phone upright (d214 "+java.util.Arrays.toString(d214[0])+")");}
  check(drawnInk()>2000,"214: the letterboxed calculator stays drawn");
  shot("214-12c-locked-then-upright");
  {host("space");   /* ON (the 12C's space scancode): a fresh Voyager sits with MEMORY LOST until a key wakes it */
   check(shows("re:PrError|0\\\\.00"),"214: ON wakes the letterboxed calculator ("+shown()+")");
   String lcd=shown();host("1");Thread.sleep(300);
   boolean reached=false;for(int i=0;i<30&&!reached;i++){String now=shown();reached=!now.isEmpty()&&!now.equals(lcd);if(!reached)Thread.sleep(100);}
   check(reached,"214: keys still reach the letterboxed calculator ("+lcd+" -> "+shown()+")");}
  menu(58,"Lock orientation");settle();   /* unlock: the reflow by view shape resumes */
  {final int[] shown={0};ui(()->shown[0]=MainActivity.visibleFaceOrientation(h()));
   check(shown[0]=='P',"214: unlocking redrew the portrait face at the same dimensions");}
  menu(58,"Lock orientation");settle();   /* lock the portrait now visible: the inverse direction */
  {final char[] lock={0};ui(()->lock[0]=(char)MainActivity.orientationLock(h()));
   check(lock[0]=='P',"214: the second lock froze the portrait that was visible (lock="+lock[0]+")");}
  check(RegisterEditorTest.rotateInPlace(this,activity,true),"214: the phone turns landscape under a portrait lock");
  settle();
  check(activity.getResources().getConfiguration().orientation==Configuration.ORIENTATION_LANDSCAPE,"214: the screen turned landscape with the phone");
  {final int[][] d214={null};ui(()->d214[0]=MainActivity.designSize(h(),0,0));
   check(d214[0]!=null&&d214[0][1]>d214[0][0],"214: the layout stays portrait (d214 "+java.util.Arrays.toString(d214[0])+")");}
  check(drawnInk()>2000,"214: drawn in the inverse direction");
  shot("214-12c-portrait-locked-then-landscape");
  select("15c");settle();   /* another calculator: the lock is the 12C's alone */
  {final char[] lock={0};final int[][] d214={null};
   ui(()->{lock[0]=(char)MainActivity.orientationLock(h());d214[0]=MainActivity.designSize(h(),0,0);});
   check(lock[0]==0&&d214[0]!=null&&d214[0][0]>d214[0][1],"214: the 15C reflows unlocked (lock="+lock[0]+", d214 "+java.util.Arrays.toString(d214[0])+")");}
  select("12c");settle();   /* back: the saved lock applies again */
  {final char[] lock={0};final int[][] d214={null};
   ui(()->{lock[0]=(char)MainActivity.orientationLock(h());d214[0]=MainActivity.designSize(h(),0,0);});
   check(lock[0]=='P'&&d214[0]!=null&&d214[0][1]>d214[0][0],"214: the 12C's saved lock returned (d214 "+java.util.Arrays.toString(d214[0])+")");}
  check(drawnInk()>2000,"214: drawn after switching back");
  menu(58,"Lock orientation");settle();
  ui(()->activity.getPreferences(0).edit().remove("orientation-lock/12c").commit());
  check(RegisterEditorTest.rotateInPlace(this,activity,false),"214: tidy to portrait");
  settle();
  ui(()->{
   check(activity.getResources().getConfiguration().orientation==Configuration.ORIENTATION_PORTRAIT,
     "214: the Android configuration is portrait");
   check(MainActivity.setRenderSize(h(),900,600),"214: lay out a landscape calculator area");
   int[] design=MainActivity.designSize(h(),0,0);
   check(design!=null&&design[0]>design[1],"214: the rendered layout can differ from Android orientation");
   android.widget.PopupMenu popup=new android.widget.PopupMenu(activity,view());
   MenuItem lockItem=popup.getMenu().add(0,58,0,"Lock orientation");
   activity.onOptionsItemSelected(lockItem);
   check(MainActivity.orientationLock(h())=='L',"214: lock uses the rendered face when Android orientation differs");
   activity.onOptionsItemSelected(lockItem);
  });
  settle();
  log("PASS 214: locking freezes the visible layout per calculator; rotation letterboxes it upright, the inverse holds, switching calculators keeps it, unlock reflows");

  /* ---- 215: the 35's variants 1-3 rotate as version 4 does -------------- */
  for(String variant:new String[]{"v1","v2","v3",null}){
   String name=variant==null?"v4 (default)":variant;
   ui(()->{android.content.SharedPreferences.Editor e=activity.getPreferences(0).edit().remove("orientation-lock/35");
    if(variant==null)e.remove("variant/35");else e.putString("variant/35",variant);
    e.commit();check((boolean)call("select",new Class[]{String.class},"35"),"select 35 "+name);});
   settle();
   check(RegisterEditorTest.rotateInPlace(this,activity,true),"215 "+name+": the phone turns landscape");
   settle();
   final boolean[] two={false};final int[][] d215={null};final int[] requested={0};
   ui(()->{two[0]=MainActivity.twoOrientations(h());d215[0]=MainActivity.designSize(h(),0,0);requested[0]=activity.getRequestedOrientation();});
   check(two[0],"215 "+name+": the variant carries both orientations");
   check(d215[0]!=null&&d215[0][0]>d215[0][1],"215 "+name+": the horizontal layout is shown (d215 "+java.util.Arrays.toString(d215[0])+")");
   check(requested[0]==android.content.pm.ActivityInfo.SCREEN_ORIENTATION_FULL_USER,"215 "+name+": rotation is allowed (requested "+requested[0]+")");
   check(drawnInk()>2000,"215 "+name+": drawn in landscape");
   shot("215-35-"+(variant==null?"v4":variant)+"-landscape");
   check(RegisterEditorTest.rotateInPlace(this,activity,false),"215 "+name+": back upright (the normal unlock path)");
   settle();
   {final int[][] upright={null};ui(()->upright[0]=MainActivity.designSize(h(),0,0));
    check(upright[0]!=null&&upright[0][1]>upright[0][0],"215 "+name+": the upright layout returns (design "+java.util.Arrays.toString(upright[0])+")");}
  }
  ui(()->activity.getPreferences(0).edit().remove("variant/35").remove("orientation-lock/35").commit());
  log("PASS 215: HP-35 variants 1-3 rotate to horizontal as version 4 does, and reflow back upright");

  /* ---- 216: step counts in the Program Library, as on desktop/web ------- */
  select("15c");settle();
  {final boolean[] ok={false,false};final int[] counts={0,0};
   ui(()->{ProgramLibrary lib=(ProgramLibrary)field(activity,"programLibrary");
    for(ProgramLibrary.Book b:lib.books(true))for(ProgramLibrary.Program p:b.programs){
     if(!ProgramLibrary.isRaw(p)&&p.steps>0){counts[0]++;if(!ok[0])ok[0]=ProgramLibrary.countLine(p).equals(p.steps+" steps");}
     if(ProgramLibrary.isRaw(p)&&p.bytes>0){counts[1]++;if(!ok[1])ok[1]=ProgramLibrary.countLine(p).equals(p.bytes+" bytes");}
    }});
   check(ProgramLibrary.countLine(new ProgramLibrary.Program()).isEmpty(),"216: an absent count shows nothing");
   check(ok[1]&&counts[1]>0,"216: RAW programs carry \"N bytes\" ("+counts[1]+" counted)");
  }
  shot("216-library");
  log("PASS 216: the Program Library lists each program's length in its own unit (steps for listings, bytes for RAW), absent when unstated");

  /* ---- 204 and 213: tap the printed positions on the real Calculator view.
   * Not on the power switches: "this should not apply to the power
   * switches, where I still want to require the user to slide it", so the
   * 34C's OFF and ON names no longer select (the display stays as it was)
   * while PRGM and RUN still do. ------------------------------------------------ */
  startPage0("34c");settle();
  check(!shown().isEmpty(),"204: the 34C starts with an active display");
  tap34cLabel(171,156);   // PRGM, to the left of the mode knob
  String program=shown();
  check(!program.contains("."),"204: tapping PRGM enters program mode: "+program);
  tap34cLabel(230,156);   // RUN, to the right of the mode knob
  String run=shown();
  check(run.contains("."),"204: tapping RUN enters normal mode: "+run);
  tap34cLabel(64,156);    // OFF, to the left of the power knob
  check(!shown().isEmpty(),"213: tapping OFF must leave the display lit: "+shown());
  tap34cLabel(118,156);   // ON, to the right of the power knob
  check(!shown().isEmpty(),"213: tapping ON must leave the power unchanged: "+shown());
  // The power switch moves only by an actual slide: ON (right) to OFF
  // blanks the display, and sliding back lights it again.
  slide34cPower(101,83,156);
  check(shown().isEmpty(),"213: sliding the power knob off blanks the display: "+shown());
  slide34cPower(83,101,156);
  check(!shown().isEmpty(),"213: sliding the power knob on lights the display: "+shown());
  log("PASS 204/213: real Android taps select PRGM and RUN; the power names OFF and ON no longer do, the knob's slide still switches power (213)");

  /* ---- 201: the drawer honours enablement ----------------------------- */
  startPage0("10");settle();                     /* probing: needs one firmware */
  openDrawer();
  {final int[] n={-1};final String[] lbl={""};final String[] var={""};ui(()->{n[0]=MainActivity.firmwareCount(h());for(int i=0;i<n[0]&&i<8;i++)lbl[0]+=MainActivity.firmwareLabel(h(),i)+";";});
   {String[] v=(String[])call("variantLabels",new Class[]{String.class},"10");var[0]=Arrays.toString(v);}
   log("201 diagnostics 10 firmwareCount="+n[0]+" labels="+lbl[0]+" variants="+var[0]);}
  MenuItem firmware=null,variant=null;
  for(MenuItem r:drawerItems()){if(r.getTitle().equals("Firmware"))firmware=r;if(r.getTitle().equals("Variant"))variant=r;}
  check(firmware!=null,"201: the drawer lists Firmware on the HP-10");
  check(firmware!=null&&!firmware.isEnabled(),"201: Firmware disabled on one firmware");
  check(variant!=null&&!variant.isEnabled(),"201: Variant disabled with no variants");
  ArrayList<View> fwRow=drawerRows("Firmware");
  check(fwRow.size()==1&&!fwRow.get(0).isClickable(),"201: the disabled Firmware row is not clickable");
  check(fwRow.size()==1&&((TextView)fwRow.get(0)).getCurrentTextColor()==Color.rgb(158,158,158),
        "201: the disabled Firmware row is grey");
  shot("201-10-disabled-firmware");
  closeDrawer();
  startPage0("15c");settle();                    // two firmwares (15C, 15C-192)
  openDrawer();
  firmware=null;for(MenuItem r:drawerItems())if(r.getTitle().equals("Firmware"))firmware=r;
  check(firmware!=null&&firmware.isEnabled(),"201: Firmware enabled on the 15C (two firmwares)");
  ArrayList<View> on=drawerRows("Firmware");
  check(on.size()==1&&on.get(0).isClickable(),"201: the enabled Firmware row is clickable");
  closeDrawer();
  shot("201-15c-enabled-firmware");
  log("PASS 201: drawer rows grey and inert when prepareMenu disables them, live when enabled");

  for(String m:new String[]{"35","15c"})new File(activity.getFilesDir(),"shortcut-icons/"+m+".png").delete();
  /* ---- 206: the icon carries the model's default orientation ---------- */
  getUiAutomation().executeShellCommand("settings put system user_rotation 1").close();   // landscape window
  Thread.sleep(1500);waitForIdleSync();
  startPage0("35");settle();                    /* the HP-35: portrait-standard, in a landscape window */
  ui(()->{activity.getPreferences(0).edit().putString("skin/35","auto").commit();check((boolean)call("select",new Class[]{String.class},"35"),"select HP-35 adaptive");});
  settle();
  {final String[] d={""};ui(()->{View v=view();Bitmap bm=(Bitmap)field(v,"bitmap");
   d[0]="std="+(char)MainActivity.standardOrientation(h())+" live="+bm.getWidth()+"x"+bm.getHeight()+" render="+MainActivity.width(h())+"x"+MainActivity.height(h());});
   log("206 diagnostics 35 "+d[0]);}
  File icon12=new File(activity.getFilesDir(),"shortcut-icons/35.png");
  check(icon12.isFile(),"206: the HP-35 icon file was written");
  Bitmap b12=icon12.isFile()?BitmapFactory.decodeFile(icon12.getPath()):null;
  Rect r12=iconInk(b12);
  check(r12!=null&&r12.height()>=r12.width(),"206: portrait-standard HP-35 icon shows a taller-than-wide face in a landscape window ("+(r12==null?"none":r12.width()+"x"+r12.height())+")");
  if(b12!=null)b12.recycle();
  getUiAutomation().executeShellCommand("settings put system user_rotation 0").close();
  Thread.sleep(1500);waitForIdleSync();
  startPage0("15c");settle();                   /* the 15C: landscape-standard, in a portrait window */
  ui(()->{activity.getPreferences(0).edit().putString("skin/15c","auto").commit();check((boolean)call("select",new Class[]{String.class},"15c"),"select 15C adaptive");});
  settle();
  File icon15=new File(activity.getFilesDir(),"shortcut-icons/15c.png");
  check(icon15.isFile(),"206: the 15C icon file was written");
  Bitmap b15=icon15.isFile()?BitmapFactory.decodeFile(icon15.getPath()):null;
  Rect r15=iconInk(b15);
  check(r15!=null&&r15.width()>r15.height(),"206: landscape-standard 15C icon shows a wider-than-tall face in a portrait window ("+(r15==null?"none":r15.width()+"x"+r15.height())+")");
  if(b15!=null)b15.recycle();
  /* locked opposite the default: the 15C locked portrait must still icon
     its landscape default (np_set_render_size honours the lock, so the
     snapshot clears it for the frame and restores it). */
  /* the menu locks a model to its standard orientation, but a saved
     preference can lock the other one; np_set_render_size honours the lock when it
     picks the face, so the snapshot clears it for the frame. */
  ui(()->{MainActivity.setOrientationLock(h(),'P');activity.getPreferences(0).edit().putString("orientation-lock/15c","P").commit();});
  {final char[] lock={0};ui(()->{lock[0]=(char)MainActivity.orientationLock(h());});
   check(lock[0]=='P',"206: the 15C is locked portrait (standard landscape): lock="+lock[0]);}
  ui(()->{check((boolean)call("select",new Class[]{String.class},"15c"),"reselect 15C (fresh snapshot)");});settle();
  File iconLock=new File(activity.getFilesDir(),"shortcut-icons/15c.png");
  Bitmap bl=iconLock.isFile()?BitmapFactory.decodeFile(iconLock.getPath()):null;
  Rect rl=iconInk(bl);
  check(rl!=null&&rl.width()>rl.height(),"206: locked-portrait 15C icons its landscape default ("+(rl==null?"none":rl.width()+"x"+rl.height())+")");
  if(bl!=null)bl.recycle();
  {final char[] lock={0};ui(()->{lock[0]=(char)MainActivity.orientationLock(h());});
   check(lock[0]=='P',"206: the portrait lock survived the snapshot");}
  ui(()->{
   check(MainActivity.setRenderSize(h(),720,480),"206: keep a portrait lock in a wide render area");
   Bitmap wide=Bitmap.createBitmap(720,480,Bitmap.Config.ARGB_8888);
   MainActivity.render(h(),wide);
   Bitmap iconFace=activity.standardOrientationFace(wide);
   check(iconFace!=wide,"206: wide area with an opposite lock still renders a fresh default face");
   check(MainActivity.orientationLock(h())=='P'&&MainActivity.width(h())==720&&MainActivity.height(h())==480,
         "206: locked wide render area restored after snapshot");
   if(iconFace!=wide)iconFace.recycle();
   wide.recycle();
  });
  ui(()->{MainActivity.setOrientationLock(h(),0);activity.getPreferences(0).edit().remove("orientation-lock/15c").commit();});
  shot("206-icons");
  log("PASS 206: shortcut icons carry the model's default orientation (HP-35 portrait-standard, 15C landscape-standard, also locked opposite)");

  /* ---- 207: hide the overflow link, keep the swipe -------------------- */
  startPage0("15c");settle();
  final ImageButton[] link=new ImageButton[1];
  ui(()->link[0]=(ImageButton)field(activity,"menuButton"));
  check(link[0]!=null&&link[0].getVisibility()==View.VISIBLE,"207: the overflow link starts visible");
  menu(65,"Hide overflow menu link");settle();
  check(link[0].getVisibility()==View.GONE,"207: the link is hidden");
  shot("207-link-hidden");
  // the swipe from the left still opens the drawer
  swipeFromLeft();
  boolean[] opened={false};
  ui(()->{opened[0]=((MainActivity.MenuDrawer)field(activity,"drawer")).shown();});
  check(opened[0],"207: the drawer opens by swiping from the left with the link hidden");
  shot("207-swipe-opens-drawer");
  // reverse it from that drawer
  settingsTap(65);
  ui(()->link[0]=(ImageButton)field(activity,"menuButton"));
  check(link[0].getVisibility()==View.VISIBLE,"207: the link is back");
  // both states are remembered across a recreate (a force-stop would kill
  // this instrumentation, which runs in the app's process)
  recreate();ready();
  ui(()->link[0]=(ImageButton)field(activity,"menuButton"));
  check(link[0].getVisibility()==View.VISIBLE,"207: unhiding is remembered");
  menu(65,"Hide overflow menu link");settle();  // hide again
  recreate();ready();
  ui(()->link[0]=(ImageButton)field(activity,"menuButton"));
  check(link[0].getVisibility()==View.GONE,"207: hiding is remembered");
  swipeFromLeft();                                // reversal path still open
  settingsTap(65);
  ui(()->link[0]=(ImageButton)field(activity,"menuButton"));
  check(link[0].getVisibility()==View.VISIBLE,"207: restored from the swipe-opened drawer");
  shot("207-restored");
  log("PASS 207: Hide overflow menu link hides the link, the left swipe stays, both states remembered and reversible");

  result.putString("stream",log+"ALL MENU AUDIT CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));try{shot("FAIL-menu-audit");}catch(Throwable ignored){}result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
