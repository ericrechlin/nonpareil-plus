/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.graphics.*;
import android.os.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;

/** The Laitram XQ2 overlay on Android (nui/overlays/README.md, "A keyboard of its own"): a board of
 *  sixteen buttons over the whole keyboard. The HP-41CV on its Default face, the XQ2 module in port 1
 *  and the overlay chosen as View > Overlay does it (showOverlay); then the answering places of the face
 *  (pointOnKey, the hit test touches use) are found on the face bitmap and grouped by rows: the top
 *  row's four keys, then the pad's rows of 4, 4, 4 and 3 and the XQ button on its own. Each button is
 *  touched through the view (sendPointerSync) and the display read after it; a touch between two of
 *  them, where a hidden key stood, does nothing. The face is saved at rest and with + held. */
public class BoardOverlayTest extends FinalArtifactTest {
 static final int[] CODES={1,2,3,4, 11,12,14,15, 31,32,34,35, 51,52,53,54, 71,72,73, 84};
 static final Object[][] RUN={{"1",52,"1_"},{"+",31,"1.0000"},{"2",53,"2_"},{"+",31,"3.0000"},{"3",54,"3_"},{"+",31,"6.0000"},
  {"4",32,"4_"},{"+",31,"10.0000"},{"5",34,"5_"},{"+",31,"15.0000"},{"6",35,"6_"},{"+",31,"21.0000"},
  {"7",12,"7_"},{"+",31,"28.0000"},{"8",14,"8_"},{"+",31,"36.0000"},{"9",15,"9_"},{"+",31,"45.0000"},
  {"5",34,"5_"},{"-",11,"40.0000"},{"2",53,"2_"},{"x",51,"80.0000"},{"4",32,"4_"},{"/",71,"20.0000"},
  {"1",52,"1_"},{"SHIFT",72,"1._"},{"5",34,"1.5_"},{"+",31,"21.5000"},{"0",73,"0_"}};
 String display()throws Exception{String[] s={""};ui(()->s[0]=new String(MainActivity.displayText(h()),StandardCharsets.ISO_8859_1));return s[0];}
 /** The face's answering regions, in bitmap pixels {x0,y0,x1,y1}, by a 2-pixel grid's connected parts. */
 List<int[]> regions()throws Exception{
  List<int[]> found=new ArrayList<>();
  ui(()->{Bitmap face=bitmap();int w=face.getWidth()/2,hh=face.getHeight()/2;boolean[] on=new boolean[w*hh],seen=new boolean[w*hh];
   for(int y=0;y<hh;y++)for(int x=0;x<w;x++)on[y*w+x]=MainActivity.pointOnKey(h(),x*2,y*2);
   ArrayDeque<Integer> q=new ArrayDeque<>();
   for(int i=0;i<w*hh;i++){if(!on[i]||seen[i])continue;int[] r={w,hh,-1,-1};seen[i]=true;q.add(i);
    while(!q.isEmpty()){int j=q.poll(),x=j%w,y=j/w;r[0]=Math.min(r[0],x);r[1]=Math.min(r[1],y);r[2]=Math.max(r[2],x);r[3]=Math.max(r[3],y);
     int[] next={x>0?j-1:-1,x<w-1?j+1:-1,y>0?j-w:-1,y<hh-1?j+w:-1};for(int k:next)if(k>=0&&on[k]&&!seen[k]){seen[k]=true;q.add(k);}}
    if((r[2]-r[0])*(r[3]-r[1])>16)found.add(new int[]{r[0]*2,r[1]*2,r[2]*2+2,r[3]*2+2});}});
  return found;}
 /** Rows: regions whose middles lie within half a region's height of each other, top down, each left to right. */
 Map<Integer,int[]> byCode(List<int[]> found){
  found.sort((a,b)->Integer.compare(a[1]+a[3],b[1]+b[3]));
  List<List<int[]>> rows=new ArrayList<>();
  for(int[] r:found){List<int[]> last=rows.isEmpty()?null:rows.get(rows.size()-1);
   if(last!=null&&Math.abs((last.get(0)[1]+last.get(0)[3])-(r[1]+r[3]))/2<(r[3]-r[1])/2)last.add(r);else{List<int[]> row=new ArrayList<>();row.add(r);rows.add(row);}}
  StringBuilder shape=new StringBuilder();for(List<int[]> row:rows){row.sort((a,b)->Integer.compare(a[0],b[0]));shape.append(row.size());}
  log.append("answering regions by row: ").append(shape).append('\n');
  check(shape.toString().equals("444431"),"the top row, then the pad's rows of 4, 4, 4, 3 and the XQ button, not "+shape);
  Map<Integer,int[]> at=new HashMap<>();int i=0;for(List<int[]> row:rows)for(int[] r:row)at.put(CODES[i++],r);return at;}
 float[] screen(int[] r)throws Exception{float[] p=new float[2];ui(()->{Bitmap b=bitmap();RectF dst=(RectF)field(view(),"dst");int[] loc=new int[2];view().getLocationOnScreen(loc);
  p[0]=loc[0]+dst.left+(r[0]+r[2])/2f*dst.width()/b.getWidth();p[1]=loc[1]+dst.top+(r[1]+r[3])/2f*dst.height()/b.getHeight();});return p;}
 void save(String name)throws Exception{ui(()->{try(FileOutputStream out=new FileOutputStream(new File(output,name))){bitmap().compress(Bitmap.CompressFormat.PNG,100,out);}});}
 void board()throws Exception{
  /* The portrait face, whatever the screen's shape (the emulator's is landscape): the saved orientation lock. */
  ui(()->activity.getPreferences(0).edit().putString("skin/41cv","auto").putFloat(MainActivity.speedPref("41cv"),1f)
   .putString("orientation-lock/41cv","P").commit());
  ui(()->{new File(activity.getFilesDir(),"41cv.nst").delete();check((boolean)call("select",new Class[]{String.class},"41cv"),"select 41cv");});
  Thread.sleep(600);waitForIdleSync();
  ui(()->check("adaptive".equals(field(activity,"skin")),"the Default face, not "+field(activity,"skin")));
  ui(()->check(MainActivity.orientationLock(h())=='P',"the portrait face"));
  ui(()->{String why=MainActivity.moduleInstall(h(),new File(((HP41Modules)field(activity,"modules")).modulesDir(),"Laitram-XQ2.mod").getPath(),1);
   check(why==null,"Laitram XQ2 install: "+why);activity.modulesChanged();});
  Thread.sleep(1500);
  int[] index={-1};
  ui(()->{for(int i=0;i<MainActivity.overlayCount();i++)if("Laitram XQ2".equals(MainActivity.overlayName(i))&&"3rd Party".equals(MainActivity.overlayGroup(i)))index[0]=i;});
  check(index[0]>=0,"the library lists Laitram XQ2 under 3rd Party");
  ui(()->{check(MainActivity.overlayFits(h(),index[0]),"it fits the 41CV");call("showOverlay",new Class[]{int.class},index[0]);});
  Thread.sleep(800);waitForIdleSync();
  save("board-rest.png");
  Map<Integer,int[]> at=byCode(regions());
  for(Object[] step:RUN){int code=(Integer)step[1];float[] p=screen(at.get(code));touch(p[0],p[1],120);Thread.sleep(600);
   String shown=display();check(shown.contains((String)step[2]),"pad "+step[0]+" (41 key "+code+"): the display shows ["+shown+"], not "+step[2]);
   log.append("PASS pad ").append(step[0]).append(" (41 key ").append(code).append("): [").append(shown).append("]\n");}
  /* Between + and the listing under it: where the 41's ENTER and neighbours stood; no button. */
  int[] plus=at.get(31),one=at.get(52);String before=display();
  float[] gap=screen(new int[]{one[0],plus[3]+8,one[2],plus[3]+12});
  int gx=(one[0]+one[2])/2,gy=plus[3]+10;boolean[] onKey={true};ui(()->onKey[0]=MainActivity.pointOnKey(h(),gx,gy));
  touch(gap[0],gap[1],120);Thread.sleep(600);
  check(!onKey[0]&&display().equals(before),"a touch off the buttons does nothing: ["+display()+"]");
  log.append("PASS a touch off the buttons, at ").append(gx).append(',').append(gy).append(", does nothing\n");
  /* + held */
  float[] p=screen(plus);long now=SystemClock.uptimeMillis();
  sendPointerSync(android.view.MotionEvent.obtain(now,now,android.view.MotionEvent.ACTION_DOWN,p[0],p[1],0));Thread.sleep(400);waitForIdleSync();
  save("board-plus-held.png");
  sendPointerSync(android.view.MotionEvent.obtain(now,SystemClock.uptimeMillis(),android.view.MotionEvent.ACTION_UP,p[0],p[1],0));Thread.sleep(600);
  log.append("PASS the face saved at rest and with + held\n");
  /* The landscape face: ON, USR, PGM and ALPHA lie in its keyboard area and still answer, with the sixteen buttons. */
  ui(()->call("updateFaceOrientation",new Class[]{char.class},'L'));Thread.sleep(1200);waitForIdleSync();
  save("board-landscape.png");
  int answering=regions().size();
  check(answering==20,"the landscape face answers at the 16 buttons and the 4 top-row keys, not "+answering+" places");
  log.append("PASS the landscape face: ").append(answering).append(" answering places\n");
  ui(()->{call("updateFaceOrientation",new Class[]{char.class},(char)0);activity.getPreferences(0).edit().remove("orientation-lock/41cv").commit();
   call("showOverlay",new Class[]{int.class},-1);});
 }
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"board-overlay");check(output.mkdir()||output.isDirectory(),"output");
  board();
  Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes("UTF-8"));
  result.putString("stream",log+"ALL BOARD OVERLAY CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));result.putString("stream",log+trace.toString());finish(Activity.RESULT_CANCELED,result);}}
}
