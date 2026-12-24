/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.regex.*;
import java.util.zip.*;

/**
 * Bounded installation of calculator and skin bundles.
 *
 * A bundle is a flat ZIP following the V41Bundle safety rules: no paths, no
 * duplicates, extension allowlist, entry count and size caps. PNG dimensions
 * are checked from the IHDR header and every KML image/bitmap reference
 * (counted with multiplicity, comments stripped, keywords case-insensitive
 * as the native lexer treats them) contributes to an aggregate decoded-memory
 * budget, so many references to one large image cannot amplify into an
 * unbounded native trial decode.
 *
 * Two bundle kinds are recognized:
 *  - full calculator: contains id.ncd and id.kml; installed as a new model
 *    under files/calculators/id/
 *  - skin variant: contains exactly one KML without an NCD; its model line
 *    must name an installed model; installed under files/skins/model-label/
 *    as model.kml (plus the model's NCD, supplied by the caller, so state
 *    files remain interchangeable with the stock skin)
 *
 * Extraction always goes to a fresh temporary directory; the caller
 * trial-opens the result, enforces the parsed-image policy against the
 * loader's own data and renames the directory into place only afterwards.
 */
final class CalculatorBundle {
 private static final long TOTAL_LIMIT=64L*1024*1024;
 private static final long ARCHIVE_LIMIT=80L*1024*1024;
 private static final int ENTRY_LIMIT=200;
 private static final long KML_LIMIT=256*1024, NCD_LIMIT=2*1024*1024, PNG_LIMIT=8*1024*1024;
 private static final int IMAGE_LIMIT=4096;
 /** Aggregate decoded pixels x 4 bytes across every image reference. */
 private static final long IMAGE_BUDGET=64L*1024*1024;

 private CalculatorBundle(){}

 static boolean isZip(File file)throws IOException{
  try(InputStream in=new FileInputStream(file)){
   return in.read()==0x50&&in.read()==0x4b&&in.read()==0x03&&in.read()==0x04;
  }
 }
 /** Copies the picked document into cache with a hard cap on input size.
     Owns the stream: it is always closed, including on failure. */
 static void copy(InputStream in,File destination)throws IOException{
  if(in==null)throw new IOException("Cannot open document");
  try(InputStream source=in){
   try(OutputStream out=new FileOutputStream(destination)){
    byte[] data=new byte[8192];long total=0;int n;
    while((n=source.read(data))!=-1){total+=n;if(total>ARCHIVE_LIMIT)throw new IOException("Bundle archive too large");out.write(data,0,n);}
   }
  }
 }
 private static boolean allowed(String name){
  if(name.length()==0||name.length()>240||name.equals(".")||name.equals("..")||name.indexOf('/')>=0||name.indexOf('\\')>=0||name.indexOf(':')>=0)return false;
  for(int i=0;i<name.length();i++)if(name.charAt(i)<32)return false;
  String lower=name.toLowerCase(Locale.ROOT);
  return lower.endsWith(".kml")||lower.endsWith(".ncd")||lower.endsWith(".png")||lower.endsWith(".txt");
 }
 /** Reads the IHDR dimensions of a PNG file, or null when not a PNG. */
 static int[] pngSize(File file)throws IOException{
  try(InputStream in=new FileInputStream(file)){
   byte[] header=new byte[24];
   if(in.read(header)!=header.length)return null;
   if((header[0]&255)!=0x89||header[1]!=0x50||header[2]!=0x4e||header[3]!=0x47)return null;
   return new int[]{(header[16]&255)<<24|(header[17]&255)<<16|(header[18]&255)<<8|(header[19]&255),
                    (header[20]&255)<<24|(header[21]&255)<<16|(header[22]&255)<<8|(header[23]&255)};
  }
 }
 private static final Pattern COMMENT=Pattern.compile("#.*");
 private static final Pattern IMAGE_REF=Pattern.compile("(?i)\\b(?:image|bitmap)\\s*\"([^\"]+)\"");
 private static final Pattern KML_TOKEN=Pattern.compile("\"[^\"\\n]*\"|#[^\\n]*|\\w+|\\S");
 private static final Pattern PLAIN_NAME=Pattern.compile("[^/\\\\:]+");

 static String kmlModelLine(byte[] kml){
  Matcher tokens=KML_TOKEN.matcher(new String(kml,StandardCharsets.ISO_8859_1));
  boolean model=false;
  while(tokens.find()){
   String token=tokens.group();
   if(token.startsWith("#"))continue;
   if(model&&token.startsWith("\""))return token.substring(1,token.length()-1);
   model=token.equalsIgnoreCase("model");
  }
  return null;
 }
 /**
  * Text-level prefilter over the KML: every image/bitmap reference must be a
  * plain name and, with multiplicity, fit the decoded-memory budget. The
  * authoritative check after extraction runs against the loader's parsed
  * data; this prefilter rejects early without decoding anything.
  */
 static void kmlImagePolicy(File kml,File directory)throws IOException{
  byte[] all=read(kml,KML_LIMIT);
  if(all==null)throw new IOException("KML too large");
  String text=COMMENT.matcher(new String(all,StandardCharsets.ISO_8859_1)).replaceAll("");
  Matcher references=IMAGE_REF.matcher(text);
  long budget=0;
  Map<String,long[]> sizes=new HashMap<>();
  while(references.find()){
   String name=references.group(1);
   if(!PLAIN_NAME.matcher(name).matches()||name.contains(".."))throw new IOException("KML references a file outside the bundle: "+name);
   long[] pixels=sizes.computeIfAbsent(name.toLowerCase(Locale.ROOT),n->{
    try{int[] size=pngSize(new File(directory,name));return size==null?null:new long[]{size[0],size[1]};}
    catch(IOException ex){return null;}
   });
   if(pixels==null)throw new IOException("KML references a missing or invalid image: "+name);
   budget+=pixels[0]*pixels[1]*4;
   if(budget>IMAGE_BUDGET)throw new IOException("Skin imagery exceeds the decoded-memory budget");
  }
 }
 private static byte[] read(File file,long limit)throws IOException{
  try(InputStream in=new FileInputStream(file)){
   ByteArrayOutputStream out=new ByteArrayOutputStream();
   byte[] data=new byte[8192];int n;long total=0;
   while((n=in.read(data))!=-1){total+=n;if(total>limit)return null;out.write(data,0,n);}
   return out.toByteArray();
  }
 }

 /** Result plan for an extracted bundle. */
 /** Stable family IDs: old portrait/landscape paths and preferences remain valid. */
 static String skinFamily(String label){
  if(label.equals("natural")||label.equals("portrait")||label.equals("landscape")||label.equals("horizontal")||label.equals("vertical"))return "";
  return label.replaceFirst("-(horizontal|vertical|landscape|portrait)$", "");
 }
 static String[] skinLabels(File files,String model){
  TreeSet<String> labels=new TreeSet<>();
  for(String root:new String[]{"faceplates","skins"}){
   File dir=new File(files,root);
   String[] children=dir.list();
   if(children==null)continue;
   for(String child:children)
    if(child.startsWith(model+"-")&&child.length()>model.length()+1&&new File(dir,child+"/"+model+".kml").isFile())
     labels.add(child.substring(model.length()+1));
  }
  return labels.toArray(new String[0]);
 }
 static String[] appearanceLabels(String[] labels,String[] catalog){
  List<String> variants=new ArrayList<>();
  for(String label:labels)
   if(!label.equals("adaptive")&&!label.equals("landscape")&&!label.equals("portrait"))variants.add(label);
  return catalogOrder(variants.toArray(new String[0]),catalog);
 }
 static File resolveSkinKml(File files,String model,String skin){
  if(!skin.equals("natural")){
   File imported=new File(files,"skins/"+model+"-"+skin+"/"+model+".kml");
   if(imported.isFile())return imported;
   File generated=new File(files,"faceplates/"+model+"-"+skin+"/"+model+".kml");
   if(generated.isFile())return generated;
  }
  File stock=new File(files,"calculators/"+model+"/"+model+".kml");
  File builtIn=new File(files,"faceplates/"+model+"/"+model+".kml");
  if(builtIn.isFile())return builtIn;
  File adaptive=new File(files,"faceplates/"+model+"-adaptive/"+model+".kml");
  return stock.isFile()||!adaptive.isFile()?stock:adaptive;
 }
 /** The order of a model's appearance variants for its Variant menu: as the catalog lists them (models.json
  *  appearance_variants, which tools/prepare_models.py writes versions newest
  *  first and the web's menu follows: the HP-35's Version 3, 2, 1 after its
  *  default face, Version 4); a folder the catalog does not list follows, by
  *  name. */
 static String[] catalogOrder(String[] labels,String[] catalog){
  List<String> out=new ArrayList<>();
  for(String name:catalog)
   if(!name.isEmpty()&&Arrays.asList(labels).contains(name)&&!out.contains(name))out.add(name);
  List<String> rest=new ArrayList<>();
  for(String name:labels)
   if(!out.contains(name))rest.add(name);
  Collections.sort(rest);
  out.addAll(rest);
  return out.toArray(new String[0]);
 }
 static String[] orientationPair(Map<String,Integer> directions,String selected){
  String family=skinFamily(selected);
  String[] pair=new String[3];
  for(Map.Entry<String,Integer> entry:directions.entrySet()){
   if(!skinFamily(entry.getKey()).equals(family))continue;
   int direction=entry.getValue();
   if(direction<1||direction>2)continue;
   if(pair[direction]!=null)throw new IllegalArgumentException("Ambiguous "+(direction==1?"horizontal":"vertical")+" skins in "+(family.isEmpty()?"stock":family)+" pair");
   pair[direction]=entry.getKey();
  }
  return pair;
 }

 static final class Plan{
  final boolean calculator;
  final String model,skin;
  final File kml;
  Plan(boolean calculator,String model,String skin,File kml){this.calculator=calculator;this.model=model;this.skin=skin;this.kml=kml;}
 }

 static File newTempDirectory(File parent)throws IOException{
  File dir=File.createTempFile("calc-bundle-","",parent);
  if(!dir.delete()||!dir.mkdir())throw new IOException("Cannot create install directory");
  return dir;
 }
 static void deleteDirectory(File dir){
  File[] children=dir.listFiles();if(children!=null)for(File file:children)file.delete();dir.delete();
 }

 static Plan extract(File archive,File directory,Set<String> knownModels)throws IOException{
  if(!directory.isDirectory()||directory.list()==null||directory.list().length!=0)throw new IOException("Install directory must be empty");
  long total=0;int count=0;File kml=null,ncd=null;Set<String> names=new HashSet<>();
  try(ZipInputStream in=new ZipInputStream(new FileInputStream(archive))){
   ZipEntry entry;byte[] data=new byte[8192];
   while((entry=in.getNextEntry())!=null){
    String name=entry.getName(),lower=name.toLowerCase(Locale.ROOT);
    if(++count>ENTRY_LIMIT||entry.isDirectory()||!allowed(name)||!names.add(lower))throw new IOException("Invalid or duplicate bundle entry");
    File target=new File(directory,name);if(!target.createNewFile())throw new IOException("Duplicate bundle file");
    long limit=lower.endsWith(".kml")?KML_LIMIT:lower.endsWith(".ncd")?NCD_LIMIT:PNG_LIMIT,bytes=0;
    try(OutputStream out=new FileOutputStream(target)){
     int n;while((n=in.read(data))!=-1){bytes+=n;total+=n;if(bytes>limit||total>TOTAL_LIMIT)throw new IOException("Bundle too large");out.write(data,0,n);}
    }
    if(lower.endsWith(".kml")){if(kml!=null)throw new IOException("More than one KML in bundle");kml=target;}
    if(lower.endsWith(".ncd")){if(ncd!=null)throw new IOException("More than one NCD in bundle");ncd=target;}
    if(lower.endsWith(".png")){
     int[] size=pngSize(target);
     if(size==null||size[0]<=0||size[1]<=0||size[0]>IMAGE_LIMIT||size[1]>IMAGE_LIMIT)throw new IOException("Invalid or oversized image "+name);
    }
    in.closeEntry();
   }
  }
  if(kml==null)throw new IOException("Bundle contains no KML");
  String base=kml.getName().substring(0,kml.getName().length()-4);
  if(ncd!=null){
   String ncdBase=ncd.getName().substring(0,ncd.getName().length()-4);
   if(!base.equals(ncdBase)||!base.matches("[a-z0-9][a-z0-9-]{0,31}"))throw new IOException("Calculator KML and NCD names must match the model id");
   return new Plan(true,base,null,kml);
  }
  String model=kmlModelLine(read(kml,KML_LIMIT));
  if(model==null||!knownModels.contains(model))throw new IOException("Skin targets unknown model "+model);
  String skin;
  if(base.equals(model))skin="custom";
  else if(base.startsWith(model+"-"))skin=base.substring(model.length()+1);
  else if(base.matches("[a-z0-9][a-z0-9-]{0,24}"))skin=base;
  else throw new IOException("Invalid skin name");
  if(skin.equals("natural")||skin.equals("auto")||skin.equals("stock"))throw new IOException("Skin names natural, auto and stock are reserved");
  if(!skin.matches("[a-z0-9][a-z0-9-]{0,24}"))throw new IOException("Invalid skin name");
  kmlImagePolicy(kml,directory);
  /* Skins install as model.kml so state files stay interchangeable. */
  if(!base.equals(model)){
   File renamed=new File(kml.getParentFile(),model+".kml");
   if(!kml.renameTo(renamed))throw new IOException("Cannot normalize skin KML name");
   kml=renamed;
  }
  return new Plan(false,model,skin,kml);
 }
}
