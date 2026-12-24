/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.AlertDialog;
import android.content.Context;
import android.view.ContextThemeWrapper;
import android.view.View;
import android.widget.Button;
import android.widget.ArrayAdapter;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.TextView;
import java.io.File;
import java.util.ArrayList;
import java.util.Locale;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** The Program Library (native/program_library.c) on Android, as on
 *  Win32 and the web. The packaged library (assets/programs/library.xml and
 *  the listings beside it) is copied with the other assets and opened once.
 *  Only the current calculator's own books and listings are shown, unless
 *  "Show programs for all models" is ticked (126). A program too large
 *  for the calculator's memory as it is is listed with what it needs and
 *  refused with the reason; a listing is
 *  keyed in through the calculator's own keyboard after the CLEAR PRGM
 *  question and read back. UI thread only. */
final class ProgramLibrary implements AutoCloseable {
 static final class Program {String title,model,page,remark,format,size,modules,name,note,row,capacity;int index;int steps,bytes,room,lacking;}
 static final class Book {String id,title,part,edition,credit,source;final ArrayList<Program> programs=new ArrayList<>();}
 final MainActivity activity;
 private long library;
 private boolean tried;
 /** Last dialogs, for tests. */
 AlertDialog bookDialog,programDialog,confirmDialog;
 /** The books the book list shows (its row positions index this list). */
 private ArrayList<Book> shownBooks=new ArrayList<>();
 ProgramLibrary(MainActivity owner){activity=owner;}
 long handle(){
  if(!tried){
   tried=true;
   File manifest=new File(activity.getFilesDir(),"programs/library.xml");
   if(manifest.isFile())library=MainActivity.programLibraryOpen(manifest.getPath());
  }
  return library;
 }
 /** The books that fit the current calculator (empty when none or no library); every
     model's listings when every (Show programs for all models). */
 ArrayList<Book> books(){return books(false);}
 ArrayList<Book> books(boolean every){
  ArrayList<Book> out=new ArrayList<>();
  long h=activity.registerHandle(),lib=handle();
  if(h==0||lib==0)return out;
  try{
   JSONObject listed=new JSONObject(MainActivity.programLibraryJson(h,lib,every));
   JSONArray books=listed.optJSONArray("books");
   if(books==null)return out;
   for(int i=0;i<books.length();i++){
    JSONObject b=books.getJSONObject(i);Book book=new Book();
    book.id=b.optString("id");book.title=b.optString("title");book.part=b.optString("part");book.edition=b.optString("edition");
    book.credit=b.optString("credit");book.source=b.optString("source");
    JSONArray programs=b.optJSONArray("programs");
    if(programs!=null)for(int k=0;k<programs.length();k++){
     JSONObject p=programs.getJSONObject(k);Program program=new Program();
     program.index=p.getInt("index");program.title=p.optString("title");program.model=p.optString("model");
     program.page=p.optString("page");program.remark=p.optString("remark");program.note=p.optString("note");
     program.format=p.optString("format","listing");program.size=p.optString("size");program.modules=p.optString("modules");program.name=p.optString("name");
     program.steps=p.optInt("steps");program.bytes=p.optInt("bytes");
     program.room=p.optInt("room",-1);program.lacking=p.optInt("lacking",-1);program.row=p.optString("row");program.capacity=p.optString("capacity");
     book.programs.add(program);
    }
    if(!book.programs.isEmpty())out.add(book);
   }
  }catch(JSONException ex){activity.cardMessage("The program library could not be read: "+ex.getMessage());}
  return out;
 }
 /** A programmable model can browse other models even if its own book list is empty. */
 boolean available(){return handle()!=0;}
 static String bookLine(Book b){
  StringBuilder s=new StringBuilder();
  if(!b.part.isEmpty())s.append(b.part);
  if(!b.edition.isEmpty())s.append(s.length()>0?" · ":"").append(b.edition);
  s.append(s.length()>0?" · ":"").append(b.programs.size()).append(b.programs.size()==1?" program":" programs");
  return s.toString();
 }
 private boolean hp65(){return "65".equals(activity.toolModel());}
 private void addCardLibraryNote(LinearLayout column,Runnable close){
  if(!hp65())return;
  Context context=column.getContext();
  TextView note=new TextView(context);
  note.setText("The HP-65's own programs are in the Card Library. These are programs from other calculators that can be translated.");
  int margin=Math.round(12*context.getResources().getDisplayMetrics().density);
  note.setPadding(margin,margin,margin,0);
  Button cards=new Button(context);
  cards.setText("Open Card Library");cards.setAllCaps(false);
  cards.setOnClickListener(v->{close.run();activity.openCardLibrary();});
  column.addView(note);column.addView(cards);
 }
 void show(){
  if(!available()){activity.cardMessage("The program library is unavailable.");return;}
  boolean browseSources=hp65()||books(false).isEmpty();
  ListView list=new ListView(activity);
  CheckBox all=new CheckBox(activity);
  all.setText("Show programs for all models");
  all.setChecked(browseSources);
  LinearLayout box=new LinearLayout(activity);box.setOrientation(LinearLayout.VERTICAL);
  box.addView(all);box.addView(list,new LinearLayout.LayoutParams(-1,0,1));
  addCardLibraryNote(box,()->bookDialog.dismiss());
  fillBooks(list,all.isChecked());
  all.setOnCheckedChangeListener((b,checked)->fillBooks(list,checked));
  bookDialog=new AlertDialog.Builder(activity).setTitle("Program library · HP-"+activity.toolModel().toUpperCase(Locale.ROOT)).setView(box)
   .setPositiveButton("Close",null).create();
  list.setOnItemClickListener((p,v,i,id)->{bookDialog.dismiss();showBook(shownBooks.get(i));});
  bookDialog.show();
  bookDialog.getWindow().setLayout(android.view.ViewGroup.LayoutParams.MATCH_PARENT,android.view.ViewGroup.LayoutParams.MATCH_PARENT);
 }
 private void fillBooks(ListView list,boolean every){
  shownBooks=books(every);
  list.setAdapter(new ArrayAdapter<Book>(activity,android.R.layout.simple_list_item_2,android.R.id.text1,shownBooks){
   @Override public android.view.View getView(int position,android.view.View convert,android.view.ViewGroup parent){
    android.view.View row=super.getView(position,convert,parent);Book b=getItem(position);
    ((TextView)row.findViewById(android.R.id.text1)).setText(b.title);
    ((TextView)row.findViewById(android.R.id.text2)).setText(bookLine(b));
    return row;
   }
  });
 }
 void showBook(Book book){
  ListView list=new ListView(activity);
  list.setAdapter(new ArrayAdapter<Program>(activity,android.R.layout.simple_list_item_2,android.R.id.text1,book.programs){
   @Override public android.view.View getView(int position,android.view.View convert,android.view.ViewGroup parent){
    android.view.View row=super.getView(position,convert,parent);Program p=getItem(position);
    ((TextView)row.findViewById(android.R.id.text1)).setText(p.title);
    StringBuilder detail=new StringBuilder();
    for(String part:new String[]{p.page.isEmpty()?"":"Page "+p.page,p.remark,countLine(p),lackLine(p),rawLine(p),p.note})
     if(!part.isEmpty())detail.append(detail.length()>0?" · ":"").append(part);
    ((TextView)row.findViewById(android.R.id.text2)).setText(detail);
    return row;
   }
  });
  LinearLayout box=new LinearLayout(activity);box.setOrientation(LinearLayout.VERTICAL);
  box.addView(list,new LinearLayout.LayoutParams(-1,0,1));
  addCardLibraryNote(box,()->programDialog.dismiss());
  programDialog=new AlertDialog.Builder(activity).setTitle(book.title).setView(box)
   .setPositiveButton("Close",null).setNegativeButton("Back to books",(d,w)->show()).create();
  list.setOnItemClickListener((p,v,i,id)->{programDialog.dismiss();confirm(book,book.programs.get(i));});
  programDialog.show();
  programDialog.getWindow().setLayout(android.view.ViewGroup.LayoutParams.MATCH_PARENT,android.view.ViewGroup.LayoutParams.MATCH_PARENT);
}

/** The Program Library as the side pane's content — the
 *  books that fit this calculator (or, with the box ticked, every model's),
 *  then a book's programs; loading one asks the shared CLEAR PRGM question.
 *  "All books" returns from a book's programs to the book list. */
private LinearLayout paneColumn;private ListView paneList;private CheckBox paneAll;private Button paneBack;private Book paneBook;private boolean paneEvery,paneEvery65=true;
View paneContent(){
 if(bookDialog!=null)bookDialog.dismiss();
 if(programDialog!=null)programDialog.dismiss();
 // Match the side pane's dark surface even when the activity uses a light theme.
 Context theme=new ContextThemeWrapper(activity,android.R.style.Theme_Material);
 paneColumn=new LinearLayout(theme);paneColumn.setOrientation(LinearLayout.VERTICAL);
 paneAll=new CheckBox(theme);paneAll.setText("Show programs for all models");
 paneAll.setChecked(hp65()?paneEvery65:paneEvery||books(false).isEmpty());
 paneBack=new Button(theme,null,android.R.attr.borderlessButtonStyle);
 paneBack.setText("‹ All books");paneBack.setAllCaps(false);paneBack.setTextSize(13);paneBack.setVisibility(android.view.View.GONE);
 paneBack.setOnClickListener(v->{paneBook=null;fillPane();});
 paneList=new ListView(theme);
 paneColumn.addView(paneAll);paneColumn.addView(paneBack);paneColumn.addView(paneList,new LinearLayout.LayoutParams(-1,0,1));
 addCardLibraryNote(paneColumn,()->{});
 paneAll.setOnCheckedChangeListener((b,checked)->{
  if(hp65())paneEvery65=checked;
  else paneEvery=checked;
  paneBook=null;fillPane();
 });
 paneBook=null;
 fillPane();
 return paneColumn;
}
private void fillPane(){
 if(paneList==null)return;
 if(paneBook==null){
  paneBack.setVisibility(android.view.View.GONE);
  ArrayList<Book> shown=books(paneAll.isChecked());
  paneList.setAdapter(new ArrayAdapter<Book>(paneList.getContext(),android.R.layout.simple_list_item_2,android.R.id.text1,shown){
   @Override public android.view.View getView(int position,android.view.View convert,android.view.ViewGroup parent){
    android.view.View row=super.getView(position,convert,parent);Book b=getItem(position);
    ((TextView)row.findViewById(android.R.id.text1)).setText(b.title);
    ((TextView)row.findViewById(android.R.id.text2)).setText(bookLine(b));
    return row;
   }
  });
  paneList.setOnItemClickListener((p,v,i,id)->{paneBook=shown.get(i);fillPane();});
 }else{
  paneBack.setVisibility(android.view.View.VISIBLE);
  final Book book=paneBook;
  paneList.setAdapter(new ArrayAdapter<Program>(paneList.getContext(),android.R.layout.simple_list_item_2,android.R.id.text1,book.programs){
   @Override public android.view.View getView(int position,android.view.View convert,android.view.ViewGroup parent){
    android.view.View row=super.getView(position,convert,parent);Program p=getItem(position);
    ((TextView)row.findViewById(android.R.id.text1)).setText(p.title);
    StringBuilder detail=new StringBuilder();
    for(String part:new String[]{p.page.isEmpty()?"":"Page "+p.page,p.remark,countLine(p),lackLine(p),rawLine(p),p.note})
     if(!part.isEmpty())detail.append(detail.length()>0?" · ":"").append(part);
    ((TextView)row.findViewById(android.R.id.text2)).setText(detail);
    return row;
   }
  });
  paneList.setOnItemClickListener((p,v,i,id)->confirm(book,book.programs.get(i)));
 }
}
 void modulesChanged(){paneBook=null;fillPane();}
 boolean modelChanged(){
  boolean open=bookDialog!=null&&bookDialog.isShowing()
   ||programDialog!=null&&programDialog.isShowing()||confirmDialog!=null&&confirmDialog.isShowing();
  if(bookDialog!=null)bookDialog.dismiss();
  if(programDialog!=null)programDialog.dismiss();
  if(confirmDialog!=null)confirmDialog.dismiss();
  modulesChanged();
  return open;
 }
 static boolean isRaw(Program p){return "raw".equals(p.format) || "hp41".equals(p.format);}
 /** On Android too (216): the program's length in its own
  *  unit — a listing's stored steps, a RAW program's bytes — so the user can
  *  see whether it fits in memory; "" when the metadata does not state it. */
 static String countLine(Program p){boolean bytes=isRaw(p)||isHp75Raw(p);int length=bytes?p.bytes:p.steps;return length>0?length+" "+(bytes?"bytes":isHp75(p)?"lines":"steps"):"";}
 /** An HP-75 BASIC program (format "hp75"): typed in as the file p.name. */
 static boolean isHp75(Program p){return "hp75".equals(p.format);}
 /** An HP-75 LEX file (format "hp75raw"): copied in as the file p.name, as Load Program does. */
 static boolean isHp75Raw(Program p){return "hp75raw".equals(p.format);}
 /** An HP-41 RAW program's line in the program list (125). */
 static String rawLine(Program p){return isRaw(p)?"HP-41 · SIZE "+(p.size.isEmpty()?"none":p.size)+(p.modules.isEmpty()?"":" · modules "+p.modules):"";}
 /** What a program the calculator cannot hold now lacks, as a list line
  *  ("Needs 94 more bytes"); "" when it fits or its room is not measured. */
 static String lackLine(Program p){return p.lacking>0&&!p.row.isEmpty()?Character.toUpperCase(p.row.charAt(0))+p.row.substring(1):"";}
 /** Win32's question: CLEAR PRGM first, or key it in at the top. A RAW program imports; CLEAR PRGM does not apply. */
 void confirm(Book book,Program p){
  long h=activity.registerHandle(),lib=handle();
  if(!isRaw(p)&&!isHp75(p)&&!isHp75Raw(p)&&h!=0&&(MainActivity.capabilities(h)&MainActivity.CAP_HP41)!=0){
   String preview=MainActivity.programLibraryPreview(h,lib,p.index);
   AlertDialog.Builder dialog=new AlertDialog.Builder(activity).setTitle(p.title).setMessage(preview.substring(1));
   if(preview.startsWith("1")){
    dialog.setPositiveButton("Load into HP-41",(d,w)->{
     if(h!=activity.registerHandle()||!preview.equals(MainActivity.programLibraryPreview(h,lib,p.index))){
      activity.cardMessage("Calculator memory or modules changed. Review the listing again.");
      return;
     }
     load(p.index,false);
    }).setNegativeButton("Cancel",null);
   }else dialog.setPositiveButton("OK",null);
   confirmDialog=dialog.show();
   return;
  }
  /* A program whose name is already in memory may fit once that one is replaced: asked about first. */
  long handle0=activity.registerHandle();
  boolean named=isRaw(p)&&handle0!=0&&!MainActivity.programLibraryDuplicates(handle0,handle(),p.index).isEmpty();
  if(p.lacking>0&&!named){   /* Refused with the core's reason, before any question; nothing changes */
   confirmDialog=new AlertDialog.Builder(activity).setTitle(p.title).setMessage(p.capacity).setPositiveButton("OK",null).show();
   return;
  }
  if(isHp75Raw(p)){   /* copied in as a file, as Load Program does; CLEAR PRGM does not apply */
   StringBuilder text=new StringBuilder(book.title);
   if(!book.part.isEmpty()||!book.edition.isEmpty())text.append("\n").append(book.part).append(book.part.isEmpty()||book.edition.isEmpty()?"":", ").append(book.edition);
   text.append("\nHP-75 LEX file, ").append(p.bytes).append(" bytes");
   if(!book.credit.isEmpty())text.append("\n").append(book.credit);
   if(!p.note.isEmpty())text.append("\n\n").append(p.note);
   text.append("\n\nThe file goes into the HP-75 as ").append(p.name)
    .append(". A file named ").append(p.name).append(" in the HP-75 is replaced.");
   confirmDialog=new AlertDialog.Builder(activity).setTitle(p.title).setMessage(text)
    .setPositiveButton("Load it",(d,w)->load(p.index,false))
    .setNegativeButton("Cancel",null).show();
   return;
  }
  if(isHp75(p)){   /* typed in as a file; CLEAR PRGM does not apply */
   StringBuilder text=new StringBuilder(book.title);
   if(!book.part.isEmpty()||!book.edition.isEmpty())text.append("\n").append(book.part).append(book.part.isEmpty()||book.edition.isEmpty()?"":", ").append(book.edition);
   if(!p.page.isEmpty())text.append("\nPage ").append(p.page);
   text.append("\nLines: ").append(p.steps);
   if(!book.credit.isEmpty())text.append("\n").append(book.credit);
   if(!p.note.isEmpty())text.append("\n\n").append(p.note);
   text.append("\n\nThe program is typed into the HP-75 as the file ").append(p.name)
    .append(". A file named ").append(p.name).append(" in the HP-75 is replaced.");
   confirmDialog=new AlertDialog.Builder(activity).setTitle(p.title).setMessage(text)
    .setPositiveButton("Type it in",(d,w)->load(p.index,false))
    .setNegativeButton("Cancel",null).show();
   return;
  }
  if("65".equals(activity.toolModel())&&!isRaw(p)){
   confirmDialog=new AlertDialog.Builder(activity).setTitle(p.title)
    .setMessage("Set the HP-65 to RUN. Loading replaces its entire program memory.")
    .setPositiveButton("Replace program",(d,w)->load(p.index,true))
    .setNegativeButton("Cancel",null).show();
   return;
  }
  if(isRaw(p)){
   StringBuilder raw=new StringBuilder(book.title);
   if(!book.part.isEmpty()||!book.edition.isEmpty())raw.append("\n").append(book.part).append(book.part.isEmpty()||book.edition.isEmpty()?"":", ").append(book.edition);
   if(!p.page.isEmpty())raw.append("\nPage ").append(p.page);
   if(!p.remark.isEmpty())raw.append("\nRemark: ").append(p.remark);
   raw.append("\n\n").append(rawLine(p));
   if(p.bytes>0)raw.append(" · Length: ").append(p.bytes).append(" bytes");   /* The RAW program's own unit, as the web details */
   raw.append("\n\nThe program is imported into program memory. Set the SIZE the example sets first if the import reports missing memory.");
   if(!p.capacity.isEmpty())raw.append("\n\n").append(p.capacity);   /* Its example's SIZE, when that would not fit */
   /* The 41 takes two programs of one name but runs only the last: ask, and replace by default. */
   String same=h==0?"":MainActivity.programLibraryDuplicates(h,lib,p.index);
   if(!same.isEmpty()){
    raw.append("\n\n").append(same).append(same.contains(",")?" are":" is").append(" already in program memory. ")
     .append("Replace it with this program, or keep both? The HP-41 runs only one of two programs with the same name.");
    confirmDialog=new AlertDialog.Builder(activity).setTitle(p.title).setMessage(raw)
     .setPositiveButton("Replace",(d,w)->loadDup(p.index,true))
     .setNeutralButton("Keep both",(d,w)->loadDup(p.index,false))
     .setNegativeButton("Cancel",null).show();
    return;
   }
   confirmDialog=new AlertDialog.Builder(activity).setTitle(p.title).setMessage(raw)
    .setPositiveButton("Import",(d,w)->load(p.index,false))
    .setNegativeButton("Cancel",null).show();
   return;
  }
  StringBuilder text=new StringBuilder();
  text.append(book.title);
  if(!book.part.isEmpty()||!book.edition.isEmpty())text.append("\n").append(book.part).append(book.part.isEmpty()||book.edition.isEmpty()?"":", ").append(book.edition);
  if(!p.page.isEmpty())text.append("\nPage ").append(p.page);
  if(!p.remark.isEmpty())text.append("\nRemark: ").append(p.remark);
  if(p.steps>0)text.append("\nSteps: ").append(p.steps);   /* On Android (216), as Win32 and the web */
  if(!book.credit.isEmpty())text.append("\n").append(book.credit);
  if(!p.note.isEmpty())text.append("\n\n").append(p.note);
  text.append("\n\nThe program is keyed in through the calculator's own keyboard and then read back step by step.\n\nClear program memory first?");
  confirmDialog=new AlertDialog.Builder(activity).setTitle(p.title).setMessage(text)
   .setPositiveButton("Clear first",(d,w)->load(p.index,true))
   .setNeutralButton("Add at the top",(d,w)->load(p.index,false))
   .setNegativeButton("Cancel",null).show();
 }
 void load(int index,boolean clear){
  long h=activity.registerHandle(),lib=handle();
  if(h==0||lib==0)return;
  activity.showLoadResult(MainActivity.programLibraryLoad(h,lib,index,clear));
  if(paneList!=null)fillPane();   /* the import may have changed the room: say again what each program lacks */
 }
 void loadDup(int index,boolean replace){
  long h=activity.registerHandle(),lib=handle();
  if(h==0||lib==0)return;
  activity.showLoadResult(MainActivity.programLibraryLoadDup(h,lib,index,replace));
  if(paneList!=null)fillPane();
 }
 @Override public void close(){if(library!=0){MainActivity.programLibraryClose(library);library=0;}tried=false;}
}
