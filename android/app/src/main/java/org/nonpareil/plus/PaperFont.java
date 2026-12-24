/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Typeface;
import java.nio.ByteBuffer;

/** The printer paper drawn in the HP printer font
 *  (assets/HPprinter.ttf — the font Win32's "HP printer font (smooth)"
 *  paper style uses), instead of the ROM dot pattern. The tape is decoded
 *  to text cells per line by the core (native/paper_text.c, through
 *  MainActivity.paperText); each glyph is drawn from the font onto the
 *  paper's dot grid — the font is itself a slanted 5x7 dot design whose
 *  dot centres sit 107 font units apart horizontally (column 0 at x=53)
 *  and 86 apart vertically (bottom row centre at y=37) — supersampled
 *  without antialiasing and box filtered to coverage, then density matched
 *  so a cell carries the ink of its ROM dots, exactly as native/win32.c
 *  renders it. Cells that do not decode, glyphs the font lacks, and whole
 *  lines that are not text are left transparent: the caller draws the ROM
 *  dots beneath, and they show there.
 *
 *  The font is exclusive. The caller empties the
 *  cells this layer draws from those dots first (PaperCells.withoutFontCells),
 *  so the ROM glyphs the font replaces are not drawn at all. They used to be
 *  drawn and covered afterwards at screen resolution; scaled dots blur by
 *  half a dot about their edges, and zoomed in that blur of the glyphs showed
 *  right of each cell and above and below it. */
final class PaperFont {
	/** The paper colour of the core's dot image (paper_dot in native/paper_render.c). */
	static final int PAPER=0xfffffff8;

	private static Typeface face;

	static boolean available(Context context){return typeface(context)!=null;}

	/** context null: the font only if it is loaded already (MainActivity.paperFontBand). */
	static synchronized Typeface typeface(Context context){
		if(face==null&&context!=null)try{face=Typeface.createFromAsset(context.getAssets(),"HPprinter.ttf");}catch(RuntimeException ignored){}
		return face;
	}

	/** The text layer as an ALPHA_8 mask (ink coverage) over an image of
	 *  width x full: dot pitches px and py, the tape's visible dot-row count
	 *  rows (the image shows the last rows of the tape, exactly as
	 *  np_paper_dots does), text the tape decoded (MainActivity.paperText).
	 *  Null when the font is unavailable, nothing decodes, or the size is
	 *  degenerate. Transparent over everything the decoder does not cover:
	 *  whole not-text line bands, and each cell without a font glyph (7
	 *  columns by the line's 10 rows), where the caller's dots show. */
	static Bitmap layer(Context context,int[] text,int width,int full,float px,float py,int rows){
		if(text==null||text.length<2||rows<=0)return null;
		return band(context,text,width,full,px,py,PaperCells.first(text[1],rows),samples(width,full));
	}

	/** Supersampling for an image of width x full: 8, as win32's
	 *  paper_text_render, stepped down to 2 as the image grows past 8e6
	 *  samples. A view that renders the same image in tiles passes the whole
	 *  image's count, so its tiles cost and look the same per line. */
	static int samples(int width,int full){
		int S=8;
		while(S>2&&(double)width*full*S*S>8e6)S--;
		return S;
	}

	/** Render the font into a band beginning at an arbitrary roll row, each
	 *  pixel supersampled S times (samples()). */
	static Bitmap band(Context context,int[] text,int width,int full,float px,float py,double first,int S){
		Typeface font=typeface(context);
		if(font==null||text==null||text.length<2||width<=0||full<=0||px<=0||py<=0||S<1)return null;
		int lines=text[1];
		if(lines<=0)return null;
		int[][] cells=PaperCells.parse(text,lines);
		int from=PaperCells.firstLine((int)Math.floor(first));
		int bw=width*S,bh=full*S;
		Bitmap supers=Bitmap.createBitmap(bw,bh,Bitmap.Config.ALPHA_8);
		Canvas canvas=new Canvas(supers);
		Paint paint=new Paint();
		paint.setTypeface(font);paint.setAntiAlias(false);paint.setColor(Color.WHITE);
		double PX=px*S,PY=py*S,sx=PX/107.0,sy=PY/86.0;
		paint.setTextSize((float)(1024.0*sy));
		paint.setTextScaleX((float)(sx/sy));
		char[] one=new char[2];
		for(int line=from;line<lines;line++){
			double lineTop=(PaperCells.slotRow(line,0)-first)*PY;
			if(lineTop>bh)break;
			if(lineTop+10*PY<0)continue;
			int[] triples=cells[line];
			if(triples==null)continue;                  // graphics: the dots show
			int saved=canvas.save();
			canvas.clipRect(0,(float)(lineTop+2*PY),bw,(float)(lineTop+10*PY));
			for(int i=0;i<triples.length;i+=3){
				int glyph=triples[i+1];
				if(glyph==0||glyph==' ')continue;       // no glyph: that cell's dots show
				double x0=(triples[i]+0.5)*PX-53.0*sx;  // font column 0 centre -> data column 0 centre
				double baseline=lineTop+2.0*PY+6.5*PY+37.0*sy; // +2*PY: the ink rows start two feed rows down
				int n=Character.toChars(glyph,one,0);
				canvas.drawText(one,0,n,(float)x0,(float)baseline,paint);
			}
			canvas.restoreToCount(saved);
		}
		/* Box filter to coverage, then density match each drawn cell so it
		   carries the ink of its ROM dots (the font's dots are smaller than
		   the dot pitch). */
		float[] cover=new float[width*full];
		int stride=supers.getRowBytes();
		ByteBuffer pixels=ByteBuffer.allocate(stride*bh);
		supers.copyPixelsToBuffer(pixels);
		pixels.rewind();
		byte[] superAlpha=pixels.array();
		for(int y=0;y<full;y++)for(int x=0;x<width;x++){
			int dark=0;
			for(int j=0;j<S;j++){
				int base=(y*S+j)*stride+x*S;
				for(int i2=0;i2<S;i2++)dark+=(superAlpha[base+i2]&0xff);
			}
			cover[y*width+x]=dark/(255f*S*S);
		}
		density(cover,cells,lines,first,px,py,width,full);
		Bitmap layer=Bitmap.createBitmap(width,full,Bitmap.Config.ALPHA_8);
		int outStride=layer.getRowBytes();
		byte[] out=new byte[outStride*full];
		for(int y=0;y<full;y++)for(int x=0;x<width;x++){
			int a=Math.round(cover[y*width+x]*255);
			out[y*outStride+x]=(byte)a;
		}
		layer.copyPixelsFromBuffer(ByteBuffer.wrap(out));
		supers.recycle();
		return layer;
	}

	/** Scale each font-drawn cell's coverage so the cell carries the same
	 *  ink as the ROM rendering of that character (its ink dots times one
	 *  dot's area). Bisection finds the gain under clamping at full ink, as
	 *  win32's paper_text_density. */
	private static void density(float[] cover,int[][] cells,int lines,double first,double px,double py,int w,int h){
		for(int line=PaperCells.firstLine((int)Math.floor(first));line<lines;line++){
			double lineTop=(PaperCells.slotRow(line,0)-first)*py;
			if(lineTop>h)break;
			if(lineTop+10*py<0)continue;
			int[] triples=cells[line];
			if(triples==null)continue;
			for(int i=0;i<triples.length;i+=3){
				if(triples[i+1]==0||triples[i+1]==' ')continue;
				int dots=triples[i+2];
				int x0=(int)Math.round((triples[i]-2)*px),x1=(int)Math.round((triples[i]+5)*px); // the 7-column cell: no overlap
				int y0=(int)Math.floor(lineTop+2*py),y1=(int)Math.ceil(lineTop+10*py); // The cell's eight ink rows
				boolean clipped=y0<0||y1>h;             // a cell cut by the image edge scales by its whole-cell ink
				if(x0<0)x0=0;if(y0<0)y0=0;if(x1>w)x1=w;if(y1>h)y1=h;
				if(clipped||x0>=x1||y0>=y1)continue;
				double have=0;
				for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)have+=cover[y*w+x];
				double want=dots*px*py;
				if(have<=0||want<=have)continue;
				double lo=1,hi=8;
				for(int k=0;k<24;k++){
					double gain=(lo+hi)/2,sum=0;
					for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){double c=cover[y*w+x]*gain;sum+=c>1?1:c;}
					if(sum<want)lo=gain;else hi=gain;
				}
				for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){float c=cover[y*w+x]*(float)lo;cover[y*w+x]=c>1?1:c;}
			}
		}
	}

	private PaperFont(){}
}
