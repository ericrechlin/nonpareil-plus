/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.AlertDialog;
import android.graphics.Typeface;
import android.os.Bundle;
import android.text.InputType;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.Spinner;
import android.widget.TextView;
import java.util.ArrayList;
import java.nio.charset.StandardCharsets;
import java.util.Locale;
import java.util.UUID;
import java.util.regex.Pattern;

/** Android controls for the shared native Program Memory edit session. The
 * same view can be hosted in the dialog or in the tablet side pane. */
final class ProgramMemory {
 private static final Pattern PADDED_DIGIT=Pattern.compile("(^| )0([0-9])(?= |$)");

 static final class Step {
  int number;
  final ArrayList<String> codes=new ArrayList<>();
  String mnemonic="";
  boolean user;
  String codesText(){StringBuilder b=new StringBuilder();for(String c:codes){if(b.length()>0)b.append(' ');b.append(c);}return b.toString();}
  String inputText(){return codesText()+(user?" u":"");}
  String instructionKey(){return PADDED_DIGIT.matcher(inputText()).replaceAll("$1$2").toLowerCase(Locale.ROOT);}

 }
 final MainActivity activity;
 private AlertDialog dialog, textDialog;
 private EditText listingInput;
 private String initialListing,restoredListing;
 private android.widget.PopupWindow codePopup;
 private LinearLayout content;
 private final ArrayList<Step> steps=new ArrayList<>();
 private ListView list;
 private LinearLayout heading;
 private TextView status;
 private Button changeButton,removeButton;
 private Spinner programs;
 private ArrayAdapter<String> catalogChoices;
 private String shownDraft="";
 private Spinner mnemonicPicker;
 private ArrayAdapter<String> instructionLabels;
 private String pickerShift="";
 private final ArrayList<Step> instructions=new ArrayList<>();
 private int displayedProgram=-1;
 private int programsRead;
 private boolean changedUnderDraft;
 private boolean edited;
 private Bundle pendingDraft;
 // Capture edited LP steps while their model is still active. A board key
 // can change models before Java next runs, invalidating the native editor.
 private String lpListing;
 private String original;
 private long session;
 private boolean ready;
 private Button undoButton,redoButton,insertButton,applyButton,newButton;
 private int lastTap=-1;
 private long lastTapTime;
 /** Last message, for tests. */
 String lastMessage="";

 ProgramMemory(MainActivity owner){activity=owner;}

 private boolean unapplied(){return ready&&"yes".equals(command("unapplied",0,""));}
 private String unconverted(){
  if(codePopup!=null&&codePopup.isShowing()){
   EditText input=(EditText)codePopup.getContentView();
   if(!input.getText().toString().equals(input.getTag()))return input.getText().toString();
  }
  if(textDialog==null||!textDialog.isShowing()||initialListing.contentEquals(listingInput.getText()))return null;
  return listingInput.getText().toString();
 }
 // The edited steps and the text still being typed are separate drafts.
 Bundle saveDraft(){
  if(pendingDraft!=null)return pendingDraft;
  String raw=unconverted();
  boolean stepsChanged=unapplied();
  if(!stepsChanged&&raw==null)return null;
  String text=command("edit-text",0,"");
  if(text==null)text=lpListing!=null?lpListing:original;
  if(text==null&&raw==null)return null;
  if(text==null)text="";
  Bundle draft=new Bundle();
  if(raw!=null)draft.putByteArray("raw",raw.getBytes(StandardCharsets.UTF_8));
  draft.putBoolean("steps",stepsChanged);
  draft.putString("model",activity.toolModel());
  draft.putInt("program",displayedProgram);
  draft.putInt("row",selected());
  draft.putString("new",command("new-name",0,""));
  draft.putBoolean("import",hp41()&&"yes".equals(command("import-by-name",0,"")));
  draft.putByteArray("text",text.getBytes(StandardCharsets.UTF_8));
  if(original!=null)draft.putByteArray("original",original.getBytes(StandardCharsets.UTF_8));
  return draft;
 }

 void restoreDraft(Bundle draft){pendingDraft=draft;}
 void holdDraft(Bundle draft,String owner){
  if(draft==null)return;
  if(!draft.getBoolean("earlier"))draft.putString("model",owner);
  draft.putBoolean("earlier",true);
  pendingDraft=draft;
  offerDraft();
 }
 void offerDraft(){
  if(pendingDraft!=null&&pendingDraft.getBoolean("earlier")){
   if(guard!=null&&guard.isShowing())return;
   byte[] raw=pendingDraft.getByteArray("raw");
   String text=new String(pendingDraft.getByteArray("text"),StandardCharsets.UTF_8);
   if(raw!=null)text=new String(raw,StandardCharsets.UTF_8)+(pendingDraft.getBoolean("steps")?"\n\n"+text:"");
   EditText listing=new EditText(activity);
   listing.setText(text);listing.setKeyListener(null);listing.setTextIsSelectable(true);
   guard=activity.dialogs.builder().setTitle("Program Memory - HP-"+pendingDraft.getString("model"))
    .setMessage("These edits belong to the earlier calculator. Copy them before discarding.")
    .setView(listing).setCancelable(false)
    .setPositiveButton("Discard edits",(d,w)->pendingDraft=null).show();
   return;
  }
  if(pendingDraft!=null&&content==null&&MainActivity.progmemSupported(activity.registerHandle()))show();
  if(restoredListing!=null){editText();restoredListing=null;}
 }

 private void recoverDraft(Bundle draft){
  int program=draft.getInt("program");
  if(programs!=null)reloadCatalog(program);else reload();
  String text=new String(draft.getByteArray("text"),StandardCharsets.UTF_8);
  byte[] raw=draft.getByteArray("raw");
  String name=draft.getString("new","");
  boolean same=ready&&activity.toolModel().equals(draft.getString("model"))&&displayedProgram==program&&
   java.util.Arrays.equals(draft.getByteArray("original"),original==null?null:original.getBytes(StandardCharsets.UTF_8));
  if(same&&(name.isEmpty()||perform("new",1,name.equals("(unnamed)")?"":name))&&
     (!draft.getBoolean("steps",true)||perform(draft.getBoolean("import")?"import":"convert-text",draft.getInt("row"),text))){
   if(raw!=null)restoredListing=new String(raw,StandardCharsets.UTF_8);
   pendingDraft=null;
   setStatus("Draft restored. Apply to write it to the calculator.");
   return;
  }
  // A changed calculator must never silently become the target of the old edits.
  if(programs!=null)reloadCatalog();else reload();
  EditText listing=new EditText(activity);
  if(raw!=null)text=new String(raw,StandardCharsets.UTF_8)+(draft.getBoolean("steps")?"\n\nProgram steps:\n"+text:"");
  listing.setText(text);listing.setKeyListener(null);listing.setTextIsSelectable(true);
  activity.dialogs.builder().setTitle("Program draft")
   .setMessage("The draft could not be restored to this program. Copy the listing to keep your edits.")
   .setView(listing).setCancelable(false)
   .setPositiveButton("Discard draft",(d,w)->pendingDraft=null).show();
 }

 private int selected(){
  int at=list.getCheckedItemPosition();
  return at>=0&&at<steps.size()?at:-1;
 }

 private void setStatus(String text){
  lastMessage=text;
  if(status!=null)status.setText(text);
 }

 private String hp55ShiftAt(int at){
  if(at<=0||!activity.toolModel().equals("55"))return "";
  Step previous=steps.get(at-1);
  if(previous.codes.size()!=1)return "";
  String key=previous.codes.get(0);
  return key.equals("31")||key.equals("32")?key:"";
 }

 private String stepLabel(Step step,String shift){
  if(!shift.isEmpty()&&step.codes.size()==1){
   String label=MainActivity.progmemHp55ShiftLabel(step.codes.get(0),shift);
   if(label!=null)return label;
  }
  return step.mnemonic;
 }

 private void updateInstructionLabels(int at){
  if(instructionLabels==null)return;
  String shift=hp55ShiftAt(at<0?steps.size():at);
  if(shift.equals(pickerShift))return;
  pickerShift=shift;
  int choice=mnemonicPicker.getSelectedItemPosition();
  ArrayList<String> labels=new ArrayList<>();
  labels.add("Choose an instruction…");
  for(Step step:instructions)
   labels.add(step.inputText()+": "+stepLabel(step,shift));
  instructionLabels.setNotifyOnChange(false);
  instructionLabels.clear();
  instructionLabels.addAll(labels);
  instructionLabels.notifyDataSetChanged();
  if(choice>=0)mnemonicPicker.setSelection(choice);
 }

 private void render(int selection){
  int at=Math.min(selection,steps.size()-1);
  ArrayList<String> rows=new ArrayList<>();
  String listed=steps.isEmpty()?null:command("numbers",0,"");
  String[] numbers=listed==null?new String[0]:listed.split("\n");
  for(int i=0;i<steps.size();i++){
   Step s=steps.get(i);
   rows.add(String.format(Locale.US,"%s  %-14s %s",i<numbers.length?numbers[i]:"",s.inputText(),stepLabel(s,hp55ShiftAt(i))));
  }
  ProgramSteps.name(heading,hp41());
  list.setAdapter(new ArrayAdapter<String>(activity,0,rows){
   @Override public View getView(int position,View view,ViewGroup parent){
    LinearLayout row=(LinearLayout)view;
    if(row==null){
     row=ProgramSteps.row(activity,false);
     row.setMinimumHeight(activity.dp(48));
     // The list marks the chosen row as activated.
     android.graphics.drawable.StateListDrawable chosen=new android.graphics.drawable.StateListDrawable();
     chosen.addState(new int[]{android.R.attr.state_activated},new android.graphics.drawable.ColorDrawable(0x443f94cc));
     row.setBackground(chosen);
    }
    Step s=steps.get(position);
    String[] cells={position<numbers.length?numbers[position]:"",s.inputText(),stepLabel(s,hp55ShiftAt(position))};
    for(int i=0;i<cells.length;i++)((TextView)row.getChildAt(i)).setText(cells[i]);
    return row;
   }
  });
  list.clearChoices();
  if(at>=0)list.setItemChecked(at,true);else if(!steps.isEmpty())list.setItemChecked(steps.size()-1,true);
  updateInstructionLabels(selected());
  String undo=command("undo-label",0,""), redo=command("redo-label",0,"");
  boolean canUndo=ready&&undo!=null&&!undo.isEmpty(),canRedo=ready&&redo!=null&&!redo.isEmpty();
  undoButton.setEnabled(canUndo);
  redoButton.setEnabled(canRedo);
  undoButton.setTooltipText(canUndo?"Undo "+undo:"Undo");
  redoButton.setTooltipText(canRedo?"Redo "+redo:"Redo");
  edited=canUndo||canRedo;
  boolean pendingSteps=unapplied();
  lpListing=pendingSteps&&MainActivity.lpPresent(activity.registerHandle())?command("edit-text",0,""):null;
  if(programs!=null){
   String draft=command("new-name",0,"");
   if(draft==null)draft="";
   if(!draft.equals(shownDraft)&&catalogChoices!=null){
    shownDraft=draft;
    if(shownDraft.isEmpty()){
     programs.setAdapter(catalogChoices);
     if(catalogChoices.getCount()>0)programs.setSelection(Math.max(0,displayedProgram));
    }else{
     ArrayAdapter<String> pending=new ArrayAdapter<>(activity,android.R.layout.simple_spinner_item,
       new String[]{shownDraft});
     programs.setAdapter(pending);
    }
   }
   programs.setEnabled(!pendingSteps && programs.getCount()>0);
  }
  if(newButton!=null)newButton.setEnabled(ready&&!pendingSteps);
  insertButton.setEnabled(ready);
  applyButton.setEnabled(ready&&!changedUnderDraft);
  boolean any=selected()>=0;
  changeButton.setEnabled(any);
  removeButton.setEnabled(any);
 }

 private String command(String action,int row,String value){
  return MainActivity.programEditor(session,activity.registerHandle(),action,row,value);
 }

 private boolean perform(String action,int row,String value){
  String result=command(action,row,value);
  if(result!=null||!action.equals("new"))setStatus(command("message",0,""));
  if(result==null)return false;
  steps.clear();
  for(String line:result.split("\n")){
   Step step=parseRow(line);
   if(step!=null)steps.add(step);
  }
  render(row);
  if(row>=0 && selected()>=0)selectInstruction(steps.get(selected()));
  return true;
 }

 void cardChanged(){
  if(content==null)return;
  int reads=MainActivity.programsRead(activity.registerHandle());
  if(reads==programsRead)return;
  programsRead=reads;
  if(hasEdits()){
   changedUnderDraft=true;
   applyButton.setEnabled(false);
   setStatus("Program memory changed. Copy your edits before choosing Reload.");
  }else if(programs!=null)reloadCatalog();else reload();
 }
 private void reload(){
  programsRead=MainActivity.programsRead(activity.registerHandle());
  changedUnderDraft=false;
  displayedProgram=index();
  String result=command("open",displayedProgram,"");
  ready=result!=null;
  original=ready?command("edit-text",0,""):null;
  steps.clear();
  if(ready)for(String line:result.split("\n")){
   Step step=parseRow(line);
   if(step!=null)steps.add(step);
  }
  populateChoices();
  render(-1);
  setStatus(command("message",0,""));
 }

 private void reloadCatalog(){reloadCatalog(index());}

 private void reloadCatalog(int previous){
  String[] names=MainActivity.progmemCatalog(activity.registerHandle());
  catalogChoices=new ArrayAdapter<>(activity,android.R.layout.simple_spinner_item,
   names==null?new String[0]:names);
  catalogChoices.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
  shownDraft="";
  displayedProgram=-1;
  programs.setAdapter(catalogChoices);
  programs.setEnabled(catalogChoices.getCount()>0);
  if(catalogChoices.getCount()>0){
   int index=Math.min(previous,catalogChoices.getCount()-1);
   programs.setSelection(index);
   selectProgram(index);
  }else reload();
 }

 private void selectProgram(int index){
  if(index>=0 && index!=displayedProgram)reload();
 }

 private static Step parseRow(String line){
  String[] fields=line.split("\t",-1);
  if(fields.length<2)return null;
  Step step=new Step();
  try{step.number=Integer.parseInt(fields[0]);}catch(NumberFormatException e){return null;}
  for(String token:fields[1].split("[ ,]+"))if(!token.isEmpty())step.codes.add(token);
  if(fields.length>2)step.mnemonic=fields[2];
  if(fields.length>3)step.user=fields[3].equals("u");
  return step;
 }

 private void selectInstruction(Step step){
  updateInstructionLabels(step==null?-1:step.number-1);
  int choice=0;
  if(step!=null){
   String wanted=step.instructionKey();
   for(int i=0;i<instructions.size();i++)
    if(instructions.get(i).instructionKey().equals(wanted)){choice=i+1;break;}
  }
  mnemonicPicker.setSelection(choice);
 }

 private String input(){
  int choice=mnemonicPicker.getSelectedItemPosition()-1;
  return choice>=0 && choice<instructions.size()?instructions.get(choice).inputText():"";
 }

 private AlertDialog guard;
 boolean hasEdits(){return pendingDraft!=null||unapplied()||unconverted()!=null;}
 boolean owns(AlertDialog d){return d==dialog||d==textDialog||d==guard;}
 boolean canApply(){return !changedUnderDraft&&pendingDraft==null&&unconverted()==null&&unapplied();}
 void resolve(String action,Runnable proceed){
  if(guard!=null&&guard.isShowing())return;
  guard=activity.dialogs.builder().setTitle("Pending program edits")
   .setMessage("Apply or discard edits in Program Memory before "+action+".")
   .setPositiveButton("Apply",(d,w)->{if(apply())proceed.run();else activity.cardMessage(lastMessage);})
   .setNegativeButton("Discard",(d,w)->proceed.run())
   .setNeutralButton("Cancel",null).show();
 }

 private boolean apply(){
  if(changedUnderDraft)return false;
  java.io.File state=new java.io.File(activity.getCacheDir(),"program-memory-"+UUID.randomUUID()+".state");
  if(programs!=null){
   String result=command("apply",-1,state.getPath());
   setStatus(command("message",0,""));
   if(result==null)return false;
   reloadCatalog(Integer.parseInt(command("index",0,"")));
  }else if(!perform("apply",-1,state.getPath()))return false;
  original=command("edit-text",0,"");
  // Apply leaves no instruction chosen, as on the web: a choice kept from the draft would make the
  // next Insert step repeat it.
  selectInstruction(null);
  return true;
 }

 /** A dialog container that wraps its content made to fill its parent instead (show). */
 private static void fill(View container){
  ViewGroup.LayoutParams lp=container.getLayoutParams();lp.height=ViewGroup.LayoutParams.MATCH_PARENT;container.setLayoutParams(lp);
 }
 void show(){
  long h=activity.registerHandle();
  if(h==0||!MainActivity.progmemSupported(h))return;
  if(dialog!=null&&dialog.isShowing())return;
  View pane=paneContent();
  if(pendingDraft!=null)return;   // Keep the recovery listing in front.
  if(pane.getParent() instanceof ViewGroup)((ViewGroup)pane.getParent()).removeView(pane);
  dialog=activity.dialogs.builder().setTitle("Program memory").setView(pane)
   .setPositiveButton("Close",null).create();
  dialog.show();
  dialog.getWindow().setLayout(ViewGroup.LayoutParams.MATCH_PARENT,ViewGroup.LayoutParams.MATCH_PARENT);
  /* The window is the full height, but the alert's own panel and the
     frame holding the listing wrap their content at the top of it, so with few or no steps the
     Close button sat high up the screen. Both fill the window, the listing takes the room, and
     Close is at the foot whatever the listing holds. */
  fill(((ViewGroup)dialog.findViewById(android.R.id.content)).getChildAt(0));
  fill((View)pane.getParent());
  dialog.getWindow().clearFlags(WindowManager.LayoutParams.FLAG_ALT_FOCUSABLE_IM);
 }

 View paneContent(){
  if(dialog!=null){
   dialog.dismiss();
   dialog=null;
  }
  if(content==null){
   session=MainActivity.newProgramEditor();
   content=buildEditor();
  }
  if(pendingDraft!=null)offerOrRecover();
  else if(!edited&&!hasEdits()){if(programs!=null)reloadCatalog();else reload();}
  return content;
 }

 private void offerOrRecover(){
  if(pendingDraft.getBoolean("earlier"))offerDraft();
  else recoverDraft(pendingDraft);
 }

 boolean modelChanged(){
  boolean open=dialog!=null&&dialog.isShowing();
  pendingDraft=null;
  close();
  return open;
 }

 private int revision;
 void close(){
  revision++;
  if(dialog!=null)dialog.dismiss();
  if(textDialog!=null)textDialog.dismiss();
  if(codePopup!=null)codePopup.dismiss();
  dialog=textDialog=null;
  listingInput=null;initialListing=restoredListing=null;
  codePopup=null;
  content=null;
  list=null;
  status=null;
  changeButton=removeButton=undoButton=redoButton=insertButton=applyButton=newButton=null;
  MainActivity.closeProgramEditor(session);
  session=0;
  original=null;
  ready=false;
  edited=false;
  lastTap=-1;
  programs=null;
  catalogChoices=null;
  shownDraft="";lpListing=null;
  mnemonicPicker=null;
  instructionLabels=null;
  pickerShift="";
  instructions.clear();
  displayedProgram=-1;
  steps.clear();
  edited=false;
 }

 private LinearLayout buildPane(){
  LinearLayout root=new LinearLayout(activity){
   @Override public boolean dispatchKeyEvent(android.view.KeyEvent event){
    int key=event.getKeyCode();
    if(event.getAction()==android.view.KeyEvent.ACTION_DOWN && !(findFocus() instanceof EditText)){
     if(event.isCtrlPressed() && (key==android.view.KeyEvent.KEYCODE_Z || key==android.view.KeyEvent.KEYCODE_Y)){
      (key==android.view.KeyEvent.KEYCODE_Z?undoButton:redoButton).performClick();return true;
     }
     if(key==android.view.KeyEvent.KEYCODE_F2 && selected()>=0){
      codeEditor(selected());return true;
     }
    }
    return super.dispatchKeyEvent(event);
   }
  };
  root.setOrientation(LinearLayout.VERTICAL);
  root.setBackgroundColor(activity.getColor(R.color.tool_surface));
  int pad=activity.dp(8);
  root.setPadding(pad,pad,pad,pad);
  return root;
 }

 static final int OPEN_TEXT=156, SAVE_TEXT=157, SAVE_RAW=158;
 private byte[] pendingExport;
 private View documentView;
 private int documentIndex;

 private int index(){
  if(programs==null)return 0;
  return Math.max(0,shownDraft.isEmpty()?programs.getSelectedItemPosition():displayedProgram);
 }

 /** The program-memory formats this calculator has: id, name, extension and "1" for UTF-16. */
 private java.util.List<String[]> exportFormats(){
  java.util.List<String[]> formats=new java.util.ArrayList<>();
  String lines=command("formats",0,"");
  if(lines!=null)for(String line:lines.split("\n")){
   String[] format=line.split("\t");
   if(format.length==4)formats.add(format);
  }
  return formats;
 }
 /** The file's bytes in the given format (null: our listing), or null with the reason in the status line. */
 private byte[] exportBytes(String[] format){
  boolean ours=format==null || format[0].equals("nonpareil");
  String text=ours?command("export",0,""):command("export-as",0,format[0]);
  if(text==null)return null;
  /* The "UTF-16" charset writes big-endian; this file is little-endian with its byte order mark. */
  return !ours&&format[3].equals("1")?("\ufeff"+text).getBytes(java.nio.charset.StandardCharsets.UTF_16LE)
                                     :text.getBytes(java.nio.charset.StandardCharsets.UTF_8);
 }
 /** Offers the file types when there is more than one, ours first. */
 private void exportMenu(){
  /* A calculator that cannot be read says so before any choice of file type. */
  if(!hp41() && command("export",0,"")==null){setStatus(command("message",0,""));return;}
  java.util.List<String[]> formats=exportFormats();
  if(formats.size()<2 && !hp41()){document(true);return;}
  java.util.List<String> names=new java.util.ArrayList<>();
  names.add("Listing (.txt)");
  for(int i=1;i<formats.size();i++)names.add(formats.get(i)[1]+" (."+formats.get(i)[2]+")");
  if(hp41())names.add("HP-41 program (.raw)");
  activity.dialogs.builder().setTitle("Export this program as")
   .setItems(names.toArray(new String[0]),(d,which)->{
    if(hp41() && which==names.size()-1)exportRaw(false);
    else document(true,which==0?null:formats.get(which));
   }).show();
 }
 private static final int LISTING_BYTES=256*1024;
 private boolean importText(String value){
  return importText(value,false);
 }
 private boolean importText(String value,boolean editing){
  if(value==null||value.length()>LISTING_BYTES||value.indexOf(0)>=0){setStatus((editing?"Error: ":"")+"Invalid or oversized listing.");return false;}
  if(perform(editing?"convert-text":"import",-1,value))return true;
  // Every bad line; the status line holds the first.
  String errors=command("errors",0,"");
  if(errors!=null&&!errors.isEmpty())
   activity.dialogs.builder().setTitle("Listing errors").setMessage(errors.trim()).setPositiveButton("OK",null).show();
  return false;
 }
 private void editText(){
  View target=content;
  int program=index();
  String text=command("edit-text",0,"");
  if(text==null){setStatus(command("message",0,""));return;}
  EditText input=new EditText(activity);
  initialListing=text;listingInput=input;
  input.setTypeface(EditorFont.get(activity));input.setMinLines(6);input.setMaxLines(16);
  input.setText(restoredListing==null?text:restoredListing);
  // Apply the editor's byte limit before accepting a paste. Until conversion the raw
  // listing travels in the Activity's saved state, which must fit in a Binder transaction.
  input.setFilters(new android.text.InputFilter[]{(source,start,end,dest,from,to)->{
   int length=dest.length()-(to-from)+(end-start);
   if(start==end||length<=LISTING_BYTES/3)return null;
   if(length<=LISTING_BYTES){
    String next=new StringBuilder(length).append(dest,0,from).append(source,start,end)
     .append(dest,to,dest.length()).toString();
    if(next.getBytes(StandardCharsets.UTF_8).length<=LISTING_BYTES)return null;
   }
   input.post(()->input.setError("The listing would exceed 256 KiB. The edit was not inserted."));
   return dest.subSequence(from,to);
  }});
  AlertDialog editor=activity.dialogs.builder().setTitle("Edit as text").setView(input)
   .setPositiveButton("Convert Text to Steps",null).setNegativeButton("Cancel",null).create();
  if(hp41())editor.setMessage("Text line \"ABC\", append |-\"ABC\", raw bytes BYTES F2 41 42.");
  textDialog=editor;
  editor.show();
  View.OnClickListener convert=v->{
   if(!activity.dialogs.current(editor)||textDialog!=editor||!editor.isShowing())return;
   if(content!=target || program!=index() || !java.util.Objects.equals(text,command("edit-text",0,""))){
    input.setError("Program changed. Copy your edits before reopening the listing.");return;
   }
   if(importText(input.getText().toString(),true))editor.dismiss();else input.setError(lastMessage);
  };
  editor.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(convert);
  // The main tool keeps its steps when hidden. Back in this separate dialog
  // would destroy the only copy of the text, including an incomplete line.
  Runnable close=()->{
   if(!activity.dialogs.current(editor)||textDialog!=editor)return;
   if(text.contentEquals(input.getText())){editor.dismiss();return;}
   if(!editor.isShowing())editor.show();
   if(guard!=null&&guard.isShowing())return;
   guard=activity.dialogs.builder().setTitle("Pending program edits")
    .setMessage("Apply your edits before closing Edit as text?")
    .setPositiveButton("Apply",(d,w)->{
     if(textDialog!=editor||!editor.isShowing())return;
     convert.onClick(null);
     if(!editor.isShowing()&&unapplied()&&!apply())activity.cardMessage(lastMessage);
    })
    .setNegativeButton("Discard edits",(d,w)->editor.dismiss())
    .setNeutralButton("Cancel",null).show();
   Button cancel=guard.getButton(AlertDialog.BUTTON_NEUTRAL);
   cancel.setFocusableInTouchMode(true);
   cancel.requestFocus();
  };
  editor.getButton(AlertDialog.BUTTON_NEGATIVE).setOnClickListener(v->close.run());
  editor.setOnCancelListener(d->close.run());
 }
 /** Anchor the hardware-code field to its row. Enter commits, Back dismisses. */
 private void codeEditor(int position){
  View row=list.getChildAt(position-list.getFirstVisiblePosition());
  if(row==null || position>=steps.size())return;
  EditText field=new EditText(activity);
  field.setSingleLine();
  field.setContentDescription(activity.toolModel().startsWith("41")?"Opcode (hex)":"Key code");
  field.setText(steps.get(position).inputText());
  field.setTag(field.getText().toString());
  field.selectAll();
  android.widget.PopupWindow popup=new android.widget.PopupWindow(field,row.getWidth(),-2,true);
  codePopup=popup;
  popup.setBackgroundDrawable(new android.graphics.drawable.ColorDrawable(activity.getColor(R.color.tool_surface)));
  popup.setInputMethodMode(android.widget.PopupWindow.INPUT_METHOD_NEEDED);
  field.setSingleLine(true);
  field.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_DONE);
  field.setOnEditorActionListener((v,action,event)->{
   if(event!=null && event.getAction()!=android.view.KeyEvent.ACTION_DOWN)return true;
   if(popup!=codePopup||!popup.isShowing())return true;
   if(perform("replace",position,field.getText().toString().trim()))popup.dismiss();
   else field.setError(lastMessage);
   return true;
  });
  popup.showAsDropDown(row,0,-row.getHeight());
  field.requestFocus();
  field.post(()->{
   android.view.inputmethod.InputMethodManager ime=activity.getSystemService(android.view.inputmethod.InputMethodManager.class);
   if(ime!=null && popup.isShowing())ime.showSoftInput(field,android.view.inputmethod.InputMethodManager.SHOW_IMPLICIT);
  });
 }
 private void document(boolean save){document(save,null);}
 private void document(boolean save,String[] format){
  pendingExport=save?exportBytes(format):null;
  if(save && pendingExport==null){setStatus(command("message",0,""));return;}
  // Android may reclaim this activity behind the picker. The complete listing must survive it.
  if(save)try{java.nio.file.Files.write(exportFile().toPath(),pendingExport);}
  catch(java.io.IOException|SecurityException ex){
   pendingExport=null;
   if(exportFile().isFile())exportFile().delete();
   setStatus("Cannot keep the listing for export. Check available storage and try again.");
   return;
  }
  documentView=content;documentIndex=index();
  android.content.Intent intent=new android.content.Intent(save?android.content.Intent.ACTION_CREATE_DOCUMENT:android.content.Intent.ACTION_OPEN_DOCUMENT);
  intent.addCategory(android.content.Intent.CATEGORY_OPENABLE);
  String extension=format==null?"txt":format[2];
  /* A text/plain document with another extension would have .txt added to its name. */
  intent.setType(!save?"*/*":extension.equals("txt")?"text/plain":"application/octet-stream");
  if(save)intent.putExtra(android.content.Intent.EXTRA_TITLE,activity.toolModel()+"."+extension);
  activity.startActivityForResult(intent,save?SAVE_TEXT:OPEN_TEXT);
 }
 private boolean hp41(){return activity.toolModel().startsWith("41");}
 /** A .raw file holds programs as calculator memory has them, so a draft is applied first. */
 private boolean rawBlocked(){
  if(!changedUnderDraft&&!hasEdits())return false;
  setStatus("Apply or Reload first: a .raw file holds the programs as they are in calculator memory.");
  return true;
 }
 private java.io.File rawFile(){return new java.io.File(activity.getCacheDir(),"progmem.raw");}
 /** The text being exported also waits in the app's cache: the system can close the app behind
  *  the picker, and the chosen file was left empty then. */
 private java.io.File exportFile(){return new java.io.File(activity.getCacheDir(),"progmem-export.txt");}
 /** Export one program (index) or, with all, every program in calculator memory as .raw. */
 private void exportRaw(boolean all){
  if(rawBlocked())return;
  long h=activity.registerHandle();
  String path=rawFile().getPath();
  if(!(all?MainActivity.program(h,path,true):MainActivity.exportProgram(h,path,index()))){
   setStatus(all?"No HP-41 programs to export.":"This program cannot be written as .raw.");return;
  }
  String name=all||programs==null||programs.getSelectedItem()==null?"programs":programs.getSelectedItem().toString().replaceAll(" \\(.*","").replaceAll("[^\\w.\\-]+","_");
  android.content.Intent intent=new android.content.Intent(android.content.Intent.ACTION_CREATE_DOCUMENT);
  intent.addCategory(android.content.Intent.CATEGORY_OPENABLE);
  intent.setType("application/octet-stream");
  intent.putExtra(android.content.Intent.EXTRA_TITLE,name+".raw");
  activity.startActivityForResult(intent,SAVE_RAW);
 }
 private String displayName(android.net.Uri uri){
  try(android.database.Cursor c=activity.getContentResolver().query(uri,new String[]{android.provider.OpenableColumns.DISPLAY_NAME},null,null,null)){
   if(c!=null&&c.moveToFirst())return c.getString(0);
  }catch(RuntimeException ignored){}
  return uri.getLastPathSegment();
 }
 /** Import a .raw file's programs into calculator memory, then show the first one it added. */
 private void importRaw(byte[] bytes)throws java.io.IOException{
  java.nio.file.Files.write(rawFile().toPath(),bytes);
  /* Imported programs go to the bottom of memory: the first is listed after the old ones. */
  int before=programs.getCount();
  String message=MainActivity.programImport(activity.registerHandle(),rawFile().getPath());
  edited=false;
  reloadCatalog();
  if(programs.getCount()>before){programs.setSelection(before);selectProgram(before);}
  setStatus(message);
 }
 void finishDocument(int request,int result,android.content.Intent data){
  try{
   if(result!=android.app.Activity.RESULT_OK || data==null || data.getData()==null)return;
   if(request==SAVE_RAW){
    byte[] raw=java.nio.file.Files.readAllBytes(rawFile().toPath());
    try(java.io.OutputStream out=activity.getContentResolver().openOutputStream(data.getData(),"wt")){
     if(out==null)throw new java.io.IOException("Cannot open destination.");
     out.write(raw);
    }
    setStatus("Saved "+displayName(data.getData())+".");
   }else if(request==SAVE_TEXT){
    if(pendingExport==null&&!exportFile().isFile())throw new java.io.IOException("The listing was not kept. Export it again.");
    byte[] text=pendingExport!=null?pendingExport:java.nio.file.Files.readAllBytes(exportFile().toPath());
    try(java.io.OutputStream out=activity.getContentResolver().openOutputStream(data.getData(),"wt")){
     if(out==null)throw new java.io.IOException("Cannot open destination.");
     out.write(text);
    }
   }else if(request==OPEN_TEXT && (content==null || documentView!=content || documentIndex!=index())){
    /* The editor that asked is gone, as when the system closed the app behind the picker. */
    activity.cardMessage("Nothing was imported: the program was closed meanwhile. Choose Import... again.");
   }else if(request==OPEN_TEXT){
    try(java.io.InputStream in=activity.getContentResolver().openInputStream(data.getData())){
     if(in==null)throw new java.io.IOException("Cannot open listing.");
     java.io.ByteArrayOutputStream bytes=new java.io.ByteArrayOutputStream();
     byte[] buffer=new byte[4096];int n;
     while((n=in.read(buffer))!=-1){
      if(bytes.size()+n>LISTING_BYTES)throw new java.io.IOException("Listing exceeds 256 KiB.");
      bytes.write(buffer,0,n);
     }
     String name=displayName(data.getData());
     if(hp41()&&name!=null&&name.toLowerCase(Locale.ROOT).endsWith(".raw")){
      if(bytes.size()>8192)throw new java.io.IOException("The file is too large for HP-41 program memory.");
      byte[] raw=bytes.toByteArray();
      if(unapplied())
       activity.dialogs.builder().setMessage("Importing a .raw file adds its programs to calculator memory and discards the unapplied edits here. Continue?")
        .setPositiveButton("Import",(d,w)->{try{importRaw(raw);}catch(java.io.IOException ex){setStatus(ex.getMessage());}})
        .setNegativeButton("Cancel",null).show();
      else importRaw(raw);
     }else
      importText(MainActivity.decodeProgramListing(bytes.toByteArray()));
    }
   }
  }catch(java.io.IOException|SecurityException ex){
   setStatus(ex.getMessage());
   if(status==null||!status.isShown())activity.cardMessage(request==OPEN_TEXT?"Cannot open the listing.":"Cannot save the program. Export it again.");
  }
  finally{pendingExport=null;documentView=null;exportFile().delete();}
 }
 /** The top row, Edit as text | Import, Export, Export all (41 series) | Copy, Paste. */
 private void listingMenu(){
  String[] names=hp41()?new String[]{"Edit as text","Import...","Export...","Export all...","Copy","Paste"}
                       :new String[]{"Edit as text","Import...","Export...","Copy","Paste"};
  activity.dialogs.builder().setItems(names,(dialog,which)->{
   android.content.ClipboardManager clipboard=(android.content.ClipboardManager)activity.getSystemService(android.content.Context.CLIPBOARD_SERVICE);
   if(!hp41()&&which>=3)which++;
   switch(which){
   case 0:editText();break;
   case 1:document(false);break;
   case 2:
    exportMenu();
    break;
   case 3:exportRaw(true);break;
   case 4:{
    String text=command("edit-text",0,"");
    if(text!=null && clipboard!=null)clipboard.setPrimaryClip(android.content.ClipData.newPlainText("Program listing",text));
    else setStatus(text==null?command("message",0,""):"Could not copy to the clipboard.");
    break;
   }
   case 5:{
    android.content.ClipData clip=clipboard!=null?clipboard.getPrimaryClip():null;
    if(clip!=null && clip.getItemCount()==1 && clip.getItemAt(0).getText()!=null)
     importText(clip.getItemAt(0).getText().toString(),true);
    else setStatus("Clipboard must contain a text listing.");
    break;
   }
   }
  }).show();
 }

 private void addListing(LinearLayout root){
  heading=ProgramSteps.heading(activity,false);
  root.addView(heading);
  list=new ListView(activity);
  list.setChoiceMode(ListView.CHOICE_MODE_SINGLE);
  root.addView(list,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,0,1f));
 }

 private void newProgram(){
  EditText name=new EditText(activity);
  name.setSingleLine(true);
  name.setHint("Program name (optional)");
  AlertDialog prompt=activity.dialogs.builder().setTitle("New Program").setView(name)
   .setNegativeButton("Cancel",null).setPositiveButton("Create",null).create();
  prompt.setOnShowListener(d->prompt.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
   if(!activity.dialogs.current(prompt))return;
   if(perform("new",1,name.getText().toString())){mnemonicPicker.setSelection(0);prompt.dismiss();}
   else name.setError(command("message",0,""));
  }));
  name.requestFocus();
  prompt.show();
 }

 private void addPrograms(LinearLayout root,boolean hp41){
  TextView label=new TextView(activity);
  label.setText("Program");
  programs=new Spinner(activity);
  programs.setId(View.generateViewId());
  label.setLabelFor(programs.getId());
  root.addView(label);
  LinearLayout picker=new LinearLayout(activity);
  picker.addView(programs,new LinearLayout.LayoutParams(0,LinearLayout.LayoutParams.WRAP_CONTENT,1));
  if(hp41)newButton=addButton(picker,"New...",this::newProgram);
  root.addView(picker);
  programs.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
   @Override public void onItemSelected(AdapterView<?> parent,View view,int position,long id){
    if(parent==programs && position==programs.getSelectedItemPosition() && !edited)selectProgram(position);
   }
   @Override public void onNothingSelected(AdapterView<?> parent){}
  });
 }

 private void populateChoices(){
  String choices=command("choices",0,"");
  ArrayList<String> labels=new ArrayList<>();
  labels.add("Choose an instruction…");
  instructions.clear();
  pickerShift="";
  if(choices!=null)for(String line:choices.split("\n")){
   Step step=parseRow(line);
   if(step!=null){instructions.add(step);labels.add(step.inputText()+": "+step.mnemonic);}
  }
  instructionLabels=new ArrayAdapter<>(activity,android.R.layout.simple_spinner_item,labels);
  instructionLabels.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
  mnemonicPicker.setAdapter(instructionLabels);
 }

 private LinearLayout buildEditor(){
  LinearLayout root=buildPane();
  String model=activity.toolModel();
  /* As Windows: the program and the listing's transfers at the top, the steps,
     then the instruction list and the editing buttons, and the step count at the foot. */
  if(model.startsWith("41") || model.equals("95c"))addPrograms(root,model.startsWith("41"));
  LinearLayout textActions=new LinearLayout(activity);
  addButton(textActions,"Listing...",this::listingMenu);
  root.addView(textActions);
  addListing(root);
  mnemonicPicker=new Spinner(activity,Spinner.MODE_DROPDOWN);
  mnemonicPicker.setContentDescription("Instruction");
  root.addView(mnemonicPicker,new LinearLayout.LayoutParams(-1,-2));
  LinearLayout actions=new LinearLayout(activity);
  insertButton=addButton(actions,"Insert step",()->perform("insert",selected()<0?steps.size():selected(),input()));
  changeButton=addButton(actions,"Change step",()->perform("replace",selected(),input()));
  removeButton=addButton(actions,"Remove step",()->perform("delete",selected(),""));
  root.addView(actions);
  LinearLayout commit=new LinearLayout(activity);
  addButton(commit,"Reload",()->{if(programs!=null)reloadCatalog();else reload();})
   .setTooltipText("Discard all unapplied changes and reread from the calculator");
  undoButton=addButton(commit,"Undo",()->perform("undo",selected(),""));
  redoButton=addButton(commit,"Redo",()->perform("redo",selected(),""));
  applyButton=addButton(commit,"Apply",this::apply);
  root.addView(commit);
  status=new TextView(activity);
  status.setPadding(0,activity.dp(4),0,0);
  root.addView(status);
  list.setTooltipText("Double-tap a step to edit its code. Long-press to filter instructions.");
  list.setOnItemLongClickListener((parent,row,position,id)->{
   if(position>=steps.size())return false;
   android.widget.ListPopupWindow popup=new android.widget.ListPopupWindow(activity);
   list.setItemChecked(position,true);
   selectInstruction(steps.get(position));
   EditText filter=new EditText(activity);
   filter.setSingleLine(true);
   filter.setHint("Filter instructions");
   ArrayList<Integer> matches=new ArrayList<>();
   ArrayAdapter<String> choices=new ArrayAdapter<>(activity,android.R.layout.simple_list_item_1);
   Runnable update=()->{
    String query=filter.getText().toString().toLowerCase(Locale.ROOT);
    matches.clear();
    choices.setNotifyOnChange(false);
    choices.clear();
    for(int i=1;i<instructionLabels.getCount();i++){
     String label=instructionLabels.getItem(i);
     if(label.toLowerCase(Locale.ROOT).contains(query)){matches.add(i);choices.add(label);}
    }
    choices.notifyDataSetChanged();
   };
   filter.addTextChangedListener(new android.text.TextWatcher(){
    public void beforeTextChanged(CharSequence s,int start,int count,int after){}
    public void onTextChanged(CharSequence s,int start,int before,int count){update.run();}
    public void afterTextChanged(android.text.Editable s){}
   });
   update.run();
   if(activity.toolModel().startsWith("41"))filter.setOnEditorActionListener((v,action,event)->{
    if(perform("replace",position,"="+filter.getText().toString().trim()))popup.dismiss();
    else filter.setError(lastMessage);
    return true;
   });
   popup.setPromptView(filter);
   popup.setInputMethodMode(android.widget.ListPopupWindow.INPUT_METHOD_NEEDED);
   popup.setAdapter(choices);popup.setAnchorView(row);popup.setModal(true);
   popup.setOnItemClickListener((adapter,v,choice,itemId)->{
    if(choice>=0 && choice<matches.size()){perform("replace",position,instructions.get(matches.get(choice)-1).inputText());}
    popup.dismiss();
   });
   popup.show();return true;
  });
  list.setOnItemClickListener((parent,view,position,id)->{
   if(position>=0&&position<steps.size()){
    Step s=steps.get(position);
    selectInstruction(s);
    long now=android.os.SystemClock.uptimeMillis();
    if(lastTap==position && now-lastTapTime<=android.view.ViewConfiguration.getDoubleTapTimeout()){
     codeEditor(position);lastTap=-1;
    }else{lastTap=position;lastTapTime=now;}
   }
  });
  return root;
 }

 private Button addButton(LinearLayout row,String label,Runnable action){
  Button button=new Button(activity);
  button.setText(label);
  row.addView(button,new LinearLayout.LayoutParams(0,LinearLayout.LayoutParams.WRAP_CONTENT,1f));
  int owner=revision;
  button.setOnClickListener(v->{if(owner==revision)action.run();});
  return button;
 }
}
