/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;
import java.io.*;
import java.nio.*;
import java.nio.file.*;
import java.util.*;
import java.util.zip.*;
public final class CalculatorBundleTest {
 static void check(boolean ok){if(!ok)throw new AssertionError("line "+Thread.currentThread().getStackTrace()[2].getLineNumber());}
 static void put(ZipOutputStream out,String name,byte[] data)throws Exception{
  out.putNextEntry(new ZipEntry(name));out.write(data);out.closeEntry();
 }
 static byte[] png(int width,int height){
  byte[] header=new byte[]{(byte)0x89,'P','N','G','\r','\n',0x1a,'\n',0,0,0,13,'I','H','D','R',
    0,0,0,0, // width placeholder (16..19)
    0,0,0,0, // height placeholder (20..23)
    8,6,0,0,0};
  header[16]=(byte)(width>>>24);header[17]=(byte)(width>>>16);header[18]=(byte)(width>>>8);header[19]=(byte)width;
  header[20]=(byte)(height>>>24);header[21]=(byte)(height>>>16);header[22]=(byte)(height>>>8);header[23]=(byte)height;
  return header;
 }
 static byte[] kml(String model)throws Exception{
  return ("global\n\ttitle \"t\"\n\tmodel \""+model+"\"\n\timage \"skin.png\"\nend\n").getBytes("UTF-8");
 }
 static File zip(File root,String name,EntryWriter writer)throws Exception{
  File file=new File(root,name);
  try(ZipOutputStream out=new ZipOutputStream(new FileOutputStream(file))){writer.write(out);}
  return file;
 }
 interface EntryWriter{void write(ZipOutputStream out)throws Exception;}
 static CalculatorBundle.Plan extract(File root,File archive,Set<String> known)throws Exception{
  File dir=CalculatorBundle.newTempDirectory(root);
  try{return CalculatorBundle.extract(archive,dir,known);}
  finally{CalculatorBundle.deleteDirectory(dir);}
 }
 static void reject(File root,File archive,Set<String> known,String why)throws Exception{
  boolean failed=false;
  try{extract(root,archive,known);}catch(IOException ex){failed=true;}
  check(failed);System.out.println("rejected: "+why);
 }
 public static void main(String[] args)throws Exception{
  Map<String,Integer> directions=new TreeMap<>();
  directions.put("natural",2);directions.put("landscape",1);
  directions.put("blue-horizontal",1);directions.put("blue-vertical",2);
  directions.put("solo",1);
  check(CalculatorBundle.orientationPair(directions,"natural")[1].equals("landscape"));
  check(CalculatorBundle.orientationPair(directions,"blue-horizontal")[2].equals("blue-vertical"));
  check(CalculatorBundle.orientationPair(directions,"solo")[2]==null);
  check(CalculatorBundle.skinFamily("blue-portrait").equals("blue"));
  directions.put("blue-landscape",1);
  boolean ambiguous=false;
  try{CalculatorBundle.orientationPair(directions,"blue-vertical");}catch(IllegalArgumentException ex){ambiguous=true;}
  check(ambiguous);
  System.out.println("orientation families: stock/legacy/custom/unpaired/ambiguous PASS");
  /* A model's variants in the catalog's order (the
     HP-35's versions newest first after its default face), a folder the
     catalog does not list after them by name, and no catalog by name. */
  check(Arrays.equals(CalculatorBundle.catalogOrder(new String[]{"v1","v2","v3"},new String[]{"v3","v2","v1"}),
                      new String[]{"v3","v2","v1"}));
  check(Arrays.equals(CalculatorBundle.catalogOrder(new String[]{"v2","silver","v1"},new String[]{"v1","v2","missing"}),
                      new String[]{"v1","v2","silver"}));
  check(Arrays.equals(CalculatorBundle.catalogOrder(new String[]{"v10","v2"},new String[0]),new String[]{"v10","v2"}));
  check(Arrays.equals(CalculatorBundle.catalogOrder(new String[0],new String[]{"v1"}),new String[0]));
  System.out.println("variant order: catalog order, unlisted folders after by name, no catalog PASS");
  File root=new File(args[0]);
  Set<String> known=new HashSet<>(Arrays.asList("15c","41cv"));
  byte[] tinyPng=png(64,64);

  /* Full calculator bundle: id.kml + id.ncd + art. */
  File calculator=zip(root,"calc.zip",out->{
   put(out,"17b.kml",kml("17b"));
   put(out,"17b.ncd",new byte[4096]);
   put(out,"background.png",tinyPng);
  });
  CalculatorBundle.Plan plan=extract(root,calculator,known);
  check(plan.calculator&&plan.model.equals("17b"));
  System.out.println("accepted calculator 17b");

  /* Skin bundle: KML without NCD naming an installed model. */
  File skin=zip(root,"skin.zip",out->{
   put(out,"15c-night.kml",kml("15c"));
   put(out,"skin.png",tinyPng);
  });
  plan=extract(root,skin,known);
  check(!plan.calculator&&plan.model.equals("15c")&&plan.skin.equals("night"));
  System.out.println("accepted skin night for 15c");

  /* A skin naming an unknown model is rejected. */
  reject(root,zip(root,"unknown.zip",out->put(out,"x.kml",kml("99x"))),known,"unknown model");

  /* Path traversal in a KML image reference is rejected. */
  reject(root,zip(root,"traverse.zip",out->{
   put(out,"15c-evil.kml","global\n\timage \"../../secret.png\"\nend\n".getBytes("UTF-8"));
  }),known,"traversal");

  /* Oversized PNG dimensions are rejected from the header alone. */
  reject(root,zip(root,"huge.zip",out->{
   put(out,"15b.kml",kml("15c"));
   put(out,"big.png",png(6000,6000));
  }),known,"oversized image");

  /* Case-insensitive duplicate entries and non-zip payloads are rejected. */
  reject(root,zip(root,"dup.zip",out->{
   put(out,"a.kml",kml("15c"));put(out,"A.KML",kml("15c"));
  }),known,"duplicate entry (case-insensitive)");
  File notZip=new File(root,"plain.zip");Files.write(notZip.toPath(),"hello".getBytes("UTF-8"));
  check(!CalculatorBundle.isZip(notZip));

  /* Calculator ids must match between KML and NCD. */
  reject(root,zip(root,"mismatch.zip",out->{
   put(out,"one.kml",kml("one"));put(out,"two.ncd",new byte[64]);
  }),known,"kml/ncd mismatch");

  /* Adjacent tokens without spaces and case-insensitive keywords. */
  reject(root,zip(root,"adjacent.zip",out->{
   byte[] kml=("global\n\tIMAGE\"../escape.png\"\nend\n").getBytes("UTF-8");
   put(out,"15c-adj.kml",kml);
  }),known,"adjacent token traversal");
  /* Commented directives must not be parsed as references. */
  File comments=zip(root,"comments.zip",out->{
   put(out,"15c-note.kml",("global\n\tmodel \"15c\"\n\t# image \"../x.png\"\nend\n").getBytes("UTF-8"));
   put(out,"skin.png",tinyPng);
  });
  plan=extract(root,comments,known);
  check(plan.model.equals("15c")&&plan.skin.equals("note"));
  System.out.println("accepted commented-reference skin");
  /* Legacy bitmap keyword is treated exactly like image. */
  reject(root,zip(root,"bitmap.zip",out->{
   put(out,"15c-old.kml","global\n\tBitmap \"../../x\"\nend\n".getBytes("UTF-8"));
  }),known,"legacy bitmap traversal");
  /* Reserved skin labels are rejected. */
  reject(root,zip(root,"reserved.zip",out->{
   put(out,"15c-auto.kml",kml("15c"));
  }),known,"reserved label auto");
  /* Archive copy enforces its own input cap before any ZIP parsing. */
  File oversized=new File(root,"oversized.zip");
  try(java.io.OutputStream out=new java.io.FileOutputStream(oversized)){
   byte[] block=new byte[64*1024];
   for(long total=0;total<81L*1024*1024;total+=block.length)out.write(block);
  }
  boolean capped=false;
  try{java.io.ByteArrayInputStream empty=new java.io.ByteArrayInputStream(new byte[0]);
   CalculatorBundle.copy(new java.io.FileInputStream(oversized),new File(root,"cap-out.zip"));}
  catch(IOException ex){capped=true;}
  check(capped);
  System.out.println("rejected oversized archive copy");

  System.out.println("CalculatorBundleTest OK");
 }
}
