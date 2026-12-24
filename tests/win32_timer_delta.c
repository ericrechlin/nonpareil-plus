/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Host test of the Win32 WM_TIMER pacing (native/win32_tick.h): replays the
   handler's GetTickCount64 baseline through np_tick on the real 41CX ROM.
   Covers normal 16 ms dispatches, a long gap while minimized or suspended,
   a clock behind the baseline, and Pause. No Windows API is used. */
#include "app.h"
#include "win32_tick.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
static chip_t *clock_chip(np_app *a) { return sim_find_chip(a->sim,"Phineas clock",0); }
static uint64_t clock_a(np_app *a) {
  uint64_t v=0,d=0,m=1;int r=sim_find_register(a->sim,clock_chip(a),"clock");
  CHECK(r>=0&&sim_read_register(a->sim,clock_chip(a),r,0,&v));
  while(v){d+=(v&15)*m;m*=10;v>>=4;}return d;
}
static void key(np_app *a,int k) {sim_key(a->sim,k,true);sim_advance(a->sim,1000);sim_key(a->sim,k,false);sim_advance(a->sim,5000);}
static void text(np_app *a,const char *s) {for(;*s;s++){np_key(a,*s,true);sim_advance(a->sim,1000);np_key(a,*s,false);sim_advance(a->sim,5000);}}
static void xeq(np_app *a,const char *s){key(a,32);key(a,4);text(a,s);key(a,4);sim_advance(a->sim,10000);}
/* One WM_TIMER dispatch, as in win32.c: np_tick(delta); last_tick=now. */
static uint64_t last_tick;
static void dispatch(np_app *a,uint64_t now){np_tick(a,np_win32_timer_seconds(now,last_tick));last_tick=now;}
int main(int argc,char **argv) {
  if(argc!=2)return 2;
  CHECK(np_win32_timer_seconds(1016,1000)==0.016);
  CHECK(np_win32_timer_seconds(1000,1016)==0);
  CHECK(np_win32_timer_seconds(38000,1000)==37.0);
  CHECK(np_win32_timer_seconds(UINT64_MAX,UINT64_MAX-5)==0.005);
  np_app *a=np_open(argv[1]);CHECK(a&&clock_chip(a));CHECK(np_set_speed(a,1));
  sim_advance(a->sim,200000);key(a,44);text(a,"9");xeq(a,"SETIME");key(a,1);
  uint64_t now=5000000;last_tick=now;   /* WM_CREATE baseline */
  uint64_t c0=clock_a(a);
  for(int i=0;i<125;i++)dispatch(a,now+=16);          /* 2 s visible */
  uint64_t c1=clock_a(a);CHECK(llabs((long long)(c1-c0)-200)<=1);
  /* Minimized: WM_TIMER is still posted but coalesced; then no dispatch at all
     for 10 minutes (host sleep). The next dispatch forwards the whole gap. */
  for(int i=0;i<10;i++)dispatch(a,now+=1000);
  dispatch(a,now+=600000);
  uint64_t c2=clock_a(a);
  printf("minimized/suspended gap: expected %d hundredths, got %llu\n",61000,(unsigned long long)(c2-c1));
  CHECK(llabs((long long)(c2-c1)-61000)<=1);
  /* A tick count behind the baseline forwards nothing and re-baselines. */
  dispatch(a,now-5000);now-=5000;CHECK(clock_a(a)==c2);
  dispatch(a,now+=16);CHECK(clock_a(a)-c2<=2);
  uint64_t c3=clock_a(a);
  /* Pause: the simulator stops; deltas delivered while paused do not advance
     the clock, and resume does not apply the paused interval. */
  sim_stop(a->sim);
  for(int i=0;i<30;i++)dispatch(a,now+=1000);
  dispatch(a,now+=300000);
  CHECK(clock_a(a)==c3);
  sim_start(a->sim);
  dispatch(a,now+=16);
  CHECK(clock_a(a)-c3<=2);
  np_close(a);
  puts("Win32 WM_TIMER delta: visible, minimized/suspended gap, backwards tick count and pause PASS");
  return 0;
}
