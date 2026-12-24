/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_DM41_H
#define NP_DM41_H
/* The "DM Style" HP-41: a tall screen with four lines and a DISP key that cycles
 * the views, as on SwissMicros' DM41X.  The bottom line is the calculator's own
 * display; the lines above it are drawn here from its registers, which are only
 * read.  The annunciators stay where the face has them, at the bottom. */
#include <stdbool.h>
#include <stdint.h>

struct np_app;

#define NP_DM41_KEY_DISP 200     /* the face's key number; the calculator never sees it */
#define NP_HOST_DM41_DISP 0x1008 /* the host key that presses it: F8 */
#define NP_DM41_COLS 12          /* the cells of the 41's display */
#define NP_DM41_LINES 4          /* the stack's lines, the calculator's own among them */
#define NP_DM41_ROWS 8           /* the most lines of a program view, the calculator's own among them */
#define NP_DM41_INFO 3           /* the lines of system information (XA and XY) */
#define NP_DM41_INFO_TEXT 40

typedef enum {
  NP_DM41_STACK,                 /* T, Z, Y, X */
  NP_DM41_XA,                    /* system information, Alpha, X */
  NP_DM41_XY,                    /* system information, Y, X */
  NP_DM41_VIEWS
} np_dm41_view;

/* In PRGM mode, as on the DM41X and in DISP's order: six lines of the program
 * under its name, eight, one (under the system information and Alpha), four. */
typedef enum { NP_DM41_SIX, NP_DM41_EIGHT, NP_DM41_ONE, NP_DM41_FOUR, NP_DM41_PROGRAM_VIEWS } np_dm41_program_view;

/* Characters of a program line that are not ASCII, as they appear in a line's text. */
/* A line's characters are Alpha bytes, shown as the calculator shows them.  These
 * are the ones a program line needs beyond ASCII. */
enum { NP_DM41_SIGMA = 0x7e, NP_DM41_NOT_EQUAL = 0x1d, NP_DM41_UP = 0x5e, NP_DM41_TEXT_MARK = 0x60,
       NP_DM41_APPEND = 0x7f };

typedef struct {
  char text[NP_DM41_COLS + 1];   /* a character a cell */
  char mark[NP_DM41_COLS + 1];   /* after each: ' ', '.', ',' or ':' */
} np_dm41_line;

/* A line of system information: words from the left, a figure at the right. */
typedef struct {
  char left[NP_DM41_INFO_TEXT];
  char right[NP_DM41_INFO_TEXT];
} np_dm41_info;

typedef struct np_dm41 {
  np_dm41_view view;
  np_dm41_program_view program_view;
  bool program;                 /* PRGM mode, as of the last reading */
  struct np_segment_coverage *small;   /* the smaller lettering, for a face layout and size */
  unsigned small_layout;
  int small_width, small_height;
  np_dm41_line line[NP_DM41_ROWS];
  unsigned blank;               /* bit per line: it says BLANK, in gray */
  int printer;                  /* the 82143A's switch when the lines were read, else -1 */
  int row;                      /* a program list's row of the current line */
  int top, listed;              /* its first line's number, and which program it lists */
  np_dm41_info info[NP_DM41_INFO];  /* alarms, memory, program and printer; else empty */
  bool read;
  uint64_t cycle;                /* when the lines were read */
} np_dm41;

/* A register as the 41 shows it: a number in the display format of the flag
 * register (address 14), or the characters of an alpha string. */
void np_dm41_format(uint64_t value, uint64_t flags, np_dm41_line *line);
/* Alpha as a line: punctuation joins the character before it. */
void np_dm41_alpha_line(const char *text, np_dm41_line *line);

/* A line's cells as the display's segments, as np_app.display has them. */
bool np_dm41_segments(struct np_app *a, const np_dm41_line *line, uint32_t lit[NP_DM41_COLS]);
/* A program step, numbered and in the listing's spelling, as the 41 writes it
 * (its last twelve characters when longer). */
void np_dm41_program_line(int number, const char *step, np_dm41_line *line);
/* The display's character code for a line's cell. */
int np_dm41_code(char c);
/* A step read from the calculator: its text is taken from the program's bytes. */
struct np_hp41_step;
void np_dm41_step_line(int number, const struct np_hp41_step *step, np_dm41_line *line);
/* True while the screen is a list of program lines, the calculator's own among them. */
bool np_dm41_multiline(const struct np_app *a);
void np_dm41_free(np_dm41 *dm);
/* The two views chosen, as a number the state file keeps; 0 is the first of each. */
unsigned np_dm41_views(const np_dm41 *dm);
void np_dm41_set_views(np_dm41 *dm, unsigned views);
/* The next view (DISP). */
void np_dm41_next_view(struct np_app *a);
/* Read the lines again when the calculator is idle; true when they changed. */
bool np_dm41_refresh(struct np_app *a);
/* Draw the lines above the calculator's own in ink colour fg. */
void np_dm41_paint(struct np_app *a, uint32_t fg);
#endif
