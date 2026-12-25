/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import java.io.File;
import java.io.IOException;
import java.util.Arrays;

/** What a calculator held before something else took its place, for Open state…. MODEL-saved-*.nst is what Start fresh
 *  set aside, perhaps the only copy of it, and what a state file replaced up to version 0.107: never deleted.
 *  MODEL-replaced-*.nst is what a state file replaced since then: the newest five of each calculator. */
final class StateBackups {
 static final int KEPT=5;
 private static final String SAVED="-saved-",REPLACED="-replaced-";
 static File ofStartFresh(File folder,String model)throws IOException{return File.createTempFile(model+SAVED,".nst",folder);}
 static File ofOpenState(File folder,String model)throws IOException{return File.createTempFile(model+REPLACED,".nst",folder);}
 /** Newest first. */
 static File[] list(File folder,String model){return starting(folder,model+SAVED,model+REPLACED);}
 /** The one just made stays, also when the clock was set back and the others are newer. */
 static void prune(File folder,String model,File made){
  int kept=made==null?0:1;
  for(File found:starting(folder,model+REPLACED))if(!found.equals(made)&&++kept>KEPT)found.delete();
 }
 private static File[] starting(File folder,String... starts){
  File[] found=folder.listFiles((dir,name)->{
   if(name.endsWith(".nst"))for(String start:starts)if(name.startsWith(start))return true;
   return false;
  });
  if(found==null)return new File[0];
  Arrays.sort(found,(a,b)->Long.compare(b.lastModified(),a.lastModified()));
  return found;
 }
 private StateBackups(){}
}
