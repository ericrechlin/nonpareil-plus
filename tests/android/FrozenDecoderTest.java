/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.app.*;
import android.content.*;
import android.os.*;
import java.io.*;
import java.nio.file.*;
import java.security.*;
import java.util.*;
import java.util.zip.*;

/** Read-only shim resolves np_display_text in the exact installed APK library. */
public final class FrozenDecoderTest extends FinalArtifactTest {
 static native String bind(String apkLibraryPath);
 static native String readText(long handle);
 String read()throws Exception{String[] s={null};ui(()->s[0]=readText(h()));return s[0];}
 void expect(String wanted)throws Exception{String got="";for(int i=0;i<30;i++){got=read();if(got.trim().equals(wanted)){log("PASS native-library decoder: "+wanted+" ["+got+"]");return;}Thread.sleep(100);}throw new AssertionError("display wanted="+wanted+" got="+got);}
 void letters(String text)throws Exception{for(char c:text.toLowerCase(Locale.ROOT).toCharArray())if(c==' ')press(82);else host(String.valueOf(c));}
 void xeq(String name)throws Exception{press(32);press(4);letters(name);press(4);Thread.sleep(400);}
 void alpha(String text)throws Exception{xeq("CLA");press(4);letters(text);log("ALPHA physical entry ["+read()+"]");press(4);xeq("AVIEW");shot("alpha-diagnostic");expect(text);shot("alpha-"+text.replace(' ','-'));}
 @Override public void onStart(){Bundle result=new Bundle();try{
  activity=(MainActivity)startActivitySync(new Intent(getTargetContext(),MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));ready();output=new File(activity.getCacheDir(),"final-artifact");check(output.mkdir()||output.isDirectory(),"output");
  System.load(new File(getContext().getApplicationInfo().nativeLibraryDir,"libfrozendecoder.so").getPath());
  String apk=getTargetContext().getApplicationInfo().sourceDir;String entry="lib/x86_64/libnonpareil_android.so";File extracted=new File(getTargetContext().getApplicationInfo().nativeLibraryDir,"libnonpareil_android.so");String wantedPath=extracted.isFile()?extracted.getPath():apk+"!/"+entry;String mapped=bind(wantedPath);check(mapped!=null&&mapped.equals(wantedPath),"mapped shipped library: "+mapped);
  MessageDigest digest=MessageDigest.getInstance("SHA-256");try(ZipFile zip=new ZipFile(apk);InputStream in=zip.getInputStream(zip.getEntry(entry))){byte[] bytes=new byte[65536];int n;while((n=in.read(bytes))!=-1)digest.update(bytes,0,n);}StringBuilder hash=new StringBuilder();for(byte b:digest.digest())hash.append(String.format(Locale.ROOT,"%02x",b&255));if(extracted.isFile()){byte[] bytes=Files.readAllBytes(extracted.toPath());StringBuilder actual=new StringBuilder();for(byte b:MessageDigest.getInstance("SHA-256").digest(bytes))actual.append(String.format(Locale.ROOT,"%02x",b&255));check(actual.toString().equals(hash.toString()),"extracted library differs from APK");}log("SHIPPED_LIBRARY "+mapped+" SHA256="+hash);
  Files.write(new File(output,"shipped-library.txt").toPath(),(mapped+"\n"+hash+"\n").getBytes("UTF-8"));
  if(!phase.equals("math")){select("15c");select("41cv");press(44);alpha("FRI");alpha("PRG IN HEPAX");alpha("O");press(44);host("0");check(read().contains("0")&&!read().contains("O"),"zero must differ from O: "+read());shot("numeric-zero");log("PASS physical ALPHA O is distinct from numeric zero");
  select("41cx");press(44);xeq("MDY");for(char c:"7.311981".toCharArray())host(c=='.'?"period":String.valueOf(c));xeq("DOW");expect("FRI");ui(()->{String[] x=RegisterEditorTest.find(MainActivity.registerSnapshot(h()),"X",true);check(x[2].equals("05000000000000"),"DOW numeric X=5 independent oracle: "+x[2]);});shot("time-dow-friday");log("PASS actual built-in Time DOW 7.311981: X=5 and FRI");}
  select("97");final long[] library={0};final byte[][][] entries={null};ui(()->{library[0]=MainActivity.libraryOpen(new File(activity.getFilesDir(),"pacs/cards-hp67-97-math/manifest.xml").getPath());check(library[0]!=0,"Math library");entries[0]=MainActivity.libraryEntries(library[0]);});
  try{for(String id:new String[]{"MA02A","MA02A-2"}){int found=-1;for(int i=0;i<entries[0].length/10;i++)if(new String(entries[0][i*10+1],"UTF-8").equals(id))found=i;check(found>=0,"Math side metadata "+id);final int index=found;ui(()->check(MainActivity.libraryLoad(h(),library[0],index),"Math load "+id));Thread.sleep(800);log("Math loaded "+id+" display=["+read()+"]");}}finally{ui(()->MainActivity.libraryClose(library[0]));}
  ui(()->MainActivity.setSpeed(h(),8));press(-11);host("2");for(char c:"406".toCharArray())host(String.valueOf(c));log("Math input406=["+read()+"]");shot("math-input406");host("Return");for(char c:"266".toCharArray())host(String.valueOf(c));log("Math input266=["+read()+"]");shot("math-input266");press(11);String resultText="";for(int i=0;i<150;i++){resultText=read().trim();if(resultText.equals("14.00"))break;Thread.sleep(100);}shot("math-diagnostic");check(resultText.equals("14.00"),"GCD expected14.00 got "+resultText);shot("math-ma02-gcd14");log("PASS new Math MA02 actual two-side load and physical input GCD(406,266)=14");
  Files.write(new File(output,"results.txt").toPath(),log.toString().getBytes("UTF-8"));result.putString("stream",log+"ALL FROZEN DECODER CHECKS PASS\n");finish(Activity.RESULT_OK,result);
 }catch(Throwable t){StringWriter trace=new StringWriter();t.printStackTrace(new PrintWriter(trace));result.putString("stream",log.toString()+trace.toString());finish(Activity.RESULT_CANCELED,result);}}
}
