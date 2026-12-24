// SPDX-License-Identifier: GPL-2.0-or-later
package org.nonpareil.plus;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;

final class DmStyleSelectionTest {
 private static void check(boolean ok,String message){
  if(!ok)throw new AssertionError(message);
 }
 public static void main(String[] args)throws Exception{
  File files=new File(args[0]);
  for(int i=1;i<args.length;i++){
   String model=args[i];
   boolean collector=model.equals("15c")||model.equals("16c");
   String[] expectedVariants=collector?new String[]{"dmstyle","ce"}:new String[]{"dmstyle"};
   String[] variants=CalculatorBundle.appearanceLabels(CalculatorBundle.skinLabels(files,model),expectedVariants);
   check(Arrays.equals(variants,expectedVariants),model+" variant menu");
   File standard=CalculatorBundle.resolveSkinKml(files,model,"adaptive");
   check(standard.isFile()&&standard.getParentFile().getName().equals(model+"-adaptive"),model+" default");
   String[] firmware=standard.getParentFile().list((dir,name)->name.endsWith(".ncd"));
   check(firmware!=null&&firmware.length>0,model+" firmware");
   for(String variant:variants){
    File selected=CalculatorBundle.resolveSkinKml(files,model,variant);
    check(selected.isFile()&&selected.getParentFile().getName().equals(model+"-"+variant),model+" variant path");
    String kml=new String(Files.readAllBytes(selected.toPath()),StandardCharsets.UTF_8);
    if(variant.equals("ce")){
     String title="HP "+model+" CE";
     check(kml.contains("label \""+title+"\"")&&kml.contains("title \""+title+"\""),model+" CE name");
     check(kml.contains("face \""+model+"-portrait.face\""),model+" CE portrait");
    }else{
     check(kml.contains("label \"DM Style\"")&&kml.contains("dmstyle"),model+" DM Style label");
    }
    for(String name:firmware){
     File expected=new File(standard.getParentFile(),name),actual=new File(selected.getParentFile(),name);
     check(Arrays.equals(Files.readAllBytes(expected.toPath()),Files.readAllBytes(actual.toPath())),model+" "+name);
    }
   }
  }
  System.out.println("Android Voyager variant discovery and KML selection: PASS");
 }
}
