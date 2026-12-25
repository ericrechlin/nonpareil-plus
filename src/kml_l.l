/*
$Id$
Copyright 2004, 2005, 2006, 2008 Eric Smith <eric@brouhaha.com>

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
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>

#ifndef NP_NATIVE
#include <gsf/gsf-infile.h>
#else
typedef void GsfInfile;
typedef void GsfInput;
#endif

#include "display.h"
#include "util.h"
#include "kml.h"
#include "kml_y.h"


int octal_escape (char *p);
static int kml_integer(const char *text, int base) {
  char *end; errno=0;
  long value=strtol(text,&end,base);
  if(errno==ERANGE || *end || value<INT_MIN || value>INT_MAX) {
    yyerror("integer out of range"); return 0;
  }
  return (int)value;
}

#define MAX_STR_CONST 300

#if 0
#define MAX_INCLUDE_DEPTH 10

int include_stack_ptr = 0;
GsfInput *include_stack [MAX_INCLUDE_DEPTH];
#endif

#undef YY_INPUT
#define YY_INPUT(buf,result,max_size) (result = kml_yyinput (buf, max_size))
%}

%option case-insensitive

octaldig	[0-7]
hexdig		[0-9a-fA-F]
digit		[0-9]
alpha		[a-zA-Z]

%%

\-?[1-9]{digit}*	{ yylval.integer = kml_integer(yytext,10); return kml_errors ? 0 : INTEGER; }
0{octaldig}*	{ yylval.integer=kml_integer(yytext,8); return kml_errors ? 0 : INTEGER; }
@{octaldig}+	{ yylval.integer=kml_integer(yytext+1,8); return kml_errors ? 0 : INTEGER; }
0x{hexdig}+	{ yylval.integer=kml_integer(yytext,16); return kml_errors ? 0 : INTEGER; }
'.'		{ yylval.integer = yytext [1]; return CHAR; }

\"[^\"\n]*\"	{ if(memchr(yytext+1,0,(size_t)yyleng-2)) {
                    yyerror("NUL byte in KML string"); return 0;
                  }
                  yylval.string = newstrn (yytext + 1, yyleng - 2);
                  return STRING; }

[ \t\n]+	;		/* whitespace */

\n.*		{ snprintf(kml_linebuf, sizeof kml_linebuf, "%s", yytext + 1);
		  kml_lineno++;
		  yyless (1);  /* give back all but the \n to rescan */
		}

#.*		{ /* Older versions read these directives as comments. */
                  static const struct { const char *name; int token; } markers[] = {
                    { "#@switchlabel", SWITCHLABEL }, { "#@cardscale", CARDSCALE }
                  };
                  for (size_t i = 0; i < sizeof markers / sizeof markers[0]; ++i) {
                    size_t len = strlen(markers[i].name);
                    if (strncmp(yytext, markers[i].name, len) == 0 &&
                        (yytext[len] == ' ' || yytext[len] == '\t')) {
                      yyless(len);
                      return markers[i].token;
                    }
                  }
                }

annunciator	return (ANNUNCIATOR);
annunciators	return (ANNUNCIATORS);
author		return (AUTHOR);
label		return (LABEL);
character	return (CHARACTER);
hardware	return (HARDWARE);
keycode		return (KEYCODE);
line		return (LINE);
listing		return (LISTING);
rect		return (RECT);
rom		return (ROM);
scaled		return (SCALED);
background	return (BACKGROUND);
orientation	return (ORIENTATION);
paper		return (PAPER);
paperbutton	return (PAPERBUTTON);
card		return (CARD);
cardclip	return (CARDCLIP);
bitmap		return (BITMAP);
button		return (BUTTON);
color		return (COLOR);
credit		return (CREDIT);
debug		return (DEBUG);
default		return (DEFAULT);
digits		return (DIGITS);
sign		return (SIGN);
display		return (DISPLAY);
matrix		return (MATRIX);
down		return (DOWN);
else		return (ELSE);
end		return (END);
face		return (FACE);
dmstyle		return (DMSTYLE);
flag		return (FLAG);
global		return (GLOBAL);
ifflag		return (IFFLAG);
ifpressed	return (IFPRESSED);
image		return (IMAGE);
lcd		return (LCD);
map		return (MAP);
menuitem	return (MENUITEM);
model		return (MODEL);
nohold		return (NOHOLD);
offset		return (OFFSET);
ondown		return (ONDOWN);
onup		return (ONUP);
outin		return (OUTIN);
overlay         return (OVERLAY);
position	return (POSITION);
press		return (PRESS);
print		return (PRINT);
release		return (RELEASE);
resetflag	return (RESETFLAG);
scancode	return (SCANCODE);
segment		return (SEGMENT);
segments	return (SEGMENTS);
alpha		return (ALPHA);
setflag		return (SETFLAG);
size		return (SIZE);
switch		return (SWITCH);
terminal	return (TERMINAL);
title		return (TITLE);
transparency	return (TRANSPARENCY);
transparent	return (TRANSPARENT);
type		return (TYPE);
virtual		return (VIRTUAL);
zoom		return (ZOOM);

[a-z]+		{ yyerror ("unknown keyword"); return 0; }

.		{ yyerror ("invalid character"); return 0; }

<<EOF>>		{
#if 0
		  if (kml_include_end () < 0)
#endif
		    yyterminate ();
		}

%%

int octal_escape (char *p)
{
  char buf [4];
  strncpy (buf, p, 3);
  buf [3] = '\0';
  return (strtoul (buf, NULL, 8));
}

int yywrap (void)
{
  return (1);
}

#if 0
void kml_include (char *fn)
{
  if (include_stack_ptr >= MAX_INCLUDE_DEPTH)
    fatal (2, "includes nexted too deeply\n");
  include_stack_ptr++;
  if (kml_gsfinfile)
    include_stack [include_stack_ptr] = gsf_infile_child_by_name (kml_gsfinfile, fn);
  else
    include_stack [include_stack_ptr] = ???;
  if (! include_stack [include_stack_ptr])
    fatal (2, "error opening include file '%s'\n", fn);
  yy_switch_to_buffer (yy_create_buffer (yyin, YY_BUF_SIZE));
}

int kml_include_end (void)
{
  if ((--include_stack_ptr) <= 0)
    return include_stack_ptr;

  yy_delete_buffer (YY_CURRENT_BUFFER);
  yy_switch_to_buffer (include_stack [include_stack_ptr]);
  return include_stack_ptr;
}
#endif
