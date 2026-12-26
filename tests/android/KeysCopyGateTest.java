/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.content.pm.ActivityInfo;
import android.content.res.Configuration;
import android.os.*;
import android.view.KeyEvent;
import java.io.*;
import java.nio.file.*;
import java.util.*;

/**
 * Android keyboard/copy gate: real KeyEvents into the Activity (HP-41CX
 * ROM, shipped library) for Tab (gold shift), ' and " (multiply), Backspace (←),
 * , < > (decimal point), and the copy shortcuts of 0.15 (as on
 * Win32: Ctrl alone copies nothing; Ctrl+C value, Ctrl+Shift+C text,
 * Ctrl+Alt+C image) plus the Edit menu copies. The clipboard used is the
 * emulator's; its prior clip is restored.
 */
public final class KeysCopyGateTest extends FinalArtifactTest {
 String lcd()throws Exception{String[] s={null};ui(()->s[0]=FrozenDecoderTest.readText(h()));return s[0];}
 ClipboardManager clipboard(){return (ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);}
 String clip()throws Exception{String[] s={null};ui(()->{ClipData c=clipboard().getPrimaryClip();s[0]=c==null||c.getItemCount()==0?null:String.valueOf(c.getItemAt(0).getText());});return s[0];}
 void setClip(String text)throws Exception{ui(()->clipboard().setPrimaryClip(ClipData.newPlainText("np-test",text)));}
 /** Android 15 shows system overlays after a copy (the clipboard preview); input injected while another app's window is the active
  *  one is refused ("not directed at a window owned by uid"). Wait, on the system's own state, until the active window is ours. */
 void awaitApp()throws Exception{
  String pkg=getTargetContext().getPackageName();
  for(int i=0;i<100;i++){android.view.accessibility.AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();
   if(root!=null&&pkg.contentEquals(String.valueOf(root.getPackageName()))){
    boolean[] focused={false};ui(()->focused[0]=activity.hasWindowFocus()&&activity.getCurrentFocus()==view());
    if(focused[0])return;
   }
   Thread.sleep(100);}
  throw new AssertionError("calculator did not regain keyboard focus");
 }
 void send(int code,int meta)throws Exception{
  awaitApp();
  long t=SystemClock.uptimeMillis();
  sendKeySync(new KeyEvent(t,t,KeyEvent.ACTION_DOWN,code,0,meta));Thread.sleep(120);
  sendKeySync(new KeyEvent(t,SystemClock.uptimeMillis(),KeyEvent.ACTION_UP,code,0,meta));Thread.sleep(250);
 }
 void key(int code)throws Exception{send(code,0);}
 void shifted(int code)throws Exception{
  awaitApp();
  long t=SystemClock.uptimeMillis();int m=KeyEvent.META_SHIFT_ON|KeyEvent.META_SHIFT_LEFT_ON;
  sendKeySync(new KeyEvent(t,t,KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_SHIFT_LEFT,0,m));
  send(code,m);
  sendKeySync(new KeyEvent(t,SystemClock.uptimeMillis(),KeyEvent.ACTION_UP,KeyEvent.KEYCODE_SHIFT_LEFT,0,0));Thread.sleep(150);
 }
 void digits(String s)throws Exception{for(char c:s.toCharArray())key(KeyEvent.KEYCODE_0+(c-'0'));}
 void expect(String regex,String what)throws Exception{
  String t="";for(int i=0;i<30;i++){t=lcd();if(t.matches(regex))break;Thread.sleep(100);}
  log(what+": LCD ["+t+"]");check(t.matches(regex),what+" expected /"+regex+"/ got ["+t+"]");
 }
 void clear()throws Exception{key(KeyEvent.KEYCODE_DEL);key(KeyEvent.KEYCODE_DEL);}
 /** Deliver a keyboard change between starting Paste and its first frame. */
 void keyboardChange()throws Exception{
  int flags=activity.getPackageManager().getActivityInfo(activity.getComponentName(),0).configChanges;
  int needed=ActivityInfo.CONFIG_KEYBOARD|ActivityInfo.CONFIG_KEYBOARD_HIDDEN|ActivityInfo.CONFIG_NAVIGATION;
  setClip("246");awaitApp();
  ui(()->{
   Configuration before=new Configuration(activity.getResources().getConfiguration());
   Configuration attached=new Configuration(before);
   attached.keyboard=before.keyboard==Configuration.KEYBOARD_QWERTY?Configuration.KEYBOARD_NOKEYS:Configuration.KEYBOARD_QWERTY;
   call("pasteFromClipboard",new Class[0]);
   check((boolean)field(activity,"pasteActive"),"Paste started");
   activity.onConfigurationChanged(attached);
   activity.onConfigurationChanged(before);
   check((boolean)field(activity,"pasteActive"),"keyboard change stopped Paste");
  });
  boolean[] active={true};
  for(int i=0;i<60&&active[0];i++){Thread.sleep(100);ui(()->active[0]=(boolean)field(activity,"pasteActive"));}
  check(!active[0],"Paste did not finish");
  expect("\\s*246_\\s*","Paste after keyboard change");
  key(KeyEvent.KEYCODE_ENTER);
  expect("\\s*246\\.0000\\s*","first key after Paste");
  check((flags&needed)==needed,"keyboard changes recreate the activity");
 }
 String clipped(String what)throws Exception{
  String c=null,l=lcd();for(int i=0;i<30;i++){c=clip();if(l.equals(c))break;Thread.sleep(100);}
  log(what+": clipboard ["+c+"] LCD ["+l+"]");check(l.equals(c),what+" clipboard equals decoded LCD");return c;
 }
 static final int DOWN=KeyEvent.ACTION_DOWN,UP=KeyEvent.ACTION_UP;
 int copies()throws Exception{int[] n={0};ui(()->n[0]=activity.copyCount);return n[0];}
 /** The clip as an image: the PNG behind the provider URI, or null. */
 android.graphics.Bitmap clipImage()throws Exception{android.graphics.Bitmap[] b={null};ui(()->{ClipData c=clipboard().getPrimaryClip();
  if(c==null||c.getItemCount()==0||c.getItemAt(0).getUri()==null)return;android.net.Uri u=c.getItemAt(0).getUri();
  check("image/png".equals(activity.getContentResolver().getType(u)),"clip is a PNG: "+u);
  try(InputStream in=activity.getContentResolver().openInputStream(u)){b[0]=android.graphics.BitmapFactory.decodeStream(in);}});return b[0];}
 /** Checks what the last copy put on the clipboard: "value", "text" or "image". */
 void copied(String name,String kind)throws Exception{
  String[] last={null};ui(()->last[0]=activity.lastCopyKind);
  check(kind.equals(last[0]),name+": copied as "+kind+", not "+last[0]);
  if(kind.equals("text")){clipped(name);return;}
  if(kind.equals("value")){String[] v={null};ui(()->{byte[] raw=MainActivity.displayValue(h());v[0]=raw==null?null:new String(raw,"UTF-8");});
   check(v[0]!=null,name+": the display holds a value");String c=null;for(int i=0;i<30;i++){c=clip();if(v[0].equals(c))break;Thread.sleep(100);}
   log(name+": clipboard ["+c+"] value ["+v[0]+"] LCD ["+lcd()+"]");check(v[0].equals(c),name+": clipboard equals the display value");return;}
  android.graphics.Bitmap img=clipImage();int[] r={0,0,0,0};ui(()->{int[] d=MainActivity.displayRect(h());System.arraycopy(d,0,r,0,4);});
  check(img!=null&&img.getWidth()==r[2]&&img.getHeight()==r[3],name+": the display image ("+r[2]+"x"+r[3]+"): "+(img==null?"none":img.getWidth()+"x"+img.getHeight()));
  save(img,"copy-image");log(name+": clipboard image "+img.getWidth()+"x"+img.getHeight()+" PNG");img.recycle();
 }
 /** Sends raw key events {code,action,meta,repeat} and checks the number of copies
  *  and, when one is expected, what it copied (kind: "value", "text", "image"). */
 void copyCase(String name,int expected,String kind,int[][] events)throws Exception{
  String sentinel="np-sentinel-"+name;setClip(sentinel);int start=copies();long t=SystemClock.uptimeMillis();
  for(int[] e:events){long now=SystemClock.uptimeMillis();sendKeySync(new KeyEvent(t,now,e[1],e[0],e[3],e[2]));Thread.sleep(e[3]>0?60:150);}
  Thread.sleep(300);int made=copies()-start;
  boolean[] focused={false};ui(()->focused[0]=activity.getCurrentFocus()==view());
  check(focused[0],name+": calculator keeps keyboard focus");
  log(name+": "+made+" copy(ies), clipboard ["+clip()+"]");
  check(made==expected,name+": expected "+expected+" copies, got "+made);
  if(expected==0)check(sentinel.equals(clip()),name+": clipboard untouched");
  else copied(name,kind);
  log("PASS "+name);
 }
 @Override public void onStart(){Bundle result=new Bundle();ClipData[] saved={null};boolean[] haveSaved={false};try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  System.load(new File(getContext().getApplicationInfo().nativeLibraryDir,"libfrozendecoder.so").getPath());
  String apk=getTargetContext().getApplicationInfo().sourceDir;File extracted=new File(getTargetContext().getApplicationInfo().nativeLibraryDir,"libnonpareil_android.so");
  String path=extracted.isFile()?extracted.getPath():apk+"!/lib/x86_64/libnonpareil_android.so";check(path.equals(FrozenDecoderTest.bind(path)),"exact installed library mapping");
  ui(()->{saved[0]=clipboard().getPrimaryClip();haveSaved[0]=true;});
  log("emulator clipboard saved ("+(saved[0]==null?"empty":saved[0].getItemCount()+" item(s)")+")");
  select("15c");select("41cx");Thread.sleep(1500);
  check(lcd().contains("MEMORY LOST"),"fresh 41CX");
  ui(()->{android.view.View v=view();v.requestFocus();check(v.hasFocus()||v.isFocused()||activity.getCurrentFocus()!=null,"calculator focus");});
  clear();expect("\\s*0\\.0000\\s*","cleared");
  keyboardChange();clear();
  // Tab = gold shift: 9 SHIFT √x(c) = x² → 81.
  digits("9");key(KeyEvent.KEYCODE_TAB);key(KeyEvent.KEYCODE_C);
  expect("\\s*81\\.0000\\s*","Tab is gold shift (9, Tab, c → x² = 81)");
  // ' and " map to multiply.
  digits("6");key(KeyEvent.KEYCODE_ENTER);digits("7");key(KeyEvent.KEYCODE_APOSTROPHE);
  expect("\\s*42\\.0000\\s*","' multiplies (6 ENTER 7 ')");
  digits("6");key(KeyEvent.KEYCODE_ENTER);digits("8");shifted(KeyEvent.KEYCODE_APOSTROPHE);
  expect("\\s*48\\.0000\\s*","\" multiplies (6 ENTER 8 Shift+')");
  // Backspace is backarrow. (Esc was until the shared keymap, keyboard-mapping.md,
  // made Esc the ON key on every model.)
  digits("12");key(KeyEvent.KEYCODE_DEL);expect("\\s*1_\\s*","Backspace deletes a digit (12 Backspace)");
  key(KeyEvent.KEYCODE_ENTER);expect("\\s*1\\.0000\\s*","after Backspace ENTER");
  // , < > are the decimal point.
  digits("1");key(KeyEvent.KEYCODE_COMMA);digits("5");key(KeyEvent.KEYCODE_ENTER);expect("\\s*1\\.5000\\s*","comma is the decimal point");
  digits("2");shifted(KeyEvent.KEYCODE_COMMA);digits("5");key(KeyEvent.KEYCODE_ENTER);expect("\\s*2\\.5000\\s*","< is the decimal point");
  digits("3");shifted(KeyEvent.KEYCODE_PERIOD);digits("5");key(KeyEvent.KEYCODE_ENTER);expect("\\s*3\\.5000\\s*","> is the decimal point");
  shot("keys-3.5");
  // Copy shortcuts (tests/fixtures/ctrl-copy-cases.txt "all"
  // rows, in order): Ctrl alone copies nothing; Ctrl+C value, Ctrl+Shift+C
  // text, Ctrl+Alt+C image; AltGr and Shift+Alt nothing.
  final int CL=KeyEvent.KEYCODE_CTRL_LEFT,CR=KeyEvent.KEYCODE_CTRL_RIGHT;
  final int ctrl=KeyEvent.META_CTRL_ON|KeyEvent.META_CTRL_LEFT_ON;
  final int cs=ctrl|KeyEvent.META_SHIFT_ON|KeyEvent.META_SHIFT_LEFT_ON,ca=ctrl|KeyEvent.META_ALT_ON|KeyEvent.META_ALT_LEFT_ON;
  final int cr=ctrl|KeyEvent.META_ALT_ON|KeyEvent.META_ALT_RIGHT_ON,csa=cs|KeyEvent.META_ALT_ON|KeyEvent.META_ALT_LEFT_ON;
  String before;
  copyCase("Ctrl alone copies nothing",0,null,new int[][]{{CL,DOWN,ctrl,0},{CL,UP,0,0}});
  copyCase("Ctrl alone with auto-repeat",0,null,new int[][]{{CL,DOWN,ctrl,0},{CL,DOWN,ctrl,1},{CL,DOWN,ctrl,2},{CL,DOWN,ctrl,3},{CL,UP,0,0}});
  digits("42");key(KeyEvent.KEYCODE_ENTER);expect("\\s*42\\.0000\\s*","42 ENTER");before=lcd();
  copyCase("Ctrl+C copies the value",1,"value",new int[][]{{CL,DOWN,ctrl,0},{KeyEvent.KEYCODE_C,DOWN,ctrl,0},{KeyEvent.KEYCODE_C,UP,ctrl,0},{CL,UP,0,0}});
  copyCase("Ctrl+C with C auto-repeat",1,"value",new int[][]{{CL,DOWN,ctrl,0},{KeyEvent.KEYCODE_C,DOWN,ctrl,0},{KeyEvent.KEYCODE_C,DOWN,ctrl,1},{KeyEvent.KEYCODE_C,DOWN,ctrl,2},{KeyEvent.KEYCODE_C,UP,ctrl,0},{CL,DOWN,ctrl,1},{CL,UP,0,0}});
  copyCase("Ctrl+Shift+C copies the text",1,"text",new int[][]{{CL,DOWN,ctrl,0},{KeyEvent.KEYCODE_SHIFT_LEFT,DOWN,cs,0},{KeyEvent.KEYCODE_C,DOWN,cs,0},{KeyEvent.KEYCODE_C,UP,cs,0},{KeyEvent.KEYCODE_SHIFT_LEFT,UP,ctrl,0},{CL,UP,0,0}});
  copyCase("Ctrl+Alt+C copies the image",1,"image",new int[][]{{CL,DOWN,ctrl,0},{KeyEvent.KEYCODE_ALT_LEFT,DOWN,ca,0},{KeyEvent.KEYCODE_C,DOWN,ca,0},{KeyEvent.KEYCODE_C,UP,ca,0},{KeyEvent.KEYCODE_ALT_LEFT,UP,ctrl,0},{CL,UP,0,0}});
  copyCase("AltGr+C copies nothing",0,null,new int[][]{{CL,DOWN,ctrl,0},{KeyEvent.KEYCODE_ALT_RIGHT,DOWN,cr,0},{KeyEvent.KEYCODE_C,DOWN,cr,0},{KeyEvent.KEYCODE_C,UP,cr,0},{KeyEvent.KEYCODE_ALT_RIGHT,UP,ctrl,0},{CL,UP,0,0}});
  copyCase("Ctrl+Shift+Alt+C copies nothing",0,null,new int[][]{{CL,DOWN,ctrl,0},{KeyEvent.KEYCODE_SHIFT_LEFT,DOWN,cs,0},{KeyEvent.KEYCODE_ALT_LEFT,DOWN,csa,0},{KeyEvent.KEYCODE_C,DOWN,csa,0},{KeyEvent.KEYCODE_C,UP,csa,0},{KeyEvent.KEYCODE_ALT_LEFT,UP,cs,0},{KeyEvent.KEYCODE_SHIFT_LEFT,UP,ctrl,0},{CL,UP,0,0}});
  check(lcd().equals(before),"no copy chord pressed the calculator's C key");
  copyCase("Ctrl+V chord",0,null,new int[][]{{CL,DOWN,ctrl,0},{KeyEvent.KEYCODE_V,DOWN,ctrl,0},{KeyEvent.KEYCODE_V,UP,ctrl,0},{CL,UP,0,0}});
  // Ctrl+V tries to paste the nonnumeric sentinel. Its warning belongs to
  // our package too, and would take the remaining chords and the 15C's ON.
  shot("invalid-paste");clickText("OK");awaitApp();
  copyCase("Ctrl+A chord",0,null,new int[][]{{CL,DOWN,ctrl,0},{KeyEvent.KEYCODE_A,DOWN,ctrl,0},{KeyEvent.KEYCODE_A,UP,ctrl,0},{CL,UP,0,0}});
  copyCase("Ctrl+Tab chord",0,null,new int[][]{{CL,DOWN,ctrl,0},{KeyEvent.KEYCODE_TAB,DOWN,ctrl,0},{KeyEvent.KEYCODE_TAB,UP,ctrl,0},{CL,UP,0,0}});
  copyCase("Ctrl then Shift (modifier-only chord)",0,null,new int[][]{{CL,DOWN,ctrl,0},{KeyEvent.KEYCODE_SHIFT_LEFT,DOWN,cs,0},{KeyEvent.KEYCODE_SHIFT_LEFT,UP,ctrl,0},{CL,UP,0,0}});
  int both=ctrl|KeyEvent.META_CTRL_RIGHT_ON;
  copyCase("left and right Ctrl together",0,null,new int[][]{{CL,DOWN,ctrl,0},{CR,DOWN,both,0},{CR,UP,ctrl,0},{CL,UP,0,0}});
  check(lcd().equals(before),"no Ctrl chord reached the calculator");
  copyCase("Ctrl alone after the chords",0,null,new int[][]{{CL,DOWN,ctrl,0},{CL,UP,0,0}});
  setClip("np-sentinel-4");
  menu(45,"Copy display text");Thread.sleep(300);
  clipped("menu Copy display text");
  setClip("np-sentinel-4v");menu(52,"Copy display as value");Thread.sleep(300);copied("menu Copy display as value","value");
  setClip("np-sentinel-4i");menu(53,"Copy display as image");Thread.sleep(300);copied("menu Copy display as image","image");
  setClip("np-sentinel-4t");menu(45,"Copy display text");Thread.sleep(300);
  String[] last={null};ui(()->last[0]=activity.lastCopiedDisplay);check(lcd().equals(last[0]),"lastCopiedDisplay");
  shot("copy-menu");
  // Android 15 shows a clipboard overlay after a copy (the image preview): input is injected into the app only when its window has the focus again.
  awaitApp();
  // Copy works for other models too (decoded display text).
  select("15c");Thread.sleep(800);if(lcd().trim().isEmpty())key(KeyEvent.KEYCODE_ESCAPE); // fresh Voyager is off: ON (Esc is the ON key on every model, keyboard-mapping.md; a touch at the key would land under Android 15's clipboard preview)
  Thread.sleep(500);clear();digits("7");key(KeyEvent.KEYCODE_ENTER);expect("\\s*7\\.0000\\s*","HP-15C 7 ENTER");
  setClip("np-sentinel-5");menu(45,"Copy display text");Thread.sleep(300);
  check(clipped("HP-15C menu copy").contains("7"),"15C copy value");
  shot("copy-15c");
  log("PASS keyboard parity and Copy LCD");
  Files.write(new File(output,"keys-copy.txt").toPath(),log.toString().getBytes("UTF-8"));
  result.putString("stream",log+"KEYS COPY GATE PASS\n");
 }catch(Throwable e){StringWriter trace=new StringWriter();e.printStackTrace(new PrintWriter(trace));result.putString("stream",log.toString()+trace);}
 finally{
  try{ui(()->{if(!haveSaved[0])return;if(saved[0]!=null)clipboard().setPrimaryClip(saved[0]);else if(Build.VERSION.SDK_INT>=28)clipboard().clearPrimaryClip();});
   result.putString("stream",result.getString("stream","")+"emulator clipboard restored\n");}
  catch(Throwable e){result.putString("stream",result.getString("stream","")+"clipboard restore failed: "+e+"\n");}
 }
 finish(Activity.RESULT_OK,result);}
}
