/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.app.AlertDialog;
import android.content.*;
import android.graphics.Typeface;
import android.text.*;
import android.view.*;
import android.widget.*;
import org.json.*;
import java.util.*;

/** UI-thread register view. Live values and pending input have separate storage. */
final class RegisterEditor {
 final MainActivity activity;
 final LinkedHashMap<Integer,Row> rows=new LinkedHashMap<>();
 final ArrayList<Row> visible=new ArrayList<>();
 String generation="",model="",filter="",lastMessage="";
 boolean stale,restoreWindow,guardOpen;
 AlertDialog dialog,guardDialog;
 TextView status,subtitle;
 Button applyAll;
 ListView list;
 Adapter adapter;
 long refreshed;
 int chip,format;
 boolean allCpu;
 LinearLayout chipTabs;
 CheckBox allFields;
 Spinner formats;
 static final String[] FORMATS={"Raw hex","Nibbles","Bytes","BCD fields","ASCII (HP-41)"};
 String[] supportedFormats(){
  String count=MainActivity.debugViewText(activity.registerHandle(),false,14,0,0,false);
  return Arrays.copyOf(FORMATS,count==null?0:Integer.parseInt(count));
 }
 void selectFormat(int selected){format=selected;formats.setSelection(selected);updatePage();}

 final Map<Long,Row> addresses=new HashMap<>();
 final Row bankMap=new Row(new String[]{"-1","BK","","","0","2","0","0","0","0","0","0"});
 final ArrayList<Row> pageRows=new ArrayList<>();
 static long address(int chip,int id){return ((long)chip<<32)|(id&0xffffffffL);}

 static final class Row {
  String[] data;String draft,pageLabel,pageValue;long changedAt;
  Row(String[] fields){data=fields;}
  int id(){return Integer.parseInt(data[0]);}
  boolean editable(){return data[7].equals("1");}
  boolean separate(){return data[8].equals("1");}
 }
 RegisterEditor(MainActivity owner,String saved){
  activity=owner;
  if(saved!=null)try{
   JSONObject state=new JSONObject(saved);generation=state.optString("generation");model=state.optString("model");filter=state.optString("filter");restoreWindow=state.optBoolean("showing");
   JSONArray drafts=state.optJSONArray("drafts");
   if(drafts!=null)for(int i=0;i<drafts.length();i++){
    JSONObject item=drafts.getJSONObject(i);JSONArray fields=item.getJSONArray("row");String[] data=new String[fields.length()];for(int k=0;k<data.length;k++)data[k]=fields.getString(k);
    if(data.length!=12)continue;Row row=new Row(data);row.draft=item.getString("text");rows.put(row.id(),row);
   }
   // Recreation opens a new simulator. Retain text, never rebind old addresses,
   // including across process death when a native counter could restart.
   stale=dirty();
   if(stale){chip=-1;pageRows.addAll(rows.values());filterRows();}
  }catch(JSONException|NumberFormatException ex){stale=true;}
 }
 boolean dirty(){for(Row row:rows.values())if(row.draft!=null)return true;return false;}
 String save(){
  try{JSONObject state=new JSONObject();state.put("generation",generation);state.put("model",model);state.put("filter",filter);state.put("showing",dialog!=null&&dialog.isShowing());
   JSONArray drafts=new JSONArray();for(Row row:rows.values())if(row.draft!=null){JSONObject item=new JSONObject();item.put("row",new JSONArray(Arrays.asList(row.data)));item.put("text",row.draft);drafts.put(item);}state.put("drafts",drafts);return state.toString();
  }catch(JSONException ex){throw new IllegalStateException(ex);}
 }
 void restoreVisibility(){if(restoreWindow){restoreWindow=false;show();}}
 void message(String text){lastMessage=text;if(status!=null)status.setText(text);}
 void frame(long now){if(column!=null&&column.isAttachedToWindow()&&now-refreshed>250000000L){refreshed=now;refresh();}}
 void refresh(){
  if(activity.registerHandle()==0)return;
  String[][] snapshot=MainActivity.registerSnapshot(activity.registerHandle());
  if(snapshot==null||snapshot.length==0){stale=true;message(dirty()?"Unapplied edits for HP-"+model+". Discard them to show current registers.":"Register configuration unavailable. Pending input retained.");updateVisible();return;}
  if((stale||!generation.equals(snapshot[0][0]))&&dirty()){
   stale=true;message("Unapplied edits for HP-"+model+". Discard them to show current registers.");updateVisible();return;
  }
  if(!generation.equals(snapshot[0][0])||stale||rows.isEmpty()){
   generation=snapshot[0][0];model=snapshot[0][1];stale=false;rows.clear();
   for(int i=1;i<snapshot.length;i++){Row row=new Row(snapshot[i]);rows.put(row.id(),row);}
   if(chip>=0)chip=0;
   loadChips();
   addresses.clear();
   for(Row row:rows.values())if("0".equals(row.data[5]))addresses.put(address(Integer.parseInt(row.data[9]),Integer.parseInt(row.data[10])|(Integer.parseInt(row.data[11])<<16)),row);
  }else{long now=android.os.SystemClock.uptimeMillis();for(int i=1;i<snapshot.length;i++){Row row=rows.get(Integer.parseInt(snapshot[i][0]));if(row!=null){if(!row.data[2].equals(snapshot[i][2]))row.changedAt=now;row.data=snapshot[i];}}}
  updatePage();
  updateVisible();
 }
 private void loadChips(){
  if(chipTabs==null)return;
  String names=MainActivity.debugViewText(activity.registerHandle(),false,12,0,0,false);
  if(names==null)return;
  String[] tabs=names.trim().split("\n");
  if(chip>=tabs.length)chip=0;
  String[] choices=supportedFormats();
  if(format>=choices.length)format=0;
  formats.setAdapter(new ArrayAdapter<>(activity,android.R.layout.simple_spinner_dropdown_item,choices));
  formats.setSelection(format);
  chipTabs.removeAllViews();
  for(int i=0;i<=tabs.length;i++){
   int index=i==tabs.length?-1:i;
   String name=index<0?"Full register editor":tabs[i];
   if(name.equals("Card Reader")||name.endsWith(" Driver")||name.equals("Program Memory"))
    name=name.substring(0,1)+name.substring(1).toLowerCase(Locale.ROOT);
   Button tab=toolButton(name,v->{chip=index;updatePage();});
   chipTabs.addView(tab);
  }
 }
 private void updatePage(){
  if(chipTabs==null || stale)return;
  for(int i=0;i<chipTabs.getChildCount();i++){
   Button tab=(Button)chipTabs.getChildAt(i);
   boolean selected=(i==chipTabs.getChildCount()-1?-1:i)==chip;
   tab.setSelected(selected);
   tab.setTypeface(selected?Typeface.DEFAULT_BOLD:Typeface.DEFAULT);
  }
  allFields.setVisibility(chip==0?View.VISIBLE:View.GONE);
  pageRows.clear();
  if(chip<0)pageRows.addAll(rows.values());
  else{
   String report=MainActivity.debugViewText(activity.registerHandle(),false,13,chip,format,allCpu);
   if(report!=null&&!report.isEmpty())for(String line:report.split("\n")){
    String[] parts=line.split("\t",3);
    int id=Integer.parseInt(parts[0]);
    Row row=id<0?bankMap:addresses.get(address(chip,id));
    if(row!=null){row.pageLabel=parts[1];row.pageValue=parts[2];pageRows.add(row);}
   }
  }
  filterRows();
  if(status!=null&&lastMessage.isEmpty())status.setText(pageRows.isEmpty()?"No exposed registers":chip<0?"Live register editor":"");
 }
 String label(Row row){return chip<0||row.pageLabel==null?row.data[1]:row.pageLabel;}
 boolean writable(Row row){
  return !stale && row.editable() && (chip<0 || (!MainActivity.running(activity.registerHandle())&&!"FI".equals(row.pageLabel)));
 }
 void filterRows(){
  ArrayList<Row> next=new ArrayList<>();String query=filter.toLowerCase(Locale.ROOT);
  for(Row row:pageRows)if(label(row).toLowerCase(Locale.ROOT).contains(query))next.add(row);
  if(!next.equals(visible)){visible.clear();visible.addAll(next);if(adapter!=null)adapter.notifyDataSetChanged();}
 }
 void updateVisible(){
  if(applyAll!=null)applyAll.setEnabled(!stale);
  if(subtitle!=null)subtitle.setText("HP-"+(stale?model:activity.toolModel()).toUpperCase(Locale.ROOT)+
    (stale?" · earlier calculator · read only":" · live values · edit in hexadecimal"));
  if(list==null)return;for(int i=0;i<list.getChildCount();i++){Object tag=list.getChildAt(i).getTag();if(tag instanceof Holder)((Holder)tag).update();}}
 int dp(float v){return Math.round(v*activity.getResources().getDisplayMetrics().density);}
 static final int SLATE=0xff263238;
/** One compact row per register like the Win32 Registers window
 *  (name, hexadecimal value, decoded value), sections ruled off, values
 *  that just changed highlighted, and Apply shown only for edited rows.
 *  The one content of this screen is hosted by whichever surface shows it
 *  now: the dialog (Debug > Registers) or the side pane's tool.
 *  Building it (re)points this editor's list, adapter and status at the new
 *  copy; only one surface shows it at a time. */

LinearLayout column;private String columnModel;
void show(){
 if(dialog!=null&&dialog.isShowing())return;
 adoptColumn();
 dialog=activity.dialogs.builder().setView(column).setPositiveButton("Close (keep drafts)",null).create();
 dialog.show();dialog.getWindow().setLayout(ViewGroup.LayoutParams.MATCH_PARENT,ViewGroup.LayoutParams.MATCH_PARENT);
 dialog.getWindow().clearFlags(android.view.WindowManager.LayoutParams.FLAG_ALT_FOCUSABLE_IM);
 refresh();filterRows();
}
/** The Registers screen hosted in the side pane, beside
 *  the live calculator. The dialog is dismissed (drafts are kept in the
 *  rows), and the existing content is reused when it is already built. */
View paneContent(){
 if(dialog!=null&&dialog.isShowing())dialog.dismiss();
 dialog=null;
 adoptColumn();
 refresh();filterRows();
 return column;
}
private void adoptColumn(){
 // The subtitle names the calculator; a model switch needs a fresh column.
 if(column!=null&&activity.currentModel().equals(columnModel)&&column.getParent() instanceof ViewGroup)
  ((ViewGroup)column.getParent()).removeView(column);
 else column=buildColumn();
}
private LinearLayout buildColumn(){
 LinearLayout column=new LinearLayout(activity);column.setOrientation(LinearLayout.VERTICAL);column.setBackgroundColor(activity.getColor(R.color.tool_surface));
 LinearLayout bar=new LinearLayout(activity);bar.setOrientation(LinearLayout.VERTICAL);bar.setBackgroundColor(SLATE);bar.setPadding(dp(16),dp(12),dp(16),dp(8));
 TextView title=new TextView(activity);title.setText("Internal registers");title.setTextSize(20);title.setTextColor(0xffffffff);title.setTypeface(Typeface.DEFAULT_BOLD);bar.addView(title);
 subtitle=new TextView(activity);subtitle.setTextColor(0xffc8d2d6);subtitle.setTextSize(13);
 subtitle.setText("HP-"+activity.currentModel().toUpperCase(Locale.ROOT)+" · live values · edit in hexadecimal");bar.addView(subtitle);
 LinearLayout tools=new LinearLayout(activity);tools.setGravity(Gravity.CENTER_VERTICAL);tools.setPadding(0,dp(6),0,0);
 EditText search=new EditText(activity);search.setSingleLine();search.setHint("Filter");search.setText(filter);search.setTextColor(0xffffffff);search.setHintTextColor(0xff90a4ae);search.setTextSize(15);
 search.setContentDescription("Filter registers");
 search.addTextChangedListener(new Watcher(){public void onTextChanged(CharSequence s,int start,int before,int count){filter=s.toString();filterRows();}});
 tools.addView(search,new LinearLayout.LayoutParams(0,LinearLayout.LayoutParams.WRAP_CONTENT,1));
 Button copy=toolButton("Copy all",v->copy()),apply=toolButton("Apply all",v->applyPending()),discard=toolButton("Discard",v->discard());
 applyAll=apply;
 tools.addView(copy);tools.addView(apply);tools.addView(discard);bar.addView(tools);
 HorizontalScrollView chipScroll=new HorizontalScrollView(activity);
 chipTabs=new LinearLayout(activity);chipScroll.addView(chipTabs);bar.addView(chipScroll);
 LinearLayout options=new LinearLayout(activity);
 formats=new Spinner(activity);formats.setContentDescription("Word format");options.addView(formats);
 formats.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
  public void onNothingSelected(AdapterView<?> parent){}
  public void onItemSelected(AdapterView<?> parent,View v,int i,long id){if(i!=format&&i==formats.getSelectedItemPosition()){format=i;updatePage();}}
 });
 allFields=new CheckBox(activity);allFields.setText("Show all CPU register fields");
 allFields.setTextColor(activity.getColor(R.color.tool_text));allFields.setChecked(allCpu);
 allFields.setOnClickListener(v->{allCpu=allFields.isChecked();updatePage();});options.addView(allFields);column.addView(options);
 column.addView(bar,0);loadChips();
 status=new TextView(activity);status.setTextSize(12);status.setTextColor(activity.getColor(R.color.register_muted));status.setPadding(dp(16),dp(6),dp(16),dp(6));
 status.setText(lastMessage.isEmpty()?"Run/Pause stays unchanged while you view or edit registers.":lastMessage);column.addView(status);
 LinearLayout heading=new LinearLayout(activity);heading.setPadding(dp(16),dp(4),dp(8),dp(4));heading.setBackgroundColor(activity.getColor(R.color.register_heading));
 String[] names={"Register","Value (hex)","Decoded"};float[] weights={.36f,.38f,.26f};
 for(int i=0;i<3;i++){TextView t=new TextView(activity);t.setText(names[i]);t.setTextSize(12);t.setTypeface(Typeface.DEFAULT_BOLD);t.setTextColor(activity.getColor(R.color.tool_secondary));heading.addView(t,new LinearLayout.LayoutParams(0,-2,weights[i]));}
 column.addView(heading);
 list=new ListView(activity);list.setItemsCanFocus(true);list.setDivider(null);adapter=new Adapter();list.setAdapter(adapter);
 list.setDescendantFocusability(ViewGroup.FOCUS_AFTER_DESCENDANTS);
 column.addView(list,new LinearLayout.LayoutParams(-1,0,1));
 columnModel=activity.currentModel();
 return column;
}
 Button toolButton(String text,View.OnClickListener click){
  Button b=new Button(activity,null,android.R.attr.borderlessButtonStyle);b.setText(text);b.setAllCaps(false);b.setTextColor(0xffffffff);b.setTextSize(13);
  b.setMinWidth(0);b.setMinimumWidth(0);b.setPadding(dp(8),0,dp(8),0);b.setOnClickListener(click);return b;
 }
 void discard(){for(Row row:rows.values())row.draft=null;stale=false;generation="";refresh();message("Drafts discarded; Run/Pause unchanged.");}
 boolean applyRows(List<Row> pending){
  refresh();if(stale){message("Stale register identity. Pending text retained.");return false;}
  int[] ids=new int[pending.size()];String[] values=new String[pending.size()];
  for(int i=0;i<pending.size();i++){Row row=pending.get(i);ids[i]=row.id();values[i]=row.draft==null?row.data[2]:row.draft;}
  String error=MainActivity.registerApply(activity.registerHandle(),generation,ids,values);
  if(error!=null){message(error);return false;}
  for(Row row:pending)row.draft=null;refresh();message("Registers written; Run/Pause unchanged.");return true;
 }
 boolean applyPending(){ArrayList<Row> pending=new ArrayList<>();for(Row row:rows.values())if(row.draft!=null)pending.add(row);return pending.isEmpty()||applyRows(pending);}
 void applyOne(Row row,String text){
  if(!writable(row))return;
  row.draft=text;
  if(row.separate())for(Row other:rows.values())if(other!=row&&other.draft!=null){message("Apply HEPAX relocation separately. Apply or discard other drafts first.");return;}
  applyRows(Collections.singletonList(row));
 }
 void copy(){
  String[][] snapshot=MainActivity.registerSnapshot(activity.registerHandle());if(snapshot==null){message("Cannot copy registers.");return;}
  StringBuilder text=new StringBuilder("Registers: ").append(snapshot[0][1]).append('\n');
  for(int i=1;i<snapshot.length;i++){String[] row=snapshot[i];if(row[6].equals("1"))text.append('\n');text.append(row[1]).append(" = ").append(row[2]);if(!row[3].isEmpty())text.append("  ").append(row[3]);text.append('\n');}
  android.content.ClipboardManager clipboard=(android.content.ClipboardManager)activity.getSystemService(Context.CLIPBOARD_SERVICE);clipboard.setPrimaryClip(ClipData.newPlainText("All registers",text));message("All live register rows copied, including filtered rows.");
 }
 void resolve(String action,Runnable proceed){resolve(action,proceed,false);}
 void resolve(String action,Runnable proceed,boolean replacing){
  refresh();if(!dirty()){proceed.run();return;}if(guardOpen)return;guardOpen=true;
  AlertDialog guard=activity.dialogs.builder().setTitle("Pending register edits").setMessage("Apply or discard edits before "+action+".")
   .setPositiveButton("Apply",null).setNegativeButton("Discard",(d,w)->{if(!replacing)discard();proceed.run();}).setNeutralButton("Cancel",null).create();
  guardDialog=guard;guard.setOnDismissListener(d->{guardOpen=false;guardDialog=null;});guard.show();guard.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(!stale);
  guard.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
   if(!activity.dialogs.current(guard))return;
   if(applyPending()){guard.dismiss();proceed.run();}else guard.setMessage(lastMessage);
  });
 }
 void close(){if(guardDialog!=null)guardDialog.dismiss();if(dialog!=null)dialog.dismiss();dialog=null;list=null;adapter=null;status=subtitle=null;applyAll=null;column=null;}
 abstract static class Watcher implements TextWatcher {public void beforeTextChanged(CharSequence s,int start,int count,int after){}public void afterTextChanged(Editable text){}}
 final class Holder {
  final LinearLayout root,line;final View rule;final TextView label,current;final EditText input;final Button apply;Row row;boolean binding;int position;
  Holder(){
   root=new LinearLayout(activity);root.setOrientation(LinearLayout.VERTICAL);root.setTag(this);
   rule=new View(activity);rule.setBackgroundColor(activity.getColor(R.color.tool_rule));root.addView(rule,new LinearLayout.LayoutParams(-1,Math.max(1,dp(1))));
   line=new LinearLayout(activity);line.setGravity(Gravity.CENTER_VERTICAL);line.setPadding(dp(16),dp(2),dp(8),dp(2));line.setMinimumHeight(dp(44));root.addView(line);
   label=new TextView(activity);label.setTextSize(14);label.setTextColor(activity.getColor(R.color.tool_text));label.setMaxLines(2);label.setEllipsize(TextUtils.TruncateAt.END);
   input=new EditText(activity);input.setSingleLine();input.setTypeface(Typeface.MONOSPACE);input.setTextSize(14);input.setTextColor(activity.getColor(R.color.tool_text));
   input.setInputType(android.text.InputType.TYPE_CLASS_TEXT|android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS|android.text.InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS);
   input.setFilters(new InputFilter[]{new InputFilter.LengthFilter(128)});input.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_DONE);
   input.setPadding(dp(6),dp(6),dp(6),dp(6));input.setBackgroundColor(0x00000000);
   current=new TextView(activity);current.setTypeface(Typeface.MONOSPACE);current.setTextSize(12);current.setTextColor(activity.getColor(R.color.register_muted));current.setSingleLine();current.setEllipsize(TextUtils.TruncateAt.END);
   apply=new Button(activity,null,android.R.attr.buttonStyleSmall);apply.setText("Apply");apply.setAllCaps(false);apply.setVisibility(View.GONE);
   line.addView(label,new LinearLayout.LayoutParams(0,-2,.36f));line.addView(input,new LinearLayout.LayoutParams(0,-2,.38f));
   line.addView(current,new LinearLayout.LayoutParams(0,-2,.26f));line.addView(apply,new LinearLayout.LayoutParams(-2,-2));
   input.addTextChangedListener(new Watcher(){public void onTextChanged(CharSequence s,int start,int before,int count){if(!binding&&row!=null){row.draft=s.toString();update();}}});
   input.setOnEditorActionListener((v,action,event)->{if(row!=null&&row.draft!=null&&row.editable()&&!stale){applyOne(row,input.getText().toString());return true;}return false;});
   apply.setOnClickListener(v->{if(row!=null)applyOne(row,input.getText().toString());});
  }
  void bind(Row value){if(row!=value){input.clearFocus();row=value;binding=true;input.setText(row.draft==null?row.data[2]:row.draft);binding=false;}update();}
  void update(){
   if(row==null)return;boolean gap=row.data[6].equals("1");
   rule.setVisibility(gap&&position>0?View.VISIBLE:View.GONE);
   label.setText(RegisterEditor.this.label(row));label.setTypeface(gap?Typeface.DEFAULT_BOLD:Typeface.DEFAULT);
   input.setContentDescription(RegisterEditor.this.label(row)+" hexadecimal");
   input.setEnabled(writable(row)&&!stale);input.setTextColor(activity.getColor(row.editable()?R.color.tool_text:R.color.register_muted));
   boolean pending=row.draft!=null&&!row.draft.equals(row.data[2]);
   apply.setVisibility(pending&&row.editable()?View.VISIBLE:View.GONE);apply.setEnabled(writable(row)&&!stale);
   current.setText(stale?"previous configuration":pending?"live "+row.data[2]:chip<0?row.data[3]:row.pageValue);
   long age=android.os.SystemClock.uptimeMillis()-row.changedAt;
   line.setBackgroundColor(activity.getColor(pending?R.color.register_draft:row.changedAt!=0&&age<1200?R.color.register_change:position%2==1?R.color.register_stripe:R.color.tool_surface));
   if(row.draft==null&&!input.hasFocus()&&!row.data[2].contentEquals(input.getText())){binding=true;input.setText(row.data[2]);binding=false;}
  }
 }
 final class Adapter extends BaseAdapter {
  public int getCount(){return visible.size();}public Object getItem(int position){return visible.get(position);}public long getItemId(int position){return visible.get(position).id();}
  public View getView(int position,View view,ViewGroup parent){Holder holder=view==null?new Holder():(Holder)view.getTag();holder.position=position;holder.bind(visible.get(position));return holder.root;}
 }
}
