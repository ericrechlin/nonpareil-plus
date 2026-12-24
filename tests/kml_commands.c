/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "keymap.h"
#include <stdio.h>
#include <stdlib.h>
static unsigned failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); failures++; } } while(0)
int main(int argc, char **argv) {
 if(argc!=2)return 2;
 np_app *a=np_open(argv[1]);if(!a)return 2;
 int first=NP_NO_KEY,second=NP_NO_KEY;
 for(unsigned i=0;i<KML_MAX_BUTTON;i++)if(a->kml->button[i]) {
  if(first==NP_NO_KEY)first=a->kml->button[i]->user_keycode;
  else if(a->kml->button[i]->user_keycode!=first){second=a->kml->button[i]->user_keycode;break;}
 }
 CHECK(first!=NP_NO_KEY&&second!=NP_NO_KEY);
 /* KML scancode blocks drive skins whose model has no shared keymap
    (native/keymaps.txt); give this skin a user-skin model name. */
 char *model=a->kml->model;a->kml->model="user-skin";
 CHECK(!np_keymap_find(a->kml->model));
 kml_scancode_t *original=a->kml->first_scancode;
 kml_command_list_t map={.cmd=KML_CMD_MAP,.arg1='q',.arg2=first};
 kml_command_list_t cond={.cmd=KML_CMD_IFPRESSED,.arg1=987,.then_part=&map,.else_part=&map};
 kml_scancode_t scan={.scancode='q',.commands=&cond};
 a->kml->first_scancode=&scan;
 np_key(a,'q',true);CHECK(a->pressed==first);
 np_key(a,'q',true);CHECK(a->pressed==first);
 np_key(a,'q',false);CHECK(a->pressed==NP_NO_KEY);
 np_key(a,'Q',true);CHECK(a->pressed==first);
 np_key(a,'Q',false);CHECK(a->pressed==NP_NO_KEY);
 map.arg1='z';np_key(a,'q',true);CHECK(a->pressed==NP_NO_KEY);map.arg1='q';
 map.arg2=999999;np_key(a,'q',true);CHECK(a->pressed==NP_NO_KEY);map.arg2=first;
 kml_command_list_t other={.cmd=KML_CMD_MAP,.arg2=second};
 map.next=&other;
 /* Both mapped keys are held; with two-key rollover the CPU sees the first. */
 np_key(a,'q',true);
 bool held_first=false,held_second=false;
 for(unsigned i=0;i<a->held_input_count;i++){
  held_first|=a->held_input[i].key==first;held_second|=a->held_input[i].key==second;
 }
 CHECK(held_first&&held_second&&a->pressed==first);
 np_key(a,'q',false);CHECK(a->pressed==NP_NO_KEY&&a->held_input_count==0);
 map.next=NULL;
 kml_command_list_t nested={.cmd=KML_CMD_IFPRESSED,.then_part=&cond,.else_part=&cond};
 scan.commands=&nested;np_key(a,'q',true);CHECK(a->pressed==first);np_key(a,'q',false);CHECK(a->pressed==NP_NO_KEY);
 /* Reject a cycle before dispatch; release an existing key on rejection. */
 scan.commands=&map;np_key(a,'q',true);CHECK(a->pressed==first);
 map.next=&map;np_key(a,'q',false);CHECK(a->pressed==NP_NO_KEY);map.next=NULL;
 nested.then_part=&nested;scan.commands=&nested;np_key(a,'q',true);CHECK(a->pressed==NP_NO_KEY);
 scan.commands=&map;scan.scancode=65293;map.arg1=65293;
 np_key(a,13,true);CHECK(a->pressed==first);np_key(a,13,false);CHECK(a->pressed==NP_NO_KEY);
 a->kml->first_scancode=original;
 a->kml->model=model;
 np_close(a);
 printf("KML commands: %u failures\n",failures);return failures?1:0;
}
