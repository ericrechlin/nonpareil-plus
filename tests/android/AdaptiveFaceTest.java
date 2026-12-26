/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.graphics.*;
import android.os.*;
import android.view.*;
import java.io.*;
import java.nio.file.*;
import java.security.MessageDigest;
import java.util.*;
import java.util.regex.*;

/** The adaptive Voyager faces on Android (milestone 5 for the 15C).
 *  For each model's adaptive skin, the face is laid out and rendered by the
 *  core at the view's free area (1:1, identity touch mapping) in both
 *  orientations; its frames are dumped as BGRA ("<model>_<orientation>-off-
 *  WxH.bgra") so the host can compare them with the native renderer at the
 *  same size. */
public class AdaptiveFaceTest extends FinalArtifactTest {
 /** Model, display after 2 ENTER 3 + (or its algebraic form), after 3 +
  *  (spaces removed), the key codes of both steps, and the ON key (0: the
  *  face is switched ON by default and has no ON key). Voyagers:
  *  backarrow 2 ENTER 3 + (35 38 36 39 40), then 3 + (39 40), ON 41. HP-65/67:
  * CLx 2 ENTER 3 + (44 73 41 74 61), then 74 61. HP-10:
  *  CE 2 += 3 += (15 52 54 53 54), then 3 += (53 54). */
 /** Display patterns where the power-on format varies (FIX 2 or FIX 4; the HP-35's "5."). */
 static final String SPICE5="re:5\\.00(00)?",SPICE8="re:8\\.00(00)?",CW5="re:5\\.(00(00)?)?",CW8="re:8\\.(00(00)?)?";
 static final String[][] MODELS={
  {"10c","5.0000","8.0000","35 38 36 39 40","39 40","41"},{"11c","5.0000","8.0000","35 38 36 39 40","39 40","41"},
  {"12c","5.00","8.00","35 38 36 39 40","39 40","41"},{"15c","5.0000","8.0000","35 38 36 39 40","39 40","41"},
  {"16c","5h","8h","35 38 36 39 40","39 40","41"},   /* 15c-192 and 16c-extended are firmware now (the Q2), not models */
  {"10","5.00","8.00","15 52 54 53 54","53 54","0"},
  {"65","5.00","8.00","44 73 41 74 61","74 61","0"},{"67","5.00","8.00","44 73 41 74 61","74 61","0"},
  /* All switched ON by default:
     - the Spice series: CLx 2 ENTER 3 + (34 63 31 64 51), then 3 + (64 51);
       FIX 4 or FIX 2 at power-on (tools/test_web_adaptive.py);
     - the HP-41C/CV/CX start with MEMORY LOST, cleared by the backarrow (44);
     - the HP-01 is algebraic and always on: C 2 + 3 + (57 12 31 11 31), then 3 +;
     - the Classic and Woodstock families (and the 19C): 0 2 ENTER 3 + and 3 +
       by the KML's own host-key map (host:). The leading 0 clears the "Error"
       a Continuous Memory model shows after a memory loss (the 19C powers up
       with it), and is a harmless leading zero otherwise. */
  {"31e",SPICE5,SPICE8,"34 63 31 64 51","64 51","0"}, {"32e",SPICE5,SPICE8,"34 63 31 64 51","64 51","0"}, {"33e",SPICE5,SPICE8,"34 63 31 64 51","64 51","0"}, {"33c",SPICE5,SPICE8,"34 63 31 64 51","64 51","0"}, {"34c",SPICE5,SPICE8,"34 63 31 64 51","64 51","0"}, {"37e",SPICE5,SPICE8,"34 63 31 64 51","64 51","0"}, {"38e",SPICE5,SPICE8,"34 63 31 64 51","64 51","0"}, {"38c",SPICE5,SPICE8,"34 63 31 64 51","64 51","0"},
  {"41c","5.0000","8.0000","44 73 41 74 61","74 61","0"},{"41cv","5.0000","8.0000","44 73 41 74 61","74 61","0"},
  {"41cx","5.0000","8.0000","44 73 41 74 61","74 61","0"},
  {"01","re:5\\.","re:8\\.","57 12 31 11 31","11 31","0"},
  {"19c",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}, {"21",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}, {"22",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}, {"25",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}, {"25c",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}, {"27",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}, {"29c",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}, {"35",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}, {"45",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}, {"55",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}, {"70",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}, {"80",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"},
  /* The Topcat printing models (their own faces): OFF/ON switch 0, ON
     by default; 2 ENTER 3 + and 3 + by the KML's host-key map. */
  {"91",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"},{"92",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"},
  {"97",CW5,CW8,"host:0 2 Return 3 plus","host:3 plus","0"}};
 /** Key codes: numbers, or host: names resolved through the KML's scancode map
  *  (as FinalArtifactTest.host: one character, Return or plus). */
 int[] keySeq(String list)throws Exception{
  if(!list.startsWith("host:"))return codes(list);
  String[] t=list.substring(5).trim().split("\\s+");int[] k=new int[t.length];String text=kml();
  for(int i=0;i<t.length;i++){String key=t[i];int code=key.length()==1?key.charAt(0):key.equals("Return")?65293:key.equals("plus")?43:-1;
   Matcher m=Pattern.compile("scancode\\s+(?:\""+Pattern.quote(key)+"\"|"+code+")\\s+map\\s+0\\s+(-?\\d+)").matcher(text);
   check(m.find(),"host key "+key+" in "+kmlFile());k[i]=Integer.parseInt(m.group(1));}
  return k;
 }
 static int[] codes(String list){String[] t=list.trim().split("\\s+");int[] k=new int[t.length];for(int i=0;i<t.length;i++)k[i]=Integer.parseInt(t[i]);return k;}
 Map<Integer,double[]> keys=new HashMap<>();double designW,designH,aspectMin,aspectMax;
 /** One face named by the KML: design size, aspect limits, key boxes. */
 static final class Face {String file;double w,h,amin,amax;final Map<Integer,double[]> keys=new HashMap<>();}
 /** The KML's faces (one, or since 0.15 a landscape and a
  *  portrait face) and the one in use, which the core keeps on a tie. */
 final ArrayList<Face> faces=new ArrayList<>();Face current;

 static Face loadFace(File file)throws Exception{
  Face f=new Face();f.file=file.getName();
  for(String line:Files.readAllLines(file.toPath())){
   String[] t=line.trim().split("\\s+");
   if(t[0].equals("size")){f.w=Double.parseDouble(t[1]);f.h=Double.parseDouble(t[2]);}
   if(t[0].equals("aspect")){ /* native/face.c: "aspect free" stretches without limits */
    if(t.length==2&&t[1].equals("free")){f.amin=0;f.amax=Double.POSITIVE_INFINITY;}
    else{f.amin=Double.parseDouble(t[1]);f.amax=Double.parseDouble(t[2]);}
   }
   if(t[0].equals("key"))f.keys.put(Integer.parseInt(t[1]),new double[]{Double.parseDouble(t[2]),Double.parseDouble(t[3]),Double.parseDouble(t[4]),Double.parseDouble(t[5])});
  }
  check(f.keys.size()>0&&f.w>0&&f.h>0&&f.amax>=f.amin,f.file+": face keys "+f.keys.size()+", size "+f.w+"x"+f.h);
  return f;
 }
 /** The faces in the order of the KML's face lines (the first is shown first). */
 void readFace()throws Exception{
  faces.clear();
  Matcher m=Pattern.compile("(?m)^\\s*face\\s+\"([^\"]+)\"").matcher(kml());
  while(m.find())faces.add(loadFace(new File(kmlFile().getParentFile(),m.group(1))));
  check(faces.size()==1||faces.size()==2,"one or two face lines in "+kmlFile()+": "+faces.size());
  if(faces.size()==2){ /* a pair: the first is the model's standard orientation (Lock orientation keeps it), the other the opposite */
   boolean firstLandscape=faces.get(0).w>=faces.get(0).h,secondLandscape=faces.get(1).w>=faces.get(1).h;
   check(firstLandscape!=secondLandscape,faces.get(0).file+" and "+faces.get(1).file+": one landscape face and one portrait");
  }
  use(faces.get(0));
 }
 void use(Face f){current=f;keys.clear();keys.putAll(f.keys);designW=f.w;designH=f.h;aspectMin=f.amin;aspectMax=f.amax;}
 /** native/face.c outside(): how far window aspect r lies outside the
  *  aspects the face covers (design aspect times its limits), in log units. */
 static double outside(Face f,double r){double d=f.w/f.h,lo=d*f.amin,hi=d*f.amax;return r<lo?Math.log(lo/r):r>hi?Math.log(r/hi):0;}
 /** native/face.c np_face_pick for a W x H render: a face that holds the
  *  window wins over one that would letterbox; between two that hold it the
  *  nearer design aspect wins; a tie keeps the current face. */
 Face pick(int width,int height){
  if(faces.size()<2)return current;
  Face other=faces.get(0)==current?faces.get(1):faces.get(0);
  double r=(double)width/height,oc=outside(current,r),oo=outside(other,r);
  Face chosen;
  if(oc!=oo)chosen=oo<oc?other:current;
  else chosen=Math.abs(Math.log(r*other.h/other.w))<Math.abs(Math.log(r*current.h/current.w))?other:current;
  use(chosen);return chosen;
 }
 void selectAdaptive(String model)throws Exception{
  ui(()->{new File(activity.getFilesDir(),model+".nst").delete();activity.getPreferences(0).edit().putString("skin/"+model,"adaptive").putFloat(MainActivity.speedPref(model),1f).putBoolean(MainActivity.PROPORTIONS+model+"/L",false).putBoolean(MainActivity.PROPORTIONS+model+"/P",false).commit();check((boolean)call("select",new Class[]{String.class},model),"select "+model+" adaptive");});
  Thread.sleep(800);waitForIdleSync();
  check(field(activity,"model").equals(model)&&field(activity,"skin").equals("adaptive"),"selected "+model+" adaptive");
 }
 /** The view draws the face 1:1 at the size the core rendered. */
 int[] geometry(String name)throws Exception{
  int[] g=new int[4];
  ui(()->{
   View v=view();v.invalidate();
  });
  waitForIdleSync();Thread.sleep(400);
  ui(()->{
   View v=view();RectF dst=(RectF)field(v,"dst");Bitmap b=bitmap();
   check(MainActivity.adaptive(h()),"adaptive face open");
   check(b.getWidth()==MainActivity.width(h())&&b.getHeight()==MainActivity.height(h()),"bitmap is the core render size");
   check(dst.width()==b.getWidth()&&dst.height()==b.getHeight(),name+": drawn 1:1, dst "+dst+" bitmap "+b.getWidth()+"x"+b.getHeight());
   check(dst.left==Math.round(dst.left)&&dst.top==Math.round(dst.top),"whole-pixel origin "+dst);
   check(b.getWidth()>=v.getWidth()*0.9,name+": fills the view width "+b.getWidth()+" of "+v.getWidth());
   g[0]=(int)dst.left;g[1]=(int)dst.top;g[2]=b.getWidth();g[3]=b.getHeight();
  });
  Face face=pick(g[2],g[3]); /* the face the core shows at this size: key positions follow it */
  log("PASS "+name+": adaptive face rendered and drawn 1:1 at "+g[2]+"x"+g[3]+" (view origin "+g[0]+","+g[1]+")"
   +(faces.size()>1?", face "+face.file:""));
  return g;
 }
 /** BGRA bytes of the frame, as core words 0xAARRGGBB in little-endian order. */
 void dump(String name)throws Exception{
  ui(()->{
   Bitmap b=bitmap();int w=b.getWidth(),hh=b.getHeight();int[] px=new int[w*hh];b.getPixels(px,0,w,0,0,w,hh);
   byte[] out=new byte[w*hh*4];
   for(int i=0;i<px.length;i++){int p=px[i];out[4*i]=(byte)p;out[4*i+1]=(byte)(p>>8);out[4*i+2]=(byte)(p>>16);out[4*i+3]=(byte)(p>>>24);}
   Files.write(new File(output,name+"-"+w+"x"+hh+".bgra").toPath(),out);
   byte[] d=MessageDigest.getInstance("SHA-256").digest(out);StringBuilder hex=new StringBuilder();for(byte x:d)hex.append(String.format("%02x",x));
   Files.write(new File(output,name+"-"+w+"x"+hh+".sha256").toPath(),(hex+"\n").getBytes("UTF-8"));
   save(b,name+"-"+w+"x"+hh);
   log("frame "+name+" "+w+"x"+hh+" sha256 "+hex);
  });
 }
 /** Centre of a key in the resolved layout (the resolver's own formula,
  *  including the aspect-limit letterbox), in screen coordinates. */
 void tap(int[] g,int code)throws Exception{
  double W=g[2],H=g[3],sx=W/designW,sy=H/designH;
  if(sx/sy>aspectMax)sx=sy*aspectMax;else if(sx/sy<aspectMin)sy=sx/aspectMin;
  double ox=(W-designW*sx)/2,oy=(H-designH*sy)/2;double[] k=keys.get(code);
  int[] loc=new int[2];ui(()->view().getLocationOnScreen(loc));
  touch((float)(loc[0]+g[0]+ox+(k[0]+k[2]/2)*sx),(float)(loc[1]+g[1]+oy+(k[1]+k[3]/2)*sy),120);
 }
 /** The LCD as text without spaces (" 5.0000" -> "5.0000", "    5 h" -> "5h"). */
 String shown()throws Exception{String[] v={""};ui(()->v[0]=new String(MainActivity.displayText(h()),"ISO-8859-1").replace(" ",""));return v[0];}
 /** Wait up to 3 s for the display to read want. */
 boolean shows(String want)throws Exception{for(int i=0;i<30;i++){String v=shown();if(want.startsWith("re:")?v.matches(want.substring(3)):v.equals(want))return true;Thread.sleep(100);}return false;}
 void rotate()throws Exception{
  // In place since the rotation change: same Activity and native core; the
  // adaptive face re-renders at the new size.
  check(RegisterEditorTest.rotateInPlace(this,activity,null),"in-place rotation");
  ready();Thread.sleep(800);waitForIdleSync();
  ensureFocus("after rotation");
 }
 /** Injected touches go to the focused window. A system "Application Not
  *  Responding" dialog of another app (seen for Google Messages on the test
  *  AVD) can hold focus; it is answered with "Wait"
  *  (that app keeps running; it is never stopped or disabled), and each
  *  dismissal is logged. */
 int anrDismissals;
 void ensureFocus(String when)throws Exception{
  for(int attempt=0;attempt<5;attempt++){
   for(int i=0;i<50&&!activity.hasWindowFocus();i++)Thread.sleep(100);
   if(activity.hasWindowFocus()){Thread.sleep(300);return;}
   String state=focus();
   check(state.contains("Application Not Responding"),"no input focus "+when+"; "+state);
   log("ANR dialog holds focus "+when+" ("+state.replaceAll(".*mCurrentFocus=Window\\{\\S+ u0 ([^}]*)\\}.*","$1")+"): choosing Wait");
   check(chooseWait(),"no Wait button in the ANR dialog; "+state);anrDismissals++;Thread.sleep(1000);
  }
  check(false,"input focus not regained "+when+"; "+focus());
 }
 /** Press "Wait" with an accessibility click (touch injection may only
  *  target this app's own windows, not the system dialog). */
 boolean chooseWait()throws Exception{
  android.accessibilityservice.AccessibilityServiceInfo info=getUiAutomation().getServiceInfo();
  info.flags|=android.accessibilityservice.AccessibilityServiceInfo.FLAG_RETRIEVE_INTERACTIVE_WINDOWS;
  getUiAutomation().setServiceInfo(info); /* getWindows() needs it */
  for(int attempt=0;attempt<30;attempt++){
   for(android.view.accessibility.AccessibilityWindowInfo w:getUiAutomation().getWindows()){
    android.view.accessibility.AccessibilityNodeInfo root=w.getRoot();if(root==null)continue;
    for(android.view.accessibility.AccessibilityNodeInfo n:root.findAccessibilityNodeInfosByText("Wait")){
     if(!"Wait".equalsIgnoreCase(String.valueOf(n.getText())))continue;
     for(android.view.accessibility.AccessibilityNodeInfo c=n;c!=null;c=c.getParent())
      if(c.isClickable())return c.performAction(android.view.accessibility.AccessibilityNodeInfo.ACTION_CLICK);
    }
   }
   Thread.sleep(100);
  }
  return false;
 }
 /** Window-manager focus state, for diagnosing injected-touch refusals. */
 String focus()throws Exception{
  ParcelFileDescriptor fd=getUiAutomation().executeShellCommand("dumpsys window");
  StringBuilder out=new StringBuilder();
  try(BufferedReader in=new BufferedReader(new InputStreamReader(new ParcelFileDescriptor.AutoCloseInputStream(fd)))){
   for(String line;(line=in.readLine())!=null;)if(line.contains("mCurrentFocus")||line.contains("mFocusedApp")||line.contains("mFocusedWindow"))out.append(line.trim()).append(" | ");
  }
  return out.toString();
 }
 /** The HP-01's firmware blanks its LED about 25-30 s after the last key or power-up (measured on the native core,
  *  unchanged since the port). A slow host can take that long between two steps (a rotation here), and a test that
  *  only wakes a display it sees blank races the timeout. So the 01 gets a key before each frame and state check,
  *  which restarts the timeout and keeps what is checked: C (57) before a power-on frame ("0."), + (31) before the
  *  carried 5. */
 void wake01(String model,int[] g,int key)throws Exception{
  if(!model.equals("01"))return;
  log("note: HP-01 display woken with key "+key+" (firmware blanks it after ~25-30 s; display was \""+shown()+"\")");tap(g,key);Thread.sleep(600);
 }
 /** One model: both orientations, touch arithmetic, rotation keeps state. */
 void model(String[] m)throws Exception{
  String model=m[0];
  selectAdaptive(model);readFace();
  String name=model.toUpperCase();   // No "Adaptive" in the skin's name
  /* 144 (86b4e0f1): an adaptive face keeps the model's descriptive name (its KML title), not the bare model number. */
  String title=(String)call("skinTitle",new Class[]{String.class,String.class},model,"adaptive");
  check(title!=null&&!title.isEmpty()&&!title.contains("Adaptive"),"skin menu title "+title);
  ui(()->check(String.valueOf(activity.getTitle()).equals("Nonpareil+ — "+title),"window title "+activity.getTitle()));
  String first=activity.getResources().getConfiguration().orientation==2?"landscape":"portrait";
  int[] g=geometry(model+" "+first);wake01(model,g,57);dump(model+"_"+first+"-off");
  rotate();
  String second=activity.getResources().getConfiguration().orientation==2?"landscape":"portrait";
  check(!second.equals(first),"orientation changed");
  int[] r=geometry(model+" "+second);wake01(model,r,57);dump(model+"_"+second+"-off");
  check(r[2]!=g[2]||r[3]!=g[3],"re-laid out for the new orientation");
  ensureFocus("before touches");
  int on=Integer.parseInt(m[5]);
  if(on!=0&&shown().isEmpty()){tap(r,on);Thread.sleep(600);} /* ON */
  /* A settle after each key: a printing model (the 19C prints each key in
     its default mode) is busy for a while and would miss a quick next key. */
  Thread.sleep(1500);String before=shown(); /* let a printing model finish its power-up output */
  for(int k:keySeq(m[3])){check(keys.containsKey(k),model+": face key "+k);tap(r,k);Thread.sleep(400);}
  if(!shows(m[1]))shot(model+"_"+second+"-FAIL");
  check(shows(m[1]),model+": 2 ENTER 3 + by touch at stretched key centres shows \""+shown()+"\" (before the keys \""+before+"\"), want "+m[1]);
  log("PASS "+model+" touch arithmetic 2 ENTER 3 + = "+shown()+" ("+second+" "+r[2]+"x"+r[3]+")");shot(model+"_"+second+"-5");
  rotate();
  int[] back=geometry(model+" "+first);
  check(back[2]==g[2]&&back[3]==g[3],"same layout after rotating back");
  wake01(model,back,31);
  check(shows(m[1]),model+": state kept through rotation: \""+shown()+"\"");
  ensureFocus("before touches");
  for(int k:keySeq(m[4])){tap(back,k);Thread.sleep(400);}
  check(shows(m[2]),model+": 3 + by touch after rotating back shows \""+shown()+"\", want "+m[2]);
  log("PASS "+model+" rotation keeps X; touch 3 + = "+shown()+" ("+first+" "+back[2]+"x"+back[3]+")");shot(model+"_"+first+"-8");
 }
 /** With its own proportions a face can be narrower than the window by an odd number of pixels: it is still drawn on
  *  whole pixels, so the screen shows the raster unchanged, and a key is where it is drawn. */
 void wholePixels()throws Exception{
  boolean turned=activity.getResources().getConfiguration().orientation!=2;if(turned)rotate();
  int odd=0;
  for(String model:new String[]{"35","25","34c","11c","45","67","41cv","10c"}){
   ui(()->{activity.getPreferences(0).edit().putString("skin/"+model,"adaptive").remove(MainActivity.PROPORTIONS+model+"/L").commit();check((boolean)call("select",new Class[]{String.class},model),"select "+model);});
   Thread.sleep(1200);waitForIdleSync();int[] rest={0};
   ui(()->{
    View v=view();Bitmap shown=Bitmap.createBitmap(v.getWidth(),v.getHeight(),Bitmap.Config.ARGB_8888);v.draw(new android.graphics.Canvas(shown));
    RectF dst=(RectF)field(v,"dst");Bitmap b=bitmap();int w=b.getWidth(),hh=b.getHeight();
    rest[0]=Math.round(((Float)field(v,"areaRight")-(Float)field(v,"areaLeft"))-w);
    check(dst.width()==w&&dst.height()==hh,model+" landscape: drawn 1:1, "+dst+" for "+w+"x"+hh);
    check(dst.left==Math.round(dst.left)&&dst.top==Math.round(dst.top),model+" landscape: on whole pixels, "+dst+", "+rest[0]+" pixels wider");
    int[] p=new int[w],q=new int[w];int differ=0;
    for(int y=0;y<hh;y++){b.getPixels(p,0,w,0,y,w,1);shown.getPixels(q,0,w,(int)dst.left,(int)dst.top+y,w,1);for(int x=0;x<w;x++)if(p[x]>>>24==255&&p[x]!=q[x])differ++;}
    check(differ*200L<(long)w*hh,model+" landscape: "+differ+" pixels of "+w+"x"+hh+" are not the raster's");
    log("PASS "+model+" landscape at "+dst+" of a window "+rest[0]+" pixels wider, "+differ+" pixels differ");
   });
   if((rest[0]&1)!=0)odd++;
   if(rest[0]>0)shot(model+"_landscape-narrow");
  }
  check(odd>0,"no face is narrower by an odd number of pixels: nothing was tested");
  if(turned)rotate();
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"adaptive-face");check(output.mkdir()||output.isDirectory(),"output");
  wholePixels();
  for(String[] m:MODELS)model(m);
  log("ANR dialogs answered with Wait: "+anrDismissals);
  Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes("UTF-8"));
  result.putString("stream",log+"ALL ADAPTIVE FACE CHECKS PASS ("+MODELS.length+" models)\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));result.putString("stream",log+trace.toString());finish(Activity.RESULT_CANCELED,result);}}
}
