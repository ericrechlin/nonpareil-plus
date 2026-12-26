/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.os.Bundle;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ListView;
import android.widget.TextView;
import java.io.File;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;

/** On the Android debug APK with its packaged library (assets/programs). An
 *  HP-41C, 41CV and 41CX as they power on each list every HP-41 RAW program (40 books, 433), and each
 *  one the memory as it is cannot hold carries what it needs, in the dialog list and in the side pane.
 *  Load on one shows the core's reason and asks nothing, and the calculator's room is as it was; the
 *  core refuses it the same way; one that fits imports, and the list then says again what each program
 *  lacks. A keystroke model's own listings are listed untagged, and the list follows the calculator. */
public final class ProgramLibraryTest extends FinalArtifactTest {
 static final class Listed {
  int books,programs,room=-1,lacking;
  ProgramLibrary.Program[] every=new ProgramLibrary.Program[0];
  final ArrayList<ProgramLibrary.Book> list=new ArrayList<>();
 }

 /** The books as the app reads them (ProgramLibrary.books), once the ROM has set the calculator's
    memory layout: about a second after the calculator opens, until when the room is not measured. */
 private Listed listed()throws Exception{
  Listed out=new Listed();
  for(int attempt=0;attempt<100;attempt++){
   final Listed[] got={null};
   ui(()->{
    got[0]=new Listed();
    got[0].list.addAll(activity.programLibrary.books());
    got[0].books=got[0].list.size();
    for(ProgramLibrary.Book b:got[0].list)got[0].programs+=b.programs.size();
    got[0].every=new ProgramLibrary.Program[got[0].programs];
    int n=0;
    for(ProgramLibrary.Book b:got[0].list)for(ProgramLibrary.Program p:b.programs){
     got[0].every[n++]=p;
     got[0].lacking+=p.lacking>0?1:0;
    }
    if(n>0)got[0].room=got[0].every[0].room;
   });
   out=got[0];
   if(out.programs>0&&out.room>=0)return out;
   Thread.sleep(200);
  }
  return out;
 }
 /** The program list can share its column with the card library note. */
 private static ListView programList(View view){
  if(view instanceof ListView)return (ListView)view;
  if(view instanceof ViewGroup){
   ViewGroup group=(ViewGroup)view;
   for(int i=0;i<group.getChildCount();i++){
    ListView list=programList(group.getChildAt(i));
    if(list!=null)return list;
   }
  }
  return null;
 }
 /** A list row's second line, as the adapter renders it. */
 private static String secondLine(ListView list,int position){
  View row=list.getAdapter().getView(position,null,list);
  return ((TextView)row.findViewById(android.R.id.text2)).getText().toString();
 }
 private static void checkCapacityTags(ListView list,ProgramLibrary.Book book){
  for(int i=0;i<book.programs.size();i++){
   ProgramLibrary.Program program=book.programs.get(i);
   String line=secondLine(list,i),tag="";
   for(String part:line.split(" · ")){
    if(!part.matches("Needs [0-9]+ more bytes"))continue;
    check(tag.isEmpty(),"duplicate byte-shortage tags in "+line);
    tag=part;
   }
   check(tag.equals(ProgramLibrary.lackLine(program)),program.title+" has the wrong byte-shortage tag: "+line);
  }
 }
 private static ProgramLibrary.Program biggest(Listed l){
  ProgramLibrary.Program best=null;
  for(ProgramLibrary.Program p:l.every)if(best==null||p.bytes>best.bytes)best=p;
  return best;
 }
 private static ProgramLibrary.Program smallestFitting(Listed l){
  ProgramLibrary.Program best=null;
  for(ProgramLibrary.Program p:l.every)if(p.lacking==0&&(best==null||p.bytes<best.bytes))best=p;
  return best;
 }
 private static ProgramLibrary.Book bookOf(Listed l,ProgramLibrary.Program p){
  for(ProgramLibrary.Book b:l.list)if(b.programs.contains(p))return b;
  throw new AssertionError("no book holds "+p.title);
 }

 private void hp41(String model,int powerOnRoom,int maximumRoom)throws Exception{
  select(model);
  final Listed l=listed();
  check(l.books==40&&l.programs==433,"HP-"+model+": "+l.books+" books, "+l.programs+" programs");
  check(l.room==powerOnRoom,"HP-"+model+" as it powers on: "+l.room+" bytes for programs, expected "+powerOnRoom);
  for(ProgramLibrary.Program p:l.every){
   int want=p.bytes>l.room?p.bytes-l.room:0;
   check(p.format.equals("hp41")&&p.lacking==want&&p.room==l.room,
     "HP-"+model+" "+p.title+": lacking "+p.lacking+" of "+p.bytes+" bytes, expected "+want+" in room "+p.room);
   check(ProgramLibrary.lackLine(p).equals(want>0?"Needs "+want+" more bytes":""),
     "HP-"+model+" "+p.title+": list line \""+ProgramLibrary.lackLine(p)+"\"");
   if(want==0){
    check(ProgramLibrary.countLine(p).equals(p.bytes+" bytes"),"HP-"+model+" "+p.title+": byte count");
   }else{
    // A retry after freeing memory only makes sense if the entire program can fit at SIZE 000.
    boolean beyond=p.bytes>maximumRoom;
    check(p.row.equals("needs "+want+" more bytes")&&p.capacity.startsWith("Not enough program memory: ")&&
     p.capacity.contains("Needs "+want+" more bytes")&&p.capacity.contains("load again")==!beyond,
     "HP-"+model+" "+p.title+": \""+p.row+"\" \""+p.capacity+"\"");
    if(beyond){
     String hardware=model.equals("41c")?"Plug HP 82106A memory modules":"This HP-41 takes no more memory modules.";
     check(p.capacity.contains(maximumRoom+" free at most (SIZE 000)")&&p.capacity.contains(hardware),
      "HP-"+model+" "+p.title+": installed memory limit: "+p.capacity);
    }
   }
  }
  check(l.lacking>0&&l.lacking<l.programs,"HP-"+model+": "+l.lacking+" programs need more");
  log("PASS HP-"+model+" as it powers on ("+l.room+" bytes for programs): all "+l.programs+" programs in "+l.books+" books listed, "+l.lacking+" tagged with the bytes they need");

  /* The dialog list: the book of the biggest program, every row there, the biggest one tagged. */
  final ProgramLibrary.Program big=biggest(l),small=smallestFitting(l);
  final ProgramLibrary.Book book=bookOf(l,big);
  ui(()->activity.programLibrary.showBook(book));
  waitForIdleSync();Thread.sleep(600);
  ui(()->{
   AlertDialog dialog=activity.programLibrary.programDialog;
   check(dialog!=null&&dialog.isShowing(),"the program list dialog");
   ListView list=programList(dialog.findViewById(android.R.id.custom));
   check(list!=null&&list.isShown(),"the dialog contains the program list");
   check(list.getCount()==book.programs.size(),"the whole book is listed: "+list.getCount()+" rows");
   String line=secondLine(list,book.programs.indexOf(big));
   check(line.contains(ProgramLibrary.countLine(big))&&line.contains("Needs "+big.lacking+" more bytes")&&line.contains(ProgramLibrary.rawLine(big)),
     "the biggest program's row: "+line);
   checkCapacityTags(list,book);
  });
  shot("item281-"+model+"-program-list");

  /* Load on it: the core's reason and no question; the room is as it was. */
  ui(()->{
   if(activity.programLibrary.programDialog!=null)activity.programLibrary.programDialog.dismiss();
   activity.programLibrary.confirm(book,big);
   AlertDialog ask=activity.programLibrary.confirmDialog;
   check(ask!=null&&ask.isShowing(),"the reason is shown");
   TextView message=(TextView)ask.findViewById(android.R.id.message);
   check(message!=null&&message.getText().toString().equals(big.capacity),"the reason: "+(message==null?null:message.getText()));
   check(ask.getButton(AlertDialog.BUTTON_POSITIVE)!=null&&ask.getButton(AlertDialog.BUTTON_POSITIVE).getText().toString().equals("OK"),
     "no import question: only OK");
  });
  waitForIdleSync();Thread.sleep(400);
  shot("item281-"+model+"-too-large-reason");
  ui(()->activity.programLibrary.confirmDialog.dismiss());
  Listed kept=listed();
  check(kept.room==l.room&&kept.lacking==l.lacking,
    "HP-"+model+": after the refusal the room is "+kept.room+" with "+kept.lacking+" tagged (were "+l.room+", "+l.lacking+")");
  log("PASS HP-"+model+" too large: \""+big.capacity+"\" shown, no question, the room unchanged at "+kept.room);

  /* The core refuses it the same way; one that fits imports; the list then says again what each lacks. */
  final long[] lib={0};
  final String[] message={null,null};
  final int[] status={0,0};
  ui(()->{
   lib[0]=activity.programLibrary.handle();
   message[0]=MainActivity.programLibraryLoad(h(),lib[0],big.index,false);
   status[0]=MainActivity.programStatus();
  });
  check(status[0]!=0&&message[0].equals(big.capacity),"HP-"+model+": the core's refusal: status "+status[0]+" \""+message[0]+"\"");
  kept=listed();
  check(kept.room==l.room&&kept.lacking==l.lacking,"HP-"+model+": the core's refusal changed nothing: room "+kept.room+", "+kept.lacking+" tagged");
  ui(()->{
   message[1]=MainActivity.programLibraryLoad(h(),lib[0],small.index,false);
   status[1]=MainActivity.programStatus();
  });
  check(status[1]==0&&message[1].equals("Loaded into program memory."),
    "HP-"+model+": the import: status "+status[1]+" \""+message[1]+"\"");
  Listed after=listed();
  int expectedLacking=0;
  for(ProgramLibrary.Program p:l.every)if(p.bytes>after.room)expectedLacking++;
  check(after.programs==l.programs&&after.room<l.room&&after.lacking==expectedLacking,
    "HP-"+model+": after importing "+small.title+" ("+small.bytes+" bytes) the room is "+after.room+" with "+after.lacking+" tagged (were "+l.room+", "+l.lacking+")");
  log("PASS HP-"+model+" loads: the core refuses the too-large program as the list said; \""+small.title+"\" ("+small.bytes+" bytes) imported; room "+l.room+" then "+after.room+", "+l.lacking+" then "+after.lacking+" tagged");

  /* The side pane: the books, then a book's programs, each row the memory cannot hold tagged. */
  final Listed now=after;
  ui(()->{
   activity.programLibrary.paneContent();
   ListView pane=(ListView)field(activity.programLibrary,"paneList");
   check(pane.getCount()==now.books,"the side pane lists "+pane.getCount()+" books");
   check(pane.performItemClick(pane.getAdapter().getView(0,null,pane),0,0),"open the first book in the pane");
  });
  waitForIdleSync();
  final ProgramLibrary.Book first=now.list.get(0);
  ui(()->{
   ListView pane=(ListView)field(activity.programLibrary,"paneList");
   check(pane.getCount()==first.programs.size(),"the side pane lists the book's "+pane.getCount()+" programs");
   checkCapacityTags(pane,first);
  });
  log("PASS HP-"+model+" side pane: \""+first.title+"\" lists its "+first.programs.size()+" programs with the tags");
 }

 private void keystrokeModel()throws Exception{
  select("19c");
  Listed l=listed();
  check(l.books==10&&l.programs==136,"19C: "+l.books+" books, "+l.programs+" programs");
  for(ProgramLibrary.Program p:l.every)
   check(p.format.equals("listing")&&p.model.equals("19c")&&p.lacking==0&&p.room==98&&p.row.isEmpty()&&p.capacity.isEmpty()&&ProgramLibrary.lackLine(p).isEmpty(),
     "19C "+p.title+": lacking "+p.lacking+", room "+p.room+", \""+p.row+"\"");
  log("PASS 19C after the HP-41s: its own 136 listings listed, none tagged (a fixed 98-step memory, every one fits)");
 }

 private void cardAndBridge()throws Exception{
  select("41cx");
  listed();
  int[] withReader={-1};
  ui(()->{
   ProgramLibrary library=activity.programLibrary;
   ProgramLibrary.Book quadratic=null;
   ProgramLibrary.Program program=null;
   for(ProgramLibrary.Book book:library.books(true))for(ProgramLibrary.Program entry:book.programs)
    if(entry.model.equals("25")&&entry.title.equals("Quadratic Equation")){quadratic=book;program=entry;}
   check(quadratic!=null,"HP-25 listing available in all-model view");
   int before=MainActivity.programNames(h()).length;
   library.confirm(quadratic,program);
   AlertDialog preview=library.confirmDialog;
   check(preview.getButton(AlertDialog.BUTTON_POSITIVE).getText().toString().equals("Load into HP-41") &&
    ((TextView)preview.findViewById(android.R.id.message)).getText().toString().contains("XEQ"),
    "one-way load shows its XEQ name");
   preview.getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
   check(MainActivity.programNames(h()).length==before,"cancelling preserves program memory");

   File rom=new File(activity.getFilesDir(),"modules/CARD-RDR.MOD");
   check(MainActivity.moduleInstall(h(),rom.getPath(),4)==null,"install reader in port 4");
   activity.modulesChanged();
   check(activity.hasHp41Reader(),"reader capability");
   withReader[0]=MainActivity.programNames(h()).length;
   ProgramLibrary.Book kepler=null;
   ProgramLibrary.Program listing=null;
   for(ProgramLibrary.Book book:library.books())for(ProgramLibrary.Program entry:book.programs)
    if(entry.model.equals("67")&&entry.title.equals("Kepler's Equation")){kepler=book;listing=entry;}
   check(kepler!=null,"HP-67 listing appears in the default Program library");
   library.confirm(kepler,listing);
   preview=library.confirmDialog;
   String readerPreview=((TextView)preview.findViewById(android.R.id.message)).getText().toString();
   check(preview.getButton(AlertDialog.BUTTON_POSITIVE).getText().toString().equals("Load into HP-41") &&
    readerPreview.contains("82104A"),"reader conversion preview: "+readerPreview);
   preview.getButton(AlertDialog.BUTTON_POSITIVE).performClick();
  });
  waitForIdleSync();
  ui(()->{
   check(MainActivity.programNames(h()).length==withReader[0]+1,"confirmation appends a program: "+
    java.util.Arrays.toString(MainActivity.programNames(h()))+" status "+MainActivity.programStatus());
   CardLibrary cards=(CardLibrary)field(activity,"cardLibrary");
   CardLibrary.Entry movingAverage=null;
   for(CardLibrary.Pac pac:cards.pacs("41cx"))for(CardLibrary.Entry card:pac.cards)
    if(card.fields[1].equals("STD01-1")&&card.fields[2].contains("Moving Average"))movingAverage=card;
   check(movingAverage!=null,"Card library offers the two-track 67/97 Moving Average");
   check(MainActivity.libraryHp41Offer(h(),movingAverage.collection.handle,movingAverage.index,
         movingAverage.collection.bundled,null).contains("2 tracks"),
    "Card library previews both tracks");
   check(MainActivity.libraryLoad(h(),movingAverage.collection.handle,movingAverage.index) &&
    MainActivity.libraryMessage().contains("2 tracks"),"Card library fed both tracks");
   String refused=MainActivity.hp41DataTrack(h(),new File(output,"blank.xml").getPath(),true);
   check(refused.startsWith("0")&&refused.contains("WDTA"),"blank track requires a WDTA prompt");
   check(MainActivity.moduleRemoveChecked(h(),4)==null,"remove reader");
   activity.modulesChanged();
   for(ProgramLibrary.Book book:activity.programLibrary.books())for(ProgramLibrary.Program entry:book.programs)
    check(!entry.model.equals("67")&&!entry.model.equals("97"),"default filter refreshed after removal");
  });
  log("PASS Android 82104A filters, card and one-way previews, confirmation, paired tracks, WDTA guard and removal");
 }

 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();
  output=new File(activity.getCacheDir(),"program-library");check(output.mkdir()||output.isDirectory(),"output");
  if(!phase.equals("hp41-reader")){
   hp41("41c",322,441);hp41("41cv",322,2233);hp41("41cx",1533,2233);keystrokeModel();
  }
  cardAndBridge();
  Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes(StandardCharsets.UTF_8));
  result.putString("stream",log+"ALL PROGRAM LIBRARY CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));
  try{shot("failure");}catch(Throwable ignored){}
  result.putString("stream",log+trace.toString());finish(Activity.RESULT_CANCELED,result);}}
}
