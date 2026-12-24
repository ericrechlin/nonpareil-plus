/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A long app closure is forwarded through np_tick's constant-time Phineas
   catch-up, never cycle-by-cycle emulation, and the Time ROM handles the
   past-due alarm itself. Runs the real 41CX ROM. */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
static chip_t *clock_chip(np_app *a) { return sim_find_chip(a->sim,"Phineas clock",0); }
static uint64_t get(np_app *a,const char *n,int i) {
  uint64_t v=0;int r=sim_find_register(a->sim,clock_chip(a),(char *)n);
  CHECK(r>=0&&sim_read_register(a->sim,clock_chip(a),r,i,&v));return v;
}
static uint64_t decimal(uint64_t n){uint64_t v=0,m=1;while(n){v+=(n&15)*m;m*=10;n>>=4;}return v;}
static void key(np_app *a,int k) {sim_key(a->sim,k,true);sim_advance(a->sim,1000);sim_key(a->sim,k,false);sim_advance(a->sim,5000);}
static void text(np_app *a,const char *s) {for(;*s;s++){np_key(a,*s,true);sim_advance(a->sim,1000);np_key(a,*s,false);sim_advance(a->sim,5000);}}
static void alpha(np_app *a,const char *s){key(a,4);text(a,s);key(a,4);}
static void xeq(np_app *a,const char *s){key(a,32);alpha(a,s);sim_advance(a->sim,10000);}
static double now_s(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9;}
static bool awake(np_app *a){uint64_t v=0;chip_t *cpu=sim_get_next_chip(a->sim,NULL);int r=sim_find_register(a->sim,cpu,"awake");CHECK(r>=0&&sim_read_register(a->sim,cpu,r,0,&v));return v!=0;}
int main(int argc,char **argv) {
  if(argc!=2)return 2;
  const double day=86400;
  for(int with_alarm=0;with_alarm<2;with_alarm++) {
    np_app *a=np_open(argv[1]);CHECK(a&&clock_chip(a));CHECK(np_set_speed(a,1));
    sim_advance(a->sim,200000);key(a,44);
    text(a,"9");xeq(a,"SETIME");
    if(with_alarm){
      /* Message alarm at 9:01 today (Y=0, Z=0 no repeat): long past due after 30 days. */
      alpha(a,"ALARM");text(a,"0");key(a,41);key(a,41);text(a,"9.01");xeq(a,"XYZALM");xeq(a,"CLA");
    }
    key(a,1);CHECK(!awake(a));
    uint64_t before=decimal(get(a,"clock",0)),cycles=sim_get_cycle_count(a->sim);
    double start=now_s();
    np_tick(a,30*day);
    double took=now_s()-start;
    uint64_t after=decimal(get(a,"clock",0));
    printf("alarm=%d 30-day forward took %.6f s, clock %llu -> %llu, cpu cycles %llu\n",with_alarm,took,
      (unsigned long long)before,(unsigned long long)after,(unsigned long long)(sim_get_cycle_count(a->sim)-cycles));
    CHECK(took<1.0);
    /* np_tick runs at most one 0.1 s CPU slice; the rest is O(1) catch-up. */
    CHECK(sim_get_cycle_count(a->sim)-cycles<=671);
    if(!with_alarm){
      CHECK(after-before>=(uint64_t)(30*day*100)-1&&after-before<=(uint64_t)(30*day*100)+1);
      CHECK(!awake(a));
    } else {
      /* The overdue alarm woke the calculator; the ROM shows the message. */
      bool seen=strstr(np_display_text(a),"ALARM")!=NULL;
      for(int i=0;i<300&&!seen;i++){np_tick(a,.02);seen=strstr(np_display_text(a),"ALARM")!=NULL;}
      printf("past-due alarm display: [%s]\n",np_display_text(a));
      CHECK(seen);
    }
    np_close(a);
  }
  puts("30-day closure: O(1) catch-up under 1 s, exact clock, ROM past-due alarm PASS");
  return 0;
}
