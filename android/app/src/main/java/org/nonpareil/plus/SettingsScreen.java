/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.app.Activity;
import android.app.Dialog;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MenuItem;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowInsets;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toolbar;

import java.util.List;

/** Every setting on one full-screen page: a header per group, a switch for each on/off setting and
 *  the current value under each choice. The rows are the application's menu items, so a tap here
 *  does exactly what the menu command does and stores it under the same key. */
final class SettingsScreen extends Dialog {
 /** A group of settings and the menu items it offers, in order. */
 static final class Group {
  final String title;final List<MenuItem> items;
  Group(String title,List<MenuItem> items){this.title=title;this.items=items;}
 }
 interface Host {
  /** The groups as they stand now: visibility, enabled and checked state are read from the items. */
  List<Group> groups();
  /** The current value of a setting that is a choice, or null. */
  String value(int id);
  void choose(int id);
 }

 private final Activity activity;
 private final Host host;
 LinearLayout list;
 ScrollView scroll;

 SettingsScreen(Activity activity,Host host){
  super(activity,R.style.Nonpareil);
  this.activity=activity;this.host=host;
  setOwnerActivity(activity);
 }

 @Override protected void onCreate(Bundle saved){
  super.onCreate(saved);
  requestWindowFeature(Window.FEATURE_NO_TITLE);
  LinearLayout root=new LinearLayout(activity);root.setOrientation(LinearLayout.VERTICAL);
  Toolbar bar=new Toolbar(getContext());
  bar.setTitle("Settings");bar.setTitleTextColor(Color.WHITE);
  TypedValue up=new TypedValue();getContext().getTheme().resolveAttribute(android.R.attr.homeAsUpIndicator,up,true);
  android.graphics.drawable.Drawable arrow=getContext().getDrawable(up.resourceId).mutate();arrow.setTint(Color.WHITE);
  bar.setNavigationIcon(arrow);bar.setNavigationContentDescription("Back");
  bar.setNavigationOnClickListener(v->dismiss());
  LinearLayout header=new LinearLayout(activity);header.setBackgroundColor(activity.getColor(R.color.chrome));
  header.addView(bar,new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,ViewGroup.LayoutParams.WRAP_CONTENT));
  root.addView(header);
  scroll=new ScrollView(activity);
  list=new LinearLayout(getContext());list.setOrientation(LinearLayout.VERTICAL);
  scroll.addView(list);
  root.addView(scroll,new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,0,1));
  // Edge to edge on recent Android: keep the header and the last row clear of the system bars.
  root.setOnApplyWindowInsetsListener((v,insets)->{
   int left,top,right,bottom;
   if(Build.VERSION.SDK_INT>=30){
    Insets bars=insets.getInsets(WindowInsets.Type.systemBars()|WindowInsets.Type.displayCutout());
    left=bars.left;top=bars.top;right=bars.right;bottom=bars.bottom;
   }else{
    left=insets.getSystemWindowInsetLeft();top=insets.getSystemWindowInsetTop();
    right=insets.getSystemWindowInsetRight();bottom=insets.getSystemWindowInsetBottom();
   }
   header.setPadding(left,top,right,0);scroll.setPadding(left,0,right,bottom);
   return insets;
  });
  setContentView(root);
  getWindow().setLayout(ViewGroup.LayoutParams.MATCH_PARENT,ViewGroup.LayoutParams.MATCH_PARENT);
  rebuild();
 }

 /** A choice's own list has closed, or the calculator behind has changed: show what is set now. */
 @Override public void onWindowFocusChanged(boolean focused){super.onWindowFocusChanged(focused);if(focused)rebuild();}

 void rebuild(){
  if(list==null)return;
  int y=scroll.getScrollY();
  list.removeAllViews();
  for(Group group:host.groups()){
   boolean titled=false;
   for(MenuItem item:group.items){
    if(!item.isVisible())continue;
    if(!titled){list.addView(heading(group.title));titled=true;}
    list.addView(row(item));
   }
  }
  scroll.post(()->scroll.scrollTo(0,y));
 }

 private int dp(int value){return Math.round(value*activity.getResources().getDisplayMetrics().density);}

 private TextView heading(String text){
  TextView heading=new TextView(getContext());heading.setText(text);
  heading.setTextSize(14);heading.setTypeface(Typeface.DEFAULT_BOLD);
  heading.setTextColor(activity.getColor(R.color.menu_section));
  heading.setPadding(dp(16),dp(20),dp(16),dp(4));
  if(Build.VERSION.SDK_INT>=28)heading.setAccessibilityHeading(true);
  return heading;
 }

 private View row(MenuItem item){
  final int id=item.getItemId();
  boolean enabled=item.isEnabled(),checkable=item.isCheckable();
  LinearLayout row=new LinearLayout(getContext());row.setGravity(Gravity.CENTER_VERTICAL);
  row.setTag(id);row.setMinimumHeight(dp(56));row.setPadding(dp(16),dp(8),dp(16),dp(8));
  LinearLayout text=new LinearLayout(getContext());text.setOrientation(LinearLayout.VERTICAL);
  TextView title=new TextView(getContext());title.setText(item.getTitle());title.setTextSize(16);
  title.setTextColor(enabled?activity.getColor(R.color.tool_text):Color.rgb(158,158,158));
  text.addView(title);
  String value=host.value(id);
  if(value!=null){
   TextView summary=new TextView(getContext());summary.setText(value);summary.setTextSize(14);
   summary.setTextColor(Color.rgb(128,128,128));
   text.addView(summary);
  }
  row.addView(text,new LinearLayout.LayoutParams(0,ViewGroup.LayoutParams.WRAP_CONTENT,1));
  if(checkable){
   Switch toggle=new Switch(getContext());toggle.setChecked(item.isChecked());toggle.setEnabled(enabled);
   toggle.setClickable(false);toggle.setFocusable(false);toggle.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
   row.addView(toggle);
  }
  row.setContentDescription(item.getTitle()+(checkable?(item.isChecked()?", on":", off"):value!=null?", "+value:"")+(enabled?"":", not available"));
  if(enabled){
   TypedValue ripple=new TypedValue();getContext().getTheme().resolveAttribute(android.R.attr.selectableItemBackground,ripple,true);
   row.setBackgroundResource(ripple.resourceId);
   row.setOnClickListener(v->{host.choose(id);rebuild();});
  }
  return row;
 }
}
