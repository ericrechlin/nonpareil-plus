/* SPDX-License-Identifier: GPL-2.0-or-later */
/* HP-19C cold-start and arithmetic Error displays keep the rightmost cell's
 * decimal point unlit. The 19C ROM's Error routine
 * (ncd/19c-29c/19c29c.asm L2632-L2663) parks the PICK flush counter's exit
 * value 15 in B[1] while restoring the "Error" pattern to A; bit 0 of B[1]
 * is the scan position 1 decimal point, cell 13 of the display. The real
 * calculator leaves that cell unlit during Error.
 * Mantissa decimal points (the "0.00" cell 3 dot) still light. */
#include "app.h"
#include <stdio.h>
#include <string.h>
#define CHECK(c) do{if(!(c)){fprintf(stderr,"line %d: %s\n",__LINE__,#c);return 1;}}while(0)
#define DP 0x80 /* the LED decimal point bit (np_display_text's period) */
static void key(np_app *a, int k){sim_key(a->sim,k,true);sim_advance(a->sim,2000);sim_key(a->sim,k,false);sim_advance(a->sim,60000);}
static int has(np_app *a, const char *word){
  return !!strstr(np_display_text(a), word);
}
static void settle(np_app *a){ /* through "Error", the blink and the pause */
  sim_advance(a->sim, 1000000);
}
int main(int argc, char **argv){
  CHECK(argc == 2);
  {
    np_app *a = np_open(argv[1]);
    CHECK(a);
    CHECK(!strcmp(a->kml->model, "19c"));
    settle(a);                                   /* first power-on: Error, pause */
    CHECK(has(a, "Error"));                      /* the message itself renders */
    CHECK(a->display[1] != 0);                   /* its letters are lit */
    CHECK((a->display[13] & DP) == 0);           /* no dot after the pause */
    sim_advance(a->sim, 2000000);                /* still waiting for a key */
    CHECK(has(a, "Error"));
    CHECK((a->display[13] & DP) == 0);
    key(a, 24);                                  /* CLx clears Error */
    CHECK(!has(a, "Error"));
    CHECK((a->display[3] & DP) != 0);            /* "0.00" keeps its dot */
    np_close(a);
  }
  {
    np_app *a = np_open(argv[1]);                /* arithmetic Error, fresh core */
    CHECK(a);
    settle(a);
    key(a, 24);                                  /* CLx */
    key(a, 52);                                  /* 1 */
    key(a, 21);                                  /* ENTER */
    key(a, 62);                                  /* 0 */
    key(a, 61);                                  /* divide by zero */
    CHECK(has(a, "Error"));
    CHECK((a->display[13] & DP) == 0);
    np_close(a);
  }
  puts("PASS HP19C Error displays keep the rightmost decimal point unlit");
  return 0;
}
