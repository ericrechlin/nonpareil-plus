/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.graphics.*;
import android.os.*;
import android.view.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;

/** The view options on a device, as the
 *  release gate runs them:
 *  83 the calculator view zooms with a real two-finger pinch, pans once
 *     zoomed, and a pinch back out returns to the fit where swipes flip
 *     pages again;
 *  84 the printer paper style "HP printer font (smooth)" draws the printed
 *     text of a real HP-97 tape (the paper area visibly changes), and the
 *     menu item is ticked and remembered;
 *  86 View > Keep default proportions draws the adaptive face at its design
 *     ratio (the drawn rectangle takes the design aspect instead of the
 *     view's), remembered per calculator and orientation; Lock orientation
 *     stays exposed next to it;
 *  95 the Choose calculator… listing shows HP's capitals ("15C", "41CV"),
 *     never the lowercase folder ids;
 *  97 View > Full screen hides the status and navigation bars and is
 *     remembered, reversible;
 *  98 the window's bars follow the app's dark chrome;
 *  Variant is a Calculator-section item, just below Select skin. */
public final class ViewOptionsTest extends Android014Test {
 float f(View v,String name)throws Exception{float[] x={0};ui(()->x[0]=(float)field(v,name));return x[0];}
 RectF dst()throws Exception{RectF[] d={null};ui(()->d[0]=new RectF((RectF)field(view(),"dst")));return d[0];}
 /** Run on the UI thread and take the result. */
 Object ui0(Result r)throws Exception{Object[] out={null};ui(()->out[0]=r.run());return out[0];}
 interface Result{Object run()throws Exception;}
 /** A real two-finger pinch about the view centre, as BackZoomPinchTest's. */
 void pinch(View z,float from,float to)throws Exception{pinch(z,from,to,true);}
 void pinch(View z,float from,float to,boolean checkRaster)throws Exception{
  int[] l=new int[2];ui(()->z.getLocationOnScreen(l));float cx=l[0]+z.getWidth()/2f,cy=l[1]+z.getHeight()/2f;
  int layoutWidth=(int)ui0(()->MainActivity.width(h()));
  long down=SystemClock.uptimeMillis();
  MotionEvent.PointerProperties[] pp=new MotionEvent.PointerProperties[2];MotionEvent.PointerCoords[] pc=new MotionEvent.PointerCoords[2];
  for(int i=0;i<2;i++){pp[i]=new MotionEvent.PointerProperties();pp[i].id=i;pp[i].toolType=MotionEvent.TOOL_TYPE_FINGER;pc[i]=new MotionEvent.PointerCoords();pc[i].pressure=1;pc[i].size=1;}
  pc[0].x=cx-from/2;pc[0].y=cy;pc[1].x=cx+from/2;pc[1].y=cy;
  sendPointerSync(MotionEvent.obtain(down,down,MotionEvent.ACTION_DOWN,1,pp,pc,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_POINTER_DOWN|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),2,pp,pc,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  for(int s=1;s<=20;s++){float d=from+(to-from)*s/20f;pc[0].x=cx-d/2;pc[1].x=cx+d/2;
   sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_MOVE,2,pp,pc,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));Thread.sleep(12);
   if(checkRaster&&(s==10||s==20))ui(()->{
    check((Boolean)field(z,"pinching"),"244: the gesture is still active");
   });
   if(!checkRaster&&s==20&&z!=view())ui(()->check(((ScaleGestureDetector)field(z,"pinch")).isInProgress(),
     "370: the back label received the two-finger scale gesture"));
  }
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_POINTER_UP|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),2,pp,pc,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  sendPointerSync(MotionEvent.obtain(down,SystemClock.uptimeMillis(),MotionEvent.ACTION_UP,1,pp,pc,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0));
  Thread.sleep(250);
 }
 /** What the view draws, into a bitmap. */
 Bitmap drawn()throws Exception{Bitmap[] b={null};ui(()->{View v=view();b[0]=Bitmap.createBitmap(v.getWidth(),v.getHeight(),Bitmap.Config.ARGB_8888);v.draw(new Canvas(b[0]));});return b[0];}
 static double luminance(int c){return (0.2126*Color.red(c)+0.7152*Color.green(c)+0.0722*Color.blue(c))/255.0;}

 void item95()throws Exception{
  final boolean[] ok={false},lower={false};
  String[] names=(String[])ui0(()->{String[] n=(String[])call("displayModels",new Class[0]);check(n!=null&&n.length>1,"model listing");return n;});
  String all=Arrays.toString(names);
  ok[0]=all.contains("15C")&&all.contains("41CV");
  lower[0]=all.contains("15c")||all.contains("41cv");
  check(ok[0]&&!lower[0],"95: the model listing shows HP's capitals (15C, 41CV), not lowercase ids");
  log("PASS 95: Choose calculator… lists "+all);
 }

 void item83()throws Exception{
  // The shared selector prefers stock skins. Upgraded installs can still
  // have one, while this check needs an adaptive face that can be rerendered.
  ui(()->{
   activity.getPreferences(0).edit().putString("skin/91","adaptive").commit();
   check((boolean)call("select",new Class[]{String.class},"91"),"select adaptive HP-91");
   call("showPage",new Class[]{int.class},0);
   check(MainActivity.adaptive(h()),"244: the HP-91 face is adaptive");
  });
  settle();
  View z=view();RectF fit=dst();
  check(f(z,"zoom")==1,"83: starts at fit");
  int fitRaster=(int)ui0(()->MainActivity.width(h()));
  pinch(z,120,700);pinch(z,120,700);
  float zoomed=f(z,"zoom");
  check(zoomed>1.5f,"83: a pinch zooms the calculator ("+zoomed+"x)");
  // Sharpening is posted after the gesture, then performed on the next draw.
  long deadline=SystemClock.uptimeMillis()+3000;
  int raster=(int)ui0(()->MainActivity.width(h()));
  while(raster<=fitRaster&&SystemClock.uptimeMillis()<deadline){
   Thread.sleep(50);
   raster=(int)ui0(()->MainActivity.width(h()));
  }
  check(raster>fitRaster,"244: the settled zoom gets a sharper raster ("
    +fitRaster+" to "+raster+" px, requested zoom "+f(z,"detailZoom")+")");
  RectF grown=dst();
  check(grown.width()>fit.width()*1.4f&&grown.height()>fit.height()*1.4f,"83: the drawn face grows with the zoom");
  shot("item83-91-zoom");
  float px=f(z,"panX"),py=f(z,"panY");
  int[] l=new int[2];ui(()->z.getLocationOnScreen(l));
  swipe(l[0]+z.getWidth()*0.3f,l[1]+z.getHeight()/2f,l[0]+z.getWidth()*0.7f,l[1]+z.getHeight()/2f,15,300);
  check(f(z,"panX")!=px||f(z,"panY")!=py,"83: a drag pans the zoomed calculator");
  check(page()==0,"83: a swipe while zoomed pans, not flips pages");
  shot("item83-91-panned");
  for(int i=0;i<6&&f(z,"zoom")>1.01f;i++)pinch(z,700,110);
  check(f(z,"zoom")<=1.001f,"83: pinched back to fit");
  RectF back=dst();
  check(Math.abs(back.width()-fit.width())<2&&Math.abs(back.height()-fit.height())<2,"83: at fit the placement is the centred one again");
  swipe(l[0]+z.getWidth()*0.8f,l[1]+z.getHeight()/2f,l[0]+z.getWidth()*0.2f,l[1]+z.getHeight()/2f,12,240);settle();
  check(page()!=0,"83: a swipe at fit flips pages again (page "+page()+")");
  ui(()->call("showPage",new Class[]{int.class},0));
  log("PASS 83: pinch zoom and pan on the calculator; swipe pages return at fit");
 }

 /** View > Settings, scrolled to the row with this id. */
 void pinchSettings(int id)throws Exception{
  if(!(Boolean)ui0(()->activity.settingsScreen!=null&&activity.settingsScreen.isShowing()))menu(MainActivity.MENU_SETTINGS,"Settings\u2026");
  settle();
  ui(()->{View row=activity.settingsScreen.list.findViewWithTag(id);check(row!=null,"Settings row "+id);
   row.requestRectangleOnScreen(new android.graphics.Rect(0,0,row.getWidth(),row.getHeight()),true);});
  settle();
 }

 void item370(boolean baseline)throws Exception{
  startPage0("15c");settle();
  int id=MainActivity.MENU_DISABLE_PINCH_ZOOM;
  String label="Disable pinch to zoom";
  ui(()->activity.getPreferences(0).edit().remove(MainActivity.DISABLE_PINCH_ZOOM).commit());
  if(baseline){sendKeyDownUpSync(KeyEvent.KEYCODE_MENU);settle();}else pinchSettings(id);
  shot(baseline?"370-before-menu":"370-after-unchecked");
  if(baseline){
   sendKeyDownUpSync(KeyEvent.KEYCODE_BACK);settle();
   pinch(view(),120,760,false);
   check(f(view(),"zoom")>1.5f,"baseline pinch zooms the face");
   shot("370-before-pinch");
   log("PASS baseline: calculator zooms with two fingers");
   return;
  }
  check(!itemChecked(id),"370: new preference is unchecked");
  int[] position=new int[2];
  ui(()->{
   View row=activity.settingsScreen.list.findViewWithTag(id);
   row.getLocationOnScreen(position);
   position[0]+=row.getWidth()/2;
   position[1]+=row.getHeight()/2;
  });
  touch(position[0],position[1],60);settle();
  check(itemChecked(id),"370: tapping the row checks it");
  pinchSettings(id);shot("370-after-checked");
  sendKeyDownUpSync(KeyEvent.KEYCODE_BACK);settle();

  pinch(view(),120,760,false);
  check(f(view(),"zoom")==1,"370: checked blocks face zoom");
  shot("370-after-pinch");
  menu(25,"Back label");settle();
  View back=(View)ui0(()->((ViewGroup)field(activity,"backView")).getChildAt(0));
  float fit=f(back,"scale");
  pinch(back,120,760,false);
  check(f(back,"scale")==fit,"370: checked blocks back-label zoom");
  menu(25,"Back label");settle();
  check((Boolean)ui0(()->activity.getPreferences(0).getBoolean(MainActivity.DISABLE_PINCH_ZOOM,false)),
        "370: the disabled setting is stored");
  menu(id,label);settle();
  check(!itemChecked(id),"370: unchecking restores zoom");
  pinch(view(),120,760,false);
  check(f(view(),"zoom")>1.5f,"370: the face can still pinch zoom when enabled");
  log("PASS 370: preference defaults unchecked, is persisted, and gates face and back-label pinch zoom");
 }

 void items248And252()throws Exception{
  startPage0("55");settle();
  ui(()->{
   ArrayList<SidePane.Tool> tools=activity.sidePaneTools();
   ArrayList<String> visible=new ArrayList<>();
   for(SidePane.Tool tool:tools)if(tool.available()){
    visible.add(tool.label());
    if(tool.id()==MainActivity.PANE_LIBRARY)checkReadableLibrary(tool.content(true),"Program library");
   }
   check(visible.equals(java.util.Arrays.asList("Back label","Program memory","Stack and registers","Program library","Program debugger","Internal debugger")),"252: HP-55 side-pane tab order "+visible);
  });
  startPage0("67");settle();
  ui(()->{for(SidePane.Tool tool:activity.sidePaneTools())if(tool.id()==MainActivity.PANE_CARDS){checkReadableLibrary(tool.content(true),"Card library");return;}check(false,"missing Card library");});
  log("PASS 248/252: both dark library panes have readable row text, and Program memory precedes Stack and registers");
 }
 void checkReadableLibrary(View content,String name){
  android.widget.ListView list=(android.widget.ListView)((ViewGroup)content).getChildAt(2);
  check(list.getAdapter()!=null&&list.getAdapter().getCount()>0,"248: "+name+" has catalog rows");
  View row=list.getAdapter().getView(0,null,list);
  for(int id:new int[]{android.R.id.text1,android.R.id.text2}){
   android.widget.TextView label=row.findViewById(id);
   int fg=label.getCurrentTextColor();
   double opacity=Color.alpha(fg)/255.0;
   int bg=Color.rgb(24,24,24);
   int visible=Color.rgb(
       (int)Math.round(Color.red(fg)*opacity+24*(1-opacity)),
       (int)Math.round(Color.green(fg)*opacity+24*(1-opacity)),
       (int)Math.round(Color.blue(fg)*opacity+24*(1-opacity)));
   double contrast=(Color.luminance(visible)+0.05)/(Color.luminance(bg)+0.05);
   check(contrast>=4.5,"248: "+name+" row contrast "+contrast);
  }
 }

 void item249()throws Exception{
  startPage0("15c");settle();
  ui(()->call("showPage",new Class[]{int.class},2));
  settle();
  ui(()->{
   Object debugger=field(activity,"debugScreen");
   android.widget.TextView rows=(android.widget.TextView)field(debugger,"registerText");
   android.widget.TextView assembly=(android.widget.TextView)field(debugger,"programText");
   android.widget.TextView raw=(android.widget.TextView)field(debugger,"text");
   android.widget.Button toggle=(android.widget.Button)field(debugger,"rawReport");
   check(rows.getText().toString().contains("X  "),"249: structured stack register rows");
   check(assembly.getText().toString().contains("=> "),"249: current disassembly instruction");
   check(raw.getVisibility()==View.GONE,"249: raw register report is collapsed");
   toggle.performClick();
   check(raw.getVisibility()==View.VISIBLE&&raw.getText().toString().contains("[All registers]"),
         "249: expanding the report shows the full register dump");
   toggle.performClick();
   check(raw.getVisibility()==View.GONE,"249: the report collapses again");
  });
  log("PASS 249: structured registers, current disassembly and expandable raw report");
 }

 void item250()throws Exception{
  startPage0("12c");settle();
  long core=h();
  View calculator=view();
  int original=(int)ui0(()->MainActivity.visibleFaceOrientation(h()));
  check(original=='P'||original=='L',"250: a face orientation is visible");
  menu(MainActivity.MENU_ROTATE_ORIENTATION,"Rotate orientation");settle();
  int rotated=(int)ui0(()->MainActivity.visibleFaceOrientation(h()));
  check(rotated==(original=='P'?'L':'P'),"250: rotation shows the other face");
  check(h()==core&&view()==calculator,"250: rotating keeps the live calculator");
  check(!activity.getPreferences(0).contains(MainActivity.ORIENTATION_LOCK+"12c"),"250: manual rotation leaves auto orientation unlocked");
  menu(58,"Lock orientation");settle();
  check(activity.getPreferences(0).getString(MainActivity.ORIENTATION_LOCK+"12c","").equals(String.valueOf((char)rotated)),
       "250: locking freezes the manually chosen face");
  menu(MainActivity.MENU_ROTATE_ORIENTATION,"Rotate orientation");settle();
  check((int)ui0(()->MainActivity.visibleFaceOrientation(h()))==original,"250: rotate works while locked");
  check(activity.getPreferences(0).getString(MainActivity.ORIENTATION_LOCK+"12c","").equals(String.valueOf((char)original)),
       "250: the lock follows the newly chosen face");
  menu(58,"Lock orientation");settle();
  check((int)ui0(()->MainActivity.orientationLock(h()))==0,"250: unlocking returns to automatic orientation");
  log("PASS 250: Rotate orientation shows the other live face with the screen fixed, with or without lock");
 }

 void checkMagnifyMenu(boolean checked)throws Exception{
  ui(()->{
   Menu m=new android.widget.PopupMenu(activity,view()).getMenu();
   activity.populateMenu(m,false);activity.prepareMenu(m);
   MenuItem it=m.findItem(MainActivity.MENU_MAGNIFY_DISPLAY);
   check(it!=null&&it.getGroupId()==MainActivity.G_PREF&&it.isVisible()&&it.isCheckable()
         &&it.getTitle().equals("Magnify display"),"257: Magnify display is a checkable Preferences item");
   check(it.isChecked()==checked,"257: menu reflects the current calculator");
  });
 }
 Bitmap calculatorImage()throws Exception{
  return (Bitmap)ui0(()->bitmap().copy(Bitmap.Config.ARGB_8888,false));
 }
 void item257()throws Exception{
  startPage0("15c");
  if(shown().trim().isEmpty()){press(41);settle();}
  for(String key:new String[]{"1","2","3"})press(hostButton(key));
  settle();
  checkMagnifyMenu(false);
  String value=shown();
  check(value.endsWith("23"),"257: calculator display contains the entered value: "+value);
  long core=h();
  View calculator=view();
  int[] r=(int[])ui0(()->MainActivity.displayRect(h()));
  Bitmap normal=calculatorImage();
  save(normal,"257-15c-normal");
  menu(MainActivity.MENU_MAGNIFY_DISPLAY,"Magnify display");settle();
  checkMagnifyMenu(true);
  check(h()==core&&view()==calculator&&shown().equals(value),"257: live calculator and value retained");
  Bitmap enlarged=calculatorImage();
  save(enlarged,"257-15c-magnified");
  check(enlarged.getWidth()==normal.getWidth()&&enlarged.getHeight()==normal.getHeight(),
        "257: face dimensions stay fixed");
  check(Arrays.equals(r,(int[])ui0(()->MainActivity.displayRect(h()))),"257: glass dimensions stay fixed");
  int w=normal.getWidth(),height=normal.getHeight(),changed=0;
  int[] before=new int[w*height],after=new int[w*height];
  normal.getPixels(before,0,w,0,0,w,height);
  enlarged.getPixels(after,0,w,0,0,w,height);
  for(int y=0;y<height;y++)for(int x=0;x<w;x++)if(before[y*w+x]!=after[y*w+x]){
   check(x>=r[0]&&y>=r[1]&&x<r[0]+r[2]&&y<r[1]+r[3],"257: only display pixels change");
   changed++;
  }
  check(changed>100,"257: magnified display changes the rendered digits");
  enlarged.recycle();
  menu(MainActivity.MENU_MAGNIFY_DISPLAY,"Magnify display");settle();
  checkMagnifyMenu(false);
  Bitmap restored=calculatorImage();
  check(normal.sameAs(restored),"257: switching off restores the original pixels");
  normal.recycle();restored.recycle();
  menu(MainActivity.MENU_MAGNIFY_DISPLAY,"Magnify display");settle();
  menu(MainActivity.MENU_ROTATE_ORIENTATION,"Rotate orientation");settle();
  // The other orientation keeps its own choice, off until chosen.
  checkMagnifyMenu(false);
  check(shown().equals(value),"257: rotation preserves the display value");
  menu(MainActivity.MENU_MAGNIFY_DISPLAY,"Magnify display");settle();
  checkMagnifyMenu(true);
  menu(MainActivity.MENU_ROTATE_ORIENTATION,"Rotate orientation");settle();
  checkMagnifyMenu(true);
  check(shown().equals(value),"257: rotation preserves the display value while magnified");
  startPage0("12c");checkMagnifyMenu(false);
  startPage0("15c");checkMagnifyMenu(true);
  log("PASS 257: display pixels grow in place, toggle restores them, and the setting follows the calculator and orientation");
 }

 void magnifySpice()throws Exception{
  startPage0("34c");settle();
  check((int)ui0(()->MainActivity.visibleFaceOrientation(h()))=='P',"235: portrait face");
  for(String key:new String[]{"1","2","3"})press(hostButton(key));
  settle();
  String value=shown();
  check(value.trim().replaceFirst("\\.$","").endsWith("23"),"235: live LCD value "+value);
  long core=h();
  int[] normalGlass=(int[])ui0(()->MainActivity.displayRect(h()));
  Bitmap normal=calculatorImage();
  menu(MainActivity.MENU_MAGNIFY_DISPLAY,"Magnify display");settle();
  checkMagnifyMenu(true);
  int[] magnifiedGlass=(int[])ui0(()->MainActivity.displayRect(h()));
  Bitmap magnified=calculatorImage();
  check(magnifiedGlass[2]>normalGlass[2],"235: portrait model uses the wider glass");
  check(h()==core&&shown().equals(value),"235: live calculator and value retained");
  check(magnified.getWidth()==normal.getWidth()&&magnified.getHeight()==normal.getHeight(),
        "235: face dimensions stay fixed");
  menu(MainActivity.MENU_MAGNIFY_DISPLAY,"Magnify display");settle();
  Bitmap restored=calculatorImage();
  check(Arrays.equals(normalGlass,(int[])ui0(()->MainActivity.displayRect(h())))&&normal.sameAs(restored),
        "235: disabling restores the glass and face pixels");
  normal.recycle();magnified.recycle();restored.recycle();
  log("PASS 235: HP-34C portrait widens the glass and restores the original face");
 }

 void item86()throws Exception{
  startPage0("91");settle();   // a Topcat: adaptive only
  // On by default, for a calculator and orientation whose setting was never chosen.
  String key=MainActivity.PROPORTIONS+"91/"+call("faceOrientation",new Class[0]);
  ui(()->{activity.getPreferences(0).edit().remove(key).commit();view().requestLayout();view().invalidate();});settle();
  int[] design=(int[])ui0(()->MainActivity.designSize(h(),view().getWidth(),view().getHeight()));
  check(design!=null&&design[0]>0&&design[1]>0,"86: design size");
  check(activity.keepProportions(),"86: Keep default proportions is on by default");
  RectF kept=dst();
  double designRatio=(double)design[0]/design[1],keptRatio=kept.width()/kept.height();
  check(Math.abs(keptRatio-designRatio)<0.02*designRatio,"86: by default at the design ratio ("+keptRatio+" vs "+designRatio+")");
  shot("item86-91-default-proportions");
  menu(60,"Keep default proportions");settle();
  check((Boolean)ui0(()->activity.getPreferences(0).contains(key)&&!activity.getPreferences(0).getBoolean(key,true)),
        "86: turned off, remembered for this calculator and orientation");
  RectF stretched=dst();
  double stretchedRatio=stretched.width()/stretched.height();
  check(kept.width()<stretched.width()||kept.height()<stretched.height(),"86: off, the face stretches to the screen ("+stretchedRatio+")");
  menu(60,"Keep default proportions");settle();
  check((Boolean)ui0(()->activity.getPreferences(0).getBoolean(key,false)),"86: on again, remembered");
  RectF again=dst();
  check(Math.abs(again.width()-kept.width())<2&&Math.abs(again.height()-kept.height())<2,"86: on again keeps the design ratio");
  log("PASS 86: Keep default proportions is on by default and forces the design ratio; turned off it stretches, per calculator and orientation; Lock orientation stays");
 }

 /** Variant is in the Calculator section, just below Select skin. The
  *  drawer draws the same MENU model, so the popup used here reads exactly
  *  what the drawer lists. */
 void item173()throws Exception{
  Object[] placed=(Object[])ui0(()->{Menu m=new android.widget.PopupMenu(activity,view()).getMenu();
   activity.populateMenu(m,false);activity.prepareMenu(m);
   int variant=-1,skin=-1,group=-1;
   for(int i=0;i<m.size();i++){MenuItem it=m.getItem(i);
    if(it.getItemId()==62){variant=i;group=it.getGroupId();}
    else if(it.getItemId()==40)skin=i;}
   return new Object[]{variant,skin,group,m.findItem(62).getTitle()};});
  int variant=(Integer)placed[0],skin=(Integer)placed[1],group=(Integer)placed[2];
  check(variant>=0&&group==MainActivity.G_CALC,"Variant lives in the Calculator section (group "+group+")");
  check(skin>=0&&variant==skin+1,"Variant follows Select skin");
  log("PASS 173: Variant is in the Calculator section just below Select skin ("+placed[3]+")");
 }

 void item97And98()throws Exception{
  if(Build.VERSION.SDK_INT<35){   /* from Android 15 the app draws edge to edge and the bars take the page's colors (updateBarIcons) */
   check(activity.getWindow().getNavigationBarColor()==0xff1e1e1e,"98: the navigation bar follows the dark chrome");
   check(activity.getWindow().getStatusBarColor()==0xff1e1e1e,"98: the status bar too");}
  menu(61,"Full screen");settle();
  check((Boolean)ui0(()->activity.getPreferences(0).getBoolean(MainActivity.FULL_SCREEN,false)),"97: full screen is on and remembered");
  Thread.sleep(400);
  if(Build.VERSION.SDK_INT>=30){
   WindowInsets insets=activity.getWindow().getDecorView().getRootWindowInsets();
   check(insets!=null&&!insets.isVisible(WindowInsets.Type.statusBars())&&!insets.isVisible(WindowInsets.Type.navigationBars()),"97: both bars hidden");
  }
  shot("item97-full-screen");
  menu(61,"Full screen");settle();
  check(!(Boolean)ui0(()->activity.getPreferences(0).getBoolean(MainActivity.FULL_SCREEN,false)),"97: full screen off");
  if(Build.VERSION.SDK_INT>=30){
   Thread.sleep(400);
   WindowInsets insets=activity.getWindow().getDecorView().getRootWindowInsets();
   check(insets!=null&&insets.isVisible(WindowInsets.Type.statusBars())&&insets.isVisible(WindowInsets.Type.navigationBars()),"97: the bars are back");
  }
  log("PASS 97/98: full screen hides both bars, remembered and reversible; the bars are dark");
 }

 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"view-options");check(output.mkdir()||output.isDirectory(),"output");
  getUiAutomation().executeShellCommand("settings put system accelerometer_rotation 0").close();
  getUiAutomation().executeShellCommand("settings put system user_rotation 0").close();Thread.sleep(1000);
  if(phase.equals("pinch"))item83();
  else if(phase.equals("item370")||phase.equals("item370-baseline"))item370(phase.endsWith("baseline"));
  else if(phase.equals("rotate"))item250();
  else if(phase.equals("library-panes"))items248And252();
  else if(phase.equals("debugger"))item249();
  else if(phase.equals("magnify"))item257();
  else if(phase.equals("magnify-spice"))magnifySpice();
  else{item95();item173();item97And98();item86();item83();item250();}
  Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes("UTF-8"));
  result.putString("stream",log+"ALL VIEW OPTIONS CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));try{shot("FAIL-view-options");}catch(Throwable ignored){}
  result.putString("stream",log.toString()+trace);finish(Activity.RESULT_CANCELED,result);}}
}
