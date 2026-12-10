/* SPDX-License-Identifier: GPL-2.0-or-later
 * Large Screen display state, from Emu71+ (TERMINAL.H) without its Windows
 * look and HP-71B keyboard. */
#if !defined _TERMINAL_H
#define _TERMINAL_H

#include <stddef.h>

#define TERMINAL_MAX_COLS 132					// the largest screen
#define TERMINAL_MAX_ROWS 66
#define TERMINAL_BUFFER_ROWS (TERMINAL_MAX_ROWS + 24)


typedef struct Terminal
{
	int cols, rows;							// the screen, cols x rows cells
	unsigned char cells[TERMINAL_BUFFER_ROWS * TERMINAL_MAX_COLS];
	unsigned char continued[TERMINAL_BUFFER_ROWS]; // logical lines continued by automatic wrap
	int firstRow, bufferRows;
	int x, y;
	int cursorOn, insert;
	int wrap, esc, escCol;
	int insertMode, monitor, monitorChars, roman8, pal;
	unsigned serial;						// counts the changes of the screen
	int lcdRows;							// the last rows, in the color of the calculator's own display (0: none)
} Terminal;

/* The rows shown by the renderer are a window into display memory. */
static inline const unsigned char *TerminalRow(const Terminal *t, int row)
{
	return t->cells + (t->firstRow + row) * t->cols;
}

#ifdef __cplusplus
extern "C" {
#endif

void TerminalInit(Terminal *t, int cols, int rows);	// the screen, blank; the cursor home, a replace cursor, shown
void TerminalResize(Terminal *t, int cols, int rows);
void TerminalClear(Terminal *t);				// the same screen: what a device clear and ESC E do
void TerminalChar(Terminal *t, int ch);
void TerminalHardReset(Terminal *t);

/* The screen in a saved calculator (FILES.C): its size in bytes, the bytes
 * written (0: the buffer is too small), and 1 when the bytes were taken */
size_t TerminalStateSize(const Terminal *t);
size_t TerminalSaveState(const Terminal *t, unsigned char *out, size_t size);
int TerminalLoadState(Terminal *t, const unsigned char *in, size_t size);

#ifdef __cplusplus
}
#endif

#endif
