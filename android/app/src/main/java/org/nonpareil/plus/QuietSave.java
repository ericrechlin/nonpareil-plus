/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

/** When the calculator in front is saved, so that a crash or an empty battery loses little; the
 *  web page keeps its session by the same rule. After each quiet moment: a second without a key or
 *  a touch, or ten seconds into steady typing. What a program does is noticed by the display, which
 *  must have changed and then stood still for a second. So a running program costs nothing beyond
 *  the save after its last key; one that pauses now and then to show a number is saved once, then
 *  twice a minute at most. Times are System.nanoTime(). */
final class QuietSave {
 static final long QUIET=1000000000L,TYPING=10*QUIET,SHOWN=30*QUIET;
 private Object calculator;
 private String display="";
 private boolean used,input,changed,saved;
 private long inputAt,inputFrom,changedAt,savedAt,heldFrom;
 private boolean held,retry;

 /** A key or a touch. */
 void input(long now){
  if(!input){input=true;inputFrom=now;}
  inputAt=now;used=true;
 }
 /** Something other than a key may be changing the calculator, such as a dialog's editor. */
 void touched(long now){
  if(!changed){changed=true;changedAt=now;}
  used=true;
 }
 /** Asked some times a second with what the display shows; true when it is time to save. */
 boolean due(long now,Object open,String shown){
  if(!open.equals(calculator)){
   calculator=open;display=shown;used=input=changed=saved=retry=false;   // it was just opened: as it was saved
   return false;
  }
  if(!shown.equals(display)){
   display=shown;
   if(used){changed=true;changedAt=now;}
  }
  if(retry)return now-savedAt>=TYPING;
  return input&&(now-inputAt>=QUIET||now-inputFrom>=TYPING)||
   changed&&now-changedAt>=QUIET&&(!saved||now-savedAt>=SHOWN);
 }
 /** It is time to save: whether that can be done now. While a key is held it waits, but ten seconds at most. */
 boolean free(long now,boolean down){
  if(down&&!held)heldFrom=now;
  held=down;
  return !down||now-heldFrom>=TYPING;
 }
 /** It was saved. The first result after a key is saved at once, the later ones not so often. */
 void saved(long now){
  saved=!input;savedAt=now;input=changed=held=retry=false;
 }
 /** Keep work pending, without writing on every frame when the disk is full. */
 void failed(long now){retry=true;savedAt=now;}
}
