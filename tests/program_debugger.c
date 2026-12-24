/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "program_memory.h"
#include "breakpoint.h"
#include "debug_view.h"
#include "debug_record.h"
#include "firmware.h"
#include "hp41_program.h"
#include "hp65_card.h"
#include "keymap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s line %d: %s\n",model,__LINE__,#x); return 1; } } while (0)

/* Exercise the shared host-key path, including repeat suppression. */
static bool physical(np_app *a, int code) {
  const np_keymap_layout *map=np_keymap_find(a->kml->model);
  for (unsigned i=0;i<map->count;i++) {
    if (map->keys[i].code!=code) continue;
    int host=map->keys[i].semantic[0];
    if (!host) {
      np_set_keymap_scheme(NP_KEYMAP_ALPHABETIC);
      host=map->keys[i].alphabetic[0];
    }
    if (!host) return false;
    np_key(a,host,true);
    sim_advance(a->sim,300);
    np_key(a,host,true);
    np_key(a,host,false);
    np_set_keymap_scheme(NP_KEYMAP_SEMANTIC);
    sim_advance(a->sim,150000);
    return true;
  }
  return false;
}

static bool physical_sst(np_app *a) {
  const char *m=a->kml->model;
  if (!strcmp(m,"34c")) return physical(a,25) && physical(a,24);
  if (!strcmp(m,"38e") || !strcmp(m,"38c")) return physical(a,25) && physical(a,44);
  const np_keymap_layout *map=np_keymap_find(m);
  for (unsigned i=0;i<map->count;i++)
    if (!strcmp(map->keys[i].legend,"SST")) return physical(a,map->keys[i].code);
  return false;
}

/* These are calculator operations, deliberately outside the debugger's
 * stepping path. No dispatch should be necessary to move the marker. */
static const char *navigation(const char *model) {
  if (!strncmp(model,"41",2)) return "shift SST";
  if (!strcmp(model,"15c") || !strcmp(model,"11c") || !strcmp(model,"16c")) return "g GSB";
  if (!strcmp(model,"65") || !strcmp(model,"97")) return "RTN";
  if (!strcmp(model,"67")) return "#35 #22";
  if (!strcmp(model,"25") || !strcmp(model,"25c") || !strncmp(model,"33",2)) return "GTO 0 0";
  if (!strcmp(model,"29c") || !strcmp(model,"19c")) return "GTO . 0 0";
  if (!strcmp(model,"34c")) return "#25 #12";
  if (!strncmp(model,"38",2)) return "#25 #42 0 0";
  if (!strcmp(model,"12c")) return "#43 #33 0 0";
  if (!strcmp(model,"10c")) return "GTO 0 0";
  if (!strcmp(model,"55")) return "BST";
  return "#63 #66 #31"; /* 95C, GTO . A */
}

typedef struct { sim_program_position first,second; char display[64]; } sst_result;
static int exercise(int argc,char **argv,int mode,sst_result *result) {
  if (argc < 2) return 2;
  np_app *a = np_open_for_keyboard(argv[1]);
  if (!a) return 2;
  const char *model = a->kml->model;
  if (argc > 2) CHECK(np_firmware_select(a,argv[2]));
  sim_t *sim = a->sim;
  sim_advance(sim,300000);
  sim_debug_record *r = sim_program_open(sim);
  CHECK(r && sim_debug_user_step_limit(sim) >= 17);
  r->program_view = true;
  bool hp41 = !strncmp(model,"41",2), slots = !strcmp(model,"95c");
  sim_program_position first = {slots ? 1 : 0,hp41 ? 2 : 1}, other = {1-first.program,first.number};
  CHECK(sim_program_cycle(sim,first) && sim_program_breakpoint(sim,first)==1);
  r->program_disabled = true;
  CHECK(sim_program_cycle(sim,first) && sim_program_breakpoint(sim,first)==2);
  CHECK(sim_program_cycle(sim,first) && !sim_program_breakpoint(sim,first));
  CHECK(sim_program_cycle(sim,first) && !sim_program_breakpoint(sim,other));
  CHECK(sim_program_cycle(sim,other) && sim_program_cycle(sim,other));
  r->program_disabled = false;
  CHECK(sim_program_breakpoint(sim,first)==1 && sim_program_breakpoint(sim,other)==2);

  const np_keymap_layout *keys = np_keymap_find(model);
  int run = 0;
  for (unsigned i=0;i<keys->count;i++)
    if (!strcmp(keys->keys[i].legend,"R/S")) run = keys->keys[i].code;
  CHECK(run);
  char script[256], text[1024], error[160];
  if (hp41) {
    /* Two resident programs, each with its own first line. */
    uint8_t code[] = {0xc0,0,0xf4,0,'T','S','T',0x11,0x12,0x83,0x13,0x40,0xc0,0,0x0d,
                      0xc0,0,0xf4,0,'A','L','T',0x84,0x14,0x83,0xc0,0,0x0d};
    snprintf(script,sizeof script,"model: %s\nkeys: 1\n",model);
    np_script_run(a,script,NULL);
    CHECK(np_hp41_import_raw_bytes(a,code,sizeof code));
    CHECK(np_hp41_programs(a,NULL,0)==2);
  } else {
    snprintf(text,sizeof text,"model: %s\n",model);
    if (slots) strcat(text,"A-001  7  07\n");
    for (int n=1;n<=17;n++) {
      char row[64];
      snprintf(row,sizeof row,"%s%03d  key  %02d\n",slots?"B-":"",n,n==17?run:n%9+1);
      strcat(text,row);
    }
    static np_program p;
    static np_prog_report loaded;
    CHECK(np_program_parse(text,&p,error,sizeof error));
    CHECK((!strcmp(model,"65") ? np_hp65_load_program(a,&p,&loaded) :
                                np_program_load(a,&p,NULL,&loaded)) == NP_PROG_OK);
    const char *top = !strcmp(model,"15c") ? "GTO CHS 0 0 0" :
                      !strcmp(model,"11c") ? "GTO . 0 0 0" :
                      !strcmp(model,"16c") ? "GTO #48 0 0 0" : NULL;
    if (slots) {sim_set_switch(sim,2,0);sim_advance(sim,7000);top="#63 #66 #32";}
    if (top) {
      snprintf(script,sizeof script,"model: %s\nkeys: %s\n",model,top);
      np_script_run(a,script,NULL);
    }
    if (slots) {sim_set_switch(sim,2,1);sim_advance(sim,7000);}
    CHECK(sim_program_position_now(sim).program==first.program);
  }
  CHECK(sim_running(sim));
  if (mode) {
    r->program_disabled=true;
    if (hp41) {
      snprintf(script,sizeof script,"model: %s\nxeq: ALT\nwait: 1\n",model);
      np_script_run(a,script,NULL);
      CHECK(sim_program_position_now(sim).program==1);
    }
    if (mode==3) {
      sim_program_position at={hp41?1:first.program,hp41?3:1};
      if (!sim_program_breakpoint(sim,at)) CHECK(sim_program_cycle(sim,at));
      r->program_disabled=false;
      CHECK(physical_sst(a));
      CHECK(!sim_running(sim) && r->current_step.number==at.number);
      at.number++;
      CHECK(sim_program_cycle(sim,at));
      CHECK(physical(a,run));
      for (int frame=0;frame<500 && sim_running(sim);frame++) np_tick(a,0.03);
      printf("R/S after SST wanted %u:%u, reached %u:%u, running %d\n",at.program,at.number,
             r->current_step.program,r->current_step.number,sim_running(sim));
      CHECK(!sim_running(sim) && r->current_step.number==at.number && r->current_step.program==at.program);
      np_close(a);
      return 0;
    }
    for (int i=0;i<2;i++) {
      uint64_t before=r->fetch_cycle;
      if (mode==1) CHECK(physical_sst(a));
      else CHECK(np_program_debug_execute(a,SIM_PROGRAM_INTO,first));
      sim_advance(sim,250000);
      printf("%s SST %s %u:%u, display [%s]\n",model,mode==1?"keyboard":"button",
             r->current_step.program,r->current_step.number,np_display_text(a));
      CHECK(sim_running(sim) && r->fetch_cycle!=before);
      CHECK(r->current_step.number==(unsigned)(hp41?3+i:1+i));
      if (i) result->second=r->current_step;
      else result->first=r->current_step;
    }
    snprintf(result->display,sizeof result->display,"%s",np_display_text(a));
    sim_program_position before=sim_program_display_position(sim);
    sim_program_position raw=sim_program_position_now(sim);
    uint64_t fetch=r->fetch_cycle;
    if (slots) {sim_set_switch(sim,2,0);sim_advance(sim,7000);}
    snprintf(script,sizeof script,"model: %s\nkeys: %s\n",model,navigation(model));
    CHECK(np_script_run(a,script,NULL)==NP_PROG_OK);
    sim_advance(sim,150000);
    sim_program_position after=sim_program_display_position(sim), firmware=sim_program_position_now(sim);
    printf("Navigate %s: %u:%u (pointer %u:%u) -> %u:%u (pointer %u:%u)\n",navigation(model),
           before.program,before.number,raw.program,raw.number,after.program,after.number,firmware.program,firmware.number);
    CHECK(fetch==r->fetch_cycle && (before.number!=after.number || before.program!=after.program));
    CHECK(after.program==firmware.program && after.number==firmware.number);
    CHECK(after.number==(hp41 ? 3u : 0u) && after.program==(hp41 ? 1u : 0u));
    unsigned buttons=np_debug_actions(a,true,false,true);
    CHECK((buttons & (1u<<NP_DB_INTO)) && (buttons & (1u<<NP_DB_RUN)));
    CHECK(!(buttons & ((1u<<NP_DB_BREAK)|(1u<<NP_DB_CURSOR))));
    CHECK(!(np_debug_actions(a,true,false,false) & (1u<<NP_DB_INTO)));
    np_close(a);
    return 0;
  }
  np_progmem_catalog_kind kind=np_progmem_catalog_for(a);
  char *listing=kind ? np_progmem_view(a,first.program) : np_program_debug_readback(a,sim_debug_user_step_limit(sim));
  CHECK(listing && strchr(listing,'\n'));
  free(listing);
  if (hp41) {
    snprintf(script,sizeof script,"model: %s\nxeq: TST\nwait: 1\n",model);
    np_script_run(a,script,NULL);
  } else {
    CHECK(physical(a,run));
  }
  unsigned last = hp41 ? 6 : 17;
  for (unsigned n=first.number;n<=last;n++) {
    addr_t pc = 0;
    np_debug_pc(a,&pc);
    printf("%s  program %u line %u at %04X (wanted %u)\n",model,r->current_step.program,r->current_step.number,pc,n);
    CHECK(!sim_running(sim) && r->program_stopped && r->current_step.program==first.program &&
          r->current_step.number==n);
    unsigned buttons=np_debug_actions(a,true,true,true);
    CHECK((buttons & (1u<<NP_DB_RUN)) && (buttons & (1u<<NP_DB_CURSOR)) && !(buttons & (1u<<NP_DB_BREAK)));
    CHECK(!(np_debug_actions(a,false,true,true) & (1u<<NP_DB_BREAK)));
    if (n==first.number) CHECK(physical_sst(a));
    else if (n==last) CHECK(physical(a,run));
    else CHECK(np_program_debug_execute(a,n==last-1 ? SIM_PROGRAM_CURSOR : SIM_PROGRAM_INTO,
                                       (sim_program_position){first.program,n+1}));
    if (sim_running(sim) && r->program_executing) {
      unsigned disabled=(1u<<NP_DB_RUN)|(1u<<NP_DB_INTO)|(1u<<NP_DB_OVER)|(1u<<NP_DB_OUT)|(1u<<NP_DB_CURSOR);
      unsigned actions=np_debug_actions(a,true,true,true);
      CHECK((actions & (1u<<NP_DB_BREAK)) && !(actions & disabled));
      CHECK(!(np_debug_actions(a,false,true,true) & disabled));
    }
    sim_advance(sim,200000);
  }
  CHECK(sim_running(sim));
  np_close(a);
  return 0;
}

int main(int argc,char **argv) {
  sst_result keyboard={0},button={0};
  if (exercise(argc,argv,0,NULL) || exercise(argc,argv,1,&keyboard) || exercise(argc,argv,2,&button) || exercise(argc,argv,3,NULL)) return 1;
  return keyboard.first.program!=button.first.program || keyboard.first.number!=button.first.number ||
         keyboard.second.program!=button.second.program || keyboard.second.number!=button.second.number ||
         strcmp(keyboard.display,button.display);
}
