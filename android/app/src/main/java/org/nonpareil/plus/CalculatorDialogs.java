/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.app.AlertDialog;
import android.content.DialogInterface;
import android.content.DialogInterface.OnClickListener;
import android.view.View;
import android.view.ViewGroup;
import android.widget.EditText;
import java.lang.ref.WeakReference;
import java.util.Set;
import android.widget.ListAdapter;
import java.util.ArrayList;
import java.util.WeakHashMap;

/** Dialogs belong to the session that asked the question. A launcher shortcut can
 *  replace it while the activity is away, even after Android has queued a click. */
final class CalculatorDialogs {
 private final MainActivity activity;
 // A dismissed dialog needs no strong reference. Its own dismissal listeners still run.
 private final WeakHashMap<AlertDialog,Target> targets=new WeakHashMap<>();

 CalculatorDialogs(MainActivity activity){this.activity=activity;}

 // Modal editors can still be on screen when a shortcut arrives. Keep only
 // weak references here so a dismissed field cannot retain its dialog.
 static final Object DESTINATION=new Object();
 private static final class Input {
  final WeakReference<EditText> field;
  final String initial;
  Input(EditText view){field=new WeakReference<>(view);initial=view.getText().toString();}
  boolean changed(){
   EditText view=field.get();
   return view!=null&&view.isShown()&&!initial.contentEquals(view.getText());
  }
 }
 void collectEdits(Set<String> names){
  for(AlertDialog d:new ArrayList<>(targets.keySet())){
   Target t=targets.get(d);
   if(t==null||!d.isShowing()||activity.programMemory.owns(d)||
      (activity.registerEditor!=null&&d==activity.registerEditor.dialog))continue;
   for(Input input:t.inputs)if(input.changed()){names.add(t.title);break;}
  }
 }
 // A firmware key can change the calculator before we can ask. Leave
 // the old inputs selectable, but revoke every command in that dialog.
 private static void freeze(View view){
  if(view instanceof EditText){
   ((EditText)view).setKeyListener(null);
   ((EditText)view).setTextIsSelectable(true);
  }else if(view instanceof ViewGroup){
   ViewGroup group=(ViewGroup)view;
   for(int i=0;i<group.getChildCount();i++)freeze(group.getChildAt(i));
  }else if(view.isClickable())view.setEnabled(false);
 }
 void boardChanged(String earlier){
  for(AlertDialog d:new ArrayList<>(targets.keySet())){
   Target t=targets.get(d);
   if(t==null||t.held)continue;
   if(d.isShowing()&&!activity.programMemory.owns(d)&&d!=activity.registerEditor.dialog){
    for(Input input:t.inputs)if(input.changed()){t.held=true;break;}
   }
   if(t.held){
    d.setTitle(t.title+" - HP-"+earlier+" (read only)");
    freeze(d.getWindow().getDecorView());
    android.widget.Button discard=d.getButton(DialogInterface.BUTTON_NEGATIVE);
    if(discard!=null){
     discard.setVisibility(View.VISIBLE);discard.setEnabled(true);
     discard.setText("Discard edits");discard.setOnClickListener(v->d.cancel());
    }
    d.setCancelable(false);
   }else{
    targets.remove(d);
    if(d.isShowing())d.cancel();
   }
  }
 }
 private final class Target {
  final ArrayList<Input> inputs=new ArrayList<>();
  String title;
  boolean held;
  void remember(View view){
   if(view instanceof EditText&&view.getTag()!=DESTINATION)inputs.add(new Input((EditText)view));
   if(view instanceof ViewGroup){
    ViewGroup group=(ViewGroup)view;
    for(int i=0;i<group.getChildCount();i++)remember(group.getChildAt(i));
   }
  }
  final long handle=activity.registerHandle();
  final String model=activity.currentModel();
  final String tool=handle==0?model:activity.toolModel();
 }
 boolean current(DialogInterface dialog){
  Target t=targets.get(dialog);
  return t!=null&&!t.held&&t.handle==activity.registerHandle()&&t.model.equals(activity.currentModel())
    &&(t.handle==0||t.tool.equals(activity.toolModel()));
 }
 void close(){
  ArrayList<AlertDialog> old=new ArrayList<>(targets.keySet());
  targets.clear(); // Invalidate even a return to the same model and a reused native address.
  for(AlertDialog d:old)if(d.isShowing())d.cancel(); // release staged imports
 }
 private OnClickListener guard(OnClickListener action){
  return action==null?null:(d,w)->{if(current(d))action.onClick(d,w);};
 }

 AlertDialog.Builder builder(){
  return new AlertDialog.Builder(activity){
   private View content;
   private String title="Calculator dialog";
   @Override public AlertDialog.Builder setTitle(CharSequence text){
    if(text!=null)title=text.toString();
    return super.setTitle(text);
   }
   @Override public AlertDialog.Builder setView(View view){
    content=view;
    return super.setView(view);
   }
   @Override public AlertDialog create(){
    AlertDialog d=super.create();
    Target target=new Target();target.title=title;target.remember(content);
    targets.put(d,target);
    return d;
   }
   @Override public AlertDialog.Builder setPositiveButton(CharSequence label,OnClickListener action){
    return super.setPositiveButton(label,guard(action));
   }
   @Override public AlertDialog.Builder setNegativeButton(CharSequence label,OnClickListener action){
    return super.setNegativeButton(label,guard(action));
   }
   @Override public AlertDialog.Builder setNeutralButton(CharSequence label,OnClickListener action){
    return super.setNeutralButton(label,guard(action));
   }
   @Override public AlertDialog.Builder setItems(CharSequence[] labels,OnClickListener action){
    return super.setItems(labels,guard(action));
   }
   @Override public AlertDialog.Builder setSingleChoiceItems(CharSequence[] labels,int checked,OnClickListener action){
    return super.setSingleChoiceItems(labels,checked,guard(action));
   }
   @Override public AlertDialog.Builder setSingleChoiceItems(ListAdapter adapter,int checked,OnClickListener action){
    return super.setSingleChoiceItems(adapter,checked,guard(action));
   }
   @Override public AlertDialog.Builder setMultiChoiceItems(CharSequence[] labels,boolean[] checked,DialogInterface.OnMultiChoiceClickListener action){
    return super.setMultiChoiceItems(labels,checked,(d,w,on)->{if(current(d))action.onClick(d,w,on);});
   }
  };
 }
}
