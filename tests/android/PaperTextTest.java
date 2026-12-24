/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.net.Uri;
import android.os.*;
import android.view.*;
import android.widget.PopupMenu;
import java.io.*;
import java.nio.file.*;
import java.util.*;

/** Printer paper as plain text on Android (doc/native/printer-text.md). Each
 *  known printout of tests/fixtures/paper-text (the ROMs' own tapes,
 *  tests/paper_export.c), shipped in this test APK's assets, is loaded into
 *  its calculator as the app restores a model's roll (paperFile). Then the
 *  menu's Copy printer paper as text and Save printer paper as text… run as
 *  the user picks them: the clipboard, and the document the picker returns
 *  (answered here with a file of the test's), must hold the fixture's text.
 *  With no paper, Copy changes nothing on the clipboard. */
public class PaperTextTest extends FinalArtifactTest {
 static final String[][] CASES={{"97","97"},{"19c","19c"},{"91","91"},{"92","92"},{"95c","95c"},{"10","10"},{"41","41cv"}};
 byte[] asset(String name)throws IOException{
  try(InputStream in=getContext().getAssets().open("paper-text/"+name)){
   ByteArrayOutputStream out=new ByteArrayOutputStream();byte[] b=new byte[8192];int n;
   while((n=in.read(b))>0)out.write(b,0,n);return out.toByteArray();
  }
 }
 ClipboardManager clipboard(){return (ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);}
 String clip()throws Exception{String[] s={null};ui(()->{ClipData c=clipboard().getPrimaryClip();s[0]=c==null||c.getItemCount()==0?null:String.valueOf(c.getItemAt(0).getText());});return s[0];}
 MenuItem item(int id)throws Exception{
  MenuItem[] found={null};
  ui(()->{PopupMenu popup=new PopupMenu(activity,view());activity.populateMenu(popup.getMenu(),false);activity.prepareMenu(popup.getMenu());found[0]=popup.getMenu().findItem(id);});
  return found[0];
 }
 /** Android 15 shows the clipboard preview over the app after a copy: wait until the app's window is the active one again. */
 void awaitApp()throws Exception{
  String pkg=getTargetContext().getPackageName();
  for(int i=0;i<100;i++){android.view.accessibility.AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();
   if(root!=null&&pkg.contentEquals(String.valueOf(root.getPackageName())))return;Thread.sleep(100);}
 }
 void paperText(String fixture,String model)throws Exception{
  select(model);
  if(model.equals("41cv"))ui(()->{String why=MainActivity.moduleInstall(h(),new File(((HP41Modules)field(activity,"modules")).modulesDir(),"82143a.mod").getPath(),1);
   check(why==null,"82143A install: "+why);activity.modulesChanged();});
  byte[] tape=asset(fixture+".tape");String expected=new String(asset(fixture+".txt"),"UTF-8");
  File file=new File(activity.getCacheDir(),"paper-fixture.tape");Files.write(file.toPath(),tape);
  ui(()->check((Boolean)call("paperFile",new Class[]{long.class,String.class,boolean.class},h(),file.getPath(),false),"the fixture tape loads as the paper file"));
  MenuItem copy=item(MainActivity.MENU_COPY_PAPER_TEXT),save=item(MainActivity.MENU_SAVE_PAPER_TEXT);
  check(copy!=null&&copy.isVisible()&&"Copy printer paper as text".contentEquals(copy.getTitle()),fixture+": Copy printer paper as text in the menu");
  check(save!=null&&save.isVisible()&&"Save printer paper as text…".contentEquals(save.getTitle()),fixture+": Save printer paper as text… in the menu");
  /* Copy */
  ui(()->clipboard().setPrimaryClip(ClipData.newPlainText("np-test","")));
  ui(()->check(activity.onOptionsItemSelected(copy),"copy handled"));
  Thread.sleep(300);awaitApp();
  String copied=clip();
  check(expected.equals(copied),fixture+": the clipboard holds the fixture text, not:\n"+copied);
  /* Save: the document picker answered with a file of the test's */
  File saved=new File(activity.getCacheDir(),"paper-saved.txt");saved.delete();
  Intent[] asked={null};
  Instrumentation.ActivityMonitor picker=new Instrumentation.ActivityMonitor(){
   @Override public Instrumentation.ActivityResult onStartActivity(Intent intent){
    if(!Intent.ACTION_CREATE_DOCUMENT.equals(intent.getAction()))return null;
    asked[0]=intent;
    return new Instrumentation.ActivityResult(Activity.RESULT_OK,new Intent().setData(Uri.fromFile(saved)));
   }
  };
  addMonitor(picker);
  try{
   ui(()->check(activity.onOptionsItemSelected(save),"save handled"));
   for(int i=0;i<50&&!(saved.isFile()&&saved.length()>0);i++)Thread.sleep(100);
  }finally{removeMonitor(picker);}
  check(asked[0]!=null&&"text/plain".equals(asked[0].getType())&&(model+"-paper.txt").equals(asked[0].getStringExtra(Intent.EXTRA_TITLE)),
   fixture+": the picker is asked for a text document named "+model+"-paper.txt");
  byte[] written=Files.readAllBytes(saved.toPath());
  check(Arrays.equals(written,expected.getBytes("UTF-8")),fixture+": the saved document is the fixture text (UTF-8, LF), not:\n"+new String(written,"UTF-8"));
  if(fixture.equals("97")||fixture.equals("41")){
   /* the Printer paper dialog's own Copy as Text and Save as Text… */
   MenuItem paper=item(9);
   ui(()->check(activity.onOptionsItemSelected(paper),"Printer paper"));
   /* the paper view on screen, laid out with its roll, before the picture */
   android.graphics.Rect bounds=new android.graphics.Rect();
   for(int i=0;i<50&&bounds.height()<=0;i++){Thread.sleep(100);
    android.view.accessibility.AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();
    if(root==null)continue;
    for(android.view.accessibility.AccessibilityNodeInfo n:root.findAccessibilityNodeInfosByText("Printer paper"))
     if("Printer paper".contentEquals(String.valueOf(n.getContentDescription())))n.getBoundsInScreen(bounds);}
   check(bounds.height()>0,fixture+": the Printer paper window shows the roll");
   Thread.sleep(1500);shot(fixture+"-printer-paper-dialog");
   sendKeyDownUpSync(KeyEvent.KEYCODE_BACK);Thread.sleep(300);
  }
  /* No paper: nothing copied */
  ui(()->MainActivity.clearPaper(h()));
  ui(()->clipboard().setPrimaryClip(ClipData.newPlainText("np-test","untouched")));
  awaitApp();
  ui(()->check(activity.onOptionsItemSelected(copy),"copy handled"));
  Thread.sleep(300);awaitApp();
  check("untouched".equals(clip()),fixture+": with no paper, Copy leaves the clipboard alone");
  log("PASS "+fixture+" ("+model+"): Copy printer paper as text and Save printer paper as text… give tests/fixtures/paper-text/"+fixture+".txt ("+written.length+" bytes) from the ROM's tape; an empty tape copies nothing");
  saved.delete();file.delete();
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"paper-text");check(output.mkdir()||output.isDirectory(),"output");
  for(String[] c:CASES)paperText(c[0],c[1]);
  Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes("UTF-8"));
  result.putString("stream",log+"ALL PAPER TEXT CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));result.putString("stream",log+trace.toString());finish(Activity.RESULT_CANCELED,result);}}
}
