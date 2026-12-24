/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.os.*;
import android.view.*;
import android.view.accessibility.AccessibilityNodeInfo;
import java.io.*;
import java.util.*;

/** the Q2 (stage 3c): the left drawer's Calculator > Firmware. The entry
 *  shows for a model with more than one firmware (the 15C: original, CE,
 *  Max), asks before switching, cold-starts the calculator (its memory is
 *  cleared), and the model stays the 15C (it is not a different model). */
public final class FirmwareDrawerTest extends FinalArtifactTest {
 AccessibilityNodeInfo find(String text)throws Exception{
  AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();if(root==null)return null;
  List<AccessibilityNodeInfo> hits=root.findAccessibilityNodeInfosByText(text);
  for(AccessibilityNodeInfo n:hits)if(text.contentEquals(String.valueOf(n.getText())))return n;
  return hits.isEmpty()?null:hits.get(0);
 }
 /** Clicks the node with that text, or its nearest clickable parent; waits for the UI to settle. */
 void click(String text)throws Exception{
  AccessibilityNodeInfo n=null;for(int i=0;i<30&&n==null;i++){n=find(text);if(n==null)Thread.sleep(200);}
  check(n!=null,"'"+text+"' is on screen");
  AccessibilityNodeInfo c=n;while(c!=null&&!c.isClickable())c=c.getParent();
  check((c==null?n:c).performAction(AccessibilityNodeInfo.ACTION_CLICK),"click '"+text+"'");
  Thread.sleep(500);waitForIdleSync();
 }
 /** The dialog's positive button (android:id/button1). */
 void clickPositive()throws Exception{
  List<AccessibilityNodeInfo> hits=null;for(int i=0;i<30&&(hits==null||hits.isEmpty());i++){AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();
   hits=root==null?null:root.findAccessibilityNodeInfosByViewId("android:id/button1");if(hits==null||hits.isEmpty())Thread.sleep(200);}
  check(hits!=null&&!hits.isEmpty(),"the dialog's positive button");
  check(hits.get(0).performAction(AccessibilityNodeInfo.ACTION_CLICK),"click the positive button "+hits.get(0).getText());
  Thread.sleep(500);waitForIdleSync();
 }
 boolean firmwareEntryVisible()throws Exception{boolean[] v={false};ui(()->{Menu m=new android.widget.PopupMenu(activity,view()).getMenu();activity.populateMenu(m,false);activity.prepareMenu(m);
  MenuItem i=m.findItem(56);v[0]=i!=null&&i.isVisible()&&i.isEnabled();   /* greyed, not hidden, when there is one firmware */});return v[0];}
 String model()throws Exception{return (String)field(activity,"model");}
 String display()throws Exception{String[] d={null};ui(()->d[0]=Arrays.toString(MainActivity.displayValue(h())));return d[0];}
 String current()throws Exception{String[] c={null};ui(()->c[0]=MainActivity.firmwareCurrent(h()));return c[0];}
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  getUiAutomation().executeShellCommand("settings put system accelerometer_rotation 0").close();
  getUiAutomation().executeShellCommand("settings put system user_rotation 0").close();Thread.sleep(1500);
  // A model with one firmware has no entry.
  select("15c");check(model().equals("15c"),"15C selected");
  int[] n={0};String[] names=new String[8],labels=new String[8];
  ui(()->{n[0]=MainActivity.firmwareCount(h());for(int i=0;i<n[0]&&i<8;i++){names[i]=MainActivity.firmwareName(h(),i);labels[i]=MainActivity.firmwareLabel(h(),i);}});
  check(n[0]>=3,"the 15C has its original, CE and Max firmware: "+n[0]);
  check(firmwareEntryVisible(),"the 15C shows the Firmware entry");
  String before=current();int target=-1;for(int i=0;i<n[0];i++)if(!names[i].equals(before)&&labels[i].contains("CE"))target=i;
  check(target>=0,"a CE firmware to switch to (current "+before+"; "+Arrays.toString(labels)+")");
  // Put something in the calculator so a cold start shows.
  press(41);Thread.sleep(500);host("5");Thread.sleep(400);host("5");Thread.sleep(400);
  String shown=display();
  // The drawer, by the menu key, then Calculator > Firmware.
  sendKeyDownUpSync(KeyEvent.KEYCODE_MENU);Thread.sleep(600);waitForIdleSync();
  if(find("Firmware")==null)click("Calculator");
  click("Firmware");shot("firmware-dialog");
  check(find("Firmware for HP-15C")!=null,"the Firmware dialog names the 15C");
  click(labels[target]);
  check(find("Switch to "+labels[target]+"?")!=null,"switching asks first");
  check(current().equals(before),"nothing changed before the answer");shot("firmware-confirm");
  clickPositive();Thread.sleep(1500);waitForIdleSync();
  check(model().equals("15c"),"the model stays the 15C: "+model());
  check(current().equals(names[target]),"the firmware is now "+names[target]+": "+current());
  check(!display().equals(shown),"cold start: the display was cleared ("+shown+" -> "+display()+")");
  shot("firmware-switched");
  log("PASS Calculator > Firmware: the 15C shows the entry, asks, switches to "+labels[target]+", cold-starts, and stays the 15C");
  result.putString("stream",log+"ALL FIRMWARE DRAWER CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));try{shot("FAIL-firmware");}catch(Throwable ignored){}result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
