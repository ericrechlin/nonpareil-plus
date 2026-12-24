/* SPDX-License-Identifier: GPL-2.0-or-later */ package org.nonpareil.plus;

/** The cells of a tape that the HP printer font draws, at one pixel per dot.
 *  Pure Java, so tools/test_android_paper_cells.py runs tests/java/
 *  PaperCellsTest.java on the host JDK.
 *
 *  The roll (native/paper_render.h): a blank lead line, then each line's slot
 *  of ten dot rows, two blank feed rows above the eight ink rows.
 *  MainActivity.paperText is the tape decoded by the core (native/paper_text.c
 *  through native/android.c): {kind, lines, then per retained line the cell
 *  count, or -1 when the line is not text at all, followed by column, font
 *  code point and ROM dot count triples}. */
final class PaperCells {
	static final int WIDTH=168;   // NP_PAPER_WIDTH: the tape's dot columns

	private PaperCells(){}

	/** Whether the first rows dot rows of two tapes are the same. Both hold at
	 *  least that many. (Arrays.equals takes ranges only from Android 13 on.) */
	static boolean sameStart(int[] a,int[] b,int rows){
		for(int i=0,end=rows*WIDTH;i<end;i++)if(a[i]!=b[i])return false;
		return true;
	}

	/** The roll row at the top of an image showing the last rows dot rows of
	 *  the roll of lines lines. */
	static int first(int lines,int rows){return (lines+1)*10-rows;}
	/** The first line whose slot can reach an image that shows the roll from
	 *  roll row first. */
	static int firstLine(int first){return Math.max(0,first/10-1);}
	/** The roll row, less first, where line's slot starts in that image. */
	static int slotRow(int line,int first){return (line+1)*10-first;}

	/** One tape line's cells: null when the line is not text at all, else
	 *  {column, glyph, rom dots} triples (paperText's per-line block). */
	static int[][] parse(int[] text,int lines){
		int[][] cells=new int[lines][];
		int at=2;
		for(int line=0;line<lines;line++){
			int count=text[at++];
			if(count<0)continue;                       // not text: the dots show
			int[] triples=new int[count*3];
			System.arraycopy(text,at,triples,0,triples.length);
			at+=triples.length;
			cells[line]=triples;
		}
		return cells;
	}

	/** The ROM dots with every cell the font draws
	 *  emptied (set to paper), one pixel per dot, before they are scaled.
	 *  The font layer is drawn over the dots, and covers each cell it draws;
	 *  but scaled dots blur by half a dot about their edges, and zoomed in
	 *  that blur of the ROM glyphs the font replaces showed about the font's.
	 *  A cell's dots lie on its seven columns and eight ink rows (the two feed
	 *  rows above them are paper); they alone are emptied. dots: WIDTH x rows,
	 *  as MainActivity.paperDots fills it, the last rows of the roll, changed
	 *  here; text: MainActivity.paperText's array (null: nothing is emptied).
	 *  A line that is not text, and a cell without a glyph, keep its dots: the
	 *  font layer shows the dots there. Returns the number of cells emptied. */
	static int withoutFontCells(int[] dots,int rows,int[] text,int paper){
		if(dots==null||text==null||text.length<2||rows<=0||dots.length<WIDTH*rows)return 0;
		int lines=text[1],first=first(lines,rows),emptied=0;
		int[][] cells=parse(text,lines);
		for(int line=firstLine(first);line<lines;line++){
			int[] triples=cells[line];
			if(triples==null)continue;                  // graphics: the dots show
			int slot=slotRow(line,first);
			for(int i=0;i<triples.length;i+=3){
				int glyph=triples[i+1];
				if(glyph==0||glyph==' ')continue;       // no glyph: that cell's dots show; a space has none
				int x0=Math.max(0,triples[i]-2),x1=Math.min(WIDTH,triples[i]+5);   // the 7-column cell
				for(int y=Math.max(0,slot+2);y<Math.min(rows,slot+10);y++)
					for(int x=x0;x<x1;x++)dots[y*WIDTH+x]=paper;
				emptied++;
			}
		}
		return emptied;
	}
}
