/* SPDX-License-Identifier: GPL-2.0-or-later */
package org.nonpareil.plus;
import java.awt.Color;
import java.awt.Graphics2D;
import java.awt.RenderingHints;
import java.awt.image.BufferedImage;
import java.util.Arrays;

/** On the host JDK: with the HP printer font on, the
 *  ROM glyphs the font replaces are not drawn at all. Each cell the font
 *  draws is emptied in the dot image itself (PaperCells.withoutFontCells)
 *  before the image is scaled, where the Android view (Calculator.drawPaper)
 *  and the Printer paper sheet used to draw the dots first and cover the
 *  cell afterwards at screen resolution.
 *
 *  The tape is the HP-97's "5.00  ***" in its twenty 7-column cells, one
 *  cell of it without a font glyph (the dots show there) and a second line
 *  that is not text (graphics: its dots show). */
public final class PaperCellsTest {
	static final int WIDTH=168,INK=0xff202020,PAPER=0xfffffff8;
	/** The cells of line 0 the font draws: 5, 0, 0, *, *, * (the '.' cell has no glyph). */
	static final int[] FONT_CELLS={0,2,3,6,7,8};
	static final int NO_GLYPH_CELL=1;
	static void check(boolean ok,String what){if(!ok)throw new AssertionError(what);}

	/** Two printed lines as the core's dot image gives them, 168 x 30: the
	 *  blank lead line, then each line's slot of two feed rows and eight ink
	 *  rows. Every glyph column carries ink on alternating rows. */
	static int[] tape(){
		int[] dots=new int[WIDTH*30];
		Arrays.fill(dots,PAPER);
		char[] glyphs={'5','.','0','0',' ',' ','*','*','*'};
		for(int line=0;line<2;line++)
			for(int cell=0;cell<20;cell++)
				for(int x=0;x<5;x++)for(int y=0;y<8;y++)
					if(cell<glyphs.length&&glyphs[cell]!=' '&&(x*3+y+cell)%2==0)
						dots[((line+1)*10+2+y)*WIDTH+cell*7+2+x]=INK;
		return dots;
	}

	/** The core's decode of that tape: line 0 is text (the '.' cell has no
	 *  font glyph: glyph 0), line 1 is not. */
	static int[] text(){
		int[] flat=new int[2+1+20*3+1];
		flat[0]=1;flat[1]=2;
		flat[2]=20;
		char[] glyphs={'5','.','0','0',' ',' ','*','*','*'};
		for(int cell=0;cell<20;cell++){
			int at=3+cell*3;
			flat[at]=cell*7+2;
			flat[at+1]=cell==NO_GLYPH_CELL?0:cell<glyphs.length?glyphs[cell]:' ';
			flat[at+2]=cell<glyphs.length&&glyphs[cell]!=' '?10:0;
		}
		flat[flat.length-1]=-1;
		return flat;
	}

	static int ink(int[] dots,int from,int to){
		int n=0;for(int i=from;i<to;i++)if(dots[i]==INK)n++;return n;
	}

	/** The last rows dot rows of the roll. */
	static int[] tail(int[] dots,int rows){
		return Arrays.copyOfRange(dots,(30-rows)*WIDTH,30*WIDTH);
	}

	/** What the whole roll looks like once the ink rows of the font's cells
	 *  of line 0 (roll rows 12 to 19) are paper. */
	static int[] emptiedRoll(int[] roll){
		int[] out=roll.clone();
		for(int y=12;y<20;y++)for(int cell:FONT_CELLS)for(int x=cell*7;x<cell*7+7;x++)out[y*WIDTH+x]=PAPER;
		return out;
	}

	/** dots (168 x rows) enlarged k times with bilinear filtering, as a
	 *  filtered Bitmap or canvas draws them. */
	static BufferedImage enlarged(int[] dots,int rows,int k){
		BufferedImage source=new BufferedImage(WIDTH,rows,BufferedImage.TYPE_INT_RGB);
		source.setRGB(0,0,WIDTH,rows,dots,0,WIDTH);
		BufferedImage out=new BufferedImage(WIDTH*k,rows*k,BufferedImage.TYPE_INT_RGB);
		Graphics2D g=out.createGraphics();
		g.setRenderingHint(RenderingHints.KEY_INTERPOLATION,RenderingHints.VALUE_INTERPOLATION_BILINEAR);
		g.drawImage(source,0,0,WIDTH*k,rows*k,null);
		g.dispose();
		return out;
	}

	/** Pixels that are not paper in the band right of the cell's rectangle
	 *  on its ink rows: half a dot wide, where a scaled dot column's blurred
	 *  edge lands. column is the cell's first glyph column. */
	static int bandRight(BufferedImage image,int column,int slot,int k){
		int n=0,x0=(column+5)*k,x1=x0+k/2;
		for(int y=(slot+2)*k;y<(slot+10)*k;y++)for(int x=x0;x<x1;x++)if(image.getRGB(x,y)!=PAPER)n++;
		return n;
	}
	/** The same above and below the rectangle: the half dot over its top
	 *  ink row and under its bottom one, across the glyph columns. */
	static int[] bandsAboveBelow(BufferedImage image,int column,int slot,int k){
		int above=0,below=0,x0=column*k,x1=(column+5)*k;
		for(int x=x0;x<x1;x++){
			for(int y=(slot+2)*k-k/2;y<(slot+2)*k;y++)if(image.getRGB(x,y)!=PAPER)above++;
			for(int y=(slot+10)*k;y<(slot+10)*k+k/2;y++)if(image.getRGB(x,y)!=PAPER)below++;
		}
		return new int[]{above,below};
	}

	/** Which rows of a grown roll still stand (MainActivity.PaperView.setTape). */
	static void sameStart(){
		int[] was=tape(),grown=Arrays.copyOf(was,was.length+WIDTH*10);
		check(PaperCells.sameStart(new int[0],was,0),"an empty roll starts every roll");
		check(PaperCells.sameStart(was,grown,30),"the rows before a new line are the same");
		grown[WIDTH*30]^=1;
		check(PaperCells.sameStart(was,grown,30),"a row after them does not count");
		grown[WIDTH*30-1]^=1;
		check(!PaperCells.sameStart(was,grown,30),"the last dot of them counts");
		check(PaperCells.sameStart(was,grown,29),"the rows above it are still the same");
	}

	public static void main(String[] args){
		sameStart();
		System.setProperty("java.awt.headless","true");
		int[] roll=tape(),decoded=text(),want=emptiedRoll(roll);
		int[] emptied=roll.clone();
		int cells=PaperCells.withoutFontCells(emptied,30,decoded,PAPER);
		check(cells==FONT_CELLS.length,FONT_CELLS.length+" cells carry a glyph: "+cells);
		/* Exactly the six cells the font draws have their dots removed: paper
		 * on their seven columns and eight ink rows, the feed rows above
		 * untouched. */
		check(Arrays.equals(emptied,want),"the whole roll: only the font cells' ink rows of line 0 are to be paper");
		for(int cell:FONT_CELLS)for(int y=12;y<20;y++)for(int x=cell*7;x<cell*7+7;x++)
			check(emptied[y*WIDTH+x]==PAPER,"font cell "+cell+" keeps a dot at "+x+","+y);
		/* Everything else is as it was: the lead line, the cell without a
		 * glyph, the blank cells, and the whole line that is not text. */
		check(ink(roll,10*WIDTH,20*WIDTH)>0&&ink(roll,20*WIDTH,30*WIDTH)>0,"the tape has ink on both lines");
		check(ink(emptied,NO_GLYPH_CELL*7+12*WIDTH,NO_GLYPH_CELL*7+7+20*WIDTH)>0,"the cell without a glyph lost its ink");
		for(int y=20;y<30;y++)for(int x=0;x<WIDTH;x++)
			check(emptied[y*WIDTH+x]==roll[y*WIDTH+x],"the line that is not text changed at "+x+","+y);
		for(int y=0;y<10;y++)for(int x=0;x<WIDTH;x++)check(emptied[y*WIDTH+x]==PAPER,"the lead line changed");
		for(int cell:new int[]{4,5,9,19})for(int y=10;y<20;y++)for(int x=cell*7;x<cell*7+7;x++)
			check(emptied[y*WIDTH+x]==PAPER,"a blank cell is not paper at "+x+","+y);
		/* Nothing to decode, or an image of another size: nothing changes. */
		int[] bare=roll.clone();
		check(PaperCells.withoutFontCells(bare,30,null,PAPER)==0&&Arrays.equals(bare,roll),"null text changed the dots");
		check(PaperCells.withoutFontCells(bare,1681,decoded,PAPER)==0&&Arrays.equals(bare,roll),"a short image changed the dots");
		/* The embedded paper shows the last rows of the roll: the same cells,
		 * wherever the image cuts them. Line 0's slot is roll rows 10 to 19: an
		 * image of ten rows or fewer (rows 20 up) holds none of it. */
		for(int rows:new int[]{30,25,20,15,11,10,3}){
			int[] image=tail(roll,rows);
			int changed=PaperCells.withoutFontCells(image,rows,decoded,PAPER);
			check(Arrays.equals(image,tail(want,rows)),"the "+rows+"-row image is not the emptied roll's last rows");
			check(changed==(rows>10?FONT_CELLS.length:0),"the font's cells in the image: "+changed+" at "+rows+" rows");
		}
		/* A sheet with white paper, emptied in the face's paper colour: the
		 * font cells' ink rows take that colour, their feed rows stay white. */
		int[] white=roll.clone();
		for(int i=0;i<white.length;i++)if(white[i]==PAPER)white[i]=0xffffffff;
		PaperCells.withoutFontCells(white,30,decoded,PAPER);
		for(int cell:FONT_CELLS){
			for(int y=10;y<12;y++)for(int x=cell*7;x<cell*7+7;x++)check(white[y*WIDTH+x]==0xffffffff,"a feed row of font cell "+cell+" is not white at "+x+","+y);
			for(int y=12;y<20;y++)for(int x=cell*7;x<cell*7+7;x++)check(white[y*WIDTH+x]==PAPER,"an ink row of font cell "+cell+" is not paper at "+x+","+y);
		}
		/* The artifact itself. Enlarged eight times with bilinear filtering,
		 * as the embedded paper is zoomed in: a dot's edge spreads over half
		 * a dot pitch. Before, the dots were scaled first and each font cell
		 * covered afterwards at screen resolution, so the blurred edge of the
		 * cell's last dot column and of its top and bottom dot rows showed
		 * right of the cell and above and below it. Now the cells are empty
		 * before scaling and nothing is left to show. */
		int k=8;
		BufferedImage old=enlarged(roll,30,k);
		Graphics2D g=old.createGraphics();g.setColor(new Color(PAPER));
		for(int cell:FONT_CELLS)g.fillRect(cell*7*k,12*k,7*k,8*k);       // the old blank mask: the cell's ink rows
		g.dispose();
		BufferedImage now=enlarged(emptied,30,k);
		int oldRight=0,oldAbove=0,oldBelow=0;
		for(int cell:FONT_CELLS){
			oldRight+=bandRight(old,cell*7+2,10,k);
			int[] ab=bandsAboveBelow(old,cell*7+2,10,k);oldAbove+=ab[0];oldBelow+=ab[1];
			check(bandRight(now,cell*7+2,10,k)==0,"a trace of the dots right of font cell "+cell);
			int[] none=bandsAboveBelow(now,cell*7+2,10,k);
			check(none[0]==0&&none[1]==0,"a trace of the dots above or below font cell "+cell);
		}
		check(oldRight>0&&oldAbove>0&&oldBelow>0,"the old pipeline left no blur: "+oldRight+" "+oldAbove+" "+oldBelow);
		/* The cell without a glyph keeps its dots, blurred like any dots. */
		check(bandRight(now,NO_GLYPH_CELL*7+2,10,k)>0,"the cell without a glyph lost its dots");
		System.out.println("PASS "+FONT_CELLS.length+" font cells emptied of the 20, the cell without a glyph and the line that is not text untouched; "
			+"enlarged "+k+"x, the half-dot bands about the font cells hold "+oldRight+" / "+oldAbove+" / "+oldBelow+" non-paper pixels (right / above / below) "
			+"when the scaled dots were covered afterwards and 0 / 0 / 0 now");
	}
}
