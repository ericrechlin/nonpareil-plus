/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.app.AlertDialog;
import android.content.DialogInterface;
import android.content.DialogInterface.OnClickListener;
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

 private final class Target {
  final long handle=activity.registerHandle();
  final String model=activity.currentModel();
  final String tool=handle==0?model:activity.toolModel();
 }
 boolean current(DialogInterface dialog){
  Target t=targets.get(dialog);
  return t!=null&&t.handle==activity.registerHandle()&&t.model.equals(activity.currentModel())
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
   @Override public AlertDialog create(){
    AlertDialog d=super.create();
    targets.put(d,new Target());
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
