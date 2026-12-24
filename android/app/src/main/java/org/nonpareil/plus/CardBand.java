/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.graphics.*;
import java.nio.charset.StandardCharsets;
import java.util.*;

/** Draw-only adapter: native shared code owns geometry, wrapping and ellipsis. */
final class CardBand {
 static double[] measure(byte[] utf8,int size){
  String text=new String(utf8,StandardCharsets.UTF_8);
  Paint p=new Paint(Paint.ANTI_ALIAS_FLAG);p.setTypeface(Typeface.DEFAULT);p.setTextSize(size);
  Rect ink=new Rect();p.getTextBounds(text,0,text.length(),ink);Paint.FontMetrics f=p.getFontMetrics();
  return new double[]{p.measureText(text),ink.left,ink.right,
   Math.max(-f.ascent,-ink.top),Math.max(f.descent,ink.bottom),Math.max(f.descent-f.ascent,f.bottom-f.top)};
 }
 static final class Run {
  final int size;final float x,y;final boolean gold;final String text;final RectF cell;
  /** size, x, baseline, gold (1: a shifted function, printed in gold), text. */
  Run(byte[] encoded,RectF bounds){cell=new RectF(bounds);String[] f=new String(encoded,StandardCharsets.UTF_8).split("\\t",5);
   size=Integer.parseInt(f[0]);x=Float.parseFloat(f[1]);y=Float.parseFloat(f[2]);gold=f[3].equals("1");text=f[4];}
 }
 Path outline, holder;
 int yellow,stock;
 final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
 final ArrayList<Run> runs=new ArrayList<>();
 String signature;RectF band;boolean valid;
 /** True when the last layout chose the drawn card. */
 boolean art;
 Bitmap picture;
 Rect pictureRect;
 /** Set by the activity: the card shows its labels as text (a tap on the card or
  * edited labels) although it has a drawing. */
 boolean showText;
 boolean handheld, hp65;
 /** True when the last layout had a drawing to switch to (so a tap on the band switches it). */
 boolean switchable;
 static int px(float origin,int value,float scale){return Math.round(origin+value*scale);}
 void draw(Canvas canvas,RectF dst,int width,int height,int[] geometry,String[] card){draw(canvas,dst,width,height,geometry,card,null);}
 /** cardArt: null when the card has no drawing. Either way failure falls back to the text band. */
 void draw(Canvas canvas,RectF dst,int width,int height,int[] geometry,String[] card,CardArt cardArt){
  if(card==null||geometry==null||geometry.length<28||dst.width()<=0||dst.height()<=0)return;
  boolean hasInsets=geometry.length==32;
  boolean hasContour=geometry.length>=34;
  String key=dst.toString()+Arrays.toString(geometry)+Arrays.toString(card)+
   (cardArt==null?"":cardArt.key+"@"+System.identityHashCode(cardArt))+(showText?"/text":"/drawn")+handheld+hp65;
  if(!key.equals(signature)){
   signature=key;runs.clear();valid=false;art=false;picture=null;pictureRect=null;
   switchable=cardArt!=null&&cardArt.hasDrawn();
   float sx=dst.width()/width,sy=dst.height()/height;
   RectF[] boxes=new RectF[7];
   for(int i=0;i<7;i++)boxes[i]=new RectF(dst.left+geometry[i*4]*sx,dst.top+geometry[i*4+1]*sy,
     dst.left+(geometry[i*4]+geometry[i*4+2])*sx,dst.top+(geometry[i*4+1]+geometry[i*4+3])*sy);
   band=boxes[0];boolean ok=true;
   holder=null;
   if(hasContour){
    holder=new Path();
    holder.moveTo(dst.left+geometry[28]*sx/256,dst.top+geometry[29]*sy/256);
    for(int i=30;i<geometry.length;i+=2)
     holder.lineTo(dst.left+geometry[i]*sx/256,dst.top+geometry[i+1]*sy/256);
    holder.close();
   }else if(hasInsets){
    holder=new Path();
    holder.moveTo(band.left+geometry[28]*sx,band.top);
    holder.lineTo(band.right-geometry[29]*sx,band.top);
    holder.lineTo(band.right-geometry[30]*sx,band.bottom);
    holder.lineTo(band.left+geometry[31]*sx,band.bottom);
    holder.close();
   }
   /* The text scales with the card it is printed on, as on Win32
      (np_cl_paint: the title's font is its strip's height, each label's three
      quarters of it). The old flat 12/14 px per skin pixel left the text
      microscopic wherever the band is large - the 65/67 portrait face fills a
      phone screen, so its band towered over the text. The fit still keeps
      every run inside its box (wrapping and ellipsis). */
   int titleH=Math.round(boxes[1].height());
   for(int i=1;i<7;i++){
    RectF box=new RectF(boxes[i]);box.inset(1,i==1?0:1);
    byte[] text=card[i==1?0:i].getBytes(StandardCharsets.UTF_8);
    byte[] id=i==1?card[1].getBytes(StandardCharsets.UTF_8):null;
    int desired=Math.min(32,Math.max(8,i==1?titleH:Math.round(titleH*0.75f)));
    byte[][] fitted=MainActivity.cardBandFit(text,id,box.left,box.top,box.width(),box.height(),desired);
    if(fitted==null){ok=false;break;}for(byte[] run:fitted)runs.add(new Run(run,box));
   }
   int clipped=card.length>10?Integer.parseInt(card[10]):3;
   float[] points=MainActivity.cardOutline(band.width(),band.height(),hp65,clipped);
   outline=new Path();
   if(points!=null){
    outline.moveTo(band.left+points[0],band.top+points[1]);
    for(int i=2;i<points.length;i+=2)outline.lineTo(band.left+points[i],band.top+points[i+1]);
    outline.close();
   }
   yellow=MainActivity.cardYellow();
   stock=MainActivity.cardStock();
   valid=ok;
   if(switchable&&!showText){
    pictureRect=new Rect(px(dst.left,geometry[0],sx),px(dst.top,geometry[1],sy),
      px(dst.left,geometry[0]+geometry[2],sx),px(dst.top,geometry[1]+geometry[3],sy));
    // The Canvas clips at fractional coordinates, while the bitmap bounds are rounded.
    float left=hasInsets?band.left-pictureRect.left+1:0;
    float right=hasInsets?pictureRect.right-band.right+1:0;
    float[] contour=null;
    if(hasContour){
     contour=new float[geometry.length-28];
     for(int i=28;i<geometry.length;i+=2){
      contour[i-28]=dst.left+geometry[i]*sx/256-pictureRect.left;
      contour[i-27]=dst.top+geometry[i+1]*sy/256-pictureRect.top;
     }
    }
    picture=cardArt.picture(pictureRect.width(),pictureRect.height(),handheld,
      boxes[2].centerX()-pictureRect.left,boxes[6].centerX()-pictureRect.left,
      hasInsets?geometry[28]*sx+left:0,hasInsets?geometry[29]*sx+right:0,
      hasInsets?geometry[30]*sx+right:0,hasInsets?geometry[31]*sx+left:0,contour);
    art=picture!=null;
   }
  }
  // A known band always hides stale defaults for an active card. If it is too
  // small for readable text, retain accessible full labels without clipping.
  canvas.save();canvas.clipRect(band);
  if(holder!=null&&(!art||!hasContour))canvas.clipPath(holder);
  if(art){
   canvas.drawBitmap(picture,null,pictureRect,null);
   canvas.restore();return;
  }
  paint.setColor(stock);canvas.drawPath(outline,paint);
  canvas.clipPath(outline);
  if(!valid){canvas.restore();return;}
  paint.setTypeface(Typeface.DEFAULT);
  // A shifted function (67/97 labels) is printed in gold, the unshifted in white.
  for(Run r:runs){paint.setColor(r.gold?yellow:Color.WHITE);paint.setTextSize(r.size);canvas.drawText(r.text,r.x,r.y,paint);}canvas.restore();
 }
}
