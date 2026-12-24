/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import java.io.*;
import java.nio.file.*;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;

/** Runs in an isolated app_process, using the shipped Android JNI and ROMs. */
public final class CardLibraryJniTest {
 static void check(boolean value,String message){if(!value)throw new AssertionError(message);}
 static byte[] utf8(String s){return s.getBytes(StandardCharsets.UTF_8);}
 static void advance(long h){for(int i=0;i<30;i++)MainActivity.tick(h,0.1);}
 static void key(long h,int k){int x,y;switch(k){case 84:x=268;y=580;break;case 73:x=193;y=520;break;case 72:x=118;y=520;break;case 13:x=160;y=160;break;case 11:x=40;y=160;break;default:throw new AssertionError(k);}MainActivity.pointer(h,x,y,true);advance(h);MainActivity.pointer(h,x,y,false);advance(h);}
 static int index(long l,String id){byte[][] fields=MainActivity.libraryEntries(l);for(int i=0;i<fields.length/10;i++)if(new String(fields[i*10+1],StandardCharsets.UTF_8).equals(id))return i;throw new AssertionError(id);}
 static void temperature(long h){for(int k:new int[]{84,73,72,73,13,11})key(h,k);check(MainActivity.inspect(h,false).contains("373.15"),MainActivity.inspect(h,false));}
 public static void main(String[] args){try{run(args);}catch(Throwable t){t.printStackTrace(System.out);System.exit(1);}}
 static void run(String[] args)throws Exception {
  File files=new File(args[0]),out=new File(args[1]);check(out.mkdir(),"isolated output directory");
  long h=MainActivity.open(new File(files,"calculators/65/65.kml").getPath());check(h!=0,MainActivity.openError());MainActivity.setSpeed(h,8);advance(h);
  long l=MainActivity.libraryOpen(new File(files,"pacs/cards-hp65/manifest.xml").getPath());
  // Discover the bundled HP-65 collection without assuming its directory name.
  if(l==0)for(File dir:new File(files,"pacs").listFiles()){
   long candidate=MainActivity.libraryOpen(new File(dir,"manifest.xml").getPath());if(candidate==0)continue;
   byte[][] fields=MainActivity.libraryEntries(candidate);
   if(fields.length>0&&new String(fields[3],StandardCharsets.UTF_8).equals("65")){l=candidate;break;}MainActivity.libraryClose(candidate);
  }
  check(l!=0,"HP-65 library");int index=index(l,"STD08A");
  MainActivity.pause(h,true);check(MainActivity.libraryLoad(h,l,index),"paused load");check(!MainActivity.running(h),"paused load restored pause");
  check(!MainActivity.libraryLoad(h,l,99999),"paused failure");check(!MainActivity.running(h),"paused failure restored pause");
  MainActivity.pause(h,false);temperature(h);
  check(!MainActivity.libraryLoad(h,l,99999),"running failure");check(MainActivity.running(h),"running failure retained run");
  check(MainActivity.libraryLoad(h,l,index),"running success");check(MainActivity.running(h),"running success retained run");
  byte[][] labels={utf8("𝛑 & <Kelvin>"),utf8("°R"),utf8("°F"),utf8("°C"),utf8("")};
  check(MainActivity.libraryLabels(l,index,labels),"standard UTF-8 astral label");
  labels[0]=utf8("𝛑𝛑𝛑𝛑𝛑𝛑𝛑𝛑𝛑𝛑");check(labels[0].length==40,"UTF-8 test length");
  check(!MainActivity.libraryLabels(l,index,labels),"reject 40-byte Unicode label");
  labels[0]=new byte[]{(byte)0xc0,(byte)0x80};check(!MainActivity.libraryLabels(l,index,labels),"reject malformed UTF-8");
  File manifest=new File(out,"export.xml");check(MainActivity.libraryWrite(l,manifest.getPath()),"write labels");
  byte[] exported=Files.readAllBytes(manifest.toPath());check(!MainActivity.libraryWrite(l,manifest.getPath()),"no manifest overwrite");check(Arrays.equals(exported,Files.readAllBytes(manifest.toPath())),"existing export preserved");
  long reopened=MainActivity.libraryOpen(manifest.getPath());check(reopened!=0,"reopen labels");
  check(new String(MainActivity.libraryEntries(reopened)[index*10+5],StandardCharsets.UTF_8).equals("𝛑 & <Kelvin>"),"Unicode exact roundtrip");MainActivity.libraryClose(reopened);
  // Record the loaded program through the real W/PRGM card path.
  MainActivity.pointer(h,200,95,true);MainActivity.pointer(h,200,95,false);advance(h);
  check(MainActivity.card(h,null,1),"record blank in W/PRGM");
  MainActivity.pointer(h,200,95,true);MainActivity.pointer(h,200,95,false);advance(h);
  File custom=new File(out,"custom.xml"),data=new File(out,"recorded.prog"),temp=new File(out,"temporary.xml");
  check(MainActivity.libraryCapture(h,custom.getPath(),data.getPath(),temp.getPath(),utf8("My recorded program"),true),"capture card");
  byte[] saved=Files.readAllBytes(custom.toPath()),program=Files.readAllBytes(data.toPath());
  check(new String(saved,StandardCharsets.UTF_8).contains("original authorship not asserted"),"neutral capture provenance");
  check(!MainActivity.libraryCapture(h,custom.getPath(),data.getPath(),temp.getPath(),utf8("Duplicate"),true),"refuse duplicate filename");
  check(Arrays.equals(saved,Files.readAllBytes(custom.toPath()))&&Arrays.equals(program,Files.readAllBytes(data.toPath())),"old manifest/program unchanged");
  Files.write(temp.toPath(),utf8("occupied"));File failed=new File(out,"failed.prog");
  check(!MainActivity.libraryCapture(h,custom.getPath(),failed.getPath(),temp.getPath(),utf8("Failure"),true),"publication failure");
  check(!failed.exists()&&new String(Files.readAllBytes(temp.toPath()),StandardCharsets.UTF_8).equals("occupied"),"clean only new file");
  check(Arrays.equals(saved,Files.readAllBytes(custom.toPath())),"old manifest preserved on failed publication");
  MainActivity.close(h);h=MainActivity.open(new File(files,"calculators/65/65.kml").getPath());MainActivity.setSpeed(h,8);advance(h);
  reopened=MainActivity.libraryOpen(custom.getPath());check(reopened!=0&&MainActivity.libraryLoad(h,reopened,0),"fresh simulator capture reload");temperature(h);
  MainActivity.libraryClose(reopened);MainActivity.libraryClose(l);MainActivity.close(h);
  h=MainActivity.open(new File(files,"calculators/67/67.kml").getPath());check(h!=0,"open HP-67");MainActivity.setSpeed(h,8);advance(h);
  l=MainActivity.libraryOpen(new File(files,"pacs/cards-hp67-97-business/manifest.xml").getPath());check(l!=0,"Business library");index=index(l,"BD19A");
  MainActivity.pause(h,true);check(MainActivity.libraryLoad(h,l,index),"paused HP-67 physical card transaction");check(!MainActivity.running(h),"HP-67 load restored pause");
  check(!MainActivity.libraryLoad(h,l,99999)&&!MainActivity.running(h),"HP-67 failed load retained pause");MainActivity.pause(h,false);
  String[] inputs={"12000","13","6.75","0"};int[] functions={0,1,2,4};
  for(int i=0;i<inputs.length;i++){
   for(char digit:inputs[i].toCharArray()){MainActivity.key(h,digit,true);MainActivity.tick(h,0.1);MainActivity.key(h,digit,false);advance(h);}
   int x=37+54*functions[i];MainActivity.pointer(h,x,187,true);MainActivity.tick(h,0.1);MainActivity.pointer(h,x,187,false);advance(h);
  }
  MainActivity.pointer(h,199,187,true);MainActivity.tick(h,0.1);MainActivity.pointer(h,199,187,false);advance(h);
  String report=MainActivity.inspect(h,false);check(report.matches("(?s).*\\bX\\s+\"1920\\.00\".*"),report);
  java.util.regex.Matcher pc=java.util.regex.Pattern.compile("from pc\\[0\\] = 0x([0-9A-Fa-f]+)").matcher(MainActivity.disassembly(h));check(pc.find(),"current PC");
  check(MainActivity.breakpoint(h,Integer.parseInt(pc.group(1),16),true),"set current-PC breakpoint");check(MainActivity.running(h),"started running");
  check(!MainActivity.libraryLoad(h,l,index),"breakpoint interrupts card transaction");check(!MainActivity.running(h),"load must retain new breakpoint stop");
  MainActivity.libraryClose(l);MainActivity.close(h);
  System.out.println("PASS Android JNI paused/running loads (HP-67 1920 and breakpoint stop), UTF-8, safe export, actual recording, transactional capture and fresh numerical reload");
 }
}
