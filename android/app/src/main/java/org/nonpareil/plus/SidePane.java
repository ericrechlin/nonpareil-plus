/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.content.Context;
import android.graphics.Color;
import android.graphics.Typeface;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.util.ArrayList;

/** The optional large-screen side pane; now
 * it is offered on every device. View &#8250;
 *  Side pane shows one of the tool screens beside the live calculator: the
 *  Back faceplate, Printer, the debugger (whose Registers/Debugging/Disassembly/RAM
 *  tabs replaced the separate Registers pane), the
 *  Card Library, the Program Library and Programs.
 * The pager's pages keep their contents and every menu item still reaches
 * its screen; with the pane open a tool opens beside the calculator instead
 * of on top of it (the handset layout is the unchanged baseline when
 * the pane is closed). The calculator is never paused or replaced by the
 * pane: it stays live and touchable beside it.
 *
 * The pane hosts anything that registers itself as a Tool in
 * MainActivity.sidePaneTools(); it knows nothing about where a tool's data
 * comes from, and a tool knows nothing about the pane beyond building a
 * content view.
 */
final class SidePane extends LinearLayout {
 /** A screen the pane can host. Ids are stable: the remembered tool and
  *  tests use them. All methods run on the UI thread, like the app. */
 interface Tool {
  /** Stable id of the tool (MainActivity's PANE_* constants). */
  int id();
  /** The tab's label, also its row in tests. */
  String label();
  /** Whether the tool applies to the current calculator now (the tab shows only then). */
  boolean available();
  /** Content for the side pane or its full-screen page. */
  View content(boolean pane);
 }
 /** The registered tools, in tab order. */
 final ArrayList<Tool> tools;
 private final MainActivity activity;
 private final LinearLayout tabRow;
 private final FrameLayout content;
 private int tool;
 /** True while the pane is shown (set by open/close, read by the activity). */
 private boolean shown;
 SidePane(MainActivity owner,ArrayList<Tool> registered){
  super((Context)owner);
  activity=owner;tools=registered;
  tabRow=new LinearLayout(activity);
  content=new FrameLayout(activity);
  setOrientation(LinearLayout.VERTICAL);
  setBackgroundColor(Color.rgb(24,24,24));
  // The pane owns the screen edge it touches (right, or left when swapped); its
  // left edge lies beside the calculator.
  setOnApplyWindowInsetsListener((v,insets)->{
   inset=insets;pad();
   return insets;
  });
  tabRow.setOrientation(LinearLayout.HORIZONTAL);
  strip=new HorizontalScrollView(activity);
  strip.setHorizontalScrollBarEnabled(false);
  strip.addView(tabRow);
  strip.setBackgroundColor(Color.rgb(38,50,56));
  addView(strip,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,LinearLayout.LayoutParams.WRAP_CONTENT));
  addView(content,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT,0,1f));
  setVisibility(GONE);
 }
 private WindowInsets inset;private boolean left;private HorizontalScrollView strip;
 /** The pane on the left takes the screen's left edge, and its tabs start clear of the menu button. */
 void side(boolean onLeft,int menuSpace){left=onLeft;if(strip!=null)strip.setPadding(onLeft?menuSpace:0,0,0,0);pad();}
 private void pad(){
  if(inset==null)return;
  setPadding(left?inset.getSystemWindowInsetLeft():0,inset.getSystemWindowInsetTop(),left?0:inset.getSystemWindowInsetRight(),inset.getSystemWindowInsetBottom());
 }
 /** The pane's width for the current window (MainActivity's rule). */
 void resize(){
  LinearLayout.LayoutParams lp=(LinearLayout.LayoutParams)getLayoutParams();
  if(lp!=null&&lp.width!=activity.sidePaneWidth()){lp.width=activity.sidePaneWidth();setLayoutParams(lp);}
 }
 /** Show the pane with the tool of that id (the first available one when it
  *  does not apply). Re-selecting a tool rebuilds its content. */
 void open(int wanted){
  if(tool==0||tool!=wanted||!available(tool))tool=pick(wanted);
  setVisibility(VISIBLE);shown=true;
  fillTabs();fillContent();
 }
 void close(){
  if(!shown)return;
  setVisibility(GONE);shown=false;
  content.removeAllViews();
 }
 /** Whether the pane is shown at all. */
 boolean open(){return shown;}
 /** The shown tool's id, or 0 when closed. */
 int tool(){return shown?tool:0;}
 /** Whether the pane is showing that tool now. */
 boolean showing(int id){return shown&&tool==id;}
 /** Availability changed (a model or skin switch): keep or repair the
  *  selection and rebuild the content for the new calculator. */
 void refresh(){
  if(!shown)return;
  if(!available(tool))tool=pick(0);
  fillTabs();fillContent();
 }
 /** Update the tabs after a module change. Keep the current view when its
  *  tool still applies so, for example, an open program keeps its scroll position. */
 void refreshTabs(){
  if(!shown)return;
  if(!available(tool)){
   tool=pick(0);
   sidePaneSelected(tool);
   fillContent();
  }
  fillTabs();
 }
 /** Remembered choice in the preferences (the activity owns the keys). */
 void sidePaneSelected(int id){activity.getPreferences(0).edit().putInt(MainActivity.SIDE_PANE_TOOL,id).apply();}
 private boolean available(int id){
  for(Tool t:tools)if(t.id()==id)return t.available();
  return false;
 }
 private int pick(int wanted){
  if(available(wanted))return wanted;
  for(Tool t:tools)if(t.available())return t.id();
  return 0;
 }
 private void fillTabs(){
  tabRow.removeAllViews();
  for(Tool t:tools){
   if(!t.available())continue;
   TextView tab=new TextView(activity);
   tab.setText(t.label());
   tab.setAllCaps(false);
   tab.setTextSize(12);
   tab.setTypeface(tool==t.id()?Typeface.DEFAULT_BOLD:Typeface.DEFAULT);
   tab.setTextColor(tool==t.id()?Color.WHITE:Color.rgb(176,190,197));
   tab.setBackgroundColor(tool==t.id()?Color.rgb(55,71,79):Color.TRANSPARENT);
   int pad=activity.dp(14);
   tab.setPadding(pad,activity.dp(10),pad,activity.dp(10));
   tab.setGravity(Gravity.CENTER_VERTICAL);
   tab.setClickable(true);
   tab.setContentDescription("Side pane: "+t.label());
   tab.setOnClickListener(v->{open(t.id());sidePaneSelected(t.id());});
   // Menu selections and restored tools can be outside the visible strip.
   if(tool==t.id())tab.addOnLayoutChangeListener((v,l,top,r,b,ol,ot,or,ob)->
     strip.scrollTo((l+r-strip.getWidth()+strip.getPaddingLeft())/2,0));
   tabRow.addView(tab,new LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT,LinearLayout.LayoutParams.MATCH_PARENT));
  }
 }
 private void fillContent(){
  content.removeAllViews();
  for(Tool t:tools)if(t.id()==tool){
   View view=t.content(true);
   if(view.getParent() instanceof ViewGroup)((ViewGroup)view.getParent()).removeView(view);
   content.addView(view,new FrameLayout.LayoutParams(FrameLayout.LayoutParams.MATCH_PARENT,FrameLayout.LayoutParams.MATCH_PARENT));
   break;
  }
 }
}
