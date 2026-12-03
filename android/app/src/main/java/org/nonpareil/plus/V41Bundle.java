/* SPDX-License-Identifier: GPL-3.0-only */
package org.nonpareil.plus;

import java.io.*;
import java.util.*;
import java.util.zip.*;

/** Portable, flat ZIP of one V41 LOD and its module/program sidecars. */
final class V41Bundle {
 private static final long TOTAL_LIMIT=64L*1024*1024;
 private static boolean allowed(String name){
  if(name.length()==0||name.length()>240||name.equals(".")||name.equals("..")||name.indexOf('/')>=0||name.indexOf('\\')>=0||name.indexOf(':')>=0)return false;
  for(int i=0;i<name.length();i++)if(name.charAt(i)<32)return false;
  String lower=name.toLowerCase(Locale.ROOT);
  return lower.endsWith(".lod")||lower.endsWith(".mod")||lower.endsWith(".raw");
 }
 static boolean isZip(File file)throws IOException{
  try(InputStream in=new FileInputStream(file)){return in.read()==0x50&&in.read()==0x4b&&in.read()==3&&in.read()==4;}
 }
 static File newDirectory(File parent)throws IOException{
  File dir=File.createTempFile("v41-bundle-","",parent);
  if(!dir.delete()||!dir.mkdir())throw new IOException("Cannot create configuration directory");return dir;
 }
 static void deleteDirectory(File dir){
  File[] children=dir.listFiles();if(children!=null)for(File file:children)file.delete();dir.delete();
 }
 static void write(File directory,File destination)throws IOException{
  File[] files=directory.listFiles();if(files==null||files.length>100)throw new IOException("Invalid configuration directory");
  Arrays.sort(files,Comparator.comparing(File::getName));
  long total=0;int lods=0;
  for(File file:files){
   if(!file.isFile()||!allowed(file.getName()))throw new IOException("Unexpected configuration file");
   total+=file.length();if(total>TOTAL_LIMIT)throw new IOException("Configuration too large");
   if(file.getName().toLowerCase(Locale.ROOT).endsWith(".lod"))lods++;
  }
  if(lods!=1)throw new IOException("Bundle must contain exactly one LOD");
  try(ZipOutputStream out=new ZipOutputStream(new FileOutputStream(destination))){
   byte[] data=new byte[8192];
   for(File file:files){out.putNextEntry(new ZipEntry(file.getName()));
    try(InputStream in=new FileInputStream(file)){int n;while((n=in.read(data))!=-1)out.write(data,0,n);}
    out.closeEntry();
   }
  }
 }
 /** directory must be a new, empty, app-private directory. Caller retains it
     only after the simulator successfully imports the returned LOD. */
 static File extract(File archive,File directory)throws IOException{
  if(!directory.isDirectory()||directory.list()==null||directory.list().length!=0)throw new IOException("Import directory must be empty");
  long total=0;int count=0;File lod=null;Set<String> names=new HashSet<>();
  try(ZipInputStream in=new ZipInputStream(new FileInputStream(archive))){
   ZipEntry entry;byte[] data=new byte[8192];
   while((entry=in.getNextEntry())!=null){
    String name=entry.getName(),lower=name.toLowerCase(Locale.ROOT);
    if(++count>100||entry.isDirectory()||!allowed(name)||!names.add(lower))throw new IOException("Invalid or duplicate bundle entry");
    File target=new File(directory,name);if(!target.createNewFile())throw new IOException("Duplicate bundle file");
    long limit=lower.endsWith(".lod")?1024*1024:8*1024*1024,bytes=0;
    try(OutputStream out=new FileOutputStream(target)){
     int n;while((n=in.read(data))!=-1){bytes+=n;total+=n;if(bytes>limit||total>TOTAL_LIMIT)throw new IOException("Bundle too large");out.write(data,0,n);}
    }
    if(lower.endsWith(".lod")){if(lod!=null)throw new IOException("More than one LOD in bundle");lod=target;}
    in.closeEntry();
   }
  }
  if(lod==null)throw new IOException("Bundle contains no LOD");return lod;
 }
}
