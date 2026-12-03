/* SPDX-License-Identifier: GPL-3.0-only */
package org.nonpareil.plus;
import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;
public final class V41BundleTest {
 static void check(boolean ok){if(!ok)throw new AssertionError();}
 static File zip(File root,String[] names,int bytes)throws Exception{
  File file=new File(root,"test.zip");
  try(ZipOutputStream out=new ZipOutputStream(new FileOutputStream(file))){
   byte[] block=new byte[8192];
   for(String name:names){out.putNextEntry(new ZipEntry(name));int size=name.equals("a.lod")?1:bytes;for(int n=0;n<size;n+=block.length)out.write(block,0,Math.min(block.length,size-n));out.closeEntry();}
  }return file;
 }
 static void reject(File root,File archive)throws Exception{
  File dir=V41Bundle.newDirectory(root);boolean failed=false;
  try{V41Bundle.extract(archive,dir);}catch(IOException ex){failed=true;}
  check(failed);V41Bundle.deleteDirectory(dir);
 }
 public static void main(String[] args)throws Exception{
  File root=new File(args[0]),source=V41Bundle.newDirectory(root),target=V41Bundle.newDirectory(root);
  Files.write(new File(source,"calculator.lod").toPath(),"$MODULE module.mod\n".getBytes("UTF-8"));
  byte[] rom=new byte[16000];new Random(7).nextBytes(rom);Files.write(new File(source,"module.mod").toPath(),rom);
  File archive=new File(root,"valid.zip");V41Bundle.write(source,archive);check(V41Bundle.isZip(archive));
  File lod=V41Bundle.extract(archive,target);check(lod.getName().equals("calculator.lod"));
  check(Arrays.equals(rom,Files.readAllBytes(new File(target,"module.mod").toPath())));
  boolean failed=false;try{V41Bundle.extract(archive,target);}catch(IOException ex){failed=true;}check(failed);
  check(Arrays.equals(rom,Files.readAllBytes(new File(target,"module.mod").toPath())));
  reject(root,zip(root,new String[]{"../outside.lod"},1));
  reject(root,zip(root,new String[]{"C:\\outside.lod"},1));
  reject(root,zip(root,new String[]{"x.lod","X.LOD"},1));
  reject(root,zip(root,new String[]{"module.mod"},1));
  reject(root,zip(root,new String[]{"huge.lod"},1024*1024+1));
  reject(root,zip(root,new String[]{"a.lod","huge.mod"},8*1024*1024+1));
  check(!new File(root.getParentFile(),"outside.lod").exists());
  System.out.println("PASS V41 bundle roundtrip, sidecar bytes, traversal/duplicate/size bounds, existing-file preservation");
 }
}
