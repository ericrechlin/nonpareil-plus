/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include <stdio.h>
#include <string.h>
#define CHECK(c) do { if(!(c)){fprintf(stderr,"line %d: %s\n",__LINE__,#c);return 1;} } while(0)
static void host(np_app *a,int key) {
 np_key(a,key,true);sim_advance(a->sim,1000);
 np_key(a,key,false);sim_advance(a->sim,30000);
}
static void physical(np_app *a,int key) {
 sim_key(a->sim,key,true);sim_advance(a->sim,1000);
 sim_key(a->sim,key,false);sim_advance(a->sim,30000);
}
int main(int argc,char **argv) {
 CHECK(argc==2);np_app *a=np_open(argv[1]),*b=np_open(argv[1]);CHECK(a&&b);
 CHECK(!strcmp(a->kml->model,"80"));
 sim_advance(a->sim,100000);sim_advance(b->sim,100000);
 host(a,'7');host(b,'7');CHECK(strchr(np_display_text(a),'7'));
 host(a,'c');physical(b,43);
 CHECK(!memcmp(a->display,b->display,sizeof a->display));
 CHECK(strchr(np_display_text(a),'-') && strchr(np_display_text(a),'7'));
 host(a,'c');physical(b,43);
 CHECK(!memcmp(a->display,b->display,sizeof a->display));
 CHECK(!strchr(np_display_text(a),'-') && strchr(np_display_text(a),'7'));
 printf("PASS HP80 host c equals physical CHS (43 / octal 072), -7 then +7\n");
 np_close(a);np_close(b);return 0;
}
