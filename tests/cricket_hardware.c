/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Focused peripheral/state regression tests; production firmware tests live
 * in cricket.c. Single-opcode probes exercise the documented ACT contract. */
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_cricket.h"
#include "display.h"
#include <math.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); failures++; } } while(0)
static cricket_cpu_reg_t *regs(np_app *a) { return get_chip_data(a->sim->first_chip); }
static void op(np_app *a, unsigned row) {
  cricket_cpu_reg_t *r=regs(a);
  rom_word_t saved=r->rom[0];
  r->rom[0]=(row<<6)|074; r->pc=0; r->sleeping=false;
  sim_advance(a->sim,1); r->rom[0]=saved; r->sleeping=true;
}
static void digits(digit_t *r,uint64_t v) { for(int i=0;i<12;i++){r[i]=v&15;v>>=4;} }
static double now(np_app *a) { cricket_cpu_reg_t*r=regs(a); return r->frozen_base_seconds+(a->sim->cycle_count-r->frozen_base_cycle)/3200.0; }
static void poison_register(xmlNode *n,const char *name,const char *value) {
  for(;n;n=n->next) {
    xmlChar *v=xmlGetProp(n,BAD_CAST "name");
    if(v && !strcmp((char*)v,name))xmlSetProp(n,BAD_CAST "data",BAD_CAST value);
    xmlFree(v);poison_register(n->children,name,value);
  }
}
int main(int argc,char**argv) {
  if(argc!=3) return 2;
  np_app*a=np_open(argv[1]); CHECK(a); if(!a)return 1;
  /* Cricket has register storage, not an addressable RAM callback. */
  uint64_t untouched=0x1234;
  CHECK(!sim_read_ram(a->sim,0,&untouched));
  CHECK(untouched==0x1234);
  CHECK(!sim_write_ram(a->sim,0,&untouched));
  cricket_cpu_reg_t*r=regs(a);
  cricket_set_frozen_clock(a->sim,43200.375);
  /* 1970-01-01 = day 25567 since 1900. Set 13:45:12. */
  digits(r->a,0x025567134512ULL); op(a,2);
  CHECK(fabs(now(a)-(49512.375+1.0/3200))<0.00001);
  digits(r->a,0x025567134512ULL); op(a,1);
  CHECK(fabs(now(a)-(49512+1.0/3200))<0.00001);
  /* A->SW preset 1 minute 2.34 seconds, fractional running and restore. */
  digits(r->a,0x00010234);op(a,6);CHECK(r->sw_base==6234);
  op(a,13);sim_advance(a->sim,4000); CHECK(r->sw[0]!=4 || r->sw[1]!=3);
  r->stopwatch_keeps_display=true;
  double saved_time=now(a); uint64_t saved_cycles=a->sim->cycle_count;
  CHECK(np_state_save(a,argv[2]));
  CHECK(np_state_restore(a,argv[2]));r=regs(a);
  xmlDoc *doc=xmlReadFile(argv[2],NULL,XML_PARSE_NONET);CHECK(doc);
  if(doc) {
    poison_register(xmlDocGetRootElement(doc),"sw_base","7fffffffffffffff");
    CHECK(xmlSaveFile(argv[2],doc)>0);xmlFreeDoc(doc);
    sim_t *before=a->sim;
    CHECK(!np_state_restore(a,argv[2]));CHECK(a->sim==before);
    CHECK(np_state_save(a,argv[2]));
  }

  CHECK(fabs(now(a)-saved_time)<0.000002);
  CHECK(r->sleeping && r->stopwatch_keeps_display);
  int64_t base=r->sw_base;CHECK(base>=6358 && base<=6360);
  sim_advance(a->sim,3200);op(a,5);
  int val=r->sw[0]+10*r->sw[1]+100*r->sw[2]+1000*r->sw[3]+6000*r->sw[4];
  CHECK(val>=base+99 && val<=base+101);(void)saved_cycles;
  /* Sleeping scan still expires normal LEDs; stopwatch remains visible. */
  digits(r->dsp,0x111111111000ULL);r->display_on=true;r->display_until=-1;
  r->stopwatch_keeps_display=false;r->sw_started=false;r->sleeping=true;
  sim_advance(a->sim,1);CHECK(a->sim->display_segments[0]==0);
  r->stopwatch_keeps_display=true;r->c[11]=2;
  sim_advance(a->sim,1);CHECK(a->sim->display_segments[0]!=0);
  r->dsp[3]=CRICKET_CELL_MPOINTS;sim_advance(a->sim,1);
  CHECK(a->sim->display_segments[8]==(SEGMENTS_PERIOD|0x40));
  /* Primary guide p.25: running stopwatch wraps at 24h, independently
     of the Linux reference's wider 100h storage representation. */
  digits(r->a,0);op(a,6);op(a,10);op(a,13);
  r->frozen_base_seconds+=86400.5;sim_advance(a->sim,1);
  CHECK(r->sw[6]==0 && r->sw[7]==0 && r->sw[1]>=5);
  r->sw_started=false;
  /* Civil dates before 1970 have negative Unix timestamps. A fractional
     second must floor toward the preceding second, not truncate to zero. */
  digits(r->a,0x000000134512ULL);op(a,1);
  r->frozen_base_seconds+=0.5;sim_advance(a->sim,1);
  CHECK(r->cl[0]==2 && r->cl[1]==1);
  /* Invalid shared debugger/state values must be rejected before execution. */
  CHECK(!np_register_value_valid(a->sim,a->sim->first_chip,"sw_base",UINT64_MAX));
  CHECK(!np_register_value_valid(a->sim,a->sim->first_chip,"p",12));
  double old=now(a);cricket_set_frozen_clock(a->sim,NAN);CHECK(now(a)==old);
  cricket_set_frozen_clock(NULL,0);
  cricket_set_frozen_clock(a->sim,-1);CHECK(!r->frozen_time);
  sim_advance(a->sim,1);CHECK(r->cl[5]==1 && r->cl[4]==3);
  /* Reopening a live (not frozen) running watch counts offline elapsed
     time. Move only the saved timestamp backward two seconds: no sleep. */
  digits(r->a,0);op(a,6);op(a,13);
  CHECK(np_state_save(a,argv[2]));
  doc=xmlReadFile(argv[2],NULL,XML_PARSE_NONET);CHECK(doc);
  if(doc) {
    char older[32];snprintf(older,sizeof older,"%llx",(unsigned long long)(r->sw_saved_at_us-2000000));
    poison_register(xmlDocGetRootElement(doc),"sw_saved_at_us",older);
    CHECK(xmlSaveFile(argv[2],doc)>0);xmlFreeDoc(doc);
    CHECK(np_state_restore(a,argv[2]));r=regs(a);sim_advance(a->sim,1);
    CHECK(r->sw[2]>=2 && r->sw[2]<4);
  }
  /* Save a countdown with eight seconds left. Open thirteen seconds and
     one full stopwatch day later, already counting up from zero. */
  digits(r->a,0x800);op(a,6);op(a,8);op(a,13);
  CHECK(np_state_save(a,argv[2]));
  doc=xmlReadFile(argv[2],NULL,XML_PARSE_NONET);CHECK(doc);
  if(doc) {
    char older[32];snprintf(older,sizeof older,"%llx",(unsigned long long)(r->sw_saved_at_us-86413000000LL));
    poison_register(xmlDocGetRootElement(doc),"sw_saved_at_us",older);
    CHECK(xmlSaveFile(argv[2],doc)>0);xmlFreeDoc(doc);
    CHECK(np_state_restore(a,argv[2]));r=regs(a);
    unsigned beeps=r->beep_count;
    sim_advance(a->sim,1);
    CHECK(!r->sw_decrement && r->sw[2]==5 && r->sw[3]==0 && r->beep_count==beeps+1);
    r->clock_offset_us+=1000000;
    sim_advance(a->sim,1);
    CHECK(r->sw[2]==6 && r->beep_count==beeps+1);
    r->sw_started=false;
  }
  /* Advance the existing sample, as after a brief suspension. */
  for(int hour=0;hour<=11;hour+=11) {
    cricket_set_frozen_clock(a->sim,86400+hour*3600-1);
    sim_advance(a->sim,1);
    digits(r->al,hour ? 0x110000 : 0);
    r->alarm_active=true;
    unsigned beeps=r->beep_count;
    r->frozen_base_seconds+=2;sim_advance(a->sim,1);
    CHECK(!r->alarm_active && r->beep_count==beeps+1);
    r->frozen_base_seconds+=86399;sim_advance(a->sim,1);
    CHECK(!r->alarm_active && r->beep_count==beeps+1);
    r->alarm_active=true;
    r->frozen_base_seconds-=86400;sim_advance(a->sim,1);
    CHECK(r->alarm_active && r->beep_count==beeps+1);
    r->alarm_active=false;
  }
  sim_debug_record *record=sim_record_open(a->sim);
  CHECK(record);
  record->event_mask=SIM_WATCH_WAKE;
  r->sleeping=true;
  sim_debug_resume(a->sim);
  sim_key(a->sim, 7, true);
  CHECK(!sim_running(a->sim) && record->event_hits==SIM_WATCH_WAKE);
  sim_key(a->sim, 7, false);
  record->event_mask=SIM_WATCH_ALARM;
  cricket_set_frozen_clock(a->sim,43200);
  r->clock_offset_us=0; r->last_second=0; r->alarm_active=true;
  digits(r->al,0x120000);
  sim_debug_resume(a->sim);
  sim_advance(a->sim,1);
  CHECK(!sim_running(a->sim) && record->event_hits==SIM_WATCH_ALARM);
  remove(argv[2]);np_close(a);
  fprintf(stderr,"Cricket hardware: %d failures\n",failures);
  return failures?1:0;
}
