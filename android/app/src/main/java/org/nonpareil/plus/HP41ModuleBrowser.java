/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.app.AlertDialog;
import android.content.Intent;
import android.graphics.Typeface;
import android.net.Uri;
import android.text.Editable;
import android.text.TextUtils;
import android.text.TextWatcher;
import android.view.View;
import android.view.ViewGroup;
import android.widget.*;
import java.util.ArrayList;

/** The HP-41 Modules Browser on Android, opened by a port's
 *  "Browse Modules…": the bundled modules (name, author, publish
 *  date and a shortened description; third-party ones first, with an HP /
 *  third party / all filter and a search), everything known about the one
 *  selected below the list, and a link to its manual on
 *  literature.hpcalc.org when there is one, else to the module's page on
 *  hp41.org when hp41.org's list links one. A splitter between the list and
 *  the details sizes them (drag it), remembered as "browser-split". Select puts the module in the
 *  port's drop-down, picked, and makes it the most recent third-party module;
 *  Cancel closes. The catalog, filter and details are
 *  native/hp41_module_browser.c's, shared with Win32 and the Web. UI thread
 *  only. */
final class HP41ModuleBrowser {
 static final String[] FILTERS={"Third-party modules","HP modules","All modules"};
 static final int[] FILTER_CODES={2,1,0};   /* moduleBrowserShows: 0 all, 1 HP, 2 third party */
 /** Catalog rows: file, "1"/"0" (HP's), name, author, date, short description, manual, manual URL,
  *  "1"/"0" (available: bundled; the rest of hp41.org's list is shown, not selectable). */
 static String[] catalog;
 static int rows(){return catalog==null?0:catalog.length/9;}
 static String field(int row,int k){return catalog[9*row+k];}
 static boolean available(int row){return row>=0&&"1".equals(field(row,8));}

 final HP41Modules modules;
 final int port;
 AlertDialog dialog;
 Spinner filter;EditText search;ListView list;TextView details,manual;
 /** The splitter and the list's share of the room the list and the details share (0.1 to 0.9). */
 View splitter;ScrollView detailScroll;float split;
 static final String SPLIT="browser-split";
 static final float SPLIT_DEFAULT=0.6f;
 /** The catalog rows shown, in order, and the one selected (-1: none). */
 final ArrayList<Integer> shown=new ArrayList<>();
 int selected=-1;
 HP41ModuleBrowser(HP41Modules owner,int port){modules=owner;this.port=port;if(catalog==null)catalog=MainActivity.moduleCatalog();}
 int dp(float v){return modules.dp(v);}

 void show(){
  MainActivity a=modules.activity;
  LinearLayout root=new LinearLayout(a);root.setOrientation(LinearLayout.VERTICAL);root.setPadding(dp(12),dp(4),dp(12),0);
  LinearLayout top=new LinearLayout(a);top.setOrientation(LinearLayout.HORIZONTAL);
  filter=new Spinner(a);filter.setContentDescription("Show");
  filter.setAdapter(new ArrayAdapter<>(a,android.R.layout.simple_spinner_dropdown_item,FILTERS));
  top.addView(filter,new LinearLayout.LayoutParams(0,ViewGroup.LayoutParams.WRAP_CONTENT,1));
  search=new EditText(a);search.setHint("Search");search.setSingleLine(true);search.setTextSize(14);
  top.addView(search,new LinearLayout.LayoutParams(0,ViewGroup.LayoutParams.WRAP_CONTENT,1));
  root.addView(top);
  list=new ListView(a);list.setChoiceMode(ListView.CHOICE_MODE_SINGLE);list.setContentDescription("Modules");
  split=Math.max(0.1f,Math.min(0.9f,modules.prefs().getFloat(SPLIT,SPLIT_DEFAULT)));
  root.addView(list,new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,0,split));
  splitter=new View(a){
   final android.graphics.Paint grip=new android.graphics.Paint();
   @Override protected void onDraw(android.graphics.Canvas c){
    grip.setColor(a.getColor(R.color.tool_rule));
    float w=dp(40),h=dp(3),x=(getWidth()-w)/2f,y=(getHeight()-h)/2f;
    c.drawRoundRect(x,y,x+w,y+h,h/2,h/2,grip);
   }
  };
  splitter.setContentDescription("Splitter: drag to size the list and the details");
  splitter.setOnTouchListener(new View.OnTouchListener(){
   float downY,downList,both;
   @Override public boolean onTouch(View v,android.view.MotionEvent e){
    switch(e.getActionMasked()){
     case android.view.MotionEvent.ACTION_DOWN:
      downY=e.getRawY();downList=list.getHeight();both=list.getHeight()+detailScroll.getHeight();
      v.getParent().requestDisallowInterceptTouchEvent(true);return true;
     case android.view.MotionEvent.ACTION_MOVE:
      if(both>0)setSplit((downList+e.getRawY()-downY)/both);return true;
     case android.view.MotionEvent.ACTION_UP:case android.view.MotionEvent.ACTION_CANCEL:
      modules.prefs().edit().putFloat(SPLIT,split).apply();v.performClick();return true;
    }
    return false;
   }
  });
  root.addView(splitter,new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,dp(20)));
  manual=new TextView(a);manual.setTextSize(14);manual.setPadding(0,dp(6),0,dp(2));
  manual.setTextColor(a.getColor(R.color.module_heading));manual.setPaintFlags(manual.getPaintFlags()|android.graphics.Paint.UNDERLINE_TEXT_FLAG);
  manual.setOnClickListener(v->openManual());
  root.addView(manual);
  details=new TextView(a);details.setTextSize(13);details.setTextIsSelectable(true);details.setTextColor(a.getColor(R.color.tool_text));
  detailScroll=new ScrollView(a);detailScroll.addView(details);
  root.addView(detailScroll,new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,0,1-split));
  list.setOnItemClickListener((p,v,position,id)->select(shown.get(position)));
  filter.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener(){
   public void onItemSelected(AdapterView<?> p,View v,int position,long id){fill();}
   public void onNothingSelected(AdapterView<?> p){}
  });
  search.addTextChangedListener(new TextWatcher(){
   public void beforeTextChanged(CharSequence s,int st,int c,int af){}
   public void onTextChanged(CharSequence s,int st,int b,int c){}
   public void afterTextChanged(Editable s){fill();}
  });
  dialog=a.dialogs.builder().setTitle("HP-41 Modules Browser").setView(root)
   .setPositiveButton("Select",null).setNegativeButton("Cancel",null).create();
  dialog.setOnShowListener(d->dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{if(a.dialogs.current(d))choose();}));
  dialog.show();
  dialog.getWindow().setLayout(ViewGroup.LayoutParams.MATCH_PARENT,ViewGroup.LayoutParams.MATCH_PARENT);
  fill();
 }
 /** The list's share of the room it shares with the details (the manual link between them keeps its height). */
 void setSplit(float share){
  split=Math.max(0.1f,Math.min(0.9f,share));
  ((LinearLayout.LayoutParams)list.getLayoutParams()).weight=split;
  ((LinearLayout.LayoutParams)detailScroll.getLayoutParams()).weight=1-split;
  list.requestLayout();detailScroll.requestLayout();
 }
 /** The rows the filter and the search show, keeping the selection when it is still shown. */
 void fill(){
  if(list==null)return;
  int code=FILTER_CODES[Math.max(0,filter.getSelectedItemPosition())];
  String text=search.getText().toString();
  shown.clear();
  for(int i=0;i<rows();i++)if(MainActivity.moduleBrowserShows(i,code,text))shown.add(i);
  list.setAdapter(new BaseAdapter(){
   public int getCount(){return shown.size();}
   public Object getItem(int p){return field(shown.get(p),2);}
   public long getItemId(int p){return shown.get(p);}
   public View getView(int p,View old,ViewGroup parent){return row(shown.get(p));}
  });
  int keep=shown.indexOf(selected);
  select(keep>=0?selected:shown.isEmpty()?-1:shown.get(0));
 }
 /** One row: Module Name and Publish Date, Author, Description (shortened). */
 View row(int i){
  MainActivity a=modules.activity;
  LinearLayout r=new LinearLayout(a);r.setOrientation(LinearLayout.VERTICAL);r.setPadding(dp(6),dp(6),dp(6),dp(6));
  if(i==selected)r.setBackgroundColor(a.getColor(R.color.module_card));
  LinearLayout first=new LinearLayout(a);
  TextView name=new TextView(a);name.setText(field(i,2));name.setTypeface(Typeface.DEFAULT_BOLD);name.setTextColor(a.getColor(available(i)?R.color.tool_text:R.color.tool_secondary));name.setTextSize(15);
  first.addView(name,new LinearLayout.LayoutParams(0,ViewGroup.LayoutParams.WRAP_CONTENT,1));
  TextView date=new TextView(a);date.setText(field(i,4));date.setTextColor(a.getColor(R.color.tool_secondary));date.setTextSize(13);
  first.addView(date);
  r.addView(first);
  if(!field(i,3).isEmpty()){TextView author=new TextView(a);author.setText(field(i,3));author.setTextColor(a.getColor(R.color.tool_secondary));author.setTextSize(13);r.addView(author);}
  TextView description=new TextView(a);description.setText(field(i,5));description.setTextColor(a.getColor(R.color.module_detail));description.setTextSize(13);
  description.setMaxLines(1);description.setEllipsize(TextUtils.TruncateAt.END);r.addView(description);
  r.setContentDescription(field(i,2));
  return r;
 }
 void select(int i){
  selected=i;
  details.setText(i<0?"":MainActivity.moduleDetails(i));
  boolean hasManual=i>=0&&!field(i,7).isEmpty();
  manual.setVisibility(hasManual?View.VISIBLE:View.GONE);
  /* literature.hpcalc.org's manual when there is one, else the module's page on hp41.org */
  if(hasManual){String site=manualSite(field(i,7));manual.setText("literature.hpcalc.org".equals(site)?"Manual: "+field(i,6)+" (literature.hpcalc.org)":"Open manual ("+site+")");}
  if(dialog!=null&&dialog.getButton(AlertDialog.BUTTON_POSITIVE)!=null)dialog.getButton(AlertDialog.BUTTON_POSITIVE).setEnabled(available(i));
  if(list.getAdapter()!=null)((BaseAdapter)list.getAdapter()).notifyDataSetChanged();
  int at=shown.indexOf(i);if(at>=0)list.setItemChecked(at,true);
 }
 /** hp41.org's library pages, which it serves over http only. */
 /** The manual's site, for its button: literature.hpcalc.org, hp41.org (http), systemyde.com or calc.fjk.ch. */
 static String manualSite(String url){
  for(String[] s:new String[][]{{"https://literature.hpcalc.org/","literature.hpcalc.org"},{"http://www.hp41.org/","hp41.org"},
    {"http://hp41.org/","hp41.org"},{"https://www.systemyde.com/","systemyde.com"},{"https://calc.fjk.ch/","calc.fjk.ch"}})
   if(url.startsWith(s[0]))return s[1];
  return null;
 }
 /** The manual's page, in the browser the user chose. */
 String lastManual;
 void openManual(){
  if(selected<0)return;
  String url=field(selected,7);
  if(manualSite(url)==null)return;
  lastManual=url;
  try{modules.activity.startActivity(new Intent(Intent.ACTION_VIEW,Uri.parse(url)));}
  catch(android.content.ActivityNotFoundException e){modules.say("No browser to open "+url);}
 }
 /** Select: the module goes in the port's drop-down, picked. */
 void choose(){
  if(!available(selected))return;
  dialog.dismiss();
  modules.picked(port,field(selected,0),field(selected,2));
 }
}
