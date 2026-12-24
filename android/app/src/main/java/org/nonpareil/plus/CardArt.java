/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

import android.graphics.Bitmap;

/** A loaded card's drawing (the .vector sidecar), read once per
 * card load. There is no scanned art any more: a card with no
 * drawing has no instance and the band uses text. */
final class CardArt implements AutoCloseable {
 final String key;
 private long drawn;
 private CardArt(String key,long drawn){this.key=key;this.drawn=drawn;}
 /** Reads path's .vector; null when the card has no drawing. */
 static CardArt load(String key,String path){
  return load(0,key,path);
 }
 static CardArt load(long handle,String key,String path){
  long d=MainActivity.cardDrawnLoad(handle,path);
  return d==0?null:new CardArt(key,d);
 }
 boolean hasDrawn(){return drawn!=0;}
 Bitmap picture(int w,int h,boolean handheld,double keyA,double keyE,float tl,float tr,float br,float bl,float[] contour){
  if(drawn==0||w<1||h<1)return null;
  int[] px=MainActivity.cardDrawnPicture(drawn,w,h,handheld,keyA,keyE,tl,tr,br,bl,contour);
  return px==null?null:Bitmap.createBitmap(px,w,h,Bitmap.Config.ARGB_8888);
 }
 /** The whole card filling w x h (the Card Library's picture), background outside its cut corners. */
 Bitmap whole(int w,int h,int background){
  if(drawn==0||w<1||h<1)return null;
  int[] px=MainActivity.cardDrawnPaint(drawn,w,h,background);
  return px==null?null:Bitmap.createBitmap(px,w,h,Bitmap.Config.ARGB_8888);
 }
 @Override public void close(){if(drawn!=0){MainActivity.cardDrawnFree(drawn);drawn=0;}}
}
