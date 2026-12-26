package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.os.*;
import android.view.accessibility.AccessibilityNodeInfo;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.regex.*;

/** Android gate: V41 debugger presentation on the shipped library, 41CX ROM. */
public final class V41DebuggerGateTest extends FinalArtifactTest {
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  select("15c");select("41cx");Thread.sleep(1500);
  // HP (VASM) dialect reproduces the V41 Help breakpoint strings exactly.
  ui(()->{String[] names=MainActivity.dialectNames(h());int hp=-1;for(int i=0;i<names.length;i++)if(names[i].toLowerCase(Locale.ROOT).startsWith("hp factory"))hp=i;
   check(hp>=0,"HP dialect listed: "+Arrays.toString(names));MainActivity.setDialect(h(),hp);
   check(MainActivity.breakpointText(h(),"2#5100")&&MainActivity.breakpointText(h(),"DATE"),"set breakpoints");
   String list=String.join("\n",MainActivity.breakpointList(h()));log("breakpoint list:\n"+list);
   check(list.contains("5100: 2D9168 [DATE]  GSUBNC 5AB6 (all banks)"),"DATE line");
   check(list.contains("2#5100: 0CA   C=B WPT"),"bank 2 line");
   MainActivity.breakpointsEnabled(h(),0);
   String report=MainActivity.inspect(h(),false);
   check(report.contains("BK: 11111111 11111111"),"BK line");
   check(Pattern.compile("FI: [-0-9A-D]{14}(?!\\S)").matcher(report).find(),"FI line");
   check(Pattern.compile("ST: [-8-9A-D]{6} [-0-7]{8}(?!\\S)").matcher(report).find(),"ST line");
  });
  log("PASS breakpoint list lines and native BK/FI/ST report");
  // The raw report is collapsed on the Internal registers tab.
  ui(()->call("showPage",new Class[]{int.class},MainActivity.PANE_DEBUGGER));Thread.sleep(1200);
  clickText("Internal registers");clickText("Show raw register report");
  String[] shown={null};ui(()->{
   android.widget.TextView report=(android.widget.TextView)field(field(activity,"debugScreen"),"rawText");
   check(report.isShown(),"raw register report visible");
   shown[0]=report.getText().toString();
  });
  check(shown[0].contains("BK: 11111111 11111111")&&shown[0].contains("FI: ")&&shown[0].contains("ST: "),"debugger page shows V41 lines");
  for(String l:shown[0].split("\n"))if(l.trim().matches("(BK|FI|ST): .*"))log("debugger page: "+l.trim());
  shot("v41-debugger-page");
  log("PASS debugger page shows BK/FI/ST");
  ui(()->call("showPage",new Class[]{int.class},0));Thread.sleep(500);
  // Trace: V41 lines, numeric opcode only with the Opcode flag (32).
  for(int flags:new int[]{32,0}){
   // Under cache/final-artifact, which the runner removes on restore.
   File trace=new File(output,"v41-trace-"+flags+".txt");trace.delete();
   ui(()->{check(MainActivity.traceStart(h(),trace.getPath(),false,flags),"trace start");
    MainActivity.key(h(),'7',true);int done=MainActivity.stepInstructions(h(),30);MainActivity.key(h(),'7',false);
    check(done==30,"30 steps, got "+done);MainActivity.traceStop(h());});
   int lines=0,matching=0;String first="";
   for(String l:Files.readAllLines(trace.toPath())){if(!l.matches("^[0-9A-F]{4}  .*"))continue;lines++;if(first.isEmpty())first=l;
    boolean opc=l.matches("^[0-9A-F]{4}  [0-9A-F]{3}.*");if(opc==(flags==32))matching++;}
   log("trace flags="+flags+": "+lines+" V41 lines, first ["+first.replace("\t","<TAB>")+"]");
   check(lines>=30&&matching==lines,"trace opcode column flags="+flags);
  }
  log("PASS trace Opcode toggle");
  // The trace controls now live on the Debugging tab.
  ui(()->call("showPage",new Class[]{int.class},MainActivity.PANE_DEBUGGER));Thread.sleep(800);
  clickText("Debugging");
  ui(()->{
   for(android.widget.CheckBox box:(android.widget.CheckBox[])field(field(activity,"debugScreen"),"traceBoxes"))
    if("Opcode (numeric, V41)".contentEquals(box.getText()))
     box.requestRectangleOnScreen(new android.graphics.Rect(0,0,box.getWidth(),box.getHeight()),true);
  });
  boolean found=false,checked=false;
  for(int attempt=0;attempt<20&&!found;attempt++){AccessibilityNodeInfo root=getUiAutomation().getRootInActiveWindow();
   if(root!=null)for(AccessibilityNodeInfo n:root.findAccessibilityNodeInfosByText("Opcode (numeric, V41)")){found=true;checked=n.isChecked();}
   if(!found)Thread.sleep(200);}
  shot("v41-trace-options");
  check(found&&checked,"trace Opcode checkbox present and checked");
  log("PASS trace Opcode option default on");
  Files.write(new File(output,"v41-debugger.txt").toPath(),log.toString().getBytes("UTF-8"));
  result.putString("stream",log+"V41 DEBUGGER GATE PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
