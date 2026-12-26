/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.os.Bundle;
import android.os.Looper;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.ListView;
import android.widget.PopupMenu;
import android.widget.Spinner;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.Locale;
import java.util.HashSet;

/** Program Memory on the Android debug APK with its packaged calculator ROMs. */
public final class ProgramMemoryTest extends FinalArtifactTest {
 private ProgramMemory memory(){return activity.programMemory;}
 private Spinner programs()throws Exception{return (Spinner)field(memory(),"programs");}
 private Spinner instructions()throws Exception{return (Spinner)field(memory(),"mnemonicPicker");}
 private ListView rows()throws Exception{return (ListView)field(memory(),"list");}

 private void openTool()throws Exception{
  ui(()->{
   PopupMenu anchor=new PopupMenu(activity,view());
   activity.populateMenu(anchor.getMenu(),false);
   activity.prepareMenu(anchor.getMenu());
   android.view.MenuItem item=anchor.getMenu().findItem(MainActivity.MENU_PROGRAM_MEMORY);
   check(item.isVisible(),"Program memory is in the Debug menu");
   check(activity.onOptionsItemSelected(item),"Program memory command handled");
   AlertDialog dialog=(AlertDialog)field(memory(),"dialog");
   if(activity.sidePaneOpen())
    check(activity.sidePaneShowing(MainActivity.PANE_PROGRAMS)&&dialog==null,"Program memory opens in the side pane");
   else
    check(dialog!=null&&dialog.isShowing(),"Program memory dialog opens");
  });
 }

 private void hp95c()throws Exception{
  select("95c");
  ui(()->{
   StringBuilder text=new StringBuilder("model: 95c\nA-001  1  1\n");
   for(int i=1;i<200;i++)text.append(String.format(Locale.US,"D-%03d  7  7\n",i));
   String message=MainActivity.programLoad(h(),text.toString(),true);
   check(MainActivity.programStatus()==0,message);
   MainActivity.pause(h(),true);
  });
  byte[][] before={null};
  ui(()->before[0]=MainActivity.displayText(h()));
  openTool();
  ui(()->{
   check(instructions()!=null,"HP-95C instruction picker");
   check(programs().getCount()==4,"four slots in selector");
   for(int i=0;i<4;i++)
    check(programs().getItemAtPosition(i).equals(String.valueOf((char)('A'+i))),"slot letter "+i);
   check(rows().getCount()==1&&rows().getItemAtPosition(0).toString().startsWith("A-001  1 "),"slot A step");
   programs().setSelection(1);
  });
  waitForIdleSync();
  ui(()->{
   check(rows().getCount()==0&&memory().lastMessage.contains("empty"),"slot B empty");
   programs().setSelection(3);
  });
  waitForIdleSync();
  ui(()->{
   check(rows().getCount()==199&&rows().getItemAtPosition(198).toString().startsWith("D-199  7 "),"slot D listing through last step");
   check(!MainActivity.running(h())&&Arrays.equals(before[0],MainActivity.displayText(h())),
    "reading preserves the paused HP-95C and its display");
   memory().close();
  });
  log("PASS HP-95C menu, all four slots, empty slot, full shared memory, paused state");
 }

 private void hp65()throws Exception{
  select("65");
  ui(()->check(MainActivity.card(h(),"",1),"load blank HP-65 magnetic card"));
  openTool();
  ui(()->{
   check(instructions()!=null && programs()==null,"HP-65 editor without program selector");
   check(rows().getCount()==100 && rows().getItemAtPosition(0).toString().startsWith("01  35 01 ") &&
         rows().getItemAtPosition(99).toString().startsWith("100  35 01 "),"cleared HP-65 shows all NOPs");
   memory().close();
   File card=new File(activity.getCacheDir(),"program-memory-test.prog");
   Files.write(card.toPath(),"PROG 7\n23\n11\n02\n41\n03\n61\n24\n".getBytes(StandardCharsets.US_ASCII));
   check(MainActivity.card(h(),card.getPath(),0),"load HP-65 magnetic card");
   MainActivity.pause(h(),true);
  });
  byte[][] before={null};
  ui(()->before[0]=MainActivity.displayText(h()));
  openTool();
  ui(()->{
   check(rows().getCount()==100 && rows().getItemAtPosition(0).toString().startsWith("01  23 ") &&
         rows().getItemAtPosition(6).toString().startsWith("07  24 ") &&
         rows().getItemAtPosition(7).toString().startsWith("08  35 01 "),"card and trailing NOP steps");
   check(!MainActivity.running(h())&&Arrays.equals(before[0],MainActivity.displayText(h())),
    "reading preserves the paused HP-65 and its display");
   memory().close();
  });
  log("PASS HP-65 editor, card load, 100 rows and paused state");
 }

 private void importRaw(String name,byte[] data)throws Exception{
  File file=new File(activity.getCacheDir(),name+".raw");
  Files.write(file.toPath(),data);
  check(MainActivity.program(h(),file.getPath(),false),"RAW import "+name);
 }

 private void hp41()throws Exception{
  select("41cx");
  Thread.sleep(1500); // Let the HP-41 initialize program memory before importing.
  openTool();
  ui(()->{
   check(instructions()!=null,"HP-41 instruction picker");
   check(programs().getCount()==0&&memory().lastMessage.contains("No programs"),"empty HP-41 catalog");
   memory().close();
   ByteArrayOutputStream raw=new ByteArrayOutputStream();
   for(int i=1;i<=70;i++){
    raw.write(new byte[]{(byte)0xc0,0,(byte)0xf4,0});
    raw.write(String.format(Locale.US,"P%02d",i).getBytes(StandardCharsets.US_ASCII));
    raw.write(new byte[]{0x25,(byte)0xc0,0,0x0d});
   }
   importRaw("catalog",raw.toByteArray());
   MainActivity.pause(h(),true);
  });
  byte[][] before={null};
  ui(()->before[0]=MainActivity.displayText(h()));
  openTool();
  ui(()->{
   check(programs().getCount()==70,"complete catalog after RAW import");
   programs().setSelection(69);
  });
  waitForIdleSync();
  ui(()->{
   check(rows().getCount()==3&&rows().getItemAtPosition(0).toString().endsWith("LBL \"P70\""),
    "selected program beyond the first 64 entries");
   check(!MainActivity.running(h())&&Arrays.equals(before[0],MainActivity.displayText(h())),
    "reading preserves the paused HP-41 and its display");
   memory().close();
  });
  log("PASS HP-41 menu, empty and 70-program catalogs, paused state");

  ui(()->{
   MainActivity.pause(h(),false);
   check(MainActivity.hp41New(h(),false),"clear the 70-program HP-41");
  });
  Thread.sleep(2200);
  ui(()->{
   ByteArrayOutputStream raw=new ByteArrayOutputStream();
   raw.write(new byte[]{(byte)0xc0,0,(byte)0xf4,0,'B','I','G'});
   for(int i=0;i<750;i++)raw.write(new byte[]{(byte)0xa7,0x43});
   raw.write(new byte[]{(byte)0xc0,0,0x0d});
   importRaw("long",raw.toByteArray());
  });
  openTool();
  ui(()->{
   check(rows().getCount()==752&&rows().getItemAtPosition(751).toString().endsWith(" END"),
    "long listing reaches END");
   check(MainActivity.running(h()),"running HP-41 stays running");
   memory().close();
  });
  log("PASS HP-41 752-line listing and running state");
 }

 private static Button button(View view,String label){
  if(view instanceof Button&&((Button)view).getText().toString().equals(label))return (Button)view;
  if(view instanceof ViewGroup){
   ViewGroup group=(ViewGroup)view;
   for(int i=0;i<group.getChildCount();i++){
    Button found=button(group.getChildAt(i),label);
    if(found!=null)return found;
   }
  }
  return null;
 }

 private void clickEditorButton(String label)throws Exception{
  Button control=button((View)field(memory(),"content"),label);
  check(control!=null&&control.isEnabled()&&control.performClick(),"click "+label);
 }

 private void chooseInstruction(String label)throws Exception{
  Spinner picker=instructions();
  for(int i=0;i<picker.getCount();i++)
   if(picker.getItemAtPosition(i).equals(label)){picker.setSelection(i);return;}
  throw new AssertionError("missing instruction "+label);
 }

 private void pickRow(int index)throws Exception{
  ListView list=rows();
  list.setItemChecked(index,true);
  check(list.performItemClick(list.getAdapter().getView(index,null,list),index,index),
   "select existing step "+index);
 }

 private void hp15c()throws Exception{
  select("15c");
  ui(()->{
   String message=MainActivity.programLoad(h(),"model: 15c\n01  33\n02  34\n03  43 15\n04  3\n",true);
   check(MainActivity.programStatus()==0,message);
  });
  openTool();
  ui(()->{
   Spinner picker=instructions();
   check(picker!=null&&programs()==null,"HP-15C mnemonic picker only");
   HashSet<Object> labels=new HashSet<>();
   for(int i=1;i<picker.getCount();i++)labels.add(picker.getItemAtPosition(i));
   check(picker.getCount()==701&&labels.size()==700,"700 distinct instructions");
   for(String label:new String[]{"33: R↓","43 33: g R↑","34: X⇄Y","43 15: g ∆%",
    "43 10: g x≤y?","43 30 6: g TEST 6 (x≠y?)","44 11 u: STO A (USER)"})
    check(labels.contains(label),"instruction label "+label);
   for(String code:new String[]{"22: ","42 20: ","42 33: ","43 31: ","44: "})
    check(labels.stream().noneMatch(label->label.toString().startsWith(code)),"omit non-stored token "+code);

   check(picker.getSelectedItemPosition()==0,"no instruction selected on open");
   check(rows().getCount()==4&&rows().getItemAtPosition(0).toString().contains("R↓"),"ROM mnemonic rows");
   pickRow(3);
   check(picker.getSelectedItem().equals("3: 3"),"display digit selects matching instruction");
   pickRow(0);
   check(picker.getSelectedItem().equals("33: R↓"),"rolled-down display selects matching instruction");
   chooseInstruction("43 33: g R↑");
   clickEditorButton("Change step");
   chooseInstruction("44 11 u: STO A (USER)");
   clickEditorButton("Insert step");
   check(rows().getCount()==5&&rows().getItemAtPosition(0).toString().contains("STO A (USER)"),"draft insert and change");
   clickEditorButton("Apply");
   check(MainActivity.progmemStatus()==0,memory().lastMessage);
   check(rows().getCount()==5&&rows().getItemAtPosition(0).toString().contains("44 11 u")&&
         rows().getItemAtPosition(0).toString().contains("STO A (USER)")&&
         rows().getItemAtPosition(1).toString().contains("g R↑")&&
         rows().getItemAtPosition(2).toString().contains("X⇄Y")&&
         rows().getItemAtPosition(3).toString().contains("g ∆%"),"Unicode and USER round trip after Apply");
   check(picker.getSelectedItemPosition()==0,"Apply reloads and clears selection");
   pickRow(0);
   check(picker.getSelectedItem().equals("44 11 u: STO A (USER)"),"readback selects USER option");
   clickEditorButton("Remove step");
   check(picker.getSelectedItem().equals("43 33: g R↑"),"Remove selects the following step's instruction");
   clickEditorButton("Apply");
   check(MainActivity.progmemStatus()==0&&rows().getCount()==4,memory().lastMessage);
   memory().close();
  });
  log("PASS HP-15C mnemonic choices, Unicode, row selection, insert/change/remove and USER ROM round trip");
 }

 private void hp6797(String model,int count,String initial,String replacement,String... extra)throws Exception{
  select(model);
  ui(()->{
   String message=MainActivity.programLoad(h(),"model: "+model+"\n001  "+
    initial.substring(0,initial.indexOf(':'))+"\n002  4\n",true);
   check(MainActivity.programStatus()==0,message);
  });
  openTool();
  ui(()->{
   Spinner picker=instructions();
   check(picker!=null&&programs()==null,"HP-"+model+" mnemonic picker");
   HashSet<Object> labels=new HashSet<>();
   for(int i=1;i<picker.getCount();i++)labels.add(picker.getItemAtPosition(i));
   check(picker.getCount()==count+1&&labels.size()==count,"HP-"+model+" distinct instructions");
   for(String label:extra)check(labels.contains(label),"HP-"+model+" instruction "+label);
   int loadedRows=rows().getCount();
   check(loadedRows>=2,"HP-"+model+" initial steps: "+memory().lastMessage);
   pickRow(1);
   check(picker.getSelectedItem().equals("04: 4"),"HP-"+model+" digit reselects the padded choice");
   pickRow(0);
   check(picker.getSelectedItem().equals(initial),"HP-"+model+" initial instruction selected");
   chooseInstruction(replacement);
   clickEditorButton("Change step");
   clickEditorButton("Apply");
   check(MainActivity.progmemStatus()==0,memory().lastMessage);
   String row=rows().getItemAtPosition(0).toString();
   String[] fields=replacement.split(": ",2);
   check(rows().getCount()==loadedRows&&row.contains(fields[0])&&row.endsWith(fields[1]),
    "HP-"+model+" ROM readback of "+replacement+": "+row);
   pickRow(0);
   check(picker.getSelectedItem().equals(replacement),"HP-"+model+" stored replacement selected");
   memory().close();
  });
  log("PASS HP-"+model+" "+count+" mnemonic choices, selection and ROM round trip of "+replacement);
 }

 private void voyagerPickers()throws Exception{
  select("12c");
  ui(()->{
   String message=MainActivity.programLoad(h(),"model: 12c\n01  43 33 05\n02  1\n",true);
   check(MainActivity.programStatus()==0,message);
  });
  openTool();
  ui(()->{
   Spinner picker=instructions();
   check(picker!=null&&picker.getCount()==256,"HP-12C has 255 instructions");
   pickRow(0);
   check(picker.getSelectedItem().equals("43 33 05: g GTO 05"),"HP-12C two-digit branch selection");
   pickRow(1);
   chooseInstruction("42 21: f BOND PRICE");
   clickEditorButton("Insert step");
   check(rows().getItemAtPosition(0).toString().endsWith("g GTO 06"),"shifted HP-12C branch label");
   check(rows().getItemAtPosition(1).toString().endsWith("f BOND PRICE"),"HP-12C draft instruction label");
   clickEditorButton("Apply");
   check(MainActivity.progmemStatus()==0,memory().lastMessage);
   pickRow(0);
   check(picker.getSelectedItem().equals("43 33 06: g GTO 06"),"HP-12C reads back and reselects the shifted branch");
   memory().close();
  });
  log("PASS HP-12C picker, branch renumbering and ROM readback");

  select("16c");
  ui(()->{
   String message=MainActivity.programLoad(h(),"model: 16c\n01  44 .D\n",true);
   check(MainActivity.programStatus()==0,message);
  });
  openTool();
  ui(()->{
   Spinner picker=instructions();
   check(picker!=null&&picker.getCount()==244,"HP-16C has 243 instructions");
   pickRow(0);
   check(picker.getSelectedItem().equals("44 .d: STO .D"),"HP-16C selects the ROM's hex spelling");
   chooseInstruction("44 .b: STO .B");
   clickEditorButton("Change step");
   clickEditorButton("Apply");
   check(MainActivity.progmemStatus()==0,memory().lastMessage);
   check(rows().getItemAtPosition(0).toString().endsWith("STO .B"),"HP-16C ROM hex readback");
   pickRow(0);
   check(picker.getSelectedItem().equals("44 .b: STO .B"),"HP-16C reselects the dotted register");
   memory().close();
  });
  log("PASS HP-16C picker, hexadecimal labels and ROM readback");
 }

 private void spicePicker()throws Exception{
  select("33c");
  ui(()->{
   String message=MainActivity.programLoad(h(),"model: 33c\n01  13 05\n02  1\n",true);
   check(MainActivity.programStatus()==0,message);
  });
  openTool();
  ui(()->{
   Spinner picker=instructions();
   check(picker!=null&&picker.getCount()==251,"HP-33C has 250 instructions");
   pickRow(0);
   check(picker.getSelectedItem().equals("13 05: GTO 05"),"HP-33C selects the padded branch address");
   pickRow(1);
   clickEditorButton("Remove step");
   check(rows().getItemAtPosition(0).toString().endsWith("GTO 04"),"shifted HP-33C branch label");
   clickEditorButton("Apply");
   check(MainActivity.progmemStatus()==0,memory().lastMessage);
   pickRow(0);
   check(picker.getSelectedItem().equals("13 04: GTO 04"),"HP-33C reselects the shifted branch after ROM readback");
   memory().close();
  });
  log("PASS HP-33C picker, branch renumbering and ROM readback");
 }

 private void hp19cAnd55()throws Exception{
  hp6797("19c",237,"13 12: GSB i","45 51 12: STO × i","45 31 .5: STO − .5","25 65: g SPACE");
  select("55");
  ui(()->{
   String message=MainActivity.programLoad(h(),
    "model: 55\n01. 31\n02. 12\n03. 32\n04. 12\n05. 31\n06. -09\n07. 84\n",true);
   check(MainActivity.programStatus()==0,message);
  });
  openTool();
  ui(()->{
   Spinner picker=instructions();
   check(picker!=null&&picker.getCount()==83,"HP-55 offers 82 stored choices and a prompt");
   check(rows().getItemAtPosition(1).toString().endsWith("f sin")&&
         rows().getItemAtPosition(3).toString().endsWith("g sin⁻¹")&&
         rows().getItemAtPosition(5).toString().endsWith("f x≤y? GTO 09"),
    "HP-55 rows show the functions of the separately stored shifts");
   pickRow(5);
   chooseInstruction("-01: f x≤y? GTO 01");
   pickRow(3);
   chooseInstruction("13: g cos⁻¹");
   pickRow(1);
   chooseInstruction("42: f √x");
   clickEditorButton("Change step");
   clickEditorButton("Apply");
   check(MainActivity.progmemStatus()==0,memory().lastMessage);
   check(rows().getItemAtPosition(0).toString().endsWith("f")&&
         rows().getItemAtPosition(1).toString().endsWith("f √x"),
    "HP-55 applies the shift and square root as separate steps");
   memory().close();
  });
  log("PASS HP-55 separate shift codes, contextual picker and row labels, and ROM round trip");
 }

 private void editor()throws Exception{
  select("25c");
  openTool();
  ui(()->{
   check(MainActivity.progmemSupported(h())&&!MainActivity.progmemReadOnly(h()),"HP-25C is editable");
   Spinner picker=instructions();
   check(programs()==null&&picker!=null,"HP-25C picker");
   check(picker.getCount()==194,"HP-25C picker has 193 instructions and a prompt");
   chooseInstruction("14 51: f x≥y?");
   memory().close();
  });
  select("35");
  ui(()->check(!MainActivity.progmemSupported(h()),"nonprogrammable model has no Program memory"));
  log("PASS HP-25C offers a mnemonic picker and HP-35 has no Program memory");
 }

 private void tablet()throws Exception{
  select("95c");
  ui(()->{
   activity.getPreferences(0).edit().putBoolean(MainActivity.SIDE_PANE,true)
    .putInt(MainActivity.SIDE_PANE_TOOL,MainActivity.PANE_DEBUGGER).commit();
   activity.applySidePane();
   StringBuilder text=new StringBuilder("model: 95c\n");
   for(int i=1;i<=200;i++)text.append(String.format(Locale.US,"D-%03d  7  7\n",i));
   String message=MainActivity.programLoad(h(),text.toString(),true);
   check(MainActivity.programStatus()==0,message);
  });
  openTool();
  ui(()->{
   check(programs().getCount()==4,"four slots in the side pane");
   programs().setSelection(3);
  });
  waitForIdleSync();
  ui(()->{
   check(rows().getCount()==200&&rows().getItemAtPosition(199).toString().startsWith("D-200  7 "),
    "full HP-95C slot in the side pane");
   check(MainActivity.running(h()),"side-pane viewing leaves the calculator running");
   activity.getPreferences(0).edit().remove(MainActivity.SIDE_PANE).remove(MainActivity.SIDE_PANE_TOOL).commit();
   activity.applySidePane();
  });
  log("PASS HP-95C side-pane routing, full 200-step slot and running calculator");
 }

 private void selectMenu(int id)throws Exception{
  PopupMenu menu=new PopupMenu(activity,view());
  activity.populateMenu(menu.getMenu(),true);
  activity.prepareMenu(menu.getMenu());
  android.view.MenuItem item=menu.getMenu().findItem(id);
  check(item!=null&&item.isVisible()&&activity.onOptionsItemSelected(item),"menu command "+id);
 }

 private void rotateForDraft(int rotation,int target)throws Exception{
  check(getUiAutomation().setRotation(rotation),"freeze display rotation "+rotation);
  for(int attempt=0;attempt<24;attempt++){
   boolean[] settled={false};
   ui(()->settled[0]=activity.getResources().getConfiguration().orientation==target);
   if(settled[0]){waitForIdleSync();return;}
   Thread.sleep(125);
  }
  throw new AssertionError("orientation did not change to "+target);
 }

 private void issue14()throws Exception{
  select("15c");
  ui(()->{
   PopupMenu menu=new PopupMenu(activity,view());
   activity.onCreateOptionsMenu(menu.getMenu());
   activity.prepareMenu(menu.getMenu());
   android.view.Menu viewMenu=menu.getMenu().findItem(1000+MainActivity.G_VIEW).getSubMenu();
   activity.onPrepareOptionsMenu(menu.getMenu());
   check(viewMenu.findItem(MainActivity.MENU_SETTINGS).isVisible(),"View has Settings");
   check(!viewMenu.findItem(MainActivity.MENU_PREFERENCES).isVisible()&&!viewMenu.findItem(30).isVisible(),
    "the settings are not in the View menu");
   check(viewMenu.findItem(MainActivity.MENU_ROTATE_ORIENTATION).isVisible()||
    !(MainActivity.adaptive(activity.registerHandle())&&MainActivity.twoOrientations(activity.registerHandle())),"Rotate orientation stays under View");
   android.view.SubMenu reset=menu.getMenu().findItem(MainActivity.MENU_RESET).getSubMenu();
   check(reset!=null&&reset.size()==2&&"Soft reset...".contentEquals(reset.getItem(0).getTitle())&&
    "Factory reset...".contentEquals(reset.getItem(1).getTitle()),"Edit Reset submenu");
  });
  sendKeyDownUpSync(android.view.KeyEvent.KEYCODE_MENU);
  waitForIdleSync();
  ui(()->check(((View)field(activity,"drawer")).getVisibility()==View.VISIBLE,"hardware Menu opens drawer"));
  sendKeyDownUpSync(android.view.KeyEvent.KEYCODE_MENU);
  waitForIdleSync();
  log("PASS native nested menus and hardware Menu drawer");

  ui(()->{
   activity.getPreferences(0).edit().putBoolean(MainActivity.SIDE_PANE,true).commit();
   activity.applySidePane();
  });
  select("67");
  ui(()->{
   check(activity.sidePaneOpen(),"pane survives model switch");
   selectMenu(42);
   check(activity.sidePaneShowing(MainActivity.PANE_CARDS),"67 Card library opens in pane");
   Object library=field(activity,"cardLibrary");
   ListView list=(ListView)field(library,"paneList");
   check(list.getCount()>0,"HP-67 PAC list is populated");
   check(list.performItemClick(list.getAdapter().getView(0,null,list),0,0)&&list.getCount()>0,
    "open first HP-67 PAC in pane");
   Button back=(Button)field(library,"paneBack");
   check(back.getVisibility()==View.VISIBLE&&back.performClick()&&back.getVisibility()==View.GONE,
    "return from card list to PAC list");
  });
  log("PASS HP-67 card library remains reachable after switching models with the pane open");

  select("25c");
  ui(()->{
   String result=MainActivity.programLoad(h(),"model: 25c\n01  01\n02  13 00\n",true);
   check(MainActivity.programStatus()==0,result);
   selectMenu(MainActivity.MENU_PROGRAM_MEMORY);
   check(activity.sidePaneShowing(MainActivity.PANE_PROGRAMS),"Program memory panel route");
   pickRow(0);
   Spinner picker=instructions();
   int digit=1;
   while(digit<picker.getCount()&&!picker.getItemAtPosition(digit).toString().startsWith("07:"))digit++;
   check(digit<picker.getCount(),"HP-25C digit 7 in instruction picker");
   picker.setSelection(digit);
   clickEditorButton("Change step");
   check(rows().getItemAtPosition(0).toString().matches("^01  0?7\\s.*"),"draft row");
  });
  int[] initialOrientation={0}, initialRotation={0};
  ui(()->{
   initialOrientation[0]=activity.getResources().getConfiguration().orientation;
   initialRotation[0]=activity.getWindowManager().getDefaultDisplay().getRotation();
  });
  int landscape=android.content.res.Configuration.ORIENTATION_LANDSCAPE;
  int portrait=android.content.res.Configuration.ORIENTATION_PORTRAIT;
  try{
   rotateForDraft((initialRotation[0]+1)%4,initialOrientation[0]==landscape?portrait:landscape);
   rotateForDraft(initialRotation[0],initialOrientation[0]);
  }finally{getUiAutomation().setRotation(android.app.UiAutomation.ROTATION_UNFREEZE);}
  ui(()->{
   check(rows().getItemAtPosition(0).toString().matches("^01  0?7\\s.*"),"draft survives rotation");
   selectMenu(26);
   selectMenu(MainActivity.MENU_PROGRAM_MEMORY);
   check(rows().getItemAtPosition(0).toString().matches("^01  0?7\\s.*"),"draft survives changing tabs");
   selectMenu(MainActivity.MENU_SIDE_PANE);
   selectMenu(MainActivity.MENU_PROGRAM_MEMORY);
   check(rows().getItemAtPosition(0).toString().matches("^01  0?7\\s.*"),"draft survives rehosting");
   clickEditorButton("Apply");
   check(MainActivity.progmemStatus()==0,"applying the rehosted draft");
   clickEditorButton("Reload");
   check(rows().getItemAtPosition(0).toString().matches("^01  0?7\\s.*"),"read back edited step");
   memory().close();
  });
  log("PASS HP-25C Program memory draft survives rotation, switching tabs and rehosting, then applies");
 }

 private void dragPhoneSplitter()throws Exception{
  View bar=(View)field(activity,"splitterBar"), pane=(View)field(activity,"sidePane");
  int before=pane.getLayoutParams().width;
  long time=android.os.SystemClock.uptimeMillis();
  int motion=activity.dp(45);
  for(int action:new int[]{android.view.MotionEvent.ACTION_DOWN,android.view.MotionEvent.ACTION_MOVE,
                           android.view.MotionEvent.ACTION_UP}){
   float x=action==android.view.MotionEvent.ACTION_DOWN?0:motion;
   android.view.MotionEvent event=android.view.MotionEvent.obtain(time,time,action,x,0,0);
   bar.dispatchTouchEvent(event);
   event.recycle();
  }
  check(pane.getLayoutParams().width<before,"phone-sized splitter can reduce pane width");
 }

 private void issue14Phone()throws Exception{
  select("41cv");
  ui(()->{
   check(activity.getResources().getConfiguration().smallestScreenWidthDp<600,"phone test window");
   activity.getPreferences(0).edit().remove(MainActivity.SIDE_PANE).commit();
   activity.applySidePane();
   check(!activity.sidePaneOpen(),"pane off by default");
   selectMenu(MainActivity.MENU_SIDE_PANE);
   check(activity.sidePaneOpen()&&MainActivity.running(h()),"phone pane beside live calculator");
   dragPhoneSplitter();
   selectMenu(MainActivity.MENU_SIDE_PANE);
   selectMenu(25);
  check(((View)field(activity,"backView")).getVisibility()==View.VISIBLE,"standalone Back label");
   selectMenu(26);
   check(((View)field(activity,"debugView")).getVisibility()==View.VISIBLE,"standalone Debugger");
   Object debugger=field(activity,"debugScreen");
   View tabs=(View)field(debugger,"tabRow");
   check(((ViewGroup)tabs).getChildCount()==4,"all four standalone debugger tabs");
   Button pause=(Button)field(debugger,"pauseButton");
   check(pause.performClick()&&!MainActivity.running(h()),"pause from Debugging tab");
   check(pause.performClick()&&MainActivity.running(h()),"resume from Debugging tab");
   selectMenu(27);
   check(((View)field(activity,"debugView")).getVisibility()!=View.VISIBLE,"return to calculator");
  });
  log("PASS phone HP-41CV pane, Back label, Debugger and Pause");
 }

 private void enterListingText(String text)throws Exception{
  waitForIdleSync();
  android.view.accessibility.AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();
  java.util.ArrayDeque<android.view.accessibility.AccessibilityNodeInfo> queue=new java.util.ArrayDeque<>();
  queue.add(root);
  while(!queue.isEmpty()){
   android.view.accessibility.AccessibilityNodeInfo node=queue.remove();
   if(node.isEditable()){
    Bundle arg=new Bundle();
    arg.putCharSequence(android.view.accessibility.AccessibilityNodeInfo.ACTION_ARGUMENT_SET_TEXT_CHARSEQUENCE,text);
    check(node.performAction(android.view.accessibility.AccessibilityNodeInfo.ACTION_SET_TEXT,arg),"edit listing text");
    return;
   }
   for(int i=0;i<node.getChildCount();i++){
    android.view.accessibility.AccessibilityNodeInfo child=node.getChild(i);
    if(child!=null)queue.add(child);
   }
  }
  throw new AssertionError("Listing text field missing");
 }

 private void catalogEdits(String model)throws Exception{
  boolean hp41=model.startsWith("41");
  select(model);
  Thread.sleep(1500);
  openTool();
  clickText("Listing...");
  clickText("Edit as text");
  enterListingText(hp41?"LBL \"TEST\"\n1\nEND":"model: 95c\nA-001  1");
  clickText("Convert Text to Steps");
  waitForIdleSync();
  ui(()->{
   clickEditorButton("Apply");
   int row=hp41?1:0;
   pickRow(row);
   chooseInstruction(hp41?"12: 2":"2: 2");
   clickEditorButton("Insert step");
   chooseInstruction(hp41?"13: 3":"3: 3");
   clickEditorButton("Change step");
   clickEditorButton("Undo");
   clickEditorButton("Undo");
   clickEditorButton("Redo");
   clickEditorButton("Redo");
   clickEditorButton("Apply");
   check(MainActivity.progmemExportText(h(),0,"").split("\n")[1].endsWith(" 3"),"row edits applied");
   pickRow(row);
   clickEditorButton("Remove step");
   clickEditorButton("Apply");
   check(MainActivity.progmemExportText(h(),0,"").split("\n")[1].endsWith(" 1"),"removed inserted step");
  });
  ui(()->memory().close());
  log("PASS "+model+" catalog listing, insert, replace and delete through production controls");
 }

 /** A failed Convert Text to Steps says "Error: " once, both for text the
  *  calculator rejects and for text the app itself refuses to pass on. */
 private void convertError()throws Exception{
  select("41cv");
  Thread.sleep(1500);
  openTool();
  clickText("Listing...");
  clickText("Edit as text");
  enterListingText("LBL \"TEST\"\nNOT-A-KEY\nEND");
  clickText("Convert Text to Steps");
  waitForIdleSync();
  checkError("rejected text");
  ui(()->{
   android.app.AlertDialog editor=(android.app.AlertDialog)field(memory(),"textDialog");
   java.util.ArrayDeque<View> queue=new java.util.ArrayDeque<>();queue.add(editor.getWindow().getDecorView());
   while(!queue.isEmpty()){
    View node=queue.remove();
    if(node instanceof android.widget.EditText){((android.widget.EditText)node).setText("1\u0000");break;}
    if(node instanceof android.view.ViewGroup)for(int i=0;i<((android.view.ViewGroup)node).getChildCount();i++)queue.add(((android.view.ViewGroup)node).getChildAt(i));
   }
   editor.getButton(android.app.AlertDialog.BUTTON_POSITIVE).performClick();
  });
  checkError("invalid listing");
  ui(()->{((android.app.AlertDialog)field(memory(),"textDialog")).dismiss();memory().close();});
  log("PASS failed Convert Text to Steps messages start with Error: ");
 }
 private void checkError(String path)throws Exception{
  ui(()->check(memory().lastMessage.startsWith("Error: ")&&memory().lastMessage.indexOf("Error: ",7)<0,
    path+": "+memory().lastMessage));
 }

 private boolean inPicker(){
  android.view.accessibility.AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();
  return root==null||!getTargetContext().getPackageName().contentEquals(root.getPackageName());
 }

 /* The system picker is where a wrong type would add ".txt" to another program's file name. */
 private void checkPickerName(String name)throws Exception{
  for(int attempt=0;attempt<100;attempt++){
   android.view.accessibility.AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();
   if(root!=null)for(android.view.accessibility.AccessibilityNodeInfo node:root.findAccessibilityNodeInfosByText(name))
    if(node.isEditable()){
     check(name.equals(String.valueOf(node.getText())),"picker suggests "+node.getText());
     shot("program-export-picker-"+name);
     /* Back until the picker is gone; one more would close Program memory. */
     for(int back=0;back<3&&inPicker();back++){
      getUiAutomation().performGlobalAction(android.accessibilityservice.AccessibilityService.GLOBAL_ACTION_BACK);
      Thread.sleep(1500);
     }
     waitForIdleSync();
     return;
    }
   Thread.sleep(100);
  }
  throw new AssertionError("no picker with the file name "+name);
 }

 /** Saves through the production menus, answering the file picker with a file in the cache. */
 private byte[] exportAs(String item,String type)throws Exception{
  File file=new File(activity.getCacheDir(),"program-export-test");
  file.delete();
  android.content.IntentFilter filter=new android.content.IntentFilter(Intent.ACTION_CREATE_DOCUMENT);
  filter.addCategory(Intent.CATEGORY_OPENABLE);
  filter.addDataType(type);
  ActivityMonitor picker=addMonitor(filter,new ActivityResult(Activity.RESULT_OK,
   new Intent().setData(android.net.Uri.fromFile(file))),true);
  clickText("Listing...");
  clickText("Export...");
  clickText(item);
  for(int i=0;i<50&&file.length()==0;i++)Thread.sleep(100);
  removeMonitor(picker);
  check(picker.getHits()==1&&file.length()>0,"saved "+item+" as "+type);
  return Files.readAllBytes(file.toPath());
 }

 /** A paused HP-25 cannot be read: Export, Copy and Edit as text say why. */
 private void unread()throws Exception{
  output=new File(activity.getCacheDir(),"final-artifact");
  check(output.isDirectory()||output.mkdirs(),"screenshot folder");
  select("25");
  Thread.sleep(1500);
  ui(()->MainActivity.pause(h(),true));
  openTool();
  String said="Could not read any program (the calculator paused, or PRGM step 0 was unreachable).";
  for(String item:new String[]{"Export...","Copy","Edit as text"}){
   ui(()->((android.widget.TextView)field(memory(),"status")).setText(""));
   clickText("Listing...");
   clickText(item);
   Thread.sleep(800);
   ui(()->{
    String shown=((android.widget.TextView)field(memory(),"status")).getText().toString();
    check(shown.equals(said),item+" said: "+shown);
   });
  }
  shot("program-unread");
  ui(()->{MainActivity.pause(h(),false);memory().close();});
  log("PASS an unreadable calculator is named by Export, Copy and Edit as text");
 }

 private void exportFormats()throws Exception{
  output=new File(activity.getCacheDir(),"final-artifact");
  check(output.isDirectory()||output.mkdirs(),"screenshot folder");
  select("15c");
  ui(()->{
   String message=MainActivity.programLoad(h(),"model: 15c\n001 42 21 11\n002 43 32\n",true);
   check(MainActivity.programStatus()==0,message);
  });
  Thread.sleep(1500); // The landscape calculator's rotation closes a dialog opened too soon.
  waitForIdleSync();
  openTool();
  shot("program-export-tool");
  byte[] manz=exportAs("Torsten Manz format (HP-15C Simulator, JRPN, VoyagerCalc) (.15c)","application/octet-stream");
  check(manz.length>2&&manz[0]==(byte)0xff&&manz[1]==(byte)0xfe&&manz[2]=='#'&&manz[3]==0,"UTF-16LE with its mark");
  check(new String(manz,StandardCharsets.UTF_16).contains("001 {    42 21 11 } f LBL A"),"simulator step");
  String nutem=new String(exportAs("NutEm/PC listing (.15Clst)","application/octet-stream"),StandardCharsets.US_ASCII);
  check(nutem.contains("001-42,21,11"),nutem);
  check(new String(exportAs("Listing (.txt)","text/plain"),StandardCharsets.UTF_8).startsWith("# model: 15c"),"ours");
  clickText("Listing...");
  clickText("Export...");
  Thread.sleep(800);
  shot("program-export-types");
  clickText("RLM-15C (.15c)");
  checkPickerName("15c.15c");
  clickText("Listing...");
  clickText("Export...");
  clickText("NutEm/PC listing (.15Clst)");
  checkPickerName("15c.15Clst");
  ui(()->memory().close());
  log("PASS HP-15C export file types, their bytes and the picker's file names");
  hp41Export(new byte[]{(byte)0xc0,0,(byte)0xf5,0,'T','E','S','T',0x25,(byte)0xc0,0,0x0d});
 }

 /** Time one frame of each calculator: view.draw() into an offscreen bitmap on the UI thread (the
     onDraw path: render, the card band, everything a frame does), and the card band call alone.
     Does not wait for the main thread to be idle: a draw that never lets it idle is what is measured. */
 private void drawTimes()throws Exception{
  for(String name:new String[]{"41cx","41cv","65","67","97"}){
   ui(()->{
    new File(activity.getFilesDir(),name+".nst").delete();
    activity.getPreferences(0).edit().putString("skin/"+name,"stock").putFloat(MainActivity.speedPref(name),1f).commit();
    check((boolean)call("select",new Class[]{String.class},name),"select "+name);
   });
   Thread.sleep(4000);
   final int count=30;
   final String[] names={"whole frame (view.draw)","card band call","tick (1/60 s)","lpGuiseUpdate","designSize","render (native raster)"};
   final double[][] t=new double[names.length][count];
   final int[] size={0,0};
   ui(()->{
    android.view.View v=view();
    size[0]=v.getWidth();size[1]=v.getHeight();
    android.graphics.Bitmap bitmap=android.graphics.Bitmap.createBitmap(Math.max(1,v.getWidth()),Math.max(1,v.getHeight()),android.graphics.Bitmap.Config.ARGB_8888);
    android.graphics.Canvas canvas=new android.graphics.Canvas(bitmap);
    android.graphics.Bitmap face=android.graphics.Bitmap.createBitmap(Math.max(1,MainActivity.width(h())),Math.max(1,MainActivity.height(h())),android.graphics.Bitmap.Config.ARGB_8888);
    for(int i=0;i<count;i++){
     long t0=System.nanoTime();v.draw(canvas);long t1=System.nanoTime();
     MainActivity.cardBandGeometry(h());long t2=System.nanoTime();
     MainActivity.tick(h(),1/60.0);long t3=System.nanoTime();
     MainActivity.lpGuiseUpdate(h());long t4=System.nanoTime();
     MainActivity.designSize(h(),v.getWidth(),v.getHeight());long t5=System.nanoTime();
     MainActivity.render(h(),face);long t6=System.nanoTime();
     long[] marks={t0,t1,t2,t3,t4,t5,t6};
     for(int k=0;k<names.length;k++)t[k][i]=(marks[k+1]-marks[k])/1e6;
    }
    bitmap.recycle();face.recycle();
   });
   StringBuilder line=new StringBuilder(String.format(Locale.US,"DRAW %s view %dx%d:",name,size[0],size[1]));
   for(int k=0;k<names.length;k++){
    java.util.Arrays.sort(t[k]);
    line.append(String.format(Locale.US," | %s median %.2f worst %.2f ms",names[k],t[k][count/2],t[k][count-1]));
   }
   log(line.append(" (").append(count).append(" frames)").toString());
  }
  log("PASS frame times measured");
 }

 /** Program Memory and the Program Debugger list a program alike: the heading, the text of each step and the fonts. */
 /** The heading's height, the space under it, the height of a row and the line between two rows. */
 private static int[] stepSizes(android.view.View heading,ListView list){
  return new int[]{heading.getHeight(),list.getTop()-heading.getBottom(),list.getChildAt(0).getHeight(),list.getDividerHeight()};
 }
 private void programWindows(String model,String first,boolean hp41)throws Exception{
  openTool();
  Thread.sleep(1200);
  shot("android-program-memory-"+model);
  java.util.List<String[]> listed=new java.util.ArrayList<>();
  java.util.List<android.graphics.Typeface> faces=new java.util.ArrayList<>();
  int[] sizes=new int[4];
  String[] names={"Step",hp41?"Opcode (hex)":"Key code","Mnemonic"};
  ui(()->{
   android.widget.LinearLayout heading=(android.widget.LinearLayout)field(memory(),"heading");
   for(int i=0;i<3;i++)check(names[i].contentEquals(((android.widget.TextView)heading.getChildAt(i)).getText()),"Program Memory heading "+i);
   ListView list=rows();
   System.arraycopy(stepSizes(heading,list),0,sizes,0,4);
   for(int i=0;i<list.getCount();i++){
    ViewGroup row=(ViewGroup)list.getAdapter().getView(i,null,list);
    String[] cells=new String[3];
    for(int j=0;j<3;j++){android.widget.TextView cell=(android.widget.TextView)row.getChildAt(j);cells[j]=cell.getText().toString();if(i==0)faces.add(cell.getTypeface());}
    listed.add(cells);
   }
   memory().close();
  });
  check(listed.get(0)[0].equals(first),model+" first step "+listed.get(0)[0]);
  check(faces.get(0)==android.graphics.Typeface.MONOSPACE&&faces.get(1)==faces.get(0)&&faces.get(2)!=faces.get(0),"fonts of the step list");
  ui(()->selectMenu(90));
  Thread.sleep(1500);
  ui(()->{
   DebuggerListing debugger=(DebuggerListing)field(activity,activity.sidePaneOpen()?"paneProgramDebugger":"programDebugger");
   debugger.refresh(h());
   ViewGroup heading=(ViewGroup)field(debugger,"heading");
   ListView list=(ListView)field(debugger,"list");
   int[] other=stepSizes(heading,list);
   check(sizes[0]>0&&java.util.Arrays.equals(sizes,other),model+" heading, gap, row and divider: "+java.util.Arrays.toString(sizes)+" and "+java.util.Arrays.toString(other));
   check(list.getCount()==listed.size(),model+": "+list.getCount()+" steps in the debugger, "+listed.size()+" in Program Memory");
   for(int j=0;j<3;j++)check(names[j].contentEquals(((android.widget.TextView)heading.getChildAt(j+2)).getText()),"debugger heading "+j);
   for(int i=0;i<listed.size();i++){
    ViewGroup row=(ViewGroup)list.getAdapter().getView(i,null,list);
    for(int j=0;j<3;j++){
     android.widget.TextView cell=(android.widget.TextView)row.getChildAt(j+2);
     // The debugger shows an HP-41's bytes with the links and distances in memory.
     if(j==1&&hp41&&i==3)check(cell.getText().toString().matches("B2 (?!00)..")&&listed.get(i)[2].equals("GTO 01"),"the run stored a distance: "+cell.getText());
    check((j==1&&hp41)||listed.get(i)[j].contentEquals(cell.getText()),model+" step "+(i+1)+": "+listed.get(i)[j]+" and "+cell.getText());
     check(cell.getTypeface()==faces.get(j),"font of column "+j);
    }
   }
   // A breakpoint on a tapped step keeps its mark.
   check(list.performItemClick(list.getAdapter().getView(1,null,list),1,1),"tap step 2");
   ((Button[])field(debugger,"actions"))[6].performClick();
   ViewGroup row=(ViewGroup)list.getAdapter().getView(1,null,list);
   check(((android.widget.TextView)row.getChildAt(1)).getText().length()>0,"breakpoint mark");
  });
  Thread.sleep(600);
  shot("android-program-debugger-"+model);
  log("PASS "+model+" Program Memory and Program Debugger alike");
 }
 private void programWindows()throws Exception{
  output=new File(activity.getCacheDir(),"final-artifact");
  check(output.isDirectory()||output.mkdirs(),"screenshot folder");
  select("16c");
  Thread.sleep(2500);
  ui(()->{String r=MainActivity.programLoad(h(),"model: 16c\n01  43 22 A\n02  8\n03  42 44\n04  33\n05  43 48\n06  34\n07  30\n",true);check(MainActivity.programStatus()==0,r);});
  programWindows("16c","001",false);
  select("67");
  Thread.sleep(2000);
  programWindows("67","001",false);
  select("65");
  Thread.sleep(2000);
  programWindows("65","01",false);
  ui(()->memory().show());
  ui(()->check(memory().lastMessage.contains("then NOP to the end")&&!memory().lastMessage.startsWith("100 "),memory().lastMessage));
  ui(()->memory().close());
  select("95c");
  Thread.sleep(2000);
  openTool();
  ui(()->{
   java.lang.reflect.Method perform=ProgramMemory.class.getDeclaredMethod("perform",String.class,int.class,String.class);
   perform.setAccessible(true);
   check((boolean)perform.invoke(memory(),"import",0,"model: 95c\nA-001  1\nA-002  2\n"),memory().lastMessage);
   ((Button)field(memory(),"applyButton")).performClick();
  });
  ui(()->memory().close());
  programWindows("95c","A-001",false);
  select("41cx");
  Thread.sleep(2500);
  ui(()->importRaw("ran",new byte[]{(byte)0xc0,0,(byte)0xf4,0,'G','C','D',1,0x67,(byte)0xb2,0x50,0x4b,0x76,0x71,(byte)0xb1,4,2,0x40,(byte)0xc0,0,0x0d}));
  // XEQ ALPHA GCD ALPHA: the run stores the distance to LBL 01 in GTO 01.
  press(32);press(4);
  for(int letter:new int[]{'G','C','D'}){
   ui(()->MainActivity.key(h(),letter,true));Thread.sleep(150);
   ui(()->MainActivity.key(h(),letter,false));Thread.sleep(250);
  }
  press(4);
  Thread.sleep(2000);
  openTool();
  ui(()->check(rows().getItemAtPosition(3).toString().endsWith(" GTO 01"),rows().getItemAtPosition(3).toString()));
  ui(()->memory().close());
  programWindows("41cx","01",true);
 }

 /** An edited listing is in DejaVu Sans Mono (fixed width, with the calculators' symbols), here a 16C program. */
 private void editorFont()throws Exception{
  output=new File(activity.getCacheDir(),"final-artifact");
  check(output.isDirectory()||output.mkdirs(),"screenshot folder");
  select("16c");
  Thread.sleep(2500);
  ui(()->{String r=MainActivity.programLoad(h(),"model: 16c\n01  43 22 A\n02  8\n03  42 44\n04  33\n05  43 48\n06  34\n07  30\n",true);check(MainActivity.programStatus()==0,r);});
  openTool();
  Thread.sleep(1500);
  ui(()->{
   ListView list;try{list=rows();}catch(Exception e){throw new AssertionError(e);}
   check(list.getChildCount()>=5,"the step list shows rows");
   android.graphics.Typeface want=EditorFont.get(activity);
   android.graphics.Paint paint=new android.graphics.Paint();paint.setTypeface(want);paint.setTextSize(40);
   float i=paint.measureText("i"),m=paint.measureText("M"),arrow=paint.measureText("\u2b07"),unequal=paint.measureText("\u2260");
   check(Math.abs(i-m)<.01&&Math.abs(arrow-m)<.01&&Math.abs(unequal-m)<.01,"one width for i, M, the down arrow and the unequal sign: "+i+" "+m+" "+arrow+" "+unequal);
   check(want!=android.graphics.Typeface.MONOSPACE,"the shipped font loaded, not the device's");
  });
  shot("android-program-list-16c");
  log("PASS program editor font");
 }

 /** CPU and drawing with the face drawn only when something shown changed, against drawing every frame, per model:
     idle, with a program running and with a blinking display where this can be set up; and the audit of every
     frame that was not drawn. The model list (csv), the CPU window and the audit length come as arguments. */
 private String idleModels="";private int idleCpuSeconds=6,idleAuditSeconds=60;
 private static final java.util.Set<String> VOYAGER=new java.util.HashSet<>(java.util.Arrays.asList("11c","12c","15c","16c","10c"));
 /** Every press is a finger on the face, as a person presses it (MainActivity.key takes keyboard codes, not face
  *  key numbers). Counted, so that a run in which the presses do nothing shows in the log. */
 private int taps,tapsSeen;
 private void tap(int code,int ms)throws Exception{
  float[] at=keyAt(code);String before=shownNow();
  touch(at[0],at[1],ms);Thread.sleep(200);
  taps++;if(!shownNow().equals(before))tapsSeen++;
 }
 /** Screen place of face key "key N x y w h", in whichever of the calculator's faces has the shape on screen. */
 private float[] keyAt(int code)throws Exception{
  float[] at=new float[2];
  ui(()->{String model=((String)field(activity,"model")).replace("-lp","");View v=(View)field(activity,"view");
   android.graphics.RectF d=(android.graphics.RectF)field(v,"dst");int[] loc=new int[2];v.getLocationOnScreen(loc);
   String best=null;float fit=Float.MAX_VALUE,W=0,H=0;
   for(String name:new String[]{model+".face",model+"-portrait.face",model+"-landscape.face"}){
    File face=faceIn(activity.getFilesDir(),model+"-adaptive",name);if(face==null)continue;
    String text=new String(Files.readAllBytes(face.toPath()),"UTF-8");
    java.util.regex.Matcher z=java.util.regex.Pattern.compile("(?m)^size\\s+(\\d+)\\s+(\\d+)").matcher(text);if(!z.find())continue;
    float w=Float.parseFloat(z.group(1)),h=Float.parseFloat(z.group(2)),off=Math.abs((float)Math.log(w/h/(d.width()/d.height())));
    if(off<fit){fit=off;best=text;W=w;H=h;}
   }
   check(best!=null&&fit<0.1f,model+": no face of the shape on screen");
   java.util.regex.Matcher k=java.util.regex.Pattern.compile("(?m)^key\\s+"+code+"\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)").matcher(best);check(k.find(),model+" key "+code);
   at[0]=loc[0]+d.left+(Float.parseFloat(k.group(1))+Float.parseFloat(k.group(3))/2)*d.width()/W;
   at[1]=loc[1]+d.top+(Float.parseFloat(k.group(2))+Float.parseFloat(k.group(4))/2)*d.height()/H;});
  return at;
 }
 private double[] cpu(boolean continuous,int seconds)throws Exception{
  MainActivity.drawContinuously=continuous;
  Thread.sleep(1500);
  long c0=android.os.Process.getElapsedCpuTime();int f0=MainActivity.framesRun,d0=MainActivity.framesDrawn;long t0=System.nanoTime();
  Thread.sleep(seconds*1000L);
  long c1=android.os.Process.getElapsedCpuTime();int f1=MainActivity.framesRun,d1=MainActivity.framesDrawn;double wall=(System.nanoTime()-t0)/1e9;
  return new double[]{(c1-c0)/wall,(f1-f0)/wall,(d1-d0)/wall};   // CPU ms per second, ticks per second, draws per second
 }
 private void cpuPair(String model,String what)throws Exception{
  double[] on=cpu(true,idleCpuSeconds);
  int core0=MainActivity.wantedByCore,sig0=MainActivity.wantedBySignature;
  double[] off=cpu(false,idleCpuSeconds);
  if(off[2]>0.5)log(String.format(Locale.US,"NOTE %s %s: draws asked for by the core %d, by the fingerprint %d in %d s",model,what,MainActivity.wantedByCore-core0,MainActivity.wantedBySignature-sig0,idleCpuSeconds+2));
  log(String.format(Locale.US,"CPU %s %s: drawing every frame %.0f ms/s (%.0f ticks/s, %.0f draws/s) | drawing what changed %.0f ms/s (%.0f ticks/s, %.1f draws/s)",
   model,what,on[0],on[1],on[2],off[0],off[1],off[2]));
 }

 /** Key names the face's KML gives in its comments ("map 0 84 end # R/S") to key codes. */
 /** R/S, ENTER and EEX key codes the listing vocabulary gives (the key code of a key is its row and column). */
 private static final String[][] KEYS={{"10c","31","36","26","20"},{"11c","31","36","26","20"},{"12c","31","36","26","20"},{"15c","31","36","26","20"},{"16c","31","36","",""},
  {"19c","64","21","23","51"},{"25","74","31","33","61"},{"25c","74","31","33","61"},{"29c","74","31","33","61"},{"33c","74","31","33","61"},{"33e","74","31","33","61"},{"34c","74","31","33","61"},
  {"38c","74","31","","61"},{"38e","74","31","","61"},{"41cx","84","41","43","71"},{"41cv","84","41","43","71"},{"41c","84","41","43","71"},{"55","84","41","43","71"},{"65","84","41","43","71"},{"67","84","41","43","71"},
  {"95c","64","21","23","39"},{"97","51","-21","-23","-35"}};
 private java.util.Map<String,Integer> keyNames()throws Exception{
  java.util.LinkedHashMap<String,Integer> names=new java.util.LinkedHashMap<>();
  String model=String.valueOf(field(activity,"model"));
  for(String[] k:KEYS)if(k[0].equals(model)){
   names.put("R/S",Integer.parseInt(k[1]));
   if(!k[2].isEmpty())names.put("ENTER",Integer.parseInt(k[2]));
   if(!k[3].isEmpty())names.put("EEX",Integer.parseInt(k[3]));
   if(!k[4].isEmpty())names.put("×",Integer.parseInt(k[4]));
  }
  java.util.regex.Matcher d=java.util.regex.Pattern.compile("scancode\\s+\"?([0-9])\"?\\s+map 0 (-?\\d+)").matcher(kml());
  while(d.find())names.putIfAbsent(d.group(1),Integer.parseInt(d.group(2)));
  java.util.regex.Matcher t=java.util.regex.Pattern.compile("scancode\\s+\"(?:asterisk|multiply)\"\\s+map 0 (-?\\d+)").matcher(kml());
  if(t.find())names.putIfAbsent("×",Integer.parseInt(t.group(1)));
  java.util.regex.Matcher m=java.util.regex.Pattern.compile("map 0 (-?\\d+) end\\s*#\\s*(\\S[^\\n]*)").matcher(kml());
  while(m.find())names.putIfAbsent(m.group(2).trim(),Integer.parseInt(m.group(1)));
  return names;
 }
 private Integer named(java.util.Map<String,Integer> names,String... any){
  for(String want:any){Integer code=names.get(want);if(code!=null)return code;}
  for(String want:any)for(java.util.Map.Entry<String,Integer> e:names.entrySet())if(e.getKey().startsWith(want))return e.getValue();
  return null;
 }
 /** A listing that jumps to its own first step, for the models that have program memory (step codes from the listing vocabulary). */
 private static final String[][] LOOPS={{"25","13 01"},{"25c","13 01"},{"29c","13 01"},{"19c","14 01"},{"33e","13 01"},{"33c","13 01"},
  {"34c","22 1"},{"38e","25 7 01"},{"38c","25 7 01"},{"11c","22 1"},{"15c","22 1"},{"16c","22 1"},{"12c","43 33 01"},{"10c","22 01"},
  {"55","-01"},{"67","22 01"},{"97","22 01"}};
 private interface Step{int run()throws Exception;}
 private int auditMissesTotal;
 /** Runs the step over and over for the seconds, with every frame that is not drawn checked against what drawing it would show. */
 private void audited(String model,String what,int seconds,Step step)throws Exception{
  MainActivity.drawContinuously=false;MainActivity.auditChecks=0;MainActivity.auditMisses=0;MainActivity.auditFirstMiss="";
  MainActivity.auditMissFrames=0;MainActivity.auditMissShown=null;MainActivity.auditMissNow=null;
  MainActivity.auditForget=true;MainActivity.auditBaselines=0;
  MainActivity.auditDraw=true;
  ui(()->((View)field(activity,"view")).invalidate());Thread.sleep(400);   // a real draw to compare with
  if(MainActivity.auditBaselines==0)log("NOTE "+model+" "+what+": the forced draw before the audit did not happen (view not shown?); nothing to compare with until a real draw");
  int drawn0=MainActivity.framesDrawn,ticks0=MainActivity.framesRun;
  int core0=MainActivity.wantedByCore,sig0=MainActivity.wantedBySignature;
  long end=System.nanoTime()+seconds*1_000_000_000L;int acts=0;
  try{while(System.nanoTime()<end)acts+=step.run();}finally{MainActivity.auditDraw=false;}
  log(String.format(Locale.US,"AUDIT %s %s: %d s, %d frames run, %d drawn, %d actions, %d undrawn frames compared, %d misses over %d frames, draws asked for by core %d fingerprint %d%s",
   model,what,seconds,MainActivity.framesRun-ticks0,MainActivity.framesDrawn-drawn0,acts,MainActivity.auditChecks,MainActivity.auditMisses,MainActivity.auditMissFrames,MainActivity.wantedByCore-core0,MainActivity.wantedBySignature-sig0,
   MainActivity.auditMisses>0?" (first: "+MainActivity.auditFirstMiss+")":""));
  if(MainActivity.auditMissShown!=null){String base="idle-miss-"+model+"-"+what.replaceAll("[^a-z0-9]+","-");
   save(MainActivity.auditMissShown,base+"-shown");save(MainActivity.auditMissNow,base+"-now");}
  auditMissesTotal+=MainActivity.auditMisses;
 }
 private int displayChanges(int ms)throws Exception{
  java.util.HashSet<String> seen=new java.util.HashSet<>();int changes=0;String last="";
  for(int i=0;i<ms/50;i++){String[] now={""};ui(()->{byte[] t=MainActivity.displayText(h());now[0]=t==null?"":new String(t);});if(!now[0].equals(last)){changes++;last=now[0];}Thread.sleep(50);}
  return changes;
 }
 private void drive(String model)throws Exception{
  java.util.Map<String,Integer> names=keyNames();
  Integer rs=named(names,"R/S");
  String[] loop=null;for(String[] l:LOOPS)if(l[0].equals(model))loop=l;
  /* a program running */
  if((loop!=null||model.startsWith("41")||model.equals("65"))&&rs!=null){
   boolean started=false;
   java.util.ArrayList<String> texts=new java.util.ArrayList<>();
   if(java.util.Arrays.asList("11c","15c","16c","34c","67","97").contains(model))texts.add("model: "+model+"\n01  LBL 1\n02  GTO 1\n");
   if(model.startsWith("41"))texts.add("model: "+model+"\n01 LBL 01\n02 GTO 01\n");
   else if(model.equals("65"))texts.add("model: 65\n01  23 11\n02  22 11\n");
   if(loop!=null)for(String code:new String[]{loop[1],"43 33 01","22 01","13 01"})texts.add("model: "+model+"\n01  "+code+"\n");
   for(String text:texts){
    ui(()->{String r=MainActivity.programLoad(h(),text,true);if(r!=null&&!r.isEmpty())log("program load "+model+" ("+text.trim().replace('\n','/')+"): "+r);});
    tap(rs,150);Thread.sleep(500);
    {int drawn=drawsIn(3000);log("NOTE "+model+": program started: running "+MainActivity.running(h())+", display '"+shownNow()+"', "+drawn+" frames drawn in 3 s");shot("running-"+model);}
    boolean[] run={false};ui(()->run[0]=MainActivity.running(h()));
    if(run[0]){started=true;break;}
   }
   if(started){
    cpuPair(model,"program running");
    audited(model,"program running",idleAuditSeconds/3,()->{Thread.sleep(500);return 0;});
    tap(rs,150);
   }else log("NOTE "+model+": no loop program could be started (running=false); not measured");
  }else if(model.equals("75c"))hp75Basic(model);
  else log("NOTE "+model+": "+(loop==null?"no program memory loop known for it":"no R/S key found in its KML")+"; running programs not measured");
  /* a blinking display: 9E99 ENTER 9E99 x (the overflow blinks on the models that blink) */
  Integer on=named(names,"ON"),nine=named(names,"9"),eex=named(names,"EEX"),enter=named(names,"ENTER","ENTER↑"),times=named(names,"×","x");
  if(nine!=null&&eex!=null&&enter!=null&&times!=null){
   if(on!=null)tap(on,300);
   for(int key:new int[]{nine,eex,nine,nine,enter,nine,eex,nine,nine,times})tap(key,120);
   int changes=displayChanges(2000);
   if(changes>=3){cpuPair(model,"blinking display ("+changes+" changes in 2 s)");audited(model,"blinking display",idleAuditSeconds/3,()->{Thread.sleep(500);return 0;});}
   else log("NOTE "+model+": no blink set up ("+changes+" display changes in 2 s); not measured");
   if(on!=null)tap(on,300);
  }else log("NOTE "+model+": no 9, EEX, ENTER and x keys named in its KML; blinking not set up");
  /* key presses at random, as digits of the KML */
  MainActivity.drawContinuously=false;
  java.util.ArrayList<Integer> digits=new java.util.ArrayList<>();
  for(char c='0';c<='9';c++){Integer code=names.get(String.valueOf(c));if(code!=null)digits.add(code);}
  java.util.Random random=new java.util.Random(7);
  audited(model,"random key presses",idleAuditSeconds,()->{
   int n=0;
   if(!digits.isEmpty()&&random.nextInt(4)==0){tap(digits.get(random.nextInt(digits.size())),70+random.nextInt(60));n=1;}
   Thread.sleep(200+random.nextInt(800));return n;});
 }
 private void idleDraw()throws Exception{
  String[] list;
  if(idleModels.isEmpty()){Object all=field(activity,"models");list=(String[])all;}else list=idleModels.split(",");
  for(String model:list){
   select(model);powerOn(model);
   Thread.sleep(3000);
   MainActivity.auditDraw=false;
   {String[] now={""};ui(()->{byte[] x=MainActivity.displayText(h());now[0]=x==null?"":new String(x);});
    log("DISPLAY "+model+" 3 s after selecting shows '"+now[0].trim()+"', "+displayChanges(2000)+" changes in 2 s");
    if(model.equals("01")){   // the watch's display goes dark by itself some seconds after it was woken; time how long it stays lit
     cpuPair(model,"idle with the display lit");
     long t0=SystemClock.uptimeMillis();int dark=0;
     while(SystemClock.uptimeMillis()-t0<90000){ui(()->{byte[] x=MainActivity.displayText(h());now[0]=x==null?"":new String(x);});
      if(now[0].trim().isEmpty()){if(++dark>=3)break;}else dark=0;Thread.sleep(1000);}
     log("DISPLAY 01 went dark "+(SystemClock.uptimeMillis()-t0)/1000+" s after the first check ("+(dark>=3?"dark":"still lit")+")");
     cpuPair(model,"idle with the display dark");
    }}
   if(!model.equals("01"))
   cpuPair(model,"idle");
   taps=tapsSeen=0;
   drive(model);
   scenarios(model);
   log("NOTE "+model+": "+taps+" touches on keys, the display changed after "+tapsSeen);
  }
  MainActivity.drawContinuously=false;
  check(auditMissesTotal==0,auditMissesTotal+" frames were not drawn though they differed");
  log("PASS idle drawing: no undrawn frame differed from what is shown");
 }
 private void inject(MotionEvent e){getUiAutomation().injectInputEvent(e,false);e.recycle();}
 private static void until(long when)throws Exception{long w=when-SystemClock.uptimeMillis();if(w>0)Thread.sleep(w);}
 /** Two real fingers at the point, spread from one span to the other over ms (px). */
 private void pinch(float cx,float cy,float from,float to,int ms)throws Exception{
  long down=SystemClock.uptimeMillis()+20;
  MotionEvent.PointerProperties[] pp=new MotionEvent.PointerProperties[2];
  for(int i=0;i<2;i++){pp[i]=new MotionEvent.PointerProperties();pp[i].id=i;pp[i].toolType=MotionEvent.TOOL_TYPE_FINGER;}
  int steps=Math.max(2,ms/16);
  for(int k=-2;k<=steps+1;k++){
   long when=down+Math.max(0,k)*16L;until(when);
   float span=k<0?from:from+(to-from)*Math.min(k,steps)/steps;
   int n=k==-2?1:2,action=k==-2?MotionEvent.ACTION_DOWN:k==-1?(MotionEvent.ACTION_POINTER_DOWN|1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT):k>steps?(MotionEvent.ACTION_POINTER_UP|1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT):MotionEvent.ACTION_MOVE;
   MotionEvent.PointerCoords[] pc=new MotionEvent.PointerCoords[2];
   for(int i=0;i<2;i++){pc[i]=new MotionEvent.PointerCoords();pc[i].x=cx+(i==0?-span/2:span/2);pc[i].y=cy;pc[i].pressure=1;pc[i].size=1;}
   inject(MotionEvent.obtain(down,when,action,n,pp,pc,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  }
  long when=down+(steps+2)*16L;until(when);
  MotionEvent.PointerProperties[] one={pp[0]};MotionEvent.PointerCoords[] c={new MotionEvent.PointerCoords()};c[0].x=cx-to/2;c[0].y=cy;c[0].pressure=1;c[0].size=1;
  inject(MotionEvent.obtain(down,when,MotionEvent.ACTION_UP,1,one,c,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
 }
 /** One finger from (x,y) by (dx,dy) over ms (px), with the lift. */
 private void drag(float x,float y,float dx,float dy,int ms)throws Exception{
  long down=SystemClock.uptimeMillis()+20;int steps=Math.max(2,ms/16);
  inject(MotionEvent.obtain(down,down,MotionEvent.ACTION_DOWN,x,y,0));
  for(int i=1;i<=steps;i++){long when=down+i*16L;until(when);inject(MotionEvent.obtain(down,when,MotionEvent.ACTION_MOVE,x+dx*i/steps,y+dy*i/steps,0));}
  long when=down+(steps+1)*16L;until(when);inject(MotionEvent.obtain(down,when,MotionEvent.ACTION_UP,x+dx,y+dy,0));
 }
 /** The menu, zoom and rotation: real fingers, with the audit running. */
 private void uiScenarios(String model)throws Exception{
  int sec=Math.max(10,idleAuditSeconds/3);
  View v=(View)field(activity,"view");float density=activity.getResources().getDisplayMetrics().density;
  int[] loc=new int[2];ui(()->v.getLocationOnScreen(loc));
  float cx=loc[0]+v.getWidth()/2f,cy=loc[1]+v.getHeight()/2f;
  Object drawer=field(activity,"drawer");
  java.lang.reflect.Method show=drawer.getClass().getDeclaredMethod("show"),close=drawer.getClass().getDeclaredMethod("close");show.setAccessible(true);close.setAccessible(true);
  audited(model,"side menu: edge swipe, shown, closed",sec,()->{
   drag(36*density,v.getHeight()*0.5f+loc[1],200*density,0,250);Thread.sleep(900);
   ui(()->close.invoke(drawer));Thread.sleep(700);
   ui(()->show.invoke(drawer));Thread.sleep(700);
   ui(()->close.invoke(drawer));Thread.sleep(700);
   drag(36*density,v.getHeight()*0.5f+loc[1],60*density,0,200);Thread.sleep(900);   // a part-way drag that settles
   ui(()->close.invoke(drawer));Thread.sleep(700);return 3;});
  audited(model,"zoom: pinch out, pan, pinch in",sec,()->{
   pinch(cx,cy,140*density,380*density,500);Thread.sleep(1200);
   drag(cx,cy,-90*density,-60*density,300);Thread.sleep(800);
   drag(cx,cy,70*density,90*density,300);Thread.sleep(800);
   pinch(cx,cy,380*density,140*density,500);Thread.sleep(1500);return 4;});
  audited(model,"rotation: landscape and back",sec,()->{
   ui(()->activity.setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE));Thread.sleep(3500);
   ui(()->activity.setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_PORTRAIT));Thread.sleep(3500);
   ui(()->activity.setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED));return 2;});
 }
 private void idleDrawUi()throws Exception{
  String[] list=(idleModels.isEmpty()?"15c,41cx,97":idleModels).split(",");
  for(String model:list){
   select(model);powerOn(model);
   Thread.sleep(3000);
   uiScenarios(model);
  }
  check(auditMissesTotal==0,auditMissesTotal+" frames were not drawn though they differed");
  log("PASS idle drawing with menu, zoom and rotation: no undrawn frame differed from what is shown");
 }
 @Override public void waitForIdleSync(){
  if(!phase.startsWith("idle-draw")){super.waitForIdleSync();return;}
  try{Thread.sleep(400);}catch(InterruptedException e){Thread.currentThread().interrupt();}
 }
 private void watchdog(){
  final Thread main=Looper.getMainLooper().getThread(),me=Thread.currentThread();
  Thread w=new Thread(()->{try{while(true){Thread.sleep(30000);
   for(Thread t:new Thread[]{main,me}){StringBuilder b=new StringBuilder("STACK "+t.getName()+":");int n=0;for(StackTraceElement e:t.getStackTrace()){b.append(" < ").append(e.getClassName().replaceAll("^.*\\.","")).append('.').append(e.getMethodName()).append(':').append(e.getLineNumber());if(++n>=14)break;}
    android.util.Log.i("IDLEDRAW",b.toString());}}}catch(InterruptedException e){}});
  w.setDaemon(true);w.start();
 }
 @Override void log(String text){super.log(text);android.util.Log.i("IDLEDRAW",text);}   // reaches logcat as it goes, so a run cut short keeps its results
 /** Panamatik LP firmware: its ticker and its date and time change the display without a key. */
 private void panamatik(String model)throws Exception{
  boolean[] ok={false};ui(()->ok[0]=MainActivity.firmwareSelect(h(),model+"-lp"));
  if(!ok[0]){log("NOTE "+model+": the Panamatik LP firmware could not be selected");return;}
  Thread.sleep(3000);
  int changes=displayChanges(8000);
  log("NOTE "+model+" Panamatik LP: "+changes+" display changes in 8 s on its own");
  cpuPair(model+"-lp","Panamatik ticker or clock ("+changes+" changes in 8 s)");
  audited(model+"-lp","Panamatik on its own",60,()->{Thread.sleep(500);return 0;});
  Integer one=named(keyNames(),"1");
  if(one!=null){
   tap(one,3300);Thread.sleep(1500);
   int menu=displayChanges(6000);
   log("NOTE "+model+" Panamatik LP: after holding 1 for 3 s, "+menu+" display changes in 6 s");
   shot("idle-draw-"+model+"-lp-menu");
   audited(model+"-lp","Panamatik menu",12,()->{Thread.sleep(500);return 0;});
  }
 }
 private void idleDrawLp()throws Exception{
  for(String m:(idleModels.isEmpty()?"25c,33c":idleModels).split(",")){select(m);panamatik(m);}
  check(auditMissesTotal==0,auditMissesTotal+" stretches of frames were not drawn though they differed");
  log("PASS idle drawing, Panamatik LP");
 }
 /** A program that prints X over and over (PRT X): the tape moves while the program runs, the display counts up. */
 private void printingProgram(String model)throws Exception{
  Integer rs=named(keyNames(),"R/S");if(rs==null){log("NOTE "+model+": no R/S key; the printing program was not run");return;}
  String text="model: "+model+"\n01  LBL 1\n02  1\n03  +\n04  PRT X\n05  GTO 1\n";
  ui(()->{String r=MainActivity.programLoad(h(),text,true);if(r!=null&&!r.isEmpty())log("program load "+model+" (print loop): "+r);});
  ui(()->MainActivity.printerMode(h(),1));
  int[] rev={0,0};ui(()->rev[0]=MainActivity.paperRevision(h()));
  tap(rs,150);Thread.sleep(800);
  boolean[] run={false};ui(()->run[0]=MainActivity.running(h()));
  if(!run[0]){log("NOTE "+model+": the print loop did not start; not measured");return;}
  cpuPair(model,"program printing");
  audited(model,"program printing, tape moving",Math.max(10,idleAuditSeconds/2),()->{Thread.sleep(500);return 0;});
  tap(rs,150);Thread.sleep(2500);
  ui(()->rev[1]=MainActivity.paperRevision(h()));
  log("NOTE "+model+": the paper revision went from "+rev[0]+" to "+rev[1]+" with the printing program"+(rev[1]>rev[0]?"":" (NOTHING PRINTED)"));
  int[] differing={0};settled(model,"after the printing program",differing);
 }
 /** The HP-75: a BASIC loop that shows the clock, typed as a person types it. */
 private void paste(String text)throws Exception{
  ui(()->((android.content.ClipboardManager)getTargetContext().getSystemService(android.content.Context.CLIPBOARD_SERVICE)).setPrimaryClip(android.content.ClipData.newPlainText("t",text)));
  ui(()->call("pasteFromClipboard",new Class[]{}));
  Thread.sleep(1500);
 }
 private void hp75Basic(String model)throws Exception{
  Integer enter=named(keyNames(),"ENTER");if(enter==null){log("NOTE "+model+": no ENTER key named in its KML");return;}
  String[] tries={"FOR I=1 TO 100000 @ DISP TIME$ @ NEXT I","FOR I=1 TO 100000 :: DISP TIME$ :: NEXT I"};
  for(String line:tries){
   paste(line);tap(enter,150);Thread.sleep(1500);
   int changes=displayChanges(3000);
   log("NOTE "+model+": pasted '"+line+"': "+changes+" display changes in 3 s");
   if(changes>=3){
    cpuPair(model,"BASIC loop showing TIME$ ("+changes+" changes in 3 s)");
    audited(model,"BASIC loop showing TIME$",Math.max(8,idleAuditSeconds),()->{Thread.sleep(500);return 0;});
    break;
   }
  }
  ui(()->{View v=(View)field(activity,"view");});
  Integer attn=named(keyNames(),"ATTN");if(attn!=null)tap(attn,200);
  Thread.sleep(500);
 }
 private void type(String text)throws Exception{
  for(char c:text.toCharArray()){
   if(c=='\n'){sendKeySync(new android.view.KeyEvent(android.view.KeyEvent.ACTION_DOWN,android.view.KeyEvent.KEYCODE_ENTER));
    sendKeySync(new android.view.KeyEvent(android.view.KeyEvent.ACTION_UP,android.view.KeyEvent.KEYCODE_ENTER));}
   else sendStringSync(String.valueOf(c));
   Thread.sleep(60);
  }
 }
 /** The HP-55's TIMER, as Timer55Test sets it up: the face's own switch labels, tapped (RUN, CLX, TIMER, start). */
 private float[] labelAt(int sw,int pos)throws Exception{
  float[] at=new float[2];
  ui(()->{View v=(View)field(activity,"view");android.graphics.RectF d=(android.graphics.RectF)field(v,"dst");int[] loc=new int[2];v.getLocationOnScreen(loc);
   File face=faceFile(activity.getFilesDir(),d.width()>d.height()?"55-landscape.face":"55.face");check(face!=null,"55 face file");
   String text=new String(Files.readAllBytes(face.toPath()),"UTF-8");
   java.util.regex.Matcher z=java.util.regex.Pattern.compile("(?m)^size\\s+(\\d+)\\s+(\\d+)").matcher(text);check(z.find(),"size");
   java.util.regex.Matcher k=java.util.regex.Pattern.compile("(?m)^switchlabel\\s+"+sw+"\\s+"+pos+"\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)").matcher(text);check(k.find(),"switchlabel "+sw+" "+pos);
   at[0]=loc[0]+d.left+(Float.parseFloat(k.group(1))+Float.parseFloat(k.group(3))/2)*d.width()/Float.parseFloat(z.group(1));
   at[1]=loc[1]+d.top+(Float.parseFloat(k.group(2))+Float.parseFloat(k.group(4))/2)*d.height()/Float.parseFloat(z.group(2));});
  return at;
 }
 private void timer55(String model)throws Exception{
  float[] run=labelAt(1,2),timer=labelAt(1,0);
  touch(run[0],run[1],90);Thread.sleep(500);tap(44,150);   // RUN, CLX
  touch(timer[0],timer[1],90);Thread.sleep(800);          // TIMER
  tap(84,150);Thread.sleep(1500);                         // start
  int changes=displayChanges(3000);
  log("NOTE "+model+": TIMER running, "+changes+" display changes in 3 s");
  cpuPair(model,"TIMER running ("+changes+" changes in 3 s)");
  audited(model,"TIMER running",Math.max(8,idleAuditSeconds),()->{Thread.sleep(500);return 0;});
  tap(84,150);Thread.sleep(800);                          // stop
  audited(model,"TIMER stopped",4,()->{Thread.sleep(500);return 0;});
  touch(run[0],run[1],90);Thread.sleep(500);
 }
 /** A finger on the face's own key (face statement "key N x y w h"), as a person presses it. */
 private void faceKey(String model,int code)throws Exception{tap(code,120);Thread.sleep(150);}
 private static File faceIn(File dir,String folder,String name){File[] l=dir.listFiles();if(l==null)return null;for(File f:l){if(f.getName().equals(name)&&f.getParentFile().getName().equals(folder))return f;if(f.isDirectory()){File r=faceIn(f,folder,name);if(r!=null)return r;}}return null;}
 /** A fresh Voyager starts switched off: ON, then a key to clear its memory message. */
 private void powerOn(String model)throws Exception{
  if(!VOYAGER.contains(model))return;
  Thread.sleep(1500);
  if(shownNow().isEmpty()){faceKey(model,41);Thread.sleep(2000);}
  log("NOTE "+model+": after ON the display shows '"+shownNow()+"'");shot("on-"+model);
  faceKey(model,35);Thread.sleep(1200);
  check(!shownNow().equals("Pr Error"),model+": the memory message stayed");
  log("NOTE "+model+": switched on, display '"+shownNow()+"'");
  check(!shownNow().isEmpty(),model+" did not switch on");
 }
 /** A loop that counts and pauses, started with a finger on R/S: the display must change by itself. */
 /** The HP-41 lists its functions by itself in CATALOG 3 (no text listing can be loaded on it). */
 private void catalog41(String model)throws Exception{
  faceKey(model,44);faceKey(model,31);faceKey(model,41);faceKey(model,74);Thread.sleep(500);
  int drawn=drawsIn(4000);log("NOTE "+model+": catalog 3: "+drawn+" frames drawn in 4 s, display '"+shownNow()+"'");
  shot("catalog-"+model);
  if(drawn>=3)ran(model,"CATALOG 3 scrolling");else log("NOTE "+model+": catalog 3 did not scroll; not measured");
 }
 private void countingLoop(String model)throws Exception{
  Integer rs=named(keyNames(),"R/S");check(rs!=null,model+" R/S key");
  String label=model.startsWith("41")?"01":"1";
  final String text="model: "+model+"\n01  LBL "+label+"\n02  1\n03  +\n04  PSE\n05  GTO "+label+"\n";
  final String program=model.startsWith("41")?"model: 41\n01  LBL \"A\"\n02  1\n03  +\n04  PSE\n05  GTO \"A\"\n":text;
  ui(()->{String r=MainActivity.programLoad(h(),program,true);log("program load "+model+": "+r);});
  Thread.sleep(1000);
  /* the HP-41: back arrow past its memory message, then XEQ 01 */
  if(model.startsWith("41")){faceKey(model,44);for(int key:new int[]{32,4,11,4})faceKey(model,key);}else faceKey(model,rs);
  Thread.sleep(2000);
  int drawn=drawsIn(6000);log("NOTE "+model+": counting loop: "+drawn+" frames drawn in 6 s, display '"+shownNow()+"'");
  shot("counting-"+model);
  if(drawn<3){log("NOTE "+model+": counting loop did not change the display; not measured");return;}
  ran(model,"counting loop with PSE");
  faceKey(model,rs);
 }
 private String shownNow()throws Exception{String[] now={""};ui(()->{byte[] x=MainActivity.displayText(h());now[0]=x==null?"":new String(x);});return now[0].trim();}
 /** Frames drawn in the given time, without the audit: how often the face really changes. */
 private int drawsIn(int ms)throws Exception{MainActivity.drawContinuously=false;int d=MainActivity.framesDrawn;Thread.sleep(ms);return MainActivity.framesDrawn-d;}
 /** The cases the first full run did not reach: each logs what the display showed and how many frames were drawn. */
 private void idleDrawMore()throws Exception{
  for(String entry:(idleModels.isEmpty()?"97,19c":idleModels).split(",")){
   final boolean counting=entry.endsWith("+run");final String model=counting?entry.substring(0,entry.length()-4):entry;
   select(model);powerOn(model);Thread.sleep(3000);
   if(counting){if(model.startsWith("41"))catalog41(model);else countingLoop(model);continue;}
   if(model.equals("55")){
    float[] run=labelAt(1,2),timer=labelAt(1,0);
    touch(run[0],run[1],90);Thread.sleep(500);faceKey(model,44);
    touch(timer[0],timer[1],90);Thread.sleep(800);faceKey(model,84);Thread.sleep(1000);
    ran(model,"TIMER running");
    faceKey(model,84);audited(model,"TIMER stopped",4,()->{Thread.sleep(500);return 0;});
   }else if(model.equals("41cx")){
    for(int key:new int[]{32,4,13,33,42,13,32,4})faceKey(model,key);
    Thread.sleep(1500);ran(model,"XEQ CLOCK");
   }else if(model.equals("75c")){
    paste("FOR I=1 TO 100000 @ DISP TIME$ @ NEXT I");
    for(int i=0;i<300&&!shownNow().endsWith("NEXT I");i++)Thread.sleep(200);   // a key during the typing would end it
    check(shownNow().endsWith("NEXT I"),"the line was not typed: "+shownNow());
    faceKey(model,23);Thread.sleep(2500);
    check(shownNow().matches(".*\\d\\d:\\d\\d:\\d\\d.*"),"the BASIC loop does not show the time: "+shownNow());
    ran(model,"BASIC loop showing TIME$");
   }else if(model.equals("97")||model.equals("19c")){
    int code=model.equals("97")?-14:65;   /* PRINT x */
    int[] rev={0,0};ui(()->rev[0]=MainActivity.paperRevision(h()));
    shot("print-"+model+"-before");
    faceKey(model,code);Thread.sleep(6000);ui(()->rev[1]=MainActivity.paperRevision(h()));
    log("NOTE "+model+": PRINT x touched once: paper revision "+rev[0]+" -> "+rev[1]+", display '"+shownNow()+"'");
    shot("print-"+model+"-after-touch");
    ui(()->rev[0]=MainActivity.paperRevision(h()));
    audited(model,"PRINT x pressed, tape moving",12,()->{faceKey(model,code);Thread.sleep(2000);return 1;});shot("print-"+model+"-audited");
    ui(()->rev[1]=MainActivity.paperRevision(h()));
    log("NOTE "+model+": lines printed by the key: "+(rev[1]-rev[0]));
    String text="model: "+model+"\n01  LBL 1\n02  1\n03  +\n04  PRT X\n05  GTO 1\n";
    ui(()->{String r=MainActivity.programLoad(h(),text,true);log("program load "+model+": "+r);});
    ui(()->rev[0]=MainActivity.paperRevision(h()));
    faceKey(model,model.equals("97")?51:64);Thread.sleep(500);
    audited(model,"program printing in a loop",20,()->{Thread.sleep(500);return 0;});shot("print-"+model+"-program");
    boolean[] on={false};ui(()->on[0]=MainActivity.running(h()));ui(()->rev[1]=MainActivity.paperRevision(h()));
    log("NOTE "+model+": program running "+on[0]+", lines printed by the program: "+(rev[1]-rev[0]));
    if(on[0])faceKey(model,model.equals("97")?51:64);
   }else{
    /* blinking: an error. Classic: 1 ENTER 0 divide; Voyager and Woodstock: overflow */
    java.util.Map<String,Integer> names=keyNames();
    java.util.regex.Matcher sl=java.util.regex.Pattern.compile("scancode\\s+\"slash\"\\s+map 0 (-?\\d+)").matcher(kml());
    Integer one=names.get("1"),zero=names.get("0"),nine=names.get("9"),enter=names.get("ENTER"),eex=names.get("EEX"),times=names.get("×"),over=sl.find()?Integer.parseInt(sl.group(1)):null;
    if(one!=null&&zero!=null&&enter!=null&&over!=null){for(int key:new int[]{one,enter,zero,over})tap(key,150);Thread.sleep(800);
     int drawn=drawsIn(3000);log("NOTE "+model+": after 1 ENTER 0 divide the display shows '"+shownNow()+"', "+drawn+" frames drawn in 3 s");
     if(drawn>=3){ran(model,"blinking after divide by zero");continue;}}
    if(nine!=null&&enter!=null&&eex!=null&&times!=null){tap(nine,150);
     for(int key:new int[]{eex,nine,nine,enter,nine,eex,nine,nine,times})tap(key,150);Thread.sleep(800);
     int drawn=drawsIn(3000);log("NOTE "+model+": after 9E99 ENTER 9E99 times the display shows '"+shownNow()+"', "+drawn+" frames drawn in 3 s");
     if(drawn>=3)ran(model,"blinking after overflow");}
   }
  }
  MainActivity.drawContinuously=false;
  check(auditMissesTotal==0,auditMissesTotal+" stretches of frames were not drawn though they differed");
  log("PASS idle drawing, the remaining cases");
 }
 private void ran(String model,String what)throws Exception{
  int drawn=drawsIn(4000);
  shot("case-"+model);
  log("NOTE "+model+": "+what+": the display shows '"+shownNow()+"', "+drawn+" frames drawn in 4 s");
  cpuPair(model,what);
  audited(model,what,12,()->{Thread.sleep(500);return 0;});
 }
 private static File faceFile(File dir,String name){File[] l=dir.listFiles();if(l==null)return null;for(File f:l){if(f.getName().equals(name)&&f.getParentFile().getName().equals("55-adaptive"))return f;if(f.isDirectory()){File r=faceFile(f,name);if(r!=null)return r;}}return null;}
 /** The tool pages (stack and registers, debugger, program debugger) while a program runs, then still: what shows after the
     program stops must equal what drawing every frame shows. */
 private void overlays(String model)throws Exception{
  java.util.Map<String,Integer> names=keyNames();Integer rs=named(names,"R/S");
  String[] loop=null;for(String[] l:LOOPS)if(l[0].equals(model))loop=l;
  String text=model.startsWith("41")?"model: 41\n01 LBL 01\n02 GTO 01\n":loop==null?null:"model: "+model+"\n01  "+loop[1]+"\n";
  if(rs==null||text==null){log("NOTE "+model+": no loop program for the tool pages");return;}
  ui(()->MainActivity.programLoad(h(),text,true));tap(rs,150);Thread.sleep(500);
  boolean[] run={false};ui(()->run[0]=MainActivity.running(h()));
  log("NOTE "+model+": tool pages with the program "+(run[0]?"running":"not running"));
  for(int page:new int[]{MainActivity.PANE_STACK,MainActivity.PANE_DEBUGGER,MainActivity.PANE_PROGRAM_DEBUGGER}){
   try{ui(()->call("showPage",new Class[]{int.class},page));}catch(Throwable t){log("NOTE "+model+": page "+page+" did not open: "+t.getMessage());continue;}
   Thread.sleep(1500);
   audited(model,"tool page "+page+(run[0]?" with the program running":""),Math.max(6,idleAuditSeconds/4),()->{Thread.sleep(500);return 0;});
   if(run[0]){tap(rs,150);Thread.sleep(800);}
   int[] differing={0};settled(model,"tool page "+page,differing);
   if(run[0]){tap(rs,150);Thread.sleep(300);}
  }
  ui(()->call("showPage",new Class[]{int.class},0));
  if(run[0]){boolean[] r2={false};ui(()->r2[0]=MainActivity.running(h()));if(r2[0])tap(rs,150);}
 }
 /** What the screen shows when drawn on demand equals what it shows when every frame is drawn (nothing running, status bar left out). */
 private void settled(String model,String what,int[] differing)throws Exception{
  MainActivity.drawContinuously=false;Thread.sleep(1500);
  android.graphics.Bitmap a=getUiAutomation().takeScreenshot();
  MainActivity.drawContinuously=true;Thread.sleep(1500);
  android.graphics.Bitmap b=getUiAutomation().takeScreenshot();
  MainActivity.drawContinuously=false;
  int bar=Math.round(activity.getResources().getDisplayMetrics().density*30),n=0;
  for(int y=bar;y<a.getHeight();y+=2)for(int x=0;x<a.getWidth();x+=2)if(a.getPixel(x,y)!=b.getPixel(x,y))n++;
  differing[0]=n;
  log("SETTLED "+model+" "+what+": "+n+" sampled pixels differ between drawing on demand and drawing every frame");
  if(n>0){shot("idle-draw-"+model+"-on-demand");a.recycle();auditMissesTotal++;}else a.recycle();
  b.recycle();
 }
 /** Things a model has that others lack, each with the audit running. */
 private void scenarios(String model)throws Exception{
  int sec=Math.max(10,idleAuditSeconds/3);
  if(model.equals("55"))timer55(model);
  if(model.equals("41cx")||model.equals("41cv")){
   java.util.Map<String,Integer> names=keyNames();Integer rs=named(names,"R/S");
   /* XEQ "CLOCK" from the keyboard: XEQ, ALPHA, C L O C K, ALPHA (the Time module's CLOCK shows the time, which ticks) */
   for(int key:new int[]{32,4,13,33,42,13,32,4})tap(key,180);
   Thread.sleep(1500);
   int changes=displayChanges(4000);
   String[] now={""};ui(()->{byte[] x=MainActivity.displayText(h());now[0]=x==null?"":new String(x);});
   log("NOTE "+model+": after XEQ CLOCK the display shows '"+now[0].trim()+"', "+changes+" changes in 4 s");
   if(changes>=2){cpuPair(model,"CLOCK ("+changes+" changes in 4 s)");audited(model,"CLOCK",Math.max(8,idleAuditSeconds),()->{Thread.sleep(500);return 0;});}
   else log("NOTE "+model+": CLOCK did not show a changing display; not measured");
   tap(44,150);   // back arrow ends the clock display
  }
  if(model.equals("15c")||model.equals("41cx")||model.equals("97")||model.equals("65"))overlays(model);
  if(model.equals("01")){
   /* the watch shows the time: the display changes by itself */
   audited(model,"clock",sec,()->{Thread.sleep(500);return 0;});
  }
  if(model.equals("97")||model.equals("19c"))printingProgram(model);
  if(model.equals("97")||model.equals("19c")){
   /* the printer: every key prints in TRACE; the paper moves */
   ui(()->MainActivity.printerMode(h(),1));
   java.util.Map<String,Integer> names=keyNames();java.util.ArrayList<Integer> digits=new java.util.ArrayList<>();
   for(char c='1';c<='9';c++){Integer code=names.get(String.valueOf(c));if(code!=null)digits.add(code);}
   java.util.Random random=new java.util.Random(11);int[] paper={0};ui(()->paper[0]=MainActivity.paperRevision(h()));
   int[] probe={0};
   audited(model,"printing",sec,()->{if(!digits.isEmpty()){int code=digits.get(random.nextInt(digits.size()));
    boolean[] f=new boolean[3];int[] c=new int[2];
    ui(()->{c[0]=MainActivity.wantedByCore;MainActivity.key(h(),code,true);f[0]=MainActivity.needsDraw(h());});
    Thread.sleep(90);ui(()->{f[1]=MainActivity.needsDraw(h());c[1]=MainActivity.wantedByCore;});
    ui(()->MainActivity.key(h(),code,false));Thread.sleep(90);
    if(probe[0]++<4)log("PROBE key "+code+": needsDraw right after the press "+f[0]+", 90 ms later "+f[1]+", asked by core meanwhile "+(c[1]-c[0])+", drawn so far "+MainActivity.framesDrawn);}
    Thread.sleep(300);return 1;});
   int[] after={0};ui(()->after[0]=MainActivity.paperRevision(h()));
   log("NOTE "+model+": the paper revision went from "+paper[0]+" to "+after[0]);
  }
  if(model.equals("65")||model.equals("67")||model.equals("97")){
   /* a card put in the reader and taken out */
   audited(model,"card in and out",sec,()->{
    boolean[] in={false};ui(()->in[0]=MainActivity.card(h(),"",1));Thread.sleep(1500);
    ui(()->MainActivity.card(h(),null,3));Thread.sleep(1200);return in[0]?1:0;});
  }
 }

 /** One HP-41 import and HP41UC export from a fresh 41CX (select deletes its saved state, so it
     starts at MEMORY LOST). RAW is the file's bytes. */
 private volatile String step="idle";
 private int repeatOriginal=15,repeatFresh=5;
 private boolean syncStart;
 @Override public void onCreate(Bundle args){
  if(args!=null){syncStart="1".equals(args.getString("syncstart",""));idleModels=args.getString("models","");idleCpuSeconds=Integer.parseInt(args.getString("cpu","6"));idleAuditSeconds=Integer.parseInt(args.getString("audit","60"));repeatOriginal=Integer.parseInt(args.getString("original","15"));repeatFresh=Integer.parseInt(args.getString("fresh","5"));}
  super.onCreate(args);
 }
 private void hp41Export(byte[] raw)throws Exception{
  step="select 41cx";
  select("41cx");
  step="wait for start-up";
  Thread.sleep(1500);
  step="import RAW";
  ui(()->importRaw("formats",raw));
  step="open Program Memory";
  openTool();
  step="export HP41UC";
  String uc=new String(exportAs("HP41UC text (.txt)","text/plain"),StandardCharsets.US_ASCII);
  check(uc.startsWith("LBL \""),uc);
  step="close";
  ui(()->memory().close());
  step="idle";
  log("PASS HP-41 HP41UC text export");
 }

 /** Repeat the HP-41 export from MEMORY LOST: ORIGINAL times with the label bytes the first stalled
     runs used (F4: three letters and a stray T step), NEW times with F5. A watchdog thread records
     every thread's Java stack and a screenshot if one pass takes over 90 s, says so in the log, and
     holds the app for two minutes so the host can take native stacks before anything is stopped. */
 private void stallRepeat(int original,int fresh)throws Exception{
  output=new File(activity.getCacheDir(),"final-artifact");
  check(output.isDirectory()||output.mkdirs(),"screenshot folder");
  final long[] began={0};
  final boolean[] done={false};
  Thread watchdog=new Thread(()->{
   try{
    while(!done[0]){
     Thread.sleep(2000);
     long start=began[0];
     if(start==0||SystemClock.uptimeMillis()-start<90000)continue;
     StringBuilder text=new StringBuilder("STALL-CAPTURE step="+step+"\n");
     for(java.util.Map.Entry<Thread,StackTraceElement[]> entry:Thread.getAllStackTraces().entrySet()){
      text.append("THREAD ").append(entry.getKey().getName()).append(" state=").append(entry.getKey().getState()).append('\n');
      for(StackTraceElement frame:entry.getValue())text.append("    at ").append(frame).append('\n');
     }
     try{
      android.graphics.Bitmap shot=getUiAutomation().takeScreenshot();
      if(shot!=null){
       try(java.io.FileOutputStream out=new java.io.FileOutputStream(new File(output,"stall.png"))){
        shot.compress(android.graphics.Bitmap.CompressFormat.PNG,100,out);
       }
      }
     }catch(Exception e){text.append("screenshot failed: ").append(e).append('\n');}
     try{Files.write(new File(output,"stall-java-stacks.txt").toPath(),text.toString().getBytes(StandardCharsets.UTF_8));}
     catch(java.io.IOException e){log("could not save stacks: "+e);}
     log(text.toString());
     log("STALL-CAPTURE-READY step="+step);
     Thread.sleep(120000);
     return;
    }
   }catch(InterruptedException e){}
  },"stall-watchdog");
  watchdog.setDaemon(true);
  watchdog.start();
  int total=original+fresh;
  long slowest=0;
  for(int i=1;i<=total;i++){
   boolean old=i<=original;
   byte[] raw=old?new byte[]{(byte)0xc0,0,(byte)0xf4,0,'T','E','S','T',0x25,(byte)0xc0,0,0x0d}
                  :new byte[]{(byte)0xc0,0,(byte)0xf5,0,'T','E','S','T',0x25,(byte)0xc0,0,0x0d};
   began[0]=SystemClock.uptimeMillis();
   hp41Export(raw);
   long took=SystemClock.uptimeMillis()-began[0];
   began[0]=0;
   slowest=Math.max(slowest,took);
   log("PASS pass "+i+" of "+total+" ("+(old?"original F4":"new F5")+" label) in "+took+" ms");
  }
  done[0]=true;
  watchdog.interrupt();
  log("PASS "+total+" HP-41 exports from MEMORY LOST, slowest "+slowest+" ms");
 }

 @Override public void onStart(){
  Bundle result=new Bundle();
  if(phase.startsWith("idle-draw"))watchdog();
  if(phase.startsWith("idle-draw")){output=new File(getTargetContext().getCacheDir(),"idle");output.mkdirs();}
  try{
   if(phase.startsWith("idle-draw")&&!syncStart){
    /* startActivitySync and waitForIdleSync wait for a quiet main thread, which a loaded emulator that draws every frame
       never has; wait for the activity itself instead */
    android.app.Instrumentation.ActivityMonitor monitor=addMonitor(MainActivity.class.getName(),null,false);
    getTargetContext().startActivity(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
    activity=(MainActivity)waitForMonitorWithTimeout(monitor,120000);
    if(activity==null)throw new IllegalStateException("MainActivity did not start in 120 s");
   }else
   activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class)
    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
   ready();
   if(phase.equals("catalog-edits")){catalogEdits("41cv");catalogEdits("95c");}
   else if(phase.equals("convert-error"))convertError();
   else if(phase.equals("issue14"))issue14();
   else if(phase.equals("issue14-phone"))issue14Phone();
   else if(phase.equals("tablet"))tablet();
   else if(phase.equals("voyager"))voyagerPickers();
   else if(phase.equals("export-formats"))exportFormats();
   else if(phase.equals("unread"))unread();
   else if(phase.equals("draw-times"))drawTimes();
   else if(phase.equals("editor-font"))editorFont();
   else if(phase.equals("program-windows"))programWindows();
   else if(phase.equals("idle-draw"))idleDraw();
   else if(phase.equals("idle-draw-ui"))idleDrawUi();
  else if(phase.equals("idle-draw-lp"))idleDrawLp();
  else if(phase.equals("idle-draw-more"))idleDrawMore();
   else if(phase.equals("stall-repeat"))stallRepeat(repeatOriginal,repeatFresh);
   else if(phase.equals("sting-classic"))hp19cAnd55();
   else{
    hp15c();
    hp6797("67",250,"35 53: R↓","35 54: R↑","35 52: X⇄Y","22 31 13: GTO c");
    hp6797("97",252,"-31: R↓","16 21 04: SF 4","16 22 04: CF 4","16 -14: PRT STK");
    voyagerPickers();
    spicePicker();
    hp19cAnd55();
    hp95c();hp65();hp41();editor();exportFormats();unread();
   }
   result.putString("stream",log+"ALL PROGRAM MEMORY CHECKS PASS\n");
   finish(Activity.RESULT_OK,result);
  }catch(Throwable problem){
   StringWriter stack=new StringWriter();
   problem.printStackTrace(new PrintWriter(stack));
   result.putString("stream",log+stack.toString());
   finish(Activity.RESULT_CANCELED,result);
  }
 }
}
