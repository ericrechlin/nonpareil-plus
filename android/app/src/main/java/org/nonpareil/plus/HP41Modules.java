/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.AlertDialog;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.*;
import java.io.File;
import java.util.ArrayList;

/** The HP-41 Modules view (13 on Android), the same
 *  window Win32 has: four port boxes laid out as on the calculator (ports 1
 *  and 2 above 3 and 4, HP-41C Owner's Handbook p. 5a), each with its module
 *  or Empty, HP's bundled modules that port accepts, the third-party module
 *  in the port and the ten third-party modules used most recently,
 * after "Browse Modules…", which opens the HP-41 Modules Browser
 *  (HP41ModuleBrowser), and before "From file…"; Load/Replace, Remove and Move
 *  to port; below them the 82104A Card Reader. From file… takes a .ROM
 *  image too, converted to a module file first (installRom).
 *  Rules and refusals come from native/hp41_ports.c. UI thread only.
 *
 *  Now it is also a side pane tool and a swipe
 *  page (MainActivity.PANE_MODULES), right before Program Memory: the same
 *  content in the pane's width (the four ports in one column) or in a page.
 *  There is one content view; whichever surface asked for it last holds it. */
final class HP41Modules {
 static final String READ_WARNING="Reading a program card replaces the last program if it has no END. Press GTO . . first to keep it.";
 static final String CARD_TEXT="Read card and Write card handle HP-41 RAW program dumps. "+READ_WARNING+" "
  +"Use Card library for HP-67/97 program cards. For WDTA, record one blank track at each prompt.";
 static final String NO_CARD_TEXT="Read card and Write card in the Tools menu need no module. Plug the 82104A Card Reader into port 4 to use its own functions and to load and translate HP-67/97 programs.";
 /* 0.16 (doc/native/hp41-module-memory.md): changes keep Continuous Memory
    except what the module held; the core words what is lost. */
 static final String POWER="The calculator is turned off for the change and on again, as on a real HP-41.";
 static final String NOTHING_LOST="Nothing in memory is lost.";
 /** Every port's drop-down rests on this until a
  *  module is picked, for an occupied port as for an empty one. It used to
  *  show the port's first module, which read as the one plugged in, then
  *  "Choose…", which did nothing when picked; It is
  *  blank, and the open list hides it (Choices), so it cannot be picked. */
 static final String BLANK="";
 /** The choicePaths entry of BLANK: no module picked. (From file… is a null
  *  path, as before.) */
 static final String NONE="";
 /** The first entry of every port's drop-down after the blank one, and its choicePaths entry. */
 static final String BROWSE="Browse Modules\u2026",BROWSE_PATH="\u0001browse";
 /** A port's drop-down: entry 0, the blank one it rests on, is hidden in the open list and cannot be picked. */
 static final class Choices extends ArrayAdapter<String>{
  Choices(android.content.Context context,java.util.List<String> names){super(context,android.R.layout.simple_spinner_dropdown_item,names);}
  /* A Spinner takes one view type only, so the hidden entry's empty view may come back for another entry
     to reuse: any view that is not a TextView is not reused. */
  @Override public boolean areAllItemsEnabled(){return false;}
  @Override public boolean isEnabled(int position){return position!=0;}
  @Override public View getDropDownView(int position,View convert,android.view.ViewGroup parent){
   if(position!=0)return super.getDropDownView(position,convert instanceof TextView?convert:null,parent);
   View hidden=new View(getContext());
   hidden.setLayoutParams(new AbsListView.LayoutParams(AbsListView.LayoutParams.MATCH_PARENT,0));
   return hidden;
  }
 }
 /** The recently used third-party modules, one bundled file name a line,
  *  most recent first (np_module_recents_add). */
 static final String RECENTS="recents";
 android.content.SharedPreferences prefs(){return activity.getSharedPreferences("hp41-modules",0);}
 String recents(){return prefs().getString(RECENTS,"");}
 /** A module file was used (loaded, or picked in the browser): a bundled
  *  third-party one becomes the most recent. */
 void recentUse(String file){prefs().edit().putString(RECENTS,MainActivity.moduleRecentsAdd(recents(),file)).apply();}
 /** Per port: the bundled file picked in the browser and its name, until it is loaded. */
 final String[] pending=new String[4],pendingName=new String[4];
 /** The browser last opened, for tests. */
 HP41ModuleBrowser browser;
 /** What op (0 install path in port, 1 remove port, 2 move port to to) loses,
  *  or null after showing the refusal. */
 String preview(int op,int port,int to,String path){
  String[] r=MainActivity.moduleChangePreview(h(),op,port,to,path);
  if(r==null||r.length!=2){activity.cardMessage("This change cannot be checked. Nothing changed.");return null;}
  if(!r[0].equals("1")){say(r[1]);activity.cardMessage(r[1]);return null;}
  return r[1];
 }
 /** Last confirmation shown, for tests. */
 String lastConfirmation;
 void confirm(String question,String loss,String button,Runnable go,Runnable cancel){
  lastConfirmation=question+"\n\n"+loss+"\n\n"+POWER;
  activity.dialogs.builder().setMessage(lastConfirmation).setPositiveButton(button,(d,w)->go.run())
   .setNegativeButton("Cancel",(d,w)->cancel.run()).setOnCancelListener(d->cancel.run()).show();
 }
 final MainActivity activity;
 AlertDialog dialog;LinearLayout content;TextView status;
 /** The content as last built (null before the first show), and whether it
  *  was laid out for a pane's width. */
 ScrollView view;boolean narrow;
 /** Per port (index 0..3): the choice spinner's paths (NONE = the blank entry, null = From file…). */
 final ArrayList<ArrayList<String>> choicePaths=new ArrayList<>();
 final Spinner[] choices=new Spinner[4];
 final Button[] load=new Button[4],remove=new Button[4],move=new Button[4];
 final TextView[] labels=new TextView[4];
 Button readCard,writeCard,readData,writeData;TextView cardText;
 String[] ports=new String[12];
 /** Port waiting for a module file from the document picker. */
 int pendingPort;
 String pendingModel;
 HP41Modules(MainActivity owner){activity=owner;}
 int dp(float v){return activity.dp(v);}
 long h(){return activity.registerHandle();}
 String modulesDir(){return new File(activity.getFilesDir(),"modules").getPath();}
 boolean present(int port){return ports!=null&&"1".equals(ports[3*(port-1)]);}
 void show(){
  if(dialog!=null&&dialog.isShowing()){refresh();return;}
  dialog=activity.dialogs.builder().setTitle("HP-41 modules").setView(content(false)).setPositiveButton("Close",null).create();
  dialog.setOnDismissListener(d->{if(dialog==d)dialog=null;});
  dialog.show();
  dialog.getWindow().setLayout(ViewGroup.LayoutParams.MATCH_PARENT,ViewGroup.LayoutParams.MATCH_PARENT);
  refresh();
 }
 /** The modules content for the side pane: the four
  *  ports in one column, as the pane's width asks. */
 ScrollView paneContent(){return content(true);}
/** The content view: built for the dialog and a page (ports 1 and 2 above
 *  3 and 4, `pane` false) or for the pane's width (one column), rebuilt when
 *  the layout changes. There is one content view: each request takes it from
 *  wherever it was shown last (the dialog, a page, the pane), so the port
 *  controls always refer to the view in use. */
ScrollView content(boolean pane){
 if(view!=null&&pane==narrow){
  if(view.getParent() instanceof ViewGroup)((ViewGroup)view.getParent()).removeView(view);
  return view;
 }
 if(view!=null&&view.getParent() instanceof ViewGroup)((ViewGroup)view.getParent()).removeView(view);
 narrow=pane;
 content=new LinearLayout(activity);content.setOrientation(LinearLayout.VERTICAL);content.setPadding(dp(12),dp(8),dp(12),dp(8));
  TextView intro=new TextView(activity);intro.setText("Ports as on the top of the HP-41: 1 and 2 above 3 and 4.");intro.setTextColor(activity.getColor(R.color.tool_secondary));intro.setPadding(dp(4),0,0,dp(8));
  content.addView(intro);
  choicePaths.clear();
  for(int row=0;row<(pane?4:2);row++){
   LinearLayout line=new LinearLayout(activity);line.setOrientation(LinearLayout.HORIZONTAL);
   int columns=pane?1:2;
   for(int col=0;col<columns;col++){
    int port=row*columns+col+1;choicePaths.add(new ArrayList<>());
    LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(0,ViewGroup.LayoutParams.WRAP_CONTENT,1);lp.setMargins(dp(4),dp(4),dp(4),dp(4));
    line.addView(portBox(port),lp);
   }
   content.addView(line);
  }
  LinearLayout card=box();
  TextView cardTitle=heading("82104A card reader");card.addView(cardTitle);
  LinearLayout buttons=new LinearLayout(activity);
  readCard=button("Read card…",v->activity.readCard41());writeCard=button("Write card…",v->activity.writeCard41());
  buttons.addView(readCard);buttons.addView(writeCard);card.addView(buttons);
  LinearLayout dataButtons=new LinearLayout(activity);
  readData=button("Insert data track…",v->activity.pickHp41DataTrack());
  writeData=button("Record blank track",v->activity.recordHp41DataTrack());
  dataButtons.addView(readData);dataButtons.addView(writeData);card.addView(dataButtons);
  cardText=new TextView(activity);cardText.setTextSize(13);cardText.setTextColor(activity.getColor(R.color.module_detail));card.addView(cardText);
  LinearLayout.LayoutParams cl=new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,ViewGroup.LayoutParams.WRAP_CONTENT);cl.setMargins(dp(4),dp(8),dp(4),dp(4));
  content.addView(card,cl);
  status=new TextView(activity);status.setText("Changes keep calculator memory, except what a module held; each change says what it loses.");status.setTextColor(activity.getColor(R.color.tool_secondary));status.setPadding(dp(4),dp(8),dp(4),0);
  content.addView(status);
  view=new ScrollView(activity);view.setBackgroundColor(activity.getColor(R.color.tool_surface));view.addView(content);
  refresh();
  return view;
 }
 LinearLayout box(){
  LinearLayout b=new LinearLayout(activity);b.setOrientation(LinearLayout.VERTICAL);b.setPadding(dp(10),dp(8),dp(10),dp(8));
  GradientDrawable frame=new GradientDrawable();frame.setColor(activity.getColor(R.color.module_card));frame.setStroke(Math.max(1,dp(1)),activity.getColor(R.color.tool_rule));frame.setCornerRadius(dp(6));b.setBackground(frame);
  return b;
 }
 TextView heading(String text){TextView t=new TextView(activity);t.setText(text);t.setTypeface(Typeface.DEFAULT_BOLD);t.setTextColor(activity.getColor(R.color.module_heading));t.setTextSize(15);return t;}
 Button button(String text,View.OnClickListener click){Button b=new Button(activity);b.setText(text);b.setAllCaps(false);b.setTextSize(13);b.setOnClickListener(click);return b;}
 View portBox(int port){
  int i=port-1;LinearLayout b=box();
  b.addView(heading("Port "+port));
  labels[i]=new TextView(activity);labels[i].setMaxLines(2);labels[i].setMinLines(2);labels[i].setTextColor(activity.getColor(R.color.tool_text));labels[i].setPadding(0,dp(2),0,dp(4));
  b.addView(labels[i]);
  choices[i]=new Spinner(activity);choices[i].setContentDescription("Module for port "+port);b.addView(choices[i]);
  choices[i].setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
   public void onItemSelected(AdapterView<?> parent,View v,int position,long id){
    ArrayList<String> paths=choicePaths.get(i);
    if(position<paths.size()&&BROWSE_PATH.equals(paths.get(position))){choices[i].setSelection(0);openBrowser(port);}
   }
   public void onNothingSelected(AdapterView<?> parent){}
  });
  load[i]=button("Load",v->load(port));b.addView(load[i]);
  remove[i]=button("Remove",v->remove(port));b.addView(remove[i]);
  move[i]=button("Move to…",v->chooseTarget(port));b.addView(move[i]);
  return b;
 }
 void refresh(){
  if(view==null||h()==0)return;
  String[] now=MainActivity.modulePorts(h());if(now==null||now.length!=12)return;ports=now;
  boolean card=false;
  for(int port=1;port<=4;port++){
   int i=port-1;boolean here=present(port);
   labels[i].setText(ports[3*i+2]);labels[i].setTextColor(here?activity.getColor(R.color.tool_text):0xff9e9e9e);
   card|=here&&"82104A".equals(ports[3*i+1]);
   String[] pairs=MainActivity.moduleChoices(h(),port,modulesDir(),recents());
   ArrayList<String> names=new ArrayList<>();ArrayList<String> paths=choicePaths.get(i);paths.clear();
   /* The blank entry first and selected, so the spinner
      is blank until a module is picked; then Browse Modules… and the
      port's modules (HP's, the third-party one in the
      port, the recent ones, and one just picked in the browser), then From
      file…. */
   names.add(BLANK);paths.add(NONE);
   names.add(BROWSE);paths.add(BROWSE_PATH);
   if(pairs!=null)for(int k=0;k+1<pairs.length;k+=2){names.add(pairs[k]);paths.add(pairs[k+1]);}
   int picked=0;
   if(pending[i]!=null){
    String path=new File(modulesDir(),pending[i]).getPath();
    picked=paths.indexOf(path);
    if(picked<0){names.add(pendingName[i]);paths.add(path);picked=paths.size()-1;}
   }
   names.add("From file…");paths.add(null);
   choices[i].setAdapter(new Choices(activity,names));
   choices[i].setSelection(picked);
   load[i].setText(here?"Replace":"Load");remove[i].setEnabled(here);move[i].setEnabled(here);
  }
  readCard.setVisibility(card?View.VISIBLE:View.GONE);writeCard.setVisibility(card?View.VISIBLE:View.GONE);
  readData.setVisibility(card?View.VISIBLE:View.GONE);writeData.setVisibility(card?View.VISIBLE:View.GONE);
  cardText.setText(card?CARD_TEXT:NO_CARD_TEXT);
 }
 void say(String text){if(status!=null)status.setText(text);}
 /** Selected bundled module of a port, NONE while the drop-down rests on
  *  its blank entry, or null for From file…. */
 String chosen(int port){int i=port-1,at=choices[i].getSelectedItemPosition();ArrayList<String> paths=choicePaths.get(i);return at<=0||at>=paths.size()||BROWSE_PATH.equals(paths.get(at))?NONE:paths.get(at);}
 /** "Browse Modules…": the HP-41 Modules Browser for port. */
 void openBrowser(int port){browser=new HP41ModuleBrowser(this,port);browser.show();}
 /** The browser's Select: file (bundled) is picked in port's drop-down and is the most recent. */
 void picked(int port,String file,String name){
  recentUse(file);pending[port-1]=file;pendingName[port-1]=name;
  refresh();
  say(name+" is picked for port "+port+": Load plugs it in.");
 }
 void load(int port){
  String path=chosen(port);
  if(path==null){pendingModel=activity.currentModel();pendingPort=port;activity.pickModuleFile();return;}
  /* Nothing is picked yet: say so, change nothing. */
  if(path.equals(NONE)){say("Choose a module for port "+port+" first.");return;}
  install(port,path,false);
 }
 /** Shared by the drop-down and From file…: confirm a replace, then install.
  *  A picked file (owned) is kept only when it is installed: the module
  *  configuration refers to it for later rebuilds. */
 void install(int port,String path,boolean owned){
  Runnable discard=()->{if(owned)new File(path).delete();};
  String label=MainActivity.moduleLabel(path);
  if(label==null){discard.run();activity.cardMessage("This file is not an HP-41 module (MOD1 or MOD2).");return;}
  Runnable go=()->{
   String why=MainActivity.moduleInstall(h(),path,port);
   if(why!=null){discard.run();say(why);activity.cardMessage(why);return;}
   say(label+" is in port "+port+".");
   recentUse(new File(path).getName());pending[port-1]=null;
   changed();
  };
  String loss=preview(0,port,0,path);
  if(loss==null){discard.run();return;}
  /* A load into an empty port asks only when something would be lost. */
  if(present(port))confirm("Replace the module in port "+port+" with "+label+"?",loss,"Replace",go,discard);
  else if(!loss.equals(NOTHING_LOST))confirm("Plug "+label+" into port "+port+"?",loss,"Plug in",go,discard);
  else go.run();
 }
 /** A .ROM image picked with From file… (copied to rom, named name
  *  by the picker) is converted into ConvertedROMs in the app's files folder
  *  (native/hp41_rom.h) and that module file is installed. When the image
  *  does not say whether its pages are separate pages or banks, the user is
  *  asked and it is converted again with the answer (hint 1 or 2). The copy
  *  is deleted once it is converted or refused. */
 String lastRomQuestion;
 void installRom(int port,String rom,String name,int hint){
  String[] r=MainActivity.romConvert(rom,name,new File(activity.getFilesDir(),"ConvertedROMs").getPath(),hint);
  Runnable discard=()->new File(rom).delete();
  if(r!=null&&r.length==4&&r[0].equals("2")){
   lastRomQuestion=r[1];
   activity.dialogs.builder().setTitle("Load ROM image").setMessage(r[1])
    .setPositiveButton(r[2],(d,w)->installRom(port,rom,name,1)).setNegativeButton(r[3],(d,w)->installRom(port,rom,name,2))
    .setNeutralButton("Cancel",(d,w)->discard.run()).setOnCancelListener(d->discard.run()).show();
   return;
  }
  discard.run();
  if(r==null||r.length<2||!r[0].equals("1")){
   String why=r!=null&&r.length>=2?r[1]:"The ROM image could not be converted. Nothing changed.";
   say(why);activity.cardMessage(why);return;
  }
  install(port,r[1],false);
 }
 void remove(int port){
  String loss=preview(1,port,0,null);if(loss==null)return;
  confirm("Remove the module in port "+port+"?",loss,"Remove",()->{
   String why=MainActivity.moduleRemoveChecked(h(),port); /* 82106A: highest port first */
   if(why!=null){say(why);activity.cardMessage(why);return;}
   say("Port "+port+" is empty.");changed();
  },()->{});
 }
 /** "Port 3: Empty", "Port 1: ANYA" (labels as moduleNames shows them). */
 String portLine(int port){return "Port "+port+": "+ports[3*(port-1)+2];}
 void chooseTarget(int port){
  ArrayList<String> items=new ArrayList<>();int[] to=new int[3];int n=0;
  for(int q=1;q<=4;q++)if(q!=port){items.add(portLine(q));to[n++]=q;}
  activity.dialogs.builder().setTitle("Move port "+port+" to").setItems(items.toArray(new String[0]),(d,w)->move(port,to[w]))
   .setNegativeButton("Cancel",null).show();
 }
 void move(int port,int to){
  String loss=preview(2,port,to,null);if(loss==null)return;
  confirm("Move the module in port "+port+" to port "+to+(present(to)?" (the two modules swap ports)":"")+"?",loss,"Move",()->{
    String why=MainActivity.moduleMoveTo(h(),port,to);
    if(why!=null){say(why);activity.cardMessage(why);return;}
    say("Moved from port "+port+" to port "+to+".");changed();
   },()->{});
 }
 void changed(){activity.modulesChanged();refresh();}
}
