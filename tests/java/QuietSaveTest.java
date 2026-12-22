/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

/** When the Android app saves the calculator in front (QuietSave), without a phone. */
public class QuietSaveTest {
 interface Shown{String at(long now);}
 static long now=1;
 static QuietSave rule=new QuietSave();
 static String model="15c";
 /** The app's checks for some seconds, five a second; how often it saved. */
 static int pass(double seconds,Shown shown){
  int saves=0;
  for(int i=0;i<Math.round(seconds*5);i++){now+=200000000L;if(rule.due(now,model,shown.at(now))){rule.saved(now);saves++;}}
  return saves;
 }
 static int pass(double seconds){return pass(seconds,t->"x");}
 static void check(String what,int saves,int least,int most){
  if(saves<least||saves>most)throw new AssertionError(what+": "+saves+" saves");
 }
 public static void main(String[] args){
  check("a calculator nobody touched",pass(60,Long::toString),0,0);
  pass(2);rule.input(now);
  check("in the middle of an entry",pass(.8),0,0);
  check("after a quiet second",pass(1),1,1);
  check("and only once",pass(60),0,0);
  int saves=0;
  for(int i=0;i<40;i++){rule.input(now);saves+=pass(.4);}
  check("steady typing, 16 s",saves,1,1);
  pass(3);rule.input(now);
  check("a running program: its R/S, then nothing",pass(120,Long::toString),1,1);
  check("its result",pass(2,t->"result"),1,1);
  rule.input(now);pass(1.2,t->"result");
  check("a program that pauses to show numbers, 5 minutes",pass(300,t->Long.toString(t/3000000000L)),2,11);
  pass(40);
  saves=0;for(int i=0;i<300;i++){rule.touched(now);saves+=pass(.2);}
  check("a dialog open for a minute",saves,1,2);
  pass(40);saves=0;for(int i=0;i<300;i++){rule.touched(now);saves+=pass(.2,Long::toString);}
  check("a dialog open while a program changes the display",saves,0,0);
  pass(40);rule.input(now);model="41cx";
  check("a key pressed on another calculator",pass(3),0,0);
  pass(40);rule.input(now);
  saves=0;for(int i=0;i<300;i++){now+=200000000L;if(rule.due(now,model,"x")&&rule.free(now,true)){rule.saved(now);saves++;check("no sooner than ten seconds",i,48,60);}}
  check("a key that stays down for a minute",saves,1,1);
  rule.input(now);saves=0;for(int i=0;i<15;i++){now+=200000000L;if(rule.due(now,model,"x")&&rule.free(now,i<8)){rule.saved(now);saves++;}}
  check("a key held for some seconds, then let go",saves,1,1);
  System.out.println("quiet save: ok");
 }
}
