/*
$Id$
Copyright 2004, 2006, 2008 Eric Smith <eric@brouhaha.com>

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

%{
#define YYMAXDEPTH 4096
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef NP_NATIVE
#include <gsf/gsf-infile.h>
#else
typedef void GsfInfile;
typedef void GsfInput;
#endif

#include "util.h"
#include "display.h"
#include "kml.h"
#include "scancode.h"
#include "keyboard.h"

/* parser temporaries */
kml_t *yy_kml;
int kml_cur_idx;
int kml_cur_idx2;
/* 0.78/0.79 display segment and character temporaries */
static int seg_have_color, seg_have_offset, seg_have_size;
static int seg_r, seg_g, seg_b, seg_ox, seg_oy, seg_w, seg_h;
static uint32_t seg_mask;
/* Abort before an invalid index reaches an action's array access. */
#define KML_RANGE(v,lo,hi) do { if ((v)<(lo)||(v)>(hi)) { \
  yyerror("value %d out of range [%d, %d]",(v),(lo),(hi)); YYABORT; } } while(0)
#define KML_NEW(slot,type) do { if (slot) { \
  yyerror("duplicate KML definition"); YYABORT; } slot=alloc(sizeof(type)); } while(0)

%}

%union {
  int integer;
  char *string;
  struct { int a; int b; } intpair;
  kml_command_list_t *cmdlist;
}

%token <integer> INTEGER
%token <string> STRING
%token <integer> CHAR

%token ANNUNCIATOR
%token ANNUNCIATORS
%token AUTHOR
%token LABEL
%token BACKGROUND
%token BITMAP
%token BUTTON
%token CHARACTER
%token HARDWARE
%token KEYCODE
%token LINE
%token LISTING
%token RECT
%token ROM
%token SCALED
%token CLASS
%token COLOR
%token CREDIT
%token DEBUG
%token DEFAULT
%token DIGITS
%token DISPLAY
%token MATRIX
%token DOWN
%token ELSE
%token END
%token FLAG
%token DMSTYLE
%token FACE
%token GLOBAL
%token IFFLAG
%token IFPRESSED
%token IMAGE
%token INCLUDE
%token LCD
%token MAP
%token MENUITEM
%token MODEL
%token NOHOLD
%token OFFSET
%token ONDOWN
%token ONUP
%token OUTIN
%token ORIENTATION
%token PAPER PAPERBUTTON CARD CARDCLIP CARDSCALE
%token SWITCHLABEL
%token OVERLAY
%token POSITION
%token PRESS
%token PRINT
%token RELEASE
%token RESETFLAG
%token SCANCODE
%token SEGMENT
%token SEGMENTS
%token SIGN
%token ALPHA
%token SETFLAG
%token SIZE
%token SWITCH
%token TERMINAL
%token TITLE
%token TRANSPARENCY TRANSPARENT
%token TYPE
%token VIRTUAL
%token ZOOM


%type <string>  image_stmt image_credit_stmt

%type <intpair> offset_stmt size_stmt down_stmt

%type <cmdlist> command_list command elsepart
%type <cmdlist> map_command press_command release_command setflag_command
%type <cmdlist> resetflag_command menuitem_command ifflag_command
%type <cmdlist> ifpressed_command

%type <integer> region_type card_clip card_scale
%type <integer> scancode_id seg_kind character_code
%destructor { free($$); } <string>
%destructor { free_kml_command_list($$); } <cmdlist>

%%

/*----------------------------------------------------------------------------
 top level
----------------------------------------------------------------------------*/

kml			:	sections
			;

sections		:	section
			|	section sections
			;

section			:	global_section
			|	background_section
			|	region_section
			|	display_section
			|	annunciator_section
			|	switch_section
			|	button_section
			|	scancode_section
			|	include_stmt
			;

include_stmt		:	INCLUDE STRING { free($2); yyerror("KML include is unsupported"); YYABORT; }
			;

scancode_id		:	INTEGER { $$ = $1; }
			|	STRING { $$ = get_scancode_from_name ($1); free($1); }
			;

/*----------------------------------------------------------------------------
 global section
----------------------------------------------------------------------------*/

global_section		:	GLOBAL global_stmt_list END ;

global_stmt_list	:	global_stmt
			|	global_stmt global_stmt_list
			;

global_stmt		:	title_stmt
			|	author_stmt
			|	label_stmt
			|	model_stmt
			|	hardware_stmt
			|	rom_stmt
			|	listing_stmt
			|	orientation_stmt
			|	image_stmt { free(yy_kml->image_fn); yy_kml->image_fn = $1; }
			|	image_credit_stmt { free(yy_kml->image_cr); yy_kml->image_cr = $1; }
			|	DMSTYLE { yy_kml->dm_style = true; }
			|	FACE STRING
				{ /* A second face is the other orientation (native/face.c
				     picks one by window shape); more is an error. */
				  if (yy_kml->face_alt_fn) { free($2); yyerror("more than two faces"); YYABORT; }
				  if (yy_kml->face_fn) yy_kml->face_alt_fn = $2;
				  else yy_kml->face_fn = $2; }
			|       OVERLAY DEFAULT image_stmt { free(yy_kml->default_overlay_image_fn); yy_kml->default_overlay_image_fn = $3; }
			|	transparency_stmt
			|	global_color_stmt
			|	print_stmt
			|	debug_stmt
			|	terminal_stmt
			;

/* The Large Screen (as Emu71+'s "Terminal 80 25"): the screen of
   an HP-IL video interface, COLS x ROWS cells, fills the display rectangle;
   the last row is the calculator's own display line. */
terminal_stmt		:	TERMINAL INTEGER INTEGER
				{ if ($2 < 20 || $2 > 132 || $3 < 2 || $3 > 66) {
				    yyerror("terminal COLS ROWS: 20-132 columns, 2-66 rows"); YYABORT; }
				  yy_kml->terminal_cols = $2;
				  yy_kml->terminal_rows = $3; } ;

title_stmt		:	TITLE STRING { free(yy_kml->title); yy_kml->title = $2; } ;

author_stmt		:	AUTHOR STRING { free(yy_kml->author); yy_kml->author = $2; } ;

/* The short name a menu shows for this face ("Gold", "Version 2"); the title
   stays the model's name (144, 150). */
label_stmt		:	LABEL STRING { free(yy_kml->label); yy_kml->label = $2; } ;

model_stmt		:	MODEL STRING { free(yy_kml->model); yy_kml->model = $2; } ;

/* Nonpareil 0.78/0.79 global statements: the hardware family and the ROM
   file are kept; the listing file is accepted and dropped. */
hardware_stmt		:	HARDWARE STRING { free(yy_kml->hardware); yy_kml->hardware = $2; } ;

rom_stmt		:	ROM STRING { free(yy_kml->rom_fn); yy_kml->rom_fn = $2; } ;

listing_stmt		:	LISTING STRING { free($2); } ;

orientation_stmt : ORIENTATION STRING
  { if(yy_kml->orientation!=KML_ORIENTATION_AUTO) {
      free($2); yyerror("duplicate orientation"); YYABORT;
    }
    if(!strcmp($2,"horizontal")) yy_kml->orientation=KML_ORIENTATION_HORIZONTAL;
    else if(!strcmp($2,"vertical")) yy_kml->orientation=KML_ORIENTATION_VERTICAL;
    else {free($2);yyerror("orientation must be horizontal or vertical");YYABORT;}
    free($2);
  } ;

region_type : PAPER { $$ = PAPER; }
            | PAPERBUTTON { $$ = PAPERBUTTON; }
            | CARD { $$ = CARD; }
            ;

card_clip : { $$ = 0; }
          | CARDCLIP INTEGER INTEGER INTEGER INTEGER
            {
              const int insets[] = {$2,$3,$4,$5};
              for (int i=0; i<4; ++i) {
                KML_RANGE(insets[i],0,4095);
                yy_kml->card_insets[i]=insets[i];
              }
              $$ = 1;
            }
          ;

card_scale : { $$ = 0; }
           | CARDSCALE INTEGER { KML_RANGE($2,1,100); $$ = $2; }
           ;

region_section : region_type OFFSET INTEGER INTEGER SIZE INTEGER INTEGER card_clip card_scale END
  {
    KML_RANGE($3,0,4095);KML_RANGE($4,0,4095);
    KML_RANGE($6,1,4096);KML_RANGE($7,1,4096);
    KML_RANGE($3+$6,1,4096);KML_RANGE($4+$7,1,4096);
    if ($8) {
      if ($1 != CARD) { yyerror("cardclip requires a card rectangle"); YYABORT; }
      const int *insets = yy_kml->card_insets;
      KML_RANGE(insets[0]+insets[1],0,$6-1);
      KML_RANGE(insets[2]+insets[3],0,$6-1);
    }
    if ($9 && $1 != CARD) { yyerror("cardscale requires a card rectangle"); YYABORT; }
    bool *defined;
    kml_offset_t *offset;
    kml_size_t *size;
    switch ($1) {
    case PAPERBUTTON:
      defined=&yy_kml->has_paper_button;
      offset=&yy_kml->paper_button_offset;
      size=&yy_kml->paper_button_size;
      break;
    case CARD:
      yy_kml->card_scale=$9;
      defined=&yy_kml->has_card;
      offset=&yy_kml->card_offset;
      size=&yy_kml->card_size;
      break;
    default:
      defined=&yy_kml->has_paper;
      offset=&yy_kml->paper_offset;
      size=&yy_kml->paper_size;
      break;
    }
    if (*defined) { yyerror("duplicate skin rectangle"); YYABORT; }
    *defined=true;
    *offset=(kml_offset_t){$3,$4};
    *size=(kml_size_t){$6,$7};
  } ;

transparency_stmt	:	TRANSPARENCY INTEGER
				{ yy_kml->has_transparency = 1;
				  yy_kml->transparency_threshold = $2; } ;

global_color_stmt	:	COLOR INTEGER INTEGER INTEGER INTEGER
				{ KML_RANGE ($2, 0, KML_MAX_GLOBAL_COLOR - 1);
				  KML_RANGE($3,0,255); KML_RANGE($4,0,255); KML_RANGE($5,0,255);
				  KML_NEW(yy_kml->global_color [$2], color_t);
				  yy_kml->global_color [$2]->r = $3;
				  yy_kml->global_color [$2]->g = $4;
				  yy_kml->global_color [$2]->b = $5; } ;

print_stmt		:	PRINT STRING { printf ("%s\n", $2); free($2); } ;

debug_stmt		:	DEBUG INTEGER { yy_kml->debug = $2; } ;

/*----------------------------------------------------------------------------
 common statements, used in several sections
----------------------------------------------------------------------------*/

offset_stmt		:	OFFSET INTEGER INTEGER { KML_RANGE($2,-32768,32768); KML_RANGE($3,-32768,32768); $$.a = $2; $$.b = $3; } ;

size_stmt		:	SIZE INTEGER INTEGER { KML_RANGE($2,0,4096); KML_RANGE($3,0,4096); $$.a = $2; $$.b = $3; };

down_stmt		:	DOWN INTEGER INTEGER { KML_RANGE($2,-32768,32768); KML_RANGE($3,-32768,32768); $$.a = $2; $$.b = $3; };

image_stmt		:	image_stmt_name STRING { $$ = $2; } ;

image_stmt_name		:	IMAGE
			|	BITMAP /* backward compatability */
			;

image_credit_stmt	:	IMAGE CREDIT STRING { $$ = $3; } ;

/*----------------------------------------------------------------------------
 background section
----------------------------------------------------------------------------*/

background_section	:	BACKGROUND background_stmt_list END ;

background_stmt_list	:	background_stmt
			|	background_stmt background_stmt_list
			;

background_stmt		:	offset_stmt
				{ yy_kml->has_background_offset = 1;
				  yy_kml->background_offset.x = $1.a;
				  yy_kml->background_offset.y = $1.b; }
			|	size_stmt
				{ yy_kml->has_background_size = 1;
				  yy_kml->background_size.width = $1.a;
				  yy_kml->background_size.height = $1.b; }
			;

/*----------------------------------------------------------------------------
 display section
----------------------------------------------------------------------------*/

display_section		:	display_section_name display_stmt_list END ;

display_section_name	:	DISPLAY
			|	LCD	/* backward compatability */
			;

display_stmt_list		:	display_stmt
			|	display_stmt display_stmt_list
			;

display_stmt		:	zoom_stmt
			|	TRANSPARENT { yy_kml->display_transparent = true; }
			|	digits_stmt
			|	size_stmt { yy_kml->display_size.width = $1.a;
				            yy_kml->display_size.height = $1.b; }
			|	offset_stmt { yy_kml->display_offset.x = $1.a;
					      yy_kml->display_offset.y = $1.b; }
			|	display_color_stmt
			|	segments_section
			|	annunciator_section
			|	annunciator_def
			|	display_segment_stmt
			|	character_stmt
			|	matrix_stmt
			;

/* A dot matrix display (the HP-75C's LCD): COLS x ROWS dots filling W x H
   pixels from the display's offset. */
matrix_stmt		:	MATRIX INTEGER INTEGER SIZE INTEGER INTEGER
				{ KML_RANGE ($2, 1, 1024); KML_RANGE ($3, 1, 1024);
				  KML_RANGE ($5, 1, 4096); KML_RANGE ($6, 1, 4096);
				  yy_kml->matrix_cols = $2;
				  yy_kml->matrix_rows = $3;
				  yy_kml->matrix_size.width = $5;
				  yy_kml->matrix_size.height = $6; } ;

zoom_stmt		:	ZOOM INTEGER { yy_kml->display_zoom = $2; } ;

display_color_stmt	:	COLOR INTEGER INTEGER INTEGER INTEGER
				{ KML_RANGE ($2, 0, KML_MAX_DISPLAY_COLOR - 1);
				  KML_RANGE($3,0,255); KML_RANGE($4,0,255); KML_RANGE($5,0,255);
				  KML_NEW(yy_kml->display_color [$2], color_t);
				  yy_kml->display_color [$2]->r = $3;
				  yy_kml->display_color [$2]->g = $4;
				  yy_kml->display_color [$2]->b = $5; } ;

digits_stmt		:	DIGITS INTEGER digit_param_list END
				{ KML_RANGE ($2, 1, KML_MAX_DIGITS);
				  yy_kml->display_digits = $2; } ;

digit_param_list	:	digit_param
			|	digit_param digit_param_list
			;

digit_param		:	size_stmt { yy_kml->digit_size.width = $1.a;
					    yy_kml->digit_size.height = $1.b; }
			|	offset_stmt { yy_kml->digit_offset.x = $1.a;
					      yy_kml->digit_offset.y = $1.b; }
			;

segments_section	:	SEGMENTS segments_stmt_list END ;

segments_stmt_list	:	segments_stmt
			|	segments_stmt segments_stmt_list
			;

segments_stmt		:	image_stmt { free(yy_kml->segment_image_fn); yy_kml->segment_image_fn = $1; }
			|	offset_stmt
				{ yy_kml->has_segment_image_offset = 1;
				  yy_kml->segment_image_offset.x = $1.a;
				  yy_kml->segment_image_offset.y = $1.b; }
			|	size_stmt
				{ yy_kml->has_segment_image_size = 1;
				  yy_kml->segment_image_size.width = $1.a;
				  yy_kml->segment_image_size.height = $1.b; }
			|	ALPHA { yy_kml->segment_alpha = true; }
			|	SIGN CHAR
				{ KML_RANGE ($2, KML_FIRST_SEGMENT, KML_FIRST_SEGMENT + KML_MAX_SEGMENT - 1);
				  yy_kml->sign_segment = $2 - KML_FIRST_SEGMENT + 1; }
			|	segment_stmt
			;

segment_stmt		:	SEGMENT CHAR
				{
				  KML_RANGE ($2, KML_FIRST_SEGMENT, KML_FIRST_SEGMENT + KML_MAX_SEGMENT - 1);
				  kml_cur_idx = $2 - KML_FIRST_SEGMENT;
				  KML_NEW(yy_kml->segment [kml_cur_idx], kml_segment_t);
				}
				segment_param_list END ;

segment_param_list	:	segment_param
			|	segment_param segment_param_list
			;

segment_param		:	COLOR INTEGER INTEGER INTEGER
				{ KML_RANGE($2,0,255); KML_RANGE($3,0,255); KML_RANGE($4,0,255);
				  yy_kml->segment [kml_cur_idx]->color.r = $2;
				  yy_kml->segment [kml_cur_idx]->color.g = $3;
				  yy_kml->segment [kml_cur_idx]->color.b = $4; }
			;

/* Nonpareil 0.78/0.79: segments are declared in the display itself.
     segment 'a' scaled offset X Y size W H color R G B end   (a chart colour)
     segment 'a' line|rect offset X Y size W H end            (a drawn bar)
   and the characters as segment sets:
     character 0x1f|'x'|default segment 'a' 'b' ... end */
display_segment_stmt	:	SEGMENT CHAR seg_kind seg_geometry_list END
				{ KML_RANGE ($2, KML_FIRST_SEGMENT, KML_FIRST_SEGMENT + KML_MAX_SEGMENT - 1);
				  int idx = $2 - KML_FIRST_SEGMENT;
				  KML_NEW(yy_kml->segment [idx], kml_segment_t);
				  kml_segment_t *sg = yy_kml->segment [idx];
				  sg->kind = $3;
				  if ($3 == KML_SEGMENT_COLOR) {
				    if (!seg_have_color) { yyerror("scaled segment needs a color"); YYABORT; }
				    sg->color.r = seg_r; sg->color.g = seg_g; sg->color.b = seg_b;
				    yy_kml->segment_scaled = true;
				    if (!seg_have_offset || !seg_have_size) { yyerror("scaled segment needs offset and size"); YYABORT; }
				    yy_kml->has_segment_image_offset = 1;
				    yy_kml->segment_image_offset.x = seg_ox; yy_kml->segment_image_offset.y = seg_oy;
				    yy_kml->has_segment_image_size = 1;
				    yy_kml->segment_image_size.width = seg_w; yy_kml->segment_image_size.height = seg_h;
				  } else {
				    if (!seg_have_offset || !seg_have_size) { yyerror("segment needs offset and size"); YYABORT; }
				    sg->offset.x = seg_ox; sg->offset.y = seg_oy;
				    sg->size.width = seg_w; sg->size.height = seg_h;
				  }
				  seg_have_color = seg_have_offset = seg_have_size = 0; } ;

seg_kind		:	SCALED { $$ = KML_SEGMENT_COLOR; }
			|	LINE { $$ = KML_SEGMENT_LINE; }
			|	RECT { $$ = KML_SEGMENT_RECT; }
			;

seg_geometry_list	:	seg_geometry
			|	seg_geometry seg_geometry_list
			;

seg_geometry		:	offset_stmt { seg_have_offset = 1; seg_ox = $1.a; seg_oy = $1.b; }
			|	size_stmt { seg_have_size = 1; seg_w = $1.a; seg_h = $1.b; }
			|	COLOR INTEGER INTEGER INTEGER
				{ KML_RANGE($2,0,255); KML_RANGE($3,0,255); KML_RANGE($4,0,255);
				  seg_have_color = 1; seg_r = $2; seg_g = $3; seg_b = $4; }
			;

character_stmt		:	CHARACTER character_code { seg_mask = 0; } character_segments END
				{ if ($2 < 0) { yy_kml->has_character_default = true; yy_kml->character_default = seg_mask; }
				  else { yy_kml->character_defined [$2] = true; yy_kml->character_segments [$2] = seg_mask; } } ;

character_code		:	INTEGER { KML_RANGE($1,0,255); $$ = $1; }
			|	CHAR { KML_RANGE($1,0,255); $$ = $1; }
			|	DEFAULT { $$ = -1; }
			;

character_segments	:	SEGMENT segment_letters ;

segment_letters		:	/* none: a blank character */
			|	segment_letters CHAR
				{ KML_RANGE ($2, KML_FIRST_SEGMENT, KML_FIRST_SEGMENT + KML_MAX_SEGMENT - 1);
				  seg_mask |= 1u << ($2 - KML_FIRST_SEGMENT); }
			;

/*----------------------------------------------------------------------------
 annunciator section
----------------------------------------------------------------------------*/

annunciator_section     :       ANNUNCIATORS annunciator_item_list END ;

annunciator_item_list   :	annunciator_item
			|	annunciator_item annunciator_item_list
			;

annunciator_item	:	annunciator_image
			|	annunciator_def
			;

annunciator_image	:	image_stmt { free(yy_kml->annunciator_image_fn); yy_kml->annunciator_image_fn = $1; } ;

annunciator_def		:	ANNUNCIATOR INTEGER
				{ KML_RANGE ($2, 0, KML_MAX_ANNUNCIATOR - 1);
				  kml_cur_idx = $2;
				  KML_NEW(yy_kml->annunciator [$2], kml_annunciator_t); }
				annunciator_stmt_list END
			 ;

annunciator_stmt_list	:	annunciator_stmt
			|	annunciator_stmt annunciator_stmt_list
			;

annunciator_stmt	:	size_stmt
				{ yy_kml->annunciator [kml_cur_idx]->size.width = $1.a;
				  yy_kml->annunciator [kml_cur_idx]->size.height = $1.b; }
			|	offset_stmt
				{ yy_kml->annunciator [kml_cur_idx]->offset.x = $1.a;
				  yy_kml->annunciator [kml_cur_idx]->offset.y = $1.b; }
			|	down_stmt
				{ yy_kml->annunciator [kml_cur_idx]->down.x = $1.a;
				  yy_kml->annunciator [kml_cur_idx]->down.y = $1.b; }
			;

/*----------------------------------------------------------------------------
 commands (used in button and scancode sections)
----------------------------------------------------------------------------*/

command_list		:	command { $$ = $1; }
			|	command command_list { $$ = $1; $$->next = $2; }
			;

command			:	map_command { $$ = $1; }
			|	press_command { $$ = $1; }
			|	release_command { $$ = $1; }
			|	setflag_command { $$ = $1; }
			|	resetflag_command { $$ = $1; }
			|	menuitem_command { $$ = $1; }
			|	ifflag_command { $$ = $1; }
			|	ifpressed_command { $$ = $1; }
			;

map_command		:	MAP scancode_id INTEGER
				{ $$ = alloc (sizeof (kml_command_list_t));
				  $$->cmd = KML_CMD_MAP;
				  $$->arg1 = $2;
				  $$->arg2 = $3; } ;

press_command		:	PRESS INTEGER
				{ $$ = alloc (sizeof (kml_command_list_t));
				  $$->cmd = KML_CMD_PRESS;
				  $$->arg1 = $2; } ;

release_command		:	RELEASE INTEGER
				{ $$ = alloc (sizeof (kml_command_list_t));
				  $$->cmd = KML_CMD_RELEASE;
				  $$->arg1 = $2; } ;

setflag_command		:	SETFLAG INTEGER
				{ $$ = alloc (sizeof (kml_command_list_t));
				  $$->cmd = KML_CMD_SETFLAG;
				  $$->arg1 = $2; } ;

resetflag_command	:	RESETFLAG INTEGER
				{ $$ = alloc (sizeof (kml_command_list_t));
				  $$->cmd = KML_CMD_RESETFLAG;
				  $$->arg1 = $2; } ;

menuitem_command	:	MENUITEM INTEGER
				{ $$ = alloc (sizeof (kml_command_list_t));
				  $$->cmd = KML_CMD_MENUITEM;
				  $$->arg1 = $2; } ;

elsepart		:	/* null */ { $$ = NULL; }
			|	ELSE command_list { $$ = $2; }
			;

ifflag_command		:	IFFLAG INTEGER command_list elsepart END
				{ $$ = alloc (sizeof (kml_command_list_t));
				  $$->cmd = KML_CMD_IFFLAG;
				  $$->arg1 = $2;
				  $$->then_part = $3;
				  $$->else_part = $4; };

ifpressed_command	:	IFPRESSED INTEGER command_list elsepart END
				{ $$ = alloc (sizeof (kml_command_list_t));
				  $$->cmd = KML_CMD_IFPRESSED;
				  $$->arg1 = $2;
				  $$->then_part = $3;
				  $$->else_part = $4; };


/*----------------------------------------------------------------------------
 switch section
----------------------------------------------------------------------------*/

switch_section		:	SWITCH INTEGER
				{ KML_RANGE ($2, 0, KML_MAX_SWITCH - 1);
				  kml_cur_idx = $2;
				  KML_NEW(yy_kml->kswitch [$2], kml_switch_t); }
			        switch_stmt_list END ;

switch_stmt_list	:	switch_stmt
			|	switch_stmt switch_stmt_list
			;


switch_stmt		:	size_stmt
				{ yy_kml->kswitch [kml_cur_idx]->size.width = $1.a;
				  yy_kml->kswitch [kml_cur_idx]->size.height = $1.b; }
			|	offset_stmt
				{ yy_kml->kswitch [kml_cur_idx]->offset.x = $1.a;
				  yy_kml->kswitch [kml_cur_idx]->offset.y = $1.b; }

			|	default_stmt
			|	position_section
			;

default_stmt		:	DEFAULT INTEGER { KML_RANGE($2,0,KML_MAX_SWITCH_POSITION-1); yy_kml->kswitch [kml_cur_idx]->default_position = $2; } ;


position_section	:	POSITION INTEGER
				{ KML_RANGE ($2, 0, KML_MAX_SWITCH_POSITION - 1);
				  kml_cur_idx2 = $2;
				  KML_NEW(yy_kml->kswitch [kml_cur_idx]->position [$2], kml_switch_position_t); }
				position_stmt_list END ;

position_stmt_list	:	position_stmt
			|	position_stmt position_stmt_list
			;

position_stmt		:	offset_stmt { kml_switch_position_t *ps = yy_kml->kswitch [kml_cur_idx]->position [kml_cur_idx2];
				                      ps->has_offset = true; ps->offset.x = $1.a; ps->offset.y = $1.b; }
			|	FLAG INTEGER { kml_switch_position_t *ps = yy_kml->kswitch [kml_cur_idx]->position [kml_cur_idx2];
				               ps->has_flag = true; ps->flag = $2; }
			|	image_stmt { free(yy_kml->kswitch [kml_cur_idx]->position [kml_cur_idx2]->image_fn); yy_kml->kswitch [kml_cur_idx]->position [kml_cur_idx2]->image_fn = $1; }
			|	SWITCHLABEL INTEGER INTEGER INTEGER INTEGER
				{
				  KML_RANGE($2, 0, 4095); KML_RANGE($3, 0, 4095);
				  KML_RANGE($4, 1, 4096); KML_RANGE($5, 1, 4096);
				  kml_switch_t *sw = yy_kml->kswitch[kml_cur_idx];
				  int p = kml_cur_idx2;
				  if (sw->has_label[p]) { yyerror("duplicate switch label"); YYABORT; }
				  sw->has_label[p] = true;
				  sw->label_offset[p] = (kml_offset_t){$2, $3};
				  sw->label_size[p] = (kml_size_t){$4, $5};
				}
			;


/*----------------------------------------------------------------------------
 button section
----------------------------------------------------------------------------*/

button_section		:	BUTTON INTEGER
				{ KML_RANGE ($2, -KML_MAX_KEYCODE, KML_MAX_KEYCODE);
				  KML_RANGE(yy_kml->button_count, 0, KML_MAX_BUTTON - 1);
				  kml_cur_idx = yy_kml->button_count++;
				  yy_kml->button [kml_cur_idx] = alloc (sizeof (kml_button_t)); 
				  yy_kml->button [kml_cur_idx]->user_keycode = $2;
                                }
				button_stmt_list END ;

button_stmt_list	:	button_stmt
			|	button_stmt button_stmt_list
			;

button_stmt		:	type_stmt
			|	image_stmt
				{ free(yy_kml->button [kml_cur_idx]->image_fn); yy_kml->button [kml_cur_idx]->image_fn = $1; }
			|	size_stmt
				{ yy_kml->button [kml_cur_idx]->size.width = $1.a;
				  yy_kml->button [kml_cur_idx]->size.height = $1.b; }
			|	offset_stmt
				{ yy_kml->button [kml_cur_idx]->offset.x = $1.a;
				  yy_kml->button [kml_cur_idx]->offset.y = $1.b; }
			|	down_stmt
				{ yy_kml->button [kml_cur_idx]->down.x = $1.a;
				  yy_kml->button [kml_cur_idx]->down.y = $1.b; }
			|	outin_stmt
			|	virtual_stmt
			|	nohold_stmt
			|	keycode_stmt
			|	onup_stmt
			|	ondown_stmt
			;

type_stmt		:	TYPE INTEGER { yy_kml->button [kml_cur_idx]->type = $2; } ;

outin_stmt		:	OUTIN INTEGER INTEGER { yyerror ("OUTIN not supported"); } ;

keycode_stmt		:	KEYCODE INTEGER { yy_kml->button [kml_cur_idx]->has_hw_keycode = true;
				                          yy_kml->button [kml_cur_idx]->hw_keycode = $2; } ;

virtual_stmt		:	VIRTUAL { yy_kml->button [kml_cur_idx]->virtual = 1; } ;

nohold_stmt		:	NOHOLD { yy_kml->button [kml_cur_idx]->nohold = 1; } ;

onup_stmt		:	ONUP command_list END
				{ free_kml_command_list(yy_kml->button [kml_cur_idx]->onup); yy_kml->button [kml_cur_idx]->onup = $2; } ;

ondown_stmt		:	ONDOWN command_list END
				{ free_kml_command_list(yy_kml->button [kml_cur_idx]->ondown); yy_kml->button [kml_cur_idx]->ondown = $2; } ;

/*----------------------------------------------------------------------------
 scancode section
----------------------------------------------------------------------------*/

scancode_section	:	SCANCODE scancode_id command_list END
				{ kml_scancode_t *s = alloc (sizeof (kml_scancode_t));
				  s->scancode = $2;
				  s->commands = $3;
				  if (yy_kml->last_scancode)
				    {
				      yy_kml->last_scancode->next = s;
				      yy_kml->last_scancode = s;
				    }
				  else
				    {
				      yy_kml->first_scancode = s;
				      yy_kml->last_scancode = s;
				    }
				};

%%
