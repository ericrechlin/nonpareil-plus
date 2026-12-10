/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * HP-92198 display memory and escape handling, adapted from ILVideo80 1.31
 * (Vid80Dev.cpp) by Christoph Giesselink and J-F Garnier. GPL-2.0-or-later.
 *
 * Keep the upstream linear screen memory and continuation flags. The caller
 * can render directly from the visible rows, so printable bytes need no
 * allocation, string conversion, or full-screen copy.
 */
#include <string.h>
#include "terminal.h"

enum { HARDWARE_ROWS = 48 };

static unsigned char *Line(Terminal *t, int row)
{
	return t->cells + row * t->cols;
}

static void BlankLines(Terminal *t, int row, int count)
{
	memset(Line(t,row),' ',(size_t) count * t->cols);
	memset(t->continued + row,0,(size_t) count);
}

static void MoveLines(Terminal *t, int dest, int src, int count)
{
	memmove(Line(t,dest),Line(t,src),(size_t) count * t->cols);
	memmove(t->continued + dest,t->continued + src,(size_t) count);
}

static void InsertLine(Terminal *t, int row)
{
	MoveLines(t,row + 1,row,t->bufferRows - row - 1);
	BlankLines(t,row,1);
}

static void DeleteLines(Terminal *t, int row, int count)
{
	MoveLines(t,row,row + count,t->bufferRows - row - count);
	BlankLines(t,t->bufferRows - count,count);
}

static int EndOfInputLine(const Terminal *t, int row)
{
	while (row + 1 < t->bufferRows && t->continued[row]) ++row;
	return row;
}

static void CursorLeft(Terminal *t)
{
	if (t->x-- == 0)
	{
		t->x = t->cols - 1;
		if (t->y-- == 0) t->x = t->y = 0;
	}
}

static void CursorRight(Terminal *t)
{
	if (++t->x == t->cols)
	{
		t->x = 0;
		if (++t->y == t->rows) t->y = 0;
	}
}

/* Advance the viewport, discarding the oldest line when memory is full. */
static void Scroll(Terminal *t)
{
	if (t->firstRow + t->rows < t->bufferRows) ++t->firstRow;
	else DeleteLines(t,0,1);
}

static void EvalLF(Terminal *t)
{
	if (++t->y == t->rows)
	{
		t->y = t->rows - 1;
		Scroll(t);
		BlankLines(t,t->firstRow + t->y,1);
	}
}

static void InsertChar(Terminal *t, unsigned char data)
{
	int row = t->firstRow + t->y;
	int last = EndOfInputLine(t,row);
	int end = t->cols;
	int next = row + (t->x == t->cols - 1);
	int addLine;
	unsigned char *start;

	while (end > 0 && Line(t,last)[end - 1] == ' ') --end;
	addLine = end == t->cols || next > last;
	if (addLine)
	{
		t->continued[last] = 1;
		++last;
		end = 0;
	}

	if (next == t->firstRow + t->rows || (addLine && last == t->firstRow + t->rows))
	{
		if (t->firstRow + t->rows == t->bufferRows)
		{
			--row;
			--next;
			--last;
		}
		Scroll(t);
	}
	if (addLine && last < t->bufferRows) InsertLine(t,last);

	if (row >= 0)
	{
		start = Line(t,row) + t->x;
		if (Line(t,last) + end > start)
		{
			unsigned char *limit = Line(t,t->bufferRows) - 1;
			unsigned char *tail = Line(t,last) + end;
			if (tail > limit) tail = limit;
			memmove(start + 1,start,(size_t) (tail - start));
		}
		*start = data;
	}
	t->x = (t->x + 1) % t->cols;
	t->y = next >= t->firstRow ? next - t->firstRow : 0;
}

static void DeleteChar(Terminal *t)
{
	int row = t->firstRow + t->y;
	int last = EndOfInputLine(t,row);
	unsigned char *start = Line(t,row) + t->x;
	unsigned char *end = Line(t,last) + t->cols - 1;

	memmove(start,start + 1,(size_t) (end - start));
	*end = ' ';
	while (last > row)
	{
		int col = t->cols;
		while (col > 0 && Line(t,last)[col - 1] == ' ') --col;
		if (col) break;
		t->continued[--last] = 0;
		DeleteLines(t,last + 1,1);
	}
}

void TerminalClear(Terminal *t)
{
	BlankLines(t,0,t->bufferRows);
	t->firstRow = t->x = t->y = 0;
	t->cursorOn = 1;
	t->insert = t->wrap = t->esc = t->monitorChars = 0;
	++t->serial;
}

static void SetSize(Terminal *t, int cols, int rows)
{
	t->cols = cols;
	t->rows = rows;
	t->bufferRows = rows <= 24 ? HARDWARE_ROWS : rows + 24;
}

void TerminalInit(Terminal *t, int cols, int rows)
{
	memset(t,0,sizeof(*t));
	if (cols < 1) cols = 1;
	if (cols > TERMINAL_MAX_COLS) cols = TERMINAL_MAX_COLS;
	if (rows < 1) rows = 1;
	if (rows > TERMINAL_MAX_ROWS) rows = TERMINAL_MAX_ROWS;
	SetSize(t,cols,rows);
	TerminalClear(t);
}

void TerminalResize(Terminal *t, int cols, int rows)
{
	Terminal old;
	int row, keep, width, shift;

	if (cols < 1 || cols > TERMINAL_MAX_COLS || rows < 1 || rows > TERMINAL_MAX_ROWS) return;
	if (cols == t->cols && rows == t->rows) return;
	old = *t;
	SetSize(t,cols,rows);
	t->firstRow = old.firstRow;
	if (t->firstRow > t->bufferRows - rows) t->firstRow = t->bufferRows - rows;
	BlankLines(t,0,t->bufferRows);
	shift = old.firstRow - t->firstRow;
	keep = old.rows < rows ? old.rows : rows;
	keep += t->firstRow;
	width = old.cols < cols ? old.cols : cols;
	for (row = 0; row < keep; ++row)
		memcpy(Line(t,row),Line(&old,row + shift),(size_t) width);
	if (cols == old.cols) memcpy(t->continued,old.continued + shift,(size_t) keep);
	if (t->x >= cols) t->x = cols - 1;
	if (t->y >= rows) t->y = rows - 1;
	t->wrap = t->esc = 0;
	++t->serial;
}

static void VideoMode(Terminal *t, int cols, int rows)
{
	SetSize(t,cols,rows);
	BlankLines(t,0,t->bufferRows);
	t->x = t->y = t->firstRow = 0;
	++t->serial;
}

void TerminalHardReset(Terminal *t)
{
	t->pal = t->roman8 = t->monitor = t->insertMode = 0;
	SetSize(t,80,24);
	TerminalClear(t);
}

static void Escape(Terminal *t, int ch)
{
	int row = t->firstRow + t->y;
	int last;

	switch (ch)
	{
	case '>': t->cursorOn = 1; break;
	case '<': t->cursorOn = 0; break;
	case 'A': if (t->y > 0) --t->y; break;
	case 'B': if (t->y < t->rows - 1) ++t->y; break;
	case 'C': CursorRight(t); break;
	case 'D': CursorLeft(t); break;
	case 'E': TerminalClear(t); return;
	case 'H': t->x = t->y = 0; break;
	case 'J':
		BlankLines(t,row + 1,t->rows - t->y - 1);
		memset(Line(t,row) + t->x,' ',(size_t) (t->cols - t->x));
		t->continued[row] = 0;
		break;
	case 'K':
		memset(Line(t,row) + t->x,' ',(size_t) (t->cols - t->x));
		last = EndOfInputLine(t,row);
		t->continued[row] = 0;
		DeleteLines(t,row + 1,last - row);
		break;
	case 'L': InsertLine(t,row); break;
	case 'M': DeleteLines(t,row,1); break;
	case 'N': t->insert = t->insertMode = 1; break;
	case 'O': case 'P': DeleteChar(t); break; // P is the HP-71B display alias
	case 'Q': t->insert = 1; break;
	case 'R': t->insert = t->insertMode = 0; break;
	case 'S': if (t->firstRow + t->rows < t->bufferRows) ++t->firstRow; break;
	case 'T': if (t->firstRow > 0) --t->firstRow; break;
	case 'Y': t->monitor = 1; break;
	case 'Z': t->monitor = 0; break;
	case '[': VideoMode(t,80,24); break;
	case ']': VideoMode(t,40,20); break;
	case '/': t->pal = 0; break;
	case '=': t->pal = 1; break;
	case 'e': TerminalHardReset(t); return;
	case 'h': t->x = t->y = t->firstRow = 0; break;
	case 'j': t->roman8 = 1; break;
	case 'k': t->roman8 = 0; break;
	case '%': t->esc = 2; return;
	default: return; // includes the upstream no-op RAM test (ESC z)
	}
	++t->serial;
}

static int Decode(Terminal *t, int ch)
{
	int row;

	if (t->esc && !t->monitor)
	{
		int esc = t->esc;
		t->esc = 0;
		t->wrap = 0;
		if (esc == 1) Escape(t,ch);
		else if (esc == 2)
		{
			t->escCol = ch;
			t->esc = 3;
		}
		else if (t->escCol < t->cols && ch < t->rows)
		{
			t->x = t->escCol;
			t->y = ch;
			++t->serial;
		}
		return 0;
	}

	if (!t->monitor)
	{
		switch (ch)
		{
		case 8: CursorLeft(t); t->wrap = 0; ++t->serial; return 0;
		case 10:
			if (!t->wrap) EvalLF(t);
			row = t->firstRow + t->y;
			if (row > 0) t->continued[row - 1] = 0;
			t->wrap = 0;
			++t->serial;
			return 0;
		case 13: t->x = 0; ++t->serial; return 0;
		case 27: t->esc = 1; return 0;
		}
		// Keep the two calculator glyphs used by existing Large Screen skins.
		if (ch != 12 && ch != 28 && (t->roman8 ? ch : (ch & 127)) < 32) return 0;
	}
	else
	{
		if (ch == 0) return 0;
		if ((ch & 127) < 32) t->monitorChars = 1;
		if (t->esc && ch == 'Z') t->monitor = 0;
		t->esc = ch == 27;
	}

	return 1;
}

void TerminalChar(Terminal *t, int ch)
{
	int row;

	ch &= 255;
	if ((t->esc || t->monitor || ch < 32 || ch > 126) && !Decode(t,ch)) return;
	t->wrap = 0;
	if (t->insertMode) InsertChar(t,(unsigned char) ch);
	else
	{
		row = t->firstRow + t->y;
		Line(t,row)[t->x] = (unsigned char) ch;
		if (++t->x == t->cols)
		{
			t->continued[row] = 1;
			t->x = 0;
			EvalLF(t);
			t->wrap = 1;
		}
	}
	++t->serial;
}

/* The screen in a saved calculator: what it shows, the cursor and the modes,
 * in little-endian 32-bit fields and bytes, the same on every platform. */
enum { STATE_VERSION = 1, STATE_FIELDS = 17 };

static void Put32(unsigned char *p, int v)
{
	unsigned u = (unsigned) v;
	p[0] = (unsigned char) u; p[1] = (unsigned char) (u >> 8);
	p[2] = (unsigned char) (u >> 16); p[3] = (unsigned char) (u >> 24);
}

static int Get32(const unsigned char *p)
{
	return (int) ((unsigned) p[0] | (unsigned) p[1] << 8 | (unsigned) p[2] << 16 | (unsigned) p[3] << 24);
}

size_t TerminalStateSize(const Terminal *t)
{
	return STATE_FIELDS * 4 + (size_t) t->bufferRows * t->cols + (size_t) t->bufferRows;
}

size_t TerminalSaveState(const Terminal *t, unsigned char *out, size_t size)
{
	const int fields[STATE_FIELDS] = {
		STATE_VERSION, t->cols, t->rows, t->firstRow, t->bufferRows, t->x, t->y, t->cursorOn, t->insert,
		t->wrap, t->esc, t->escCol, t->insertMode, t->monitor, t->monitorChars, t->roman8, t->pal };
	size_t need = TerminalStateSize(t), cells = (size_t) t->bufferRows * t->cols;
	int i;

	if (size < need) return 0;
	for (i = 0; i < STATE_FIELDS; ++i) Put32(out + 4 * i,fields[i]);
	memcpy(out + STATE_FIELDS * 4,t->cells,cells);
	memcpy(out + STATE_FIELDS * 4 + cells,t->continued,(size_t) t->bufferRows);
	return need;
}

/* 1 when the saved screen is taken; 0 leaves the screen as it is (another
 * version, or values no screen can have) */
int TerminalLoadState(Terminal *t, const unsigned char *in, size_t size)
{
	int f[STATE_FIELDS], i;
	size_t cells;

	if (size < STATE_FIELDS * 4) return 0;
	for (i = 0; i < STATE_FIELDS; ++i) f[i] = Get32(in + 4 * i);
	if (f[0] != STATE_VERSION) return 0;
	if (f[1] < 1 || f[1] > TERMINAL_MAX_COLS || f[2] < 1 || f[2] > TERMINAL_MAX_ROWS ||
	    f[4] < f[2] || f[4] > TERMINAL_BUFFER_ROWS || f[3] < 0 || f[3] > f[4] - f[2] ||
	    f[5] < 0 || f[5] >= f[1] || f[6] < 0 || f[6] >= f[2] || f[10] < 0 || f[10] > 3 ||
	    f[11] < 0 || f[11] > 255) return 0;
	cells = (size_t) f[4] * f[1];
	if (size != STATE_FIELDS * 4 + cells + (size_t) f[4]) return 0;
	t->cols = f[1]; t->rows = f[2]; t->firstRow = f[3]; t->bufferRows = f[4];
	t->x = f[5]; t->y = f[6]; t->cursorOn = f[7] != 0; t->insert = f[8] != 0;
	t->wrap = f[9] != 0; t->esc = f[10]; t->escCol = f[11]; t->insertMode = f[12] != 0;
	t->monitor = f[13] != 0; t->monitorChars = f[14] != 0; t->roman8 = f[15] != 0; t->pal = f[16] != 0;
	memcpy(t->cells,in + STATE_FIELDS * 4,cells);
	memcpy(t->continued,in + STATE_FIELDS * 4 + cells,(size_t) f[4]);
	t->lcdRows = 0;
	++t->serial;
	return 1;
}
