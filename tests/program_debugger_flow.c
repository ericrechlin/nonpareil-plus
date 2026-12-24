/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "program_memory.h"
#include "breakpoint.h"
#include "firmware.h"
#include "hp41_program.h"
#include "hp65_card.h"
#include "keymap.h"
#include "module_info.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *model,*call,*label,*ret,*top; } call_fixture;
static const call_fixture fixtures[] = {
  {"11c","32 1","42 21 1","43 32","GTO . 0 0 0"},
  {"15c","32 1","42 21 1","43 32","GTO CHS 0 0 0"},
  {"16c","21 1","43 22 1","43 21","GTO #48 0 0 0"},
  {"34c","13 1","25 13 1","25 12"}, {"33e","12 05","05","15 12"},
  {"33c","12 05","05","15 12"}, {"29c","12 1","15 13 1","15 12"},
  {"19c","13 1","25 14 1","25 13"}, {"97","23 1","21 1","24"},
  {"67","31 22 01","31 25 01","35 22"}, {"95c","53 1","61 63 1","61 53"},
  {"65","11","23","24"}
};
static bool load_call(np_app *a,unsigned levels) {
  const char *m=a->kml->model;
  if (!strncmp(m,"41",2)) {
    const uint8_t raw[]={0xc0,0,0xf4,0,'T','S','T',0x11,0x1e,0xf3,'S','U','B',0x13,0x84,
                         0xc0,0,0x0d,0xc0,0,0xf4,0,'S','U','B',0x14,0x83,0x85,0xc0,0,0x0d};
    return np_hp41_import_raw_bytes(a,raw,sizeof raw);
  }
  const np_keymap_layout *keys=np_keymap_find(m);
  int run=0;
  for (unsigned i=0;i<keys->count;i++)
    if (!strcmp(keys->keys[i].legend,"R/S")) run=keys->keys[i].code;
  for (size_t i=0;i<sizeof fixtures/sizeof *fixtures;i++) {
    const call_fixture *f=fixtures+i;
    if (strcmp(m,f->model)) continue;
    char text[512],error[128];static np_program p;static np_prog_report report;
    snprintf(text,sizeof text,"model: %s\n001  2  02\n002  GSB  %s\n003  3  03\n004  R/S  %d\n"
             "005  LBL  %s\n006  4  04\n007  RTN  %s\n",m,f->call,run,f->label,f->ret);
    if (!strcmp(m,"65"))
      strcpy(text,"model: 65\n001  2  02\n002  A  11\n003  3  03\n004  R/S  84\n"
                  "005  LBL  23\n006  A  11\n007  4  04\n008  RTN  24\n");
    if (levels) {
      size_t used=(size_t)snprintf(text,sizeof text,"model: %s\n001  2  02\n002  GSB  %s\n003  3  03\n004  R/S  %d\n",m,f->call,run);
      for (unsigned level=1;level<=levels;level++) {
        int n=3*level+2;
        char label[24],call[24];
        strcpy(label,f->label);label[strlen(label)-1]='0'+level;
        strcpy(call,f->call);call[strlen(call)-1]='1'+level;
        used+=(size_t)snprintf(text+used,sizeof text-used,"%03d  LBL  %s\n%03d  key  %s\n%03d  RTN  %s\n",
             n,label,n+1,level<levels?call:"04",n+2,f->ret);
      }
    }
    if (!np_program_parse(text,&p,error,sizeof error)) return false;
    if ((!strcmp(m,"65") ? np_hp65_load_program(a,&p,&report) : np_program_load(a,&p,NULL,&report))!=NP_PROG_OK)
      return false;
    if (f->top) {
      snprintf(text,sizeof text,"model: %s\nkeys: %s\n",m,f->top);
      np_script_run(a,text,NULL);
    }
    if (!strcmp(m,"95c")) {
      sim_set_switch(a->sim,2,0);sim_advance(a->sim,7000);
      np_script_run(a,"model: 95c\nkeys: #63 #66 #31\n",NULL);
      sim_set_switch(a->sim,2,1);sim_advance(a->sim,7000);
    }
    return true;
  }
  return false;
}
static bool stopped(np_app *a, unsigned program, unsigned number) {
  sim_advance(a->sim,350000);
  sim_debug_record *r=sim_record_current(a->sim);
  printf("%s wanted %u:%u, reached %u:%u, running %d\n",a->kml->model,program,number,
         r->current_step.program,r->current_step.number,sim_running(a->sim));
  return !sim_running(a->sim) && r->program_stopped && r->current_step.program==program && r->current_step.number==number;
}
static void matrix(unsigned key,const char *name,void *found) {
  if (!strcmp(name,"MATRIX")) *(unsigned*)found=key;
}
static bool exercise(np_app *a,int mode,const char *module) {
  const char *m=a->kml->model;
  bool hp41=!strncmp(m,"41",2);
  char text[128];
  sim_advance(a->sim,300000);
  if (hp41) {
    char error[128];
    if (!np_module_load_checked(a,module,error,sizeof error)) return false;
    sim_advance(a->sim,300000);
    snprintf(text,sizeof text,"model: %s\nkeys: 1\n",m);
    np_script_run(a,text,NULL);
  }
  unsigned levels=!strcmp(m,"15c")?7:!strcmp(m,"34c")?5:
                  (!strcmp(m,"11c") || !strcmp(m,"16c"))?4:0;
  if (mode==4 && !levels) return true;
  if (!load_call(a,mode==4?levels:0)) return false;
  sim_debug_record *r=sim_program_open(a->sim);
  r->program_view=true;
  sim_program_position call={0,hp41 ? 3 : 2},ret={0,call.number+1};
  if (mode==4) {
    call.number=3*(levels-1)+3;
    ret.number=call.number+1;
    return np_program_debug_execute(a,SIM_PROGRAM_CURSOR,call) && stopped(a,0,call.number) &&
           np_program_debug_execute(a,SIM_PROGRAM_OVER,ret) && stopped(a,0,ret.number) &&
           np_program_debug_execute(a,SIM_PROGRAM_OUT,ret) && stopped(a,0,ret.number-3);
  }
  if (mode==3) {
    unsigned key=0;
    np_hp41_rom_catalog(a->sim,matrix,&key);
    if (!key) return false;
    char *listing=np_hp41_rom_listing(a->sim,key);
    bool listed=listing && strstr(listing,"MATRIX") && strstr(listing,"2  ");
    free(listing);
    if (!listed || !sim_program_cycle(a->sim,(sim_program_position){key,2})) return false;
    snprintf(text,sizeof text,"model: %s\nxeq: MATRIX\n",m);
    np_script_run(a,text,NULL);
    if (!stopped(a,key,2)) return false;
    plugin_module_t *owner=NULL;
    return sim_get_page_info(a->sim,key/NP_HP41_ROM_PROGRAM-1,(key&0xffff)>>12,&owner,NULL,NULL) &&
           sim_remove_module(a->sim,owner) && !sim_program_breakpoint(a->sim,(sim_program_position){key,2});
  }
  sim_program_cycle(a->sim,call);
  if (hp41) {
    snprintf(text,sizeof text,"model: %s\nxeq: TST\n",m);
    np_script_run(a,text,NULL);
  } else if (!np_program_debug_execute(a,SIM_PROGRAM_RUN,call)) return false;
  if (!stopped(a,call.program,call.number)) return false;
  if (mode==0) {
    r->program_disabled=true;
    sim_program_cycle(a->sim,(sim_program_position){hp41?1:0,hp41?2:!strcmp(m,"65")?7:6});
  } else if (mode==2) {
    sim_program_position inside={hp41?1:0,hp41?2:!strcmp(m,"65")?7:6};
    sim_program_cycle(a->sim,inside);
    if (!np_program_debug_execute(a,SIM_PROGRAM_OVER,ret) || !stopped(a,inside.program,inside.number)) return false;
  } else {
    if (!np_program_debug_execute(a,SIM_PROGRAM_INTO,ret)) return false;
    sim_advance(a->sim,350000);
    if (sim_running(a->sim) || !r->program_stopped || (hp41 ? r->current_step.program!=1 : r->current_step.number<5)) return false;
  }
  uint64_t start_cycle = sim_get_cycle_count(a->sim);
  if (!np_program_debug_execute(a,mode==0 ? SIM_PROGRAM_OVER : SIM_PROGRAM_OUT,ret) ||
      !stopped(a,ret.program,ret.number)) return false;
  uint64_t us, cycles;
  sim_program_time_read(a->sim, &us, &cycles);
  return !r->program_timing && cycles == sim_get_cycle_count(a->sim) - start_cycle &&
         cycles > 0 && us > 0;
}
int main(int argc,char **argv) {
  if (argc<2) return 2;
  for (int mode=0;mode<5;mode++) {
    if ((mode==3 && argc!=3) || (mode==4 && argc==3)) continue;
    np_app *a=np_open(argv[1]);
    if (!a) return 2;
    bool ok=exercise(a,mode,argc==3?argv[2]:NULL);
    np_close(a);
    if (!ok) {fprintf(stderr,"call fixture failed in mode %d\n",mode);return 1;}
  }
  return 0;
}
