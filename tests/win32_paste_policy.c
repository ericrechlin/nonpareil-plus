/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "win32_paste.h"
#include "breakpoint.h"
#include <assert.h>
#include <stdlib.h>
static void key(np_app *a,int code) {sim_key(a->sim,code,true);sim_advance(a->sim,4000);sim_key(a->sim,code,false);sim_advance(a->sim,20000);}
/* A paste that was stopped has typed its first digit. ENTER on the HP-41: a number still open would be ended with ALPHA. */
static void finish(np_app *a) {if(calcdef_get_platform(sim_get_calcdef(a->sim))==PLATFORM_COCONUT)key(a,41);}
static uint64_t registers(np_app *a) {
 uint64_t h=0xcbf29ce484222325ULL;
 for(chip_t *c=sim_get_next_chip(a->sim,NULL);c;c=sim_get_next_chip(a->sim,c))for(int r=0;r<sim_get_reg_count(a->sim,c);r++) {
  const reg_info_t *info=sim_get_register_info(a->sim,c,r);for(int i=0;i<info->array_element_count;i++){uint64_t v=0;assert(sim_read_register(a->sim,c,r,i,&v));h=(h^v)*0x100000001b3ULL;}
 }
 return h;
}
/* Mode checks happen at a settled gap boundary: with the pacing a
   sleeping CPU settles on the first tick without CPU progress, so tick
   (without advancing the CPU) until the replay stops, within a bound. */
static int tick_until_stopped(np_win_paste *p,np_app *a,uint64_t generation,uint64_t now) {
 int result=NP_WP_ACTIVE;
 for(int i=0;i<64&&result==NP_WP_ACTIVE;i++)result=np_wp_tick(p,a,generation,now+=16);
 return result;
}
static void run(np_win_paste *p,np_app *a,uint64_t generation,uint64_t *now) {
 for(unsigned i=0;p->active&&i<20000;i++){*now+=16;np_tick(a,.016);int result=np_wp_tick(p,a,generation,*now);if(result==NP_WP_CANCELLED)fprintf(stderr,"cancel: %s next%zu down%d gap%d cycles%llu stamp%llu\n",p->reason,p->next,p->down,p->gap,(unsigned long long)sim_get_cycle_count(a->sim),(unsigned long long)p->phase_cycles);assert(result!=NP_WP_CANCELLED);}
 assert(!p->active&&!p->down);
}
int main(int argc,char **argv) {
 assert(argc==2);np_app *a=np_open(argv[1]);assert(a);sim_advance(a->sim,1000000);
 if(calcdef_get_platform(sim_get_calcdef(a->sim))==PLATFORM_VOYAGER)key(a,41);
 if(calcdef_get_platform(sim_get_calcdef(a->sim))==PLATFORM_COCONUT)key(a,44);
 np_key(a,'0',true);sim_advance(a->sim,4000);np_key(a,'0',false);sim_advance(a->sim,20000);
 np_win_paste paste={0};char error[256],value[128];uint64_t now=0;
 uint64_t before=registers(a),cycles=sim_get_cycle_count(a->sim);
 assert(!np_wp_begin(&paste,a,"123\nnot-a-number",1,now,error,sizeof error));assert(registers(a)==before&&sim_get_cycle_count(a->sim)==cycles&&!paste.active);
 sim_stop(a->sim);before=registers(a);assert(!np_wp_begin(&paste,a,"3",1,now,error,sizeof error));assert(!sim_running(a->sim)&&registers(a)==before);sim_start(a->sim);
 assert(np_wp_begin(&paste,a,"2\n3",1,now,error,sizeof error));assert(paste.plan.values==2&&sim_get_cycle_count(a->sim)==cycles);
 run(&paste,a,1,&now);assert(np_display_value(a,value,sizeof value)==NP_VALUE_NUMBER);assert(strtod(value,NULL)==3);
 np_key(a,'+',true);sim_advance(a->sim,4000);np_key(a,'+',false);sim_advance(a->sim,20000);
 assert(np_display_value(a,value,sizeof value)==NP_VALUE_NUMBER);assert(strtod(value,NULL)==5);
 printf("PASS %s paced ordinary keys: newline2/3 then+ gives5; invalid input and pause refuse without mutation\n",a->kml->model);
 assert(np_wp_begin(&paste,a,"1234",7,now,error,sizeof error));assert(np_wp_tick(&paste,a,7,now)==NP_WP_ACTIVE&&paste.down);
 sim_stop(a->sim);cycles=sim_get_cycle_count(a->sim);assert(np_wp_tick(&paste,a,7,now+16)==NP_WP_CANCELLED);assert(!sim_running(a->sim)&&!paste.down&&!paste.active&&sim_get_cycle_count(a->sim)==cycles);
 sim_start(a->sim);sim_advance(a->sim,20000);
 finish(a);assert(np_wp_begin(&paste,a,"1234",8,now,error,sizeof error));assert(np_wp_tick(&paste,a,8,now)==NP_WP_ACTIVE);cycles=sim_get_cycle_count(a->sim);
 assert(np_wp_tick(&paste,a,9,now+16)==NP_WP_CANCELLED&&!paste.active&&!paste.down&&sim_get_cycle_count(a->sim)==cycles);
 sim_advance(a->sim,20000);finish(a);assert(np_wp_begin(&paste,a,"1",10,now,error,sizeof error));
 assert(np_wp_tick(&paste,a,10,now+300001)==NP_WP_CANCELLED&&!paste.active);
 finish(a);assert(np_wp_begin(&paste,a,"12",12,now,error,sizeof error));assert(np_wp_tick(&paste,a,12,now)==NP_WP_ACTIVE&&paste.down);
 chip_t *cpu=sim_get_next_chip(a->sim,NULL);int state_register=sim_find_register(a->sim,cpu,"inst_state");
 if(state_register>=0){uint64_t state=1;for(int i=0;i<16&&state;i++){assert(sim_read_register(a->sim,cpu,state_register,0,&state));if(state)sim_advance(a->sim,1);}assert(!state);}
 assert(np_breakpoint_set(a,"")&&sim_breakpoint_matches_current(a->sim));cycles=sim_get_cycle_count(a->sim);np_tick(a,.016);assert(!sim_running(a->sim));
 assert(np_wp_tick(&paste,a,12,now+16)==NP_WP_CANCELLED&&!paste.active&&!paste.down&&!sim_running(a->sim));assert(sim_get_cycle_count(a->sim)==cycles);
 addr_t address;int bank;bool enabled;assert(sim_breakpoint_get(a->sim,0,&address,&bank,&enabled));sim_clear_breakpoint_bank(a->sim,address,bank);sim_start(a->sim);sim_advance(a->sim,20000);
 finish(a);assert(np_wp_begin(&paste,a,"12",13,now,error,sizeof error));assert(np_wp_tick(&paste,a,13,now)==NP_WP_ACTIVE&&paste.down);
 sim_set_io_pause_flag(a->sim,true);cycles=sim_get_cycle_count(a->sim);assert(np_wp_tick(&paste,a,13,now+16)==NP_WP_CANCELLED&&!paste.down&&sim_get_cycle_count(a->sim)==cycles);
 assert(!np_wp_begin(&paste,a,"12",14,now,error,sizeof error));sim_set_io_pause_flag(a->sim,false);sim_advance(a->sim,20000);
 puts("PASS actual breakpoint, pause, I/O, generation and deadline cancellation release held keys without CPU advancement or hidden resume");
 if(calcdef_get_platform(sim_get_calcdef(a->sim))==PLATFORM_COCONUT) {
  /* Actual ROM/key mode transition, deliberately bypassing the frontend's
     earlier manual-input cancellation to exercise the replay boundary itself. */
  finish(a);
  assert(np_wp_begin(&paste,a,"12",15,now,error,sizeof error));
  assert(np_wp_tick(&paste,a,15,now)==NP_WP_ACTIVE&&paste.down);
  sim_advance(a->sim,4000);assert(np_wp_tick(&paste,a,15,now+16)==NP_WP_ACTIVE&&!paste.down);
  key(a,4);cycles=sim_get_cycle_count(a->sim);
  assert(tick_until_stopped(&paste,a,15,now+200)==NP_WP_CANCELLED&&paste.next==1&&!paste.down);
  assert(sim_get_cycle_count(a->sim)==cycles);key(a,4);
  puts("PASS actual HP41 ALPHA key transition between queued keys cancels numeric paste before next key");
  chip_t *lcd=NULL;
  for(lcd=sim_get_next_chip(a->sim,NULL);lcd;lcd=sim_get_next_chip(a->sim,lcd))
    if(sim_get_chip_info(a->sim,lcd)->type==CHIP_COCONUT_LCD)break;
  assert(lcd);int annreg=sim_find_register(a->sim,lcd,"ann"),enreg=sim_find_register(a->sim,lcd,"enable");
  for(int control=0;control<3;control++) {
    finish(a);
    assert(np_wp_begin(&paste,a,"12",16,now,error,sizeof error));
    assert(np_wp_tick(&paste,a,16,now)==NP_WP_ACTIVE&&paste.down);
    sim_advance(a->sim,4000);assert(np_wp_tick(&paste,a,16,now+16)==NP_WP_ACTIVE&&!paste.down);
    sim_advance(a->sim,20000);
    int reg=control==2?enreg:annreg;uint64_t original;
    assert(sim_read_register(a->sim,lcd,reg,0,&original));
    /* Synthetic firmware-state controls: PRGM, unplanned SHIFT, display off. */
    uint64_t injected=control==2?0:original|(control==0?2:128);
    assert(sim_write_register(a->sim,lcd,reg,0,&injected));
    cycles=sim_get_cycle_count(a->sim);
    int outcome=tick_until_stopped(&paste,a,16,now+200);
    if(outcome==NP_WP_ACTIVE)outcome=np_wp_tick(&paste,a,16,now+216);
    assert(outcome==NP_WP_CANCELLED&&paste.next==1&&!paste.down);
    assert(sim_get_cycle_count(a->sim)==cycles);
    assert(sim_write_register(a->sim,lcd,reg,0,&original));
  }
  puts("PASS synthetic HP41 PRGM, unplanned SHIFT and LCD-disabled transitions cancel before next physical key");
  key(a,4);assert(np_wp_begin(&paste,a,"ABC 12?",11,now,error,sizeof error));assert(paste.plan.alpha);run(&paste,a,11,&now);
  assert(np_display_value(a,value,sizeof value)==NP_VALUE_TEXT&&!strcmp(value,"ABC 12?"));puts("PASS HP41 paced ALPHA including shifted digits, without toggling ALPHA");
 }
 np_close(a);return 0;
}
