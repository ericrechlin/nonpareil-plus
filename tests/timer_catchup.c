/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "phineas.h"
#include "arch.h"
#include "proc_int.h"
#include "digit_ops.h"
#include "proc_nut.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
static chip_t *clock_chip(np_app *a) { return sim_find_chip(a->sim,"Phineas clock",0); }
static uint64_t get_chip(np_app *a,chip_t *c,const char *name,int i) {
  uint64_t v=0;int r=sim_find_register(a->sim,c,(char *)name);
  CHECK(r>=0 && sim_read_register(a->sim,c,r,i,&v));return v;
}
static uint64_t get(np_app *a,const char *n,int i) {return get_chip(a,clock_chip(a),n,i);}
static void put_chip(np_app *a,chip_t *c,const char *n,int i,uint64_t v) {
  int r=sim_find_register(a->sim,c,(char *)n);CHECK(r>=0&&sim_write_register(a->sim,c,r,i,&v));
}
static void put(np_app *a,const char *n,int i,uint64_t v) {put_chip(a,clock_chip(a),n,i,v);}
static uint64_t bcd(uint64_t n) {uint64_t v=0;unsigned shift=0;while(n){v|=(n%10)<<shift;shift+=4;n/=10;}return v;}
static uint64_t decimal(uint64_t n){uint64_t v=0,m=1;while(n){v+=(n&15)*m;m*=10;n>>=4;}return v;}
static void equal(np_app *a,np_app *b) {
  nut_reg_t *na=get_chip_data(sim_get_next_chip(a->sim,NULL));
  nut_reg_t *nb=get_chip_data(sim_get_next_chip(b->sim,NULL));
  CHECK(na->awake==nb->awake);
  CHECK(!memcmp(na->ext_flag,nb->ext_flag,sizeof na->ext_flag));
  chip_t *ca=clock_chip(a),*cb=clock_chip(b);
  for(int r=0;r<sim_get_reg_count(a->sim,ca);r++) {
    const reg_info_t *i=sim_get_register_info(a->sim,ca,r);
    for(unsigned k=0;k<(unsigned)i->array_element_count;k++) {
      uint64_t va,vb;CHECK(sim_read_register(a->sim,ca,r,k,&va));CHECK(sim_read_register(b->sim,cb,r,k,&vb));
      if(va!=vb)fprintf(stderr,"%s[%u]: %llx != %llx\n",i->name,k,(unsigned long long)va,(unsigned long long)vb);
      CHECK(va==vb);
    }
  }
}
static void configure(np_app *a,unsigned seed) {
  put(a,"status",0,seed%5==0?0x20:(seed%2?0x7c0:0x6c0));
  put_chip(a,sim_get_next_chip(a->sim,NULL),"awake",0,0);
  nut_reg_t *n=get_chip_data(sim_get_next_chip(a->sim,NULL));
  memset(n->ext_flag,0,sizeof n->ext_flag);
  put(a,"clock",0,seed%3?bcd(seed*321):0x99999999999995ULL);
  put(a,"clock",1,bcd(seed*17));
  put(a,"alarm",0,seed%3?bcd(seed*321+12):2);
  put(a,"alarm",1,bcd(seed*17+3));
  put(a,"interval_timer",0,bcd(seed%7));put(a,"it_terminal_count",0,bcd(seed%11));
  put(a,"update_counter",0,1+seed%67);
}
static void key(np_app *a,int k) {sim_key(a->sim,k,true);sim_advance(a->sim,1000);sim_key(a->sim,k,false);sim_advance(a->sim,5000);}
static void text(np_app *a,const char *s) {for(;*s;s++){np_key(a,*s,true);sim_advance(a->sim,1000);np_key(a,*s,false);sim_advance(a->sim,5000);}}
static void alpha(np_app *a,const char *s){key(a,4);text(a,s);key(a,4);}
static void xeq(np_app *a,const char *s){key(a,32);alpha(a,s);sim_advance(a->sim,10000);}
int main(int argc,char **argv) {
  if(argc!=2)return 2;
  /* A differential test of the clock's own counting: a restored state must keep its clock, not take the
     computer's time as Clock from the Computer has it do on activation. */
  np_hp41_set_host_clock(false);
  np_app *a=np_open(argv[1]),*b=np_open(argv[1]);CHECK(a&&b&&clock_chip(a)&&clock_chip(b));
  /* Differential oracle: unchanged one-cycle events, not the bulk formulas. */
  for(unsigned seed=0;seed<160;seed++) {
    configure(a,seed);configure(b,seed);
    unsigned count=seed*199+1;
    uint64_t cycles=sim_get_cycle_count(a->sim);
    phineas_advance_cycles(a->sim,count);
    for(unsigned i=0;i<count;i++)sim_event(b->sim,clock_chip(b),event_cycle,0,0,NULL);
    equal(a,b);CHECK(sim_get_cycle_count(a->sim)==cycles);
    CHECK(get_chip(a,sim_get_next_chip(a->sim,NULL),"awake",0)==get_chip(b,sim_get_next_chip(b->sim,NULL),"awake",0));
  }
  /* Raw debugger/snapshot register values permit hex digits A-F. Preserve the
     historical single-tick normalization/flag behavior, not just valid BCD. */
  const uint64_t raw_clocks[]={0xF0000000000000ULL,0xFFFFFFFFFFFFFFULL,
    0xA0000000000000ULL,0x99999999999999ULL,0x1F,0};
  const uint64_t raw_intervals[]={0xFFFFF,0xA0000,0xA0001,0x99999,0xF,0};
  for(unsigned seed=0;seed<72;seed++) {
    for(unsigned copy=0;copy<2;copy++) {
      np_app *current=copy?b:a;configure(current,seed);
      put(current,"update_counter",0,seed%2?1:67);
      for(int sel=0;sel<2;sel++) {
        put(current,"clock",sel,raw_clocks[(seed+sel)%6]);
        put(current,"alarm",sel,raw_clocks[(seed/6+sel)%6]);
      }
      put(current,"interval_timer",0,raw_intervals[seed%6]);
      put(current,"it_terminal_count",0,raw_intervals[(seed/6)%6]);
      nut_reg_t *cpu=get_chip_data(sim_get_next_chip(current->sim,NULL));
      cpu->pf_addr=seed%2?PFADDR_PHINEAS:0;
      sim_event(current->sim,clock_chip(current),event_periph_select,0,0,NULL);
    }
    if(seed==1) {
      CHECK(np_state_save(a,"timer-raw.xml"));CHECK(np_state_restore(b,"timer-raw.xml"));
      sim_event(b->sim,clock_chip(b),event_periph_select,0,0,NULL);
      equal(a,b);remove("timer-raw.xml");
    }
    unsigned count=seed%3==0?67:(seed%3==1?134:6700201);
    phineas_advance_cycles(a->sim,count);
    for(unsigned i=0;i<count;i++)sim_event(b->sim,clock_chip(b),event_cycle,0,0,NULL);
    equal(a,b);
  }
  /* Full revolutions, equal-position alarm, and multiple interval periods. */
  put(a,"status",0,0x7c0);put(a,"clock",0,0x123);put(a,"alarm",0,0x123);
  put(a,"clock",1,0x456);put(a,"alarm",1,0x456);put(a,"interval_timer",0,2);
  put(a,"it_terminal_count",0,3);put(a,"update_counter",0,67);
  phineas_advance_cycles(a->sim,6700000000000000ULL);
  CHECK(get(a,"clock",0)==0x123&&get(a,"clock",1)==0x456);
  CHECK((get(a,"status",0)&31)==31);CHECK(get(a,"interval_timer",0)==0);
  put(a,"status",0,0);put(a,"update_counter",0,67);
  phineas_advance_cycles(a->sim,UINT64_MAX);
  CHECK(get(a,"update_counter",0)==67-UINT64_MAX%67);
  /* ROM-configured stopwatch remains OFF through a long frame; CPU bounded. */
  np_close(a);a=np_open(argv[1]);CHECK(a);sim_advance(a->sim,200000);key(a,44);
  xeq(a,"STOPSW");text(a,"0");xeq(a,"SETSW");xeq(a,"RUNSW");key(a,1);
  CHECK(!get_chip(a,sim_get_next_chip(a->sim,NULL),"awake",0));
  for(unsigned i=0;i<5;i++) {
    double ratio=(double[]){1,.5,2,.1,16}[i];CHECK(np_set_speed(a,ratio));
    uint64_t before=decimal(get(a,"clock",1)),cy=sim_get_cycle_count(a->sim);
    np_tick(a,1.52);
    uint64_t delta=decimal(get(a,"clock",1))-before;
    /* The clock keeps real time at any speed. */
    CHECK(fabs(delta-152.0)<=1);CHECK(sim_get_cycle_count(a->sim)-cy<=10720);
    CHECK(!get_chip(a,sim_get_next_chip(a->sim,NULL),"awake",0));
  }
  CHECK(np_set_speed(a,1));sim_stop(a->sim);uint64_t before=get(a,"clock",1),phase=get(a,"update_counter",0);
  np_tick(a,1.52);CHECK(get(a,"clock",1)==before&&get(a,"update_counter",0)==phase&&!sim_running(a->sim));
  sim_start(a->sim);sim_set_io_pause_flag(a->sim,true);np_tick(a,1.52);CHECK(get(a,"clock",1)==before);sim_set_io_pause_flag(a->sim,false);
  np_tick(a,NAN);np_tick(a,INFINITY);np_tick(a,-1);np_tick(a,1e300);CHECK(get(a,"clock",1)==before);
  addr_t pc=get_chip(a,sim_get_next_chip(a->sim,NULL),"pc",0);
  sim_set_breakpoint(a->sim,pc);np_tick(a,1.52);CHECK(!sim_running(a->sim));
  CHECK(get(a,"clock",1)==before);np_tick(a,10);CHECK(get(a,"clock",1)==before);
  sim_clear_breakpoint(a->sim,pc);
  CHECK(np_set_speed(a,0));sim_stop(a->sim);np_tick(a,99);CHECK(get(a,"clock",1)==before&&!sim_running(a->sim));
  /* Maximum retains its one 256-cycle sleeping probe, then yields because
     the CPU instruction counter did not move. The clock is given the real
     time that passed, not the probe's cycles. */
  sim_start(a->sim);uint64_t cy=sim_get_cycle_count(a->sim);
  uint64_t old_cs=decimal(get(a,"clock",1));
  np_tick(a,1000);uint64_t advanced=sim_get_cycle_count(a->sim)-cy;
  CHECK(advanced==0);CHECK(llabs((long long)(decimal(get(a,"clock",1))-old_cs)-100000)<=1);
  CHECK(np_set_speed(a,1));sim_start(a->sim);
  CHECK(np_state_save(a,"timer-catchup.xml"));CHECK(np_state_restore(b,"timer-catchup.xml"));
  equal(a,b);np_tick(a,1.527);np_tick(b,1.527);equal(a,b);remove("timer-catchup.xml");
  /* Actual Time ROM message alarm crossed entirely inside one omitted span. */
  np_close(a);a=np_open(argv[1]);CHECK(a);sim_advance(a->sim,200000);key(a,44);
  text(a,"9");xeq(a,"SETIME");alpha(a,"ALARM");text(a,"0");key(a,41);key(a,41);text(a,"9.01");xeq(a,"XYZALM");xeq(a,"CLA");key(a,1);
  CHECK(!get_chip(a,sim_get_next_chip(a->sim,NULL),"awake",0));
  CHECK(np_state_save(a,"timer-catchup.xml"));CHECK(np_state_restore(b,"timer-catchup.xml"));
  for(unsigned copy=0;copy<2;copy++) {
    np_app *current=copy?b:a;uint64_t cycles=sim_get_cycle_count(current->sim);
    np_tick(current,70);CHECK(sim_get_cycle_count(current->sim)-cycles<=671);
    bool seen=strstr(np_display_text(current),"ALARM")!=NULL;
    for(int i=0;i<200&&!seen;i++){np_tick(current,.02);seen=strstr(np_display_text(current),"ALARM")!=NULL;}
    CHECK(seen);CHECK(sim_running(current->sim));
  }
  remove("timer-catchup.xml");
  np_close(a);np_close(b);puts("timer bulk differential, wrap, phase, OFF stopwatch, pause, speed, snapshot and due ROM alarm PASS");return 0;
}
