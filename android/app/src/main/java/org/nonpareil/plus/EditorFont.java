/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;

import android.content.Context;
import android.graphics.Typeface;

/** The fixed-width font of the program editor: DejaVu Sans Mono, which has the calculators' symbols
 *  (R⬇, x≠0, ↔) that the device's own monospace font lacks, so the columns line up. */
final class EditorFont{
 private static Typeface face;
 private EditorFont(){}
 static synchronized Typeface get(Context context){
  if(face==null){
   try{face=Typeface.createFromAsset(context.getAssets(),"DejaVuSansMono.ttf");}
   catch(RuntimeException ignored){face=Typeface.MONOSPACE;}
  }
  return face;
 }
}
