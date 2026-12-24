/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.os.*;
import android.view.accessibility.AccessibilityNodeInfo;
import java.io.*;
import java.lang.reflect.*;
import java.nio.file.*;
import java.util.*;
import java.util.regex.*;

/** Android gate: module moves and New session through the real dialogs,
 * UTF-8 Module Info and the explicit-page LOD rejection. 41CV, synthetic MOD2. */
public final class ModuleConfigGateTest extends FinalArtifactTest {
 static byte[] mod2(String title,int[][] pages,int[] fatName)throws Exception{
  ByteArrayOutputStream out=new ByteArrayOutputStream();
  byte[] header=new byte[729];System.arraycopy("MOD2".getBytes("US-ASCII"),0,header,0,4);
  byte[] t=title.getBytes("ISO-8859-1");System.arraycopy(t,0,header,5,t.length);header[696]=(byte)pages.length;out.write(header);
  for(int i=0;i<pages.length;i++){
   byte[] meta=new byte[36];byte[] n=("P"+i).getBytes("US-ASCII");System.arraycopy(n,0,meta,0,n.length);
   meta[29]=(byte)pages[i][0];meta[30]=(byte)pages[i][1];meta[31]=(byte)pages[i][2];out.write(meta);
   int[] rom=new int[4096];
   if(fatName!=null){rom[0]=5;rom[1]=1;rom[2]=1;rom[3]=0;for(int k=0;k<fatName.length;k++)rom[0x100-1-k]=fatName[k];rom[0x100]=0x3e0;}
   for(int w:rom){out.write(w>>8);out.write(w&0xff);}
   out.write(new byte[32]);
  }
  return out.toByteArray();
 }
 File write(File dir,String name,byte[] data)throws Exception{File f=new File(dir,name);Files.write(f.toPath(),data);return f;}
 String names()throws Exception{String[] r={null};ui(()->r[0]=String.join("\n",MainActivity.moduleNames(h())));return r[0];}
 String pages()throws Exception{String[] r={null};ui(()->r[0]=MainActivity.moduleInfo(h(),false));return r[0];}
 /** Touches the dialog row/button whose text starts with text. AlertDialog list
  * rows are not clickable accessibility nodes, so this injects a real touch. */
 /** A system "not responding" dialog (another app, e.g. Digital Wellbeing on
  *  the test AVD) can cover the app; it is answered with Wait and logged, as
  *  AdaptiveFaceTest does, never by stopping that app. */
 boolean answerAnr()throws Exception{
  android.accessibilityservice.AccessibilityServiceInfo info=getUiAutomation().getServiceInfo();
  info.flags|=android.accessibilityservice.AccessibilityServiceInfo.FLAG_RETRIEVE_INTERACTIVE_WINDOWS;getUiAutomation().setServiceInfo(info);
  for(android.view.accessibility.AccessibilityWindowInfo w:getUiAutomation().getWindows()){
   AccessibilityNodeInfo root=w.getRoot();if(root==null)continue;
   boolean anr=!root.findAccessibilityNodeInfosByText("isn't responding").isEmpty()||!root.findAccessibilityNodeInfosByText("not responding").isEmpty();
   if(!anr)continue;
   for(AccessibilityNodeInfo n:root.findAccessibilityNodeInfosByText("Wait"))
    for(AccessibilityNodeInfo c=n;c!=null;c=c.getParent())if(c.isClickable()){log("ANR dialog answered with Wait");c.performAction(AccessibilityNodeInfo.ACTION_CLICK);Thread.sleep(1000);return true;}
  }
  return false;
 }
 boolean click(String text)throws Exception{
  for(int attempt=0;attempt<30;attempt++){if(attempt%10==9)answerAnr();AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();
   if(root!=null)for(AccessibilityNodeInfo n:root.findAccessibilityNodeInfosByText(text)){
    String shown=String.valueOf(n.getText());
    if(!shown.toLowerCase(Locale.ROOT).startsWith(text.toLowerCase(Locale.ROOT)))continue;
    android.graphics.Rect r=new android.graphics.Rect();n.getBoundsInScreen(r);touch(r.centerX(),r.centerY(),60);
    waitForIdleSync();Thread.sleep(600);return true;}
   Thread.sleep(200);}
  return false;
 }
 String line(String report,String page){for(String l:report.split("\r?\n"))if(l.startsWith(page+":"))return l;return "";}
 List<String> sideTabs() {
  android.widget.HorizontalScrollView strip=(android.widget.HorizontalScrollView)activity.sidePane.getChildAt(0);
  android.widget.LinearLayout tabs=(android.widget.LinearLayout)strip.getChildAt(0);
  List<String> labels=new ArrayList<>();
  for(int i=0;i<tabs.getChildCount();i++)labels.add(((android.widget.TextView)tabs.getChildAt(i)).getText().toString());
  return labels;
 }
 void printerSidePane()throws Exception{
  ui(()->{
   SidePane pane=activity.sidePane;
   boolean wasOpen=pane.open();
   int wasSelected=pane.tool();
   android.content.SharedPreferences prefs=activity.getPreferences(0);
   int remembered=prefs.getInt(MainActivity.SIDE_PANE_TOOL,0);
   String printer=new File(((HP41Modules)field(activity,"modules")).modulesDir(),"82143a.mod").getPath();
   pane.open(MainActivity.PANE_DEBUGGER);
   List<String> before=sideTabs();
   check(before.indexOf("Back label")>=0&&!before.contains("Printer"),"tabs without a printer: "+before);
   check(MainActivity.moduleInstall(h(),printer,1)==null,"attach an 82143A");
   activity.modulesChanged();
   List<String> withPrinter=new ArrayList<>(before);
   withPrinter.add(withPrinter.indexOf("Back label")+1,"Printer");
   check(sideTabs().equals(withPrinter),"Printer follows Back label: "+sideTabs());
   check(pane.showing(MainActivity.PANE_DEBUGGER),"attach preserves the selected tab");
   check(activity.paneRoute(MainActivity.PANE_PRINTER),"open the Printer tab");
   check(MainActivity.moduleRemoveChecked(h(),1)==null,"detach the 82143A");
   activity.modulesChanged();
   check(sideTabs().equals(before),"detach preserves the other tabs: "+sideTabs());
   check(pane.showing(MainActivity.PANE_BACK),"detaching selected Printer returns to Back label");
   prefs.edit().putInt(MainActivity.SIDE_PANE_TOOL,remembered).apply();
   if(wasOpen)pane.open(wasSelected);else pane.close();
  });
  log("PASS HP-41 Printer tab order and selection across attach and detach");
 }
 /** Resume the model's on-disk session through MainActivity.select. */
 void restoreConflictingSession(File dir)throws Exception{
  select("41cv");
  File base=new File(dir,"peripheral-base.nst");
  File raw=write(dir,"peripheral-session.raw",new byte[]{(byte)0xc0,0,(byte)0xf7,0,'N','P','T','E','S','T',
                     0x12,(byte)0x83,0x13,0x40,(byte)0xc0,0,0x0d});
  String[] paths=new String[2];
  ui(()->{
   check(MainActivity.hp41New(h(),true),"fresh HP-41 memory");
   HP41Modules modules=(HP41Modules)field(activity,"modules");
   String printer=new File(modules.modulesDir(),"82143a.mod").getPath();
   paths[0]=new File(modules.modulesDir(),"HPIL.MOD").getPath();
   paths[1]=(String)call("statePathFor",new Class[]{String.class},"41cv");
   check(MainActivity.moduleInstall(h(),printer,2)==null,"install printer in port 2");
   String conflict=MainActivity.moduleInstall(h(),paths[0],3);
   check(conflict!=null&&conflict.contains("cannot be installed together"),"new conflicting install refused");
  });
  ui(()->MainActivity.key(h(),8,true));
  Thread.sleep(120);
  ui(()->MainActivity.key(h(),8,false));
  Thread.sleep(250);
  ui(()->{
   check(MainActivity.program(h(),raw.getPath(),false),"load the test program");
   check(MainActivity.state(h(),base.getPath(),true),"save seed session");
  });
  String state=new String(Files.readAllBytes(base.toPath()),"UTF-8");
  Matcher status=Pattern.compile("<loc addr=\"d\" data=\"([0-9a-f]+)\"/>").matcher(state);
  check(status.find(),"HP-41 status register in fixture");
  String address=Long.toHexString((Long.parseLong(status.group(1),16)>>12)&0x3ff);
  String r00="<loc addr=\""+address+"\" data=\"";
  String value="12345000000002";
  String amended=state.replaceFirst(Pattern.quote(r00)+"[0-9a-f]+",r00+value);
  check(!amended.equals(state),"seed user register R00");
  int body=amended.indexOf('\n',amended.indexOf("<state "))+1;
  check(body>0,"find state body");
  byte[] legacy=(amended.substring(0,body)+
    "<module port=\"3\" path=\""+paths[0]+"\"><chip name=\"HP-IL controller\"><registers/></chip></module>\n"+
    amended.substring(body)).getBytes("UTF-8");

  select("35");
  File autosave=new File(paths[1]);
  Files.write(autosave.toPath(),legacy);
  ui(()->check((boolean)call("select",new Class[]{String.class},"41cv"),"resume legacy autosave"));
  String notice=activity.lastStateNotice;
  check(notice!=null&&notice.contains("82143A Printer in port 2")&&
        notice.contains("82160A HP-IL Module from port 3")&&notice.contains("cannot be installed together"),"notice: "+notice);
  boolean shown=false;
  for(int attempt=0;attempt<30&&!shown;attempt++){
   AccessibilityNodeInfo active=getUiAutomation().getRootInActiveWindow();
   shown=active!=null&&!active.findAccessibilityNodeInfosByText("Kept the 82143A Printer").isEmpty();
   if(!shown)Thread.sleep(200);
  }
  check(shown,"restore notice visible in the active window");
  Thread.sleep(200);
  shot("item316-restore-adaptation");
  ui(()->{
   String[] ports=MainActivity.modulePorts(h());
   check("82143A".equals(ports[4])&&ports[7].isEmpty(),"keep the lower port only");
   check(Arrays.toString(MainActivity.programNames(h())).contains("NPTEST"),"keep program memory");
   check(MainActivity.state(h(),base.getPath(),true),"inspect restored R00");
  });
  check(new String(Files.readAllBytes(base.toPath()),"UTF-8").contains(r00+value+"\"/>"),"keep user register R00");
  check(Arrays.equals(Files.readAllBytes(autosave.toPath()),legacy),"leave autosave bytes intact");
  log("PASS Android autosave notice, lowest port, register R00, NPTEST program and original file bytes");
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  File dir=new File(activity.getCacheDir(),"wp7");dir.mkdirs();
  if(phase.equals("restore-conflict")){
   restoreConflictingSession(dir);
   result.putString("stream",log+"ITEM 316 RESTORE PASS\n");finish(Activity.RESULT_OK,result);
   return;
  }
  File a=write(dir,"ANYA.MOD",mod2("ANYA",new int[][]{{0x1f,0,1}},null)),b=write(dir,"ANYB.MOD",mod2("ANYB",new int[][]{{0x1f,0,1}},null));
  select("15c");select("41cv");Thread.sleep(1200);
  ui(()->check(MainActivity.module(h(),a.getPath())&&MainActivity.module(h(),b.getPath()),"load two modules"));
  check(names().contains("Port 1: ANYA")&&names().contains("Port 2: ANYB"),"ports 1,2");
  check(line(pages(),"08").contains("ANYA")&&line(pages(),"10").contains("ANYB"),"pages 8 and A: "+pages());
  // Real dialog (the HP-41 Modules view): port 2 -> Move to… -> Port 1 -> confirm.
  menu(20,"HP-41 modules");Thread.sleep(600);
  ui(()->{HP41Modules m=(HP41Modules)field(activity,"modules");check(m.dialog!=null&&m.dialog.isShowing(),"modules view");
   m.move[1].performClick();});
  waitForIdleSync();Thread.sleep(400);clickText("Port 1: ANYA");
  waitForIdleSync();Thread.sleep(400);shot("wp7-move-confirm");clickText("Move");waitForIdleSync();Thread.sleep(600);
  ui(()->((HP41Modules)field(activity,"modules")).dialog.dismiss());
  Thread.sleep(800);log("after move to port 1:\n"+names());
  check(names().contains("Port 1: ANYB")&&names().contains("Port 2: ANYA"),"swapped ports");
  check(line(pages(),"08").contains("ANYB")&&line(pages(),"10").contains("ANYA"),"ANYB now lower memory: "+pages());
  log("PASS Move (port 2 to port 1) through the HP-41 modules view");
  // Move down from the last port is refused, configuration unchanged.
  ui(()->check(!MainActivity.moduleMove(h(),4,1)&&!MainActivity.moduleMove(h(),3,1),"refused moves"));
  check(names().contains("Port 1: ANYB"),"unchanged");
  // New session: keep, then remove.
  menu(46,"New HP-41 session");shot("wp7-new-session");check(click("Keep modules"),"keep");Thread.sleep(800);
  check(names().contains("Port 1: ANYB")&&names().contains("Port 2: ANYA"),"kept modules");
  menu(46,"New HP-41 session");check(click("Remove modules"),"remove");Thread.sleep(800);
  check(names().split("empty",-1).length-1==4,"all ports empty: "+names());
  log("PASS New HP-41 session keep/remove");
  printerSidePane();
  // UTF-8 Module Info on Android.
  File uni=write(dir,"UNI.MOD",mod2("Café ©",new int[][]{{0x1f,0,1}},new int[]{0x4E,0x01,0x4C,0x1E,0x02,0x03,0x04,0x05|0x80}));
  ui(()->check(MainActivity.module(h(),uni.getPath()),"load UNI"));
  String[] full={null};ui(()->full[0]=MainActivity.moduleInfo(h(),true));
  check(full[0].contains("05,00 8100 ΣAµ↑BCDE 4K MCODE"),"UTF-8 FAT name");
  check(full[0].contains("module: Café ©"),"UTF-8 title");
  log("PASS UTF-8 Module Info");
  // V41 configuration naming the same explicit page twice: rejected with reason.
  write(dir,"FIXC.MOD",mod2("FIXC",new int[][]{{0x0c,0,1}},null));write(dir,"FIXC2.MOD",mod2("FIXC2",new int[][]{{0x0c,0,1}},null));
  File lod=write(dir,"conflict.lod","$MODULE NUT-CV\n$MODULE FIXC\n$MODULE FIXC2\n".getBytes("US-ASCII"));
  String[] error={null};
  ui(()->{Method m=MainActivity.class.getDeclaredMethod("importV41",File.class);m.setAccessible(true);
   try{m.invoke(activity,lod);error[0]="(imported)";}catch(InvocationTargetException e){error[0]=String.valueOf(e.getCause().getMessage());}});
  log("import message: "+error[0]);
  check(error[0].contains("Module FIXC2 needs its fixed page C (bank 1), which is already occupied by FIXC"),"explicit page conflict explained");
  check(names().contains("Port 1: Caf"),"calculator preserved after rejection");
  log("PASS explicit-page LOD rejection");
  Files.write(new File(output,"wp7.txt").toPath(),log.toString().getBytes("UTF-8"));
  result.putString("stream",log+"MODULE GATE PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
