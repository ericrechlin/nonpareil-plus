/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import java.io.File;
import java.io.IOException;
import java.util.Arrays;
import java.util.List;

/** Start fresh and the unnumbered backups of previous versions always stay.
 *  Keep five numbered replacements per calculator, including the ones in use. */
final class StateBackups {
 static final int KEPT=5;
 private static final String SAVED="-saved-",REPLACED="-replaced-";
 static File ofStartFresh(File folder,String model)throws IOException{return reserve(folder,model,SAVED);}
 static File ofOpenState(File folder,String model)throws IOException{return reserve(folder,model,REPLACED);}
 static void setAside(File folder,String model,File source)throws IOException{
  File copy=ofStartFresh(folder,model);
  try(java.io.FileInputStream in=new java.io.FileInputStream(source);
      java.io.FileOutputStream out=new java.io.FileOutputStream(copy)){
   byte[] buffer=new byte[65536];int count;
   while((count=in.read(buffer))!=-1)out.write(buffer,0,count);
   out.getFD().sync();
   if(copy.length()!=source.length())throw new IOException("Incomplete backup");
  }catch(IOException ex){copy.delete();throw ex;}
 }

 // Older versions used random decimal suffixes. Only n followed by our serial is ordered.
 private static long number(File file,String model){
  String name=file.getName();
  for(String kind:new String[]{REPLACED,SAVED}){
   String prefix=model+kind+"n";
   if(name.startsWith(prefix)&&name.endsWith(".nst")){
    String digits=name.substring(prefix.length(),name.length()-4);
    try{
     long n=Long.parseLong(digits);
     if(n>0&&Long.toString(n).equals(digits))return n;
    }catch(NumberFormatException ignored){}
   }
  }
  return 0;
 }
 private static File reserve(File folder,String model,String kind)throws IOException{
  File[] files=folder.listFiles();
  if(files==null)throw new IOException("Cannot check existing backups.");
  long last=0;
  for(File file:files)last=Math.max(last,number(file,model));
  if(last==Long.MAX_VALUE)throw new IOException("Cannot number another backup.");
  File next=new File(folder,model+kind+"n"+(last+1)+".nst");
  if(!next.createNewFile())throw new IOException("Cannot reserve the next backup.");
  return next;
 }
 /** Newest first. Dates are only labels in Open state. */
 static File[] list(File folder,String model){
  File[] files=folder.listFiles(file->file.getName().endsWith(".nst")&&
    (file.getName().startsWith(model+SAVED)||file.getName().startsWith(model+REPLACED))&&file.isFile());
  if(files==null)return new File[0];
  Arrays.sort(files,(a,b)->Long.compare(number(b,model),number(a,model)));
  return files;
 }
 /** Called only after the replacement was saved. Never prune its source or the work just set aside. */
 static void prune(File folder,String model,File... protectedFiles){
  List<File> keep=Arrays.asList(protectedFiles);
  File[] files=list(folder,model);
  int kept=0;
  for(File file:files)if(replacement(file,model)&&keep.contains(file))kept++;
  for(File file:files)if(replacement(file,model)&&!keep.contains(file)&&++kept>KEPT)file.delete();
 }
 private static boolean replacement(File file,String model){
  return file.getName().startsWith(model+REPLACED)&&number(file,model)>0;
 }
 private StateBackups(){}
}
