/*
Copyright 2004-2022 Eric Smith <spacewar@gmail.com>

Nonpareil is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 3 as
published by the Free Software Foundation.  Note that permission is NOT
granted to redistribute or modify Nonpareil under the terms of any other
version, earlier or later, of the General Public License.

Nonpareil is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program (in the file "COPYING"); if not, write to the
Free Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
MA 02111, USA.
*/

#define KML_MAX_GLOBAL_COLOR 2
#define KML_MAX_DISPLAY_COLOR 16

#define KML_MAX_DIGITS 15

/* For details of display segments, see the comments at the bottom of
 * the header file display.h.  */
#define KML_FIRST_SEGMENT 'a'
#define KML_MAX_SEGMENT 17

#define KML_MAX_ANNUNCIATOR 16

#define KML_MAX_BUTTON 256
/* A button's code: a calculator's keycode (MAX_KEYCODE), or one of the
   HP-75C's keyboard matrix codes, up to 0x83 (keymap.md), as a face's are. */
#define KML_MAX_KEYCODE 255

#define KML_MAX_SWITCH 4
#define KML_MAX_SWITCH_POSITION 4

#define KML_MAX_SCANCODE 256



typedef struct
{
  int x;
  int y;
} kml_offset_t;

typedef struct
{
  int width;
  int height;
} kml_size_t;

typedef struct
{
  int foo;
  int bar;
} kml_down_t;

typedef struct
{
  kml_size_t size;
  kml_offset_t offset;
  kml_offset_t down;
} kml_annunciator_t;

typedef enum
  {
    KML_CMD_MAP = 1,
    KML_CMD_PRESS,
    KML_CMD_RELEASE,
    KML_CMD_SETFLAG,
    KML_CMD_RESETFLAG,
    KML_CMD_MENUITEM,
    KML_CMD_IFFLAG,
    KML_CMD_IFPRESSED
  } kml_cmd_t;

typedef struct kml_command_list_t
{
  struct kml_command_list_t *next;
  kml_cmd_t cmd;
  int arg1;
  int arg2;
  struct kml_command_list_t *then_part;
  struct kml_command_list_t *else_part;
} kml_command_list_t;

typedef struct
{
  char *image_fn;
  bool has_flag;         // 0.78/0.79 "flag N" on a position
  int flag;
  kml_offset_t offset;   // 0.78/0.79: where the position's pointer sits
  bool has_offset;
  kml_command_list_t *onselect;
  kml_command_list_t *ondeselect;
} kml_switch_position_t;

typedef struct
{
  kml_size_t size;
  kml_offset_t offset;
  int default_position;
  kml_switch_position_t *position [KML_MAX_SWITCH_POSITION];
  /* Optional tap target for each printed position name. Adaptive faces use
     switchlabel statements; bitmap KML uses #@switchlabel X Y W H inside
     the position block so older runtimes can still load the skin. */
  bool has_label [KML_MAX_SWITCH_POSITION];
  kml_offset_t label_offset [KML_MAX_SWITCH_POSITION];
  kml_size_t label_size [KML_MAX_SWITCH_POSITION];
  bool by_position;      /* 0.78/0.79: the positions have places, the switch has none (native/app.c) */
} kml_switch_t;

typedef struct
{
  int user_keycode;
  int type;
  char *image_fn;
  kml_size_t size;
  kml_offset_t offset;
  kml_offset_t down;
  kml_offset_t shade_offset;  /* optional press shading rectangle: an adaptive face's "cover" (native/face.c), or a stock Classic bitmap skin's button rectangle grown by a pixel (native/app.c); 0 size shades "offset" */
  kml_size_t shade_size;
  int virtual;
  int nohold;
  bool has_hw_keycode;   // 0.78/0.79 "keycode": the hardware code, parsed and kept
  int hw_keycode;
  kml_command_list_t *onup;
  kml_command_list_t *ondown;
} kml_button_t;


typedef struct kml_scancode_t
{
  struct kml_scancode_t *next;
  int scancode;
  kml_command_list_t *commands;
} kml_scancode_t;


typedef enum {
  KML_SEGMENT_COLOR = 0,   // the segments image portion drawn in this color
  KML_SEGMENT_LINE = 1,    // Nonpareil 0.78/0.79 "segment 'a' line": a drawn rectangle
  KML_SEGMENT_RECT = 2     // the same, for a dot ("rect")
} kml_segment_kind_t;

typedef struct
{
  color_t  color;  // used for "scaled" segment type, which extracts
                       // only the portion of the image in this color
  kml_segment_kind_t kind;  // 0.78/0.79 grammar: line and rect segments are
  kml_offset_t offset;      // drawn at offset and size inside a digit cell
  kml_size_t size;
} kml_segment_t;


typedef enum {
  KML_ORIENTATION_AUTO = 0,
  KML_ORIENTATION_HORIZONTAL = 1,
  KML_ORIENTATION_VERTICAL = 2
} kml_orientation_t;

typedef struct
{
  char *title;
  char *label;                        // short name for a menu (Variant); "" when none
  char *author;
  char *model;
  char *image_fn;
  char *image_cr;
  char *default_overlay_image_fn;
  char *face_fn;                      // adaptive vector face (native/face.c)
  bool dm_style;                     // two stack lines and side annunciators
  char *face_alt_fn;                  // its other orientation, chosen by window shape
  char *hardware;                     // 0.78/0.79 global "hardware" (e.g. "Voyager")
  char *rom_fn;                       // global "rom" (a supported .ncd selects the default firmware)
  int has_transparency;
  int transparency_threshold;
  color_t *global_color [KML_MAX_GLOBAL_COLOR];
  int debug;
  kml_orientation_t orientation; /* AUTO until actual canvas dimensions known */
  bool has_paper;
  bool paper_after_print;  /* The face draws the installed paper at rest. */
  kml_offset_t paper_offset;
  kml_size_t paper_size;
  /* The control beside the roll, resolved from an adaptive face's paperbutton. */
  bool has_card;
  kml_offset_t card_offset;
  kml_size_t card_size;
  int card_scale; /* inserted artwork percentage, or 0 for the default */
  int card_insets[4]; /* horizontal insets from the band corners, clockwise from top left */

  bool has_paper_button;
  kml_offset_t paper_button_offset;
  kml_size_t paper_button_size;
  int paper_button_slot;  /* index + 1 in button[] for pressed artwork */

  bool has_background_offset;
  kml_offset_t background_offset;
  bool has_background_size;
  kml_size_t background_size;

  int display_digits;
  kml_size_t digit_size;
  kml_offset_t digit_offset;
  /* Horizontal advance per digit. Zero uses the cell width. Magnified
   * displays may pack the cells closer than their width. */
  int digit_pitch;
  /* Optional first-to-last origin distance for evenly spaced cells whose
   * pitch falls between two integer pixel distances. */
  int digit_span;
  char *segment_image_fn;             // used for "scaled" segment type
  bool has_segment_image_offset;
  kml_offset_t segment_image_offset;  // used for "scaled" segment type
  bool has_segment_image_size;
  kml_size_t segment_image_size;      // used for "scaled" segment type
  kml_segment_t *segment [KML_MAX_SEGMENT];
  bool segment_scaled;                // a 0.78/0.79 "scaled" segment was declared
  // 0.78/0.79 character tables ("character 0x1f segment 'a' 'b' end"): which
  // characters are defined and each one's segment bits (bit = letter - 'a').
  bool has_character_default;
  uint32_t character_default;
  bool character_defined [256];
  uint32_t character_segments [256];

  bool display_transparent;
  bool segment_alpha;  /* consecutive coverage cells, in ascending segment-bit order */
  int sign_segment;    /* "sign 'j'": 1 + the bit the leftmost cell draws for its g; 0 none */
  int display_zoom;
  int matrix_cols, matrix_rows;  /* "matrix COLS ROWS size W H": a dot matrix display */
  kml_size_t matrix_size;
  int terminal_cols, terminal_rows;  /* "terminal COLS ROWS": the Large Screen */
  kml_size_t display_size;
  kml_offset_t display_offset;
  color_t *display_color [KML_MAX_DISPLAY_COLOR];

  char *annunciator_image_fn;
  kml_annunciator_t *annunciator [KML_MAX_ANNUNCIATOR];

  kml_switch_t *kswitch [KML_MAX_SWITCH];

  int button_count;
  kml_button_t *button [KML_MAX_BUTTON];

  kml_scancode_t *first_scancode;
  kml_scancode_t *last_scancode;
} kml_t;

/* True when the KML draws its segments as bars (0.78/0.79 line/rect). */
static inline bool np_kml_drawn_segments (const kml_t *k)
{
  for (int i = 0; i < KML_MAX_SEGMENT; i++)
    if (k->segment [i] && k->segment [i]->kind != KML_SEGMENT_COLOR)
      return true;
  return false;
}

kml_t *read_kml_file (char *fn);

kml_t *read_kml_file_from_gsfinfile (GsfInfile *nui, char *fn);

void free_kml (kml_t *kml);
void free_kml_command_list(kml_command_list_t *list);
void yyrestart(FILE *input_file);
int yylex_destroy(void);

void print_kml (FILE *f, kml_t *kml);

void rescale_kml_file (kml_t *kml, int factor);


// for use in kml.c, kmll.l, and kmly.y only:

extern FILE *yyin;

extern GsfInfile *kml_gsfinfile;

extern int kml_lineno;
extern int kml_tokenpos;
extern int kml_errors;

#define KML_LINEBUF_SIZE 500
extern char kml_linebuf [KML_LINEBUF_SIZE];

int yylex (void);
int yyparse (void);
void yyerror (char *fmt, ...);

void range_check (int val, int min, int max);
void range_check_char (int val, int min, int max);

void kml_include (char *fn);
//int kml_include_end (void);

int kml_yyinput (char *buf, size_t max_size);
