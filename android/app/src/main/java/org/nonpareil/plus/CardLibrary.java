/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.AlertDialog;
import android.content.Context;
import android.view.ContextThemeWrapper;
import android.content.SharedPreferences;
import android.graphics.*;
import android.view.View;
import android.widget.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.concurrent.Executor;
import java.util.concurrent.Executors;

/** Activity-owned catalog handles: a read-only browser of the packaged pacs and the captured cards. */
final class CardLibrary implements AutoCloseable {
 private static final Executor CARD_CHECKS=Executors.newSingleThreadExecutor();
 private long detailsGeneration;
 final MainActivity activity;
 final SharedPreferences prefs;
 final ArrayList<Collection> collections=new ArrayList<>();
 final ArrayList<Entry> entries=new ArrayList<>();
 static final class Collection {long handle; File directory; String id; boolean bundled;}
 /** An application pac: every side with that pac id, across collections (one
  *  pac can be split over several collections, e.g. HP-65 EE Pac 1). */
 static final class Pac {
  String id,name,model;
  boolean showModel;
  final ArrayList<Entry> cards=new ArrayList<>();
  public String toString(){return name;}
  String subtitle(){
   String prefix=showModel?(model.equals("65")?"HP-65":"HP-67 / HP-97")+" · ":"";
   return prefix+cards.size()+(cards.size()==1?" card side":" card sides");
  }
 }
 static final class Entry {
  Collection collection; int index; String[] fields;
  /** What every frontend calls this side: its printed
   *  name, "BD1-04A" or "BD1-04A-2" (np_card_display_name). The identity
   *  (id(), saved choices) stays the card id in fields[1]. */
  String name;
  String id(){return collection.id+"/"+fields[0]+"/"+fields[1];}
  public String toString(){return name+" — "+fields[2];}
 }
 CardLibrary(MainActivity a){activity=a;prefs=a.getSharedPreferences("card-library",0);}
 /** What the last read() left out, for the user, or empty: the calculators open without it. */
 String unreadable="";
 void read() throws IOException {
  close();
  try{readCollections();}finally{fillPane();}
 }
 private void readCollections() throws IOException {
  unreadable="";File root=new File(activity.getFilesDir(),"pacs");File[] dirs=root.listFiles();
  if(dirs==null)return;Arrays.sort(dirs);
  String[] packaged=activity.getAssets().list("cards");
  Set<String> bundled=packaged==null?Collections.emptySet():new HashSet<>(Arrays.asList(packaged));
  for(File dir:dirs){
   String name=dir.getName();
   File manifest=new File(dir,"manifest.xml");if(!manifest.isFile())manifest=new File(dir,"labels.xml");
   if(!manifest.isFile())continue;
   Collection c=new Collection();c.directory=dir;
   c.id=name;c.bundled=bundled.contains(name);
   c.handle=MainActivity.libraryOpen(manifest.getPath());
   if(c.handle==0&&c.bundled&&manifest.getName().equals("manifest.xml")){   // the app has it: whole again
    activity.copyAssets("cards/"+name+"/manifest.xml",manifest);
    c.handle=MainActivity.libraryOpen(manifest.getPath());
   }
   if(c.handle==0){unreadable+="\nThe cards of "+name;continue;}
   collections.add(c);byte[][] data=MainActivity.libraryEntries(c.handle);
   // Apply saved label overrides by identity so a package update can add cards.
   File saved=new File(dir,"labels.xml");
   if(!manifest.equals(saved)&&saved.isFile()){
    long old=MainActivity.libraryOpen(saved.getPath());
    if(old==0)unreadable+="\nThe saved labels of "+name;
    else try{
     byte[][] oldEntries=MainActivity.libraryEntries(old);HashMap<String,byte[][]> overrides=new HashMap<>();
     for(int i=0;i<oldEntries.length/10;i++)overrides.put(new String(oldEntries[i*10],StandardCharsets.UTF_8)+"/"+new String(oldEntries[i*10+1],StandardCharsets.UTF_8),Arrays.copyOfRange(oldEntries,i*10+5,i*10+10));
     for(int i=0;i<data.length/10;i++){
      byte[][] labels=overrides.get(new String(data[i*10],StandardCharsets.UTF_8)+"/"+new String(data[i*10+1],StandardCharsets.UTF_8));
      if(labels!=null&&MainActivity.libraryLabels(c.handle,i,labels))System.arraycopy(labels,0,data,i*10+5,5);
     }
    }finally{MainActivity.libraryClose(old);}
   }
   String[] names=MainActivity.libraryNames(c.handle);
   for(int i=0;i<data.length/10;i++){Entry entry=new Entry();entry.collection=c;entry.index=i;entry.fields=new String[10];
    for(int k=0;k<10;k++)entry.fields[k]=new String(data[i*10+k],StandardCharsets.UTF_8);
    entry.name=names!=null&&i<names.length?names[i]:entry.fields[1];entries.add(entry);
   }
  }
 }
 /** Pacs in name order; with a model, only pacs whose cards that model reads. */
 ArrayList<Pac> pacs(String model){
  LinkedHashMap<String,Pac> byId=new LinkedHashMap<>();
  for(Entry e:entries){
   if(model!=null&&!compatible(e,model)&&!translationCandidate(e,model)&&!model.startsWith("41"))continue;
   String key=e.fields[3]+"/"+e.fields[0];Pac pac=byId.get(key);
   if(pac==null){
    String name=MainActivity.libraryPacLabel(e.collection.handle,e.index,model);
    if(name==null)continue;
    pac=new Pac();pac.id=e.fields[0];pac.model=e.fields[3];pac.name=name;pac.showModel=model==null;byId.put(key,pac);
   }
   pac.cards.add(e);
  }
  ArrayList<Pac> list=new ArrayList<>(byId.values());
  list.sort((a,b)->a.name.compareToIgnoreCase(b.name));
  for(Pac pac:list)pac.cards.sort((a,b)->naturalCompare(a.name,b.name));
  return list;
 }
 /** Natural order (130), as np_natural_compare in native/card_library.c: digit runs by value. */
 static int naturalCompare(String a,String b){
  int i=0,j=0;
  while(i<a.length()&&j<b.length()){
   char x=a.charAt(i),y=b.charAt(j);
   if(x>='0'&&x<='9'&&y>='0'&&y<='9'){
    int i2=i,j2=j;
    while(i2<a.length()&&a.charAt(i2)>='0'&&a.charAt(i2)<='9')i2++;
    while(j2<b.length()&&b.charAt(j2)>='0'&&b.charAt(j2)<='9')j2++;
    String da=a.substring(i,i2).replaceFirst("^0+(?=\\d)",""),db=b.substring(j,j2).replaceFirst("^0+(?=\\d)","");
    if(da.length()!=db.length())return da.length()<db.length()?-1:1;
    int c=da.compareTo(db);
    if(c!=0)return c<0?-1:1;
    i=i2;j=j2;
    continue;
   }
   if(x!=y)return x<y?-1:1;
   i++;j++;
  }
  if(i<a.length()||j<b.length())return i<a.length()?1:-1;
  return 0;
 }
static boolean compatible(Entry e,String model){return e.fields[3].equals("65")?model.equals("65"):model.equals("67")||model.equals("97");}
 static boolean translationCandidate(Entry e,String model){
  return e.fields[3].equals("65")&&(model.equals("67")||model.equals("97")||model.startsWith("41"));
 }
/** The pac list's rows, shared by the dialog and the side pane. */
ArrayAdapter<Pac> pacAdapter(Context context, ArrayList<Pac> list){
 return new ArrayAdapter<Pac>(context,android.R.layout.simple_list_item_2,android.R.id.text1,list){
  @Override public android.view.View getView(int position,android.view.View convert,android.view.ViewGroup parent){
   android.view.View row=super.getView(position,convert,parent);Pac pac=getItem(position);
   ((TextView)row.findViewById(android.R.id.text1)).setText(pac.name);
   ((TextView)row.findViewById(android.R.id.text2)).setText(pac.subtitle());
   return row;
  }
 };
}
/** A pac's card sides, shared by the dialog and the side pane. */
ArrayAdapter<Entry> cardAdapter(Context context, Pac pac){
 return new ArrayAdapter<Entry>(context,android.R.layout.simple_list_item_2,android.R.id.text1,pac.cards){
  @Override public android.view.View getView(int position,android.view.View convert,android.view.ViewGroup parent){
   android.view.View row=super.getView(position,convert,parent);Entry e=getItem(position);
   ((TextView)row.findViewById(android.R.id.text1)).setText(e.toString()+(pac.showModel?" (HP-"+e.fields[3]+")":""));
   StringBuilder keys=new StringBuilder();for(int k=5;k<10;k++)if(!e.fields[k].isEmpty())keys.append(keys.length()==0?"":"  ·  ").append((char)('A'+k-5)).append(": ").append(e.fields[k].replace('\n',' '));
   ((TextView)row.findViewById(android.R.id.text2)).setText(keys.length()==0?"No key labels transcribed":keys);
   return row;
  }
 };
}
/** Choose an application pac, then one of its cards. Filtered to
 *  the current calculator by default, like the Win32 library. */
AlertDialog pacDialog;boolean allModels;
void showPacs(){
 try{read();}catch(IOException e){activity.cardMessage(e.toString());return;}
 String model=activity.currentModel();
 boolean filtered=!allModels&&(model.equals("65")||model.equals("67")||model.equals("97")||model.startsWith("41"));
 ArrayList<Pac> list=pacs(filtered?model:null);
 LinearLayout column=new LinearLayout(activity);column.setOrientation(LinearLayout.VERTICAL);
 CheckBox all=new CheckBox(activity);all.setText("Show pacs for all card calculators");all.setChecked(!filtered);
 int pad=(int)(16*activity.getResources().getDisplayMetrics().density);all.setPadding(all.getPaddingLeft(),pad/2,pad,pad/2);
 column.addView(all);
 ListView view=new ListView(activity);
 view.setAdapter(pacAdapter(view.getContext(),list));
 column.addView(view,new LinearLayout.LayoutParams(-1,0,1));
 int sides=0;for(Pac pac:list)sides+=pac.cards.size();
 String modelPrefix=filtered?"HP-"+model.toUpperCase(Locale.ROOT)+" · ":"";
 pacDialog=activity.dialogs.builder().setTitle("Card library · "+modelPrefix+list.size()+" pacs, "+sides+" sides").setView(column)
  .setPositiveButton("Close",null).setNeutralButton("Capture returned card",(d,w)->capture()).create();
 view.setOnItemClickListener((p,v,index,id)->{pacDialog.dismiss();showPac(list.get(index));});
 all.setOnCheckedChangeListener((b,on)->{allModels=on;pacDialog.dismiss();showPacs();});
 pacDialog.show();
 pacDialog.getWindow().setLayout(android.view.ViewGroup.LayoutParams.MATCH_PARENT,android.view.ViewGroup.LayoutParams.MATCH_PARENT);
}
AlertDialog cardDialog;
void showPac(Pac pac){
 ListView view=new ListView(activity);
 view.setAdapter(cardAdapter(view.getContext(),pac));
 cardDialog=activity.dialogs.builder().setTitle(pac.name).setView(view)
  .setPositiveButton("Close",null).setNegativeButton("Back to pacs",(d,w)->showPacs()).create();
 AlertDialog list=cardDialog;
 view.setOnItemClickListener((p,v,index,id)->details(pac.cards.get(index),list::dismiss));
 cardDialog.show();
 cardDialog.getWindow().setLayout(android.view.ViewGroup.LayoutParams.MATCH_PARENT,android.view.ViewGroup.LayoutParams.MATCH_PARENT);
}
/** The Card Library as the side pane's content —
 *  the pac list for this calculator (or, with the box ticked, for every
 *  card calculator), then a pac's card sides; a side opens the shared card
 *  dialog. One pane level at a time: "All pacs" returns from a pac's sides to
 *  the pac list. Capture returned card is under the list, as in the dialog. */
private LinearLayout paneColumn;private ListView paneList;private CheckBox paneAll;private Button paneBack;private Pac panePac;
View paneContent(){
 if(pacDialog!=null)pacDialog.dismiss();
 if(cardDialog!=null)cardDialog.dismiss();
 // Match the side pane's dark surface even when the activity uses a light theme.
 Context theme=new ContextThemeWrapper(activity,android.R.style.Theme_Material);
 paneColumn=new LinearLayout(theme);paneColumn.setOrientation(LinearLayout.VERTICAL);
 paneAll=new CheckBox(theme);paneAll.setText("Show pacs for all card calculators");paneAll.setChecked(allModels);
 int pad=(int)(16*activity.getResources().getDisplayMetrics().density);paneAll.setPadding(paneAll.getPaddingLeft(),pad/2,pad,pad/2);
 paneBack=new Button(theme,null,android.R.attr.borderlessButtonStyle);
 paneBack.setText("‹ All pacs");paneBack.setAllCaps(false);paneBack.setTextSize(13);paneBack.setVisibility(View.GONE);
 paneBack.setOnClickListener(v->{panePac=null;fillPane();});
 paneList=new ListView(theme);
 Button capture=new Button(theme,null,android.R.attr.borderlessButtonStyle);
 capture.setText("Capture returned card");capture.setAllCaps(false);capture.setOnClickListener(v->capture());
 paneColumn.addView(paneAll);paneColumn.addView(paneBack);paneColumn.addView(paneList,new LinearLayout.LayoutParams(-1,0,1));paneColumn.addView(capture);
 paneAll.setOnCheckedChangeListener((b,on)->{allModels=on;panePac=null;fillPane();});
 panePac=null;
 try{read();}catch(IOException e){activity.cardMessage(e.toString());}
 return paneColumn;
}
private void fillPane(){
 if(paneList==null)return;
 if(panePac==null){
  paneBack.setVisibility(View.GONE);
  String model=activity.currentModel();
  boolean filtered=!allModels&&(model.equals("65")||model.equals("67")||model.equals("97")||model.startsWith("41"));
  ArrayList<Pac> list=pacs(filtered?model:null);
  paneList.setAdapter(pacAdapter(paneList.getContext(),list));
  paneList.setOnItemClickListener((p,v,index,id)->{panePac=list.get(index);fillPane();});
 }else{
  paneBack.setVisibility(View.VISIBLE);
  final Pac pac=panePac;
  paneList.setAdapter(cardAdapter(paneList.getContext(),pac));
  paneList.setOnItemClickListener((p,v,index,id)->details(pac.cards.get(index),()->{}));
 }
}
 void modulesChanged(){panePac=null;fillPane();}
 /** The card itself (as Windows' Card Library shows it), its provenance, Show and Load card. */
 CardPreview preview;
 private boolean currentDetails(Entry e,long handle,String model,long generation){
  return generation==detailsGeneration&&handle==activity.registerHandle()&&model.equals(activity.currentModel())
    &&collections.contains(e.collection);
 }
 private final class Hp41Details implements Runnable {
  final AlertDialog card;
  final TextView about;
  final Entry entry;
  final long handle,generation;
  final String model,action;
  final boolean hp65;
  final Runnable finishList;
  String reader,proof;
  long environment;

  Hp41Details(AlertDialog card,TextView about,Entry entry,long generation,Runnable finishList){
   this.card=card;this.about=about;this.entry=entry;this.generation=generation;
   this.finishList=finishList;
   handle=activity.registerHandle();model=activity.currentModel();
   hp65=entry.fields[3].equals("65");
   action=MainActivity.libraryIsProgram(entry.collection.handle,entry.index)?"Translate card":"Load card";
  }
  boolean current(){return activity.dialogs.current(card)&&currentDetails(entry,handle,model,generation);}
  String offer(){
   return MainActivity.libraryHp41Offer(handle,entry.collection.handle,entry.index,entry.collection.bundled,proof);
  }
  @Override public void run(){
   if(!card.isShowing()||!current())return;
   long now=MainActivity.libraryHp41Environment(handle);
   String installed=MainActivity.libraryHp41Reader(handle);
   if(!installed.equals(reader)){
    reader=installed;proof=null;
    if(hp65&&!entry.collection.bundled&&!installed.isEmpty()){
     long job=MainActivity.libraryStartHp41(handle,entry.collection.handle,entry.index);
     CARD_CHECKS.execute(()->{
      String result=MainActivity.libraryFinishHp41(job);
      activity.runOnUiThread(()->{
       if(!card.isShowing()||!current()||!installed.equals(reader)||
           !installed.equals(MainActivity.libraryHp41Reader(handle)))return;
       proof=result;
       refresh(offer());
      });
     });
    }
    refreshOffer();
   }else if(environment!=now)refreshOffer();
   environment=now;
   about.postDelayed(this,500);
  }
  void refreshOffer(){
   if(hp65&&!entry.collection.bundled&&!reader.isEmpty()&&proof==null){
    Button button=card.getButton(AlertDialog.BUTTON_POSITIVE);
    button.setText("Validating...");
    button.setEnabled(false);
    about.setText(entry.fields[4]);
   }else refresh(offer());
  }
  void refresh(String result){
   int split=result.indexOf('\n');
   char status=result.charAt(0);
   String ticket=result.substring(1,split),detail=result.substring(split+1);
   Button button=card.getButton(AlertDialog.BUTTON_POSITIVE);
   button.setText(status=='I'?"Incompatible":action);
   button.setEnabled(status=='R');
   about.setText(status=='R'?entry.fields[4]:detail+"\n\n"+entry.fields[4]);
   button.setOnClickListener(view->{
    if(!current()){card.dismiss();return;}
    if(!result.equals(offer())){refreshOffer();return;}
    card.dismiss();
    finishList.run();
    activity.dialogs.builder().setTitle(action.equals("Translate card")?"Translate "+entry.name:"Load "+entry.name)
     .setMessage(detail).setNegativeButton("Cancel",null).setPositiveButton(action,(confirm,which)->{
      if(!current()||!result.equals(offer())){
       activity.cardMessage("The card, reader or calculator memory changed. Preview the card again.");
       return;
      }
      if(hp65){
       if(MainActivity.libraryHp41Load(handle,entry.collection.handle,entry.index,entry.collection.bundled,proof,ticket)){
        clearActive(model);
        activity.cardChanged();
       }
       activity.cardMessage(MainActivity.libraryMessage());
      }else load(entry,model);
     }).show();
   });
  }
 }
 void details(Entry e,Runnable finishList){
  if(!collections.contains(e.collection))return;
  long generation=++detailsGeneration;
  LinearLayout column=new LinearLayout(activity);column.setOrientation(LinearLayout.VERTICAL);
  int pad=(int)(20*activity.getResources().getDisplayMetrics().density);column.setPadding(pad,pad/2,pad,0);
  preview=new CardPreview(activity,e);column.addView(preview,new LinearLayout.LayoutParams(-1,-2));
  TextView about=new TextView(activity);about.setPadding(0,pad/2,0,0);column.addView(about);
  ScrollView scroll=new ScrollView(activity);scroll.addView(column);
  AlertDialog.Builder dialog=activity.dialogs.builder().setTitle(e.name+" — "+e.fields[2]).setView(scroll).setNegativeButton("Close",null);
  String model=activity.currentModel();
  if(model.startsWith("41")){
   AlertDialog card=dialog.setPositiveButton(MainActivity.libraryIsProgram(e.collection.handle,e.index)?
       "Translate card":"Load card",null).create();
   card.show();
   Hp41Details details=new Hp41Details(card,about,e,generation,finishList);
   card.setOnDismissListener(closed->about.removeCallbacks(details));
   details.run();
   return;
  }
  if(translationCandidate(e,model)){
   long h=activity.registerHandle();
   String result=MainActivity.libraryTranslation(h,e.collection.handle,e.index,e.collection.bundled);
   int split=result.indexOf('\n');
   String ticket=result.substring(0,split),detail=result.substring(split+1);
   about.setText(ticket.isEmpty()?detail+"\n\n"+e.fields[4]:e.fields[4]);
   AlertDialog card=dialog.setPositiveButton(ticket.isEmpty()?"Incompatible":"Translate card",(d,w)->{
    finishList.run();
    activity.dialogs.builder().setTitle("Translate "+e.name).setMessage(detail)
     .setNegativeButton("Cancel",null).setPositiveButton("Translate card",(confirm,button)->{
      if(h!=activity.registerHandle()||!model.equals(activity.currentModel())||!collections.contains(e.collection)){
       activity.cardMessage("The selected calculator or card changed. Preview the translation again.");return;
      }
      if(activity.loadTranslatedLibraryCard(e.collection.handle,e.index,e.collection.bundled,ticket))
       clearActive(model);
     }).show();
   }).setNeutralButton("Show", (d,w)->{
    finishList.run();
    activity.showLibraryCard(e.collection.handle,e.index,model);
   }).create();
   card.show();
   card.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(!ticket.isEmpty());
   return;
  }
  if(!compatible(e,model)){
   about.setText("This card is incompatible with the current calculator.\n\n"+e.fields[4]);
   AlertDialog unavailable=dialog.setPositiveButton("Incompatible",null).create();
   unavailable.show();
   unavailable.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(false);
   return;
  }
  about.setText(e.fields[4]);
  dialog.setPositiveButton("Load card",(d,w)->{
    if(!collections.contains(e.collection))return;
    String path=MainActivity.libraryDataPath(e.collection.handle,e.index);
    activity.confirmCard(path,()->{
     if(!collections.contains(e.collection))return;
     finishList.run();load(e,model);
    });
   })
   .setNeutralButton("Show",(d,w)->{finishList.run();activity.showLibraryCard(e.collection.handle,e.index,model);})
   .show();
 }
 /** Starts with the drawing when available. A tap switches to the title and labels. */
 static final class CardPreview extends View {
  final Entry entry;final CardArt art;final CardBand band=new CardBand();boolean text;
  static final double ASPECT=6.45;   /* NP_CARD_VECTOR_ASPECT: 71 x 11 mm */
  CardPreview(MainActivity activity,Entry e){
   super(activity);entry=e;band.hp65="65".equals(e.fields[3]);
   art=CardArt.load("library",MainActivity.libraryDataPath(e.collection.handle,e.index));
   if(art!=null){setClickable(true);setOnClickListener(v->{text=!text;invalidate();});}
   setContentDescription(e.name+" — "+e.fields[2]);
  }
  @Override protected void onMeasure(int w,int h){int width=MeasureSpec.getSize(w);setMeasuredDimension(width,(int)Math.round(width/ASPECT));}
  @Override protected void onDetachedFromWindow(){super.onDetachedFromWindow();if(art!=null)art.close();}
  @Override protected void onDraw(Canvas canvas){
   int w=getWidth(),h=getHeight();if(w<8||h<2)return;
   if(!text&&art!=null){Bitmap picture=art.whole(w,h,0);if(picture!=null){canvas.drawBitmap(picture,0,0,null);return;}}
   int pad=Math.max(2,h/12),top=pad+Math.round(h*.3f)+h/10,cell=(w-2*pad)/5;
   int[] geometry=new int[28];
   int[][] boxes=new int[7][];boxes[0]=new int[]{0,0,w,h};int corner=Math.round(w*.061f);   /* past the cut upper-left corner (CardBand) */
   boxes[1]=new int[]{corner,pad,w-corner-pad,Math.round(h*.3f)};
   for(int i=0;i<5;i++)boxes[i+2]=new int[]{pad+i*cell,top,cell-pad/2,h-top-pad};
   for(int i=0;i<7;i++)System.arraycopy(boxes[i],0,geometry,i*4,4);
   band.draw(canvas,new RectF(0,0,w,h),w,h,geometry,presentation(entry));
  }
 }
 void clearActive(String model){prefs.edit().remove("active/"+model).commit();activity.refreshCardLabels();}
 void load(Entry e,String model){
  if(activity.loadLibraryCard(e.collection.handle,e.index,model)){
   prefs.edit().putString("active/"+model,e.id()).commit();activity.cardText=false;activity.refreshCardLabels();
  }else clearActive(model);
 }
 Entry match(String[] slot){
  if(slot[8].isEmpty())return null;
  for(Entry e:entries)if(e.fields[0].equals(slot[7]) && e.fields[1].equals(slot[8])) {
   String path=MainActivity.libraryDataPath(e.collection.handle,e.index);
   if(path!=null && new File(path).getName().equals(slot[9]))return e;
  }
  return null;
 }
 Entry activeEntry(String model){String id=prefs.getString("active/"+model,"");
  for(Entry e:entries)if(e.id().equals(id))return e;return null;}
 /** {title, name (the band heading), A-E labels}. */
 static String[] presentation(Entry e){return e==null?null:new String[]{e.fields[2],e.name,e.fields[5],e.fields[6],e.fields[7],e.fields[8],e.fields[9]};}
 String[] activePresentation(String model){return presentation(activeEntry(model));}
 String[] active(String model){String id=prefs.getString("active/"+model,"");
  for(Entry e:entries)if(e.id().equals(id))return Arrays.copyOfRange(e.fields,5,10);return null;}
 void capture(){activity.captureLibraryCard();}
 public void close(){
  // A row and its click listener both hold entries with native library handles.
  panePac=null;
  if(paneList!=null){paneList.setOnItemClickListener(null);paneList.setAdapter(null);}
  for(Collection c:collections){MainActivity.libraryClose(c.handle);c.handle=0;}
  collections.clear();entries.clear();
 }
}
