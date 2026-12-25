/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import java.io.File;
import java.io.IOException;

/** Which backups of a calculator the Android app keeps (StateBackups), without a phone. */
public class StateBackupsTest {
 static long time=1700000000000L;
 static File at(File file){time+=60000;if(!file.setLastModified(time))throw new AssertionError("no time set");return file;}
 static void check(String what,boolean good){if(!good)throw new AssertionError(what);}
 public static void main(String[] args)throws IOException{
  File folder=new File(args[0]);
  File[] fresh=new File[7],opened=new File[7];
  for(int i=0;i<7;i++)fresh[i]=at(StateBackups.ofStartFresh(folder,"15c"));   // also what 0.107 left
  File other=at(StateBackups.ofOpenState(folder,"15c-192")),state=new File(folder,"15c.nst");
  check("the calculator's own state",state.createNewFile());
  for(int i=0;i<7;i++){
   opened[i]=at(StateBackups.ofOpenState(folder,"15c"));
   StateBackups.prune(folder,"15c",opened[i]);
   int there=0;
   for(int k=0;k<=i;k++)if(opened[k].isFile())there++;
   check("after "+(i+1)+" of Open state: "+there,there==Math.min(i+1,5)&&opened[i].isFile());
  }
  for(int i=0;i<7;i++){
   check("Start fresh, "+i,fresh[i].isFile());
   check("Open state, "+i,opened[i].isFile()==(i>=2));
  }
  check("another calculator's and the own state",other.isFile()&&state.isFile());
  File[] list=StateBackups.list(folder,"15c");
  check("the list has "+list.length,list.length==12);
  for(int i=0;i<5;i++)check("newest first, "+i,list[i].equals(opened[6-i]));
  for(int i=0;i<7;i++)check("then those of Start fresh, "+i,list[5+i].equals(fresh[6-i]));
  File made=StateBackups.ofOpenState(folder,"15c");   // the clock was set back: the others are newer
  check("an old time",made.setLastModified(1600000000000L));
  StateBackups.prune(folder,"15c",made);
  check("the one just made stays",made.isFile()&&!opened[2].isFile()&&opened[3].isFile());
  System.out.println("the newest five of Open state, all of Start fresh");
 }
}
