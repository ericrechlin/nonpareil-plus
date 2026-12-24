/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "platform.h"
#include "arch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL %s line%d: %s\n",argv[1],__LINE__,#x);goto cleanup;}}while(0)
static void press(np_app *a,int key){np_key(a,key,true);sim_advance(a->sim,1000);np_key(a,key,false);sim_advance(a->sim,20000);}
static uint64_t registers(np_app *a) {
  uint64_t h=0xcbf29ce484222325ULL;
  for(chip_t *c=sim_get_next_chip(a->sim,NULL);c;c=sim_get_next_chip(a->sim,c))
    for(int r=0;r<sim_get_reg_count(a->sim,c);r++) {
      const reg_info_t *info=sim_get_register_info(a->sim,c,r);
      for(int i=0;i<info->array_element_count;i++) {
        uint64_t value=0;if(!sim_read_register(a->sim,c,r,i,&value))abort();
        h=(h^value)*0x100000001b3ULL;
      }
    }
  return h;
}
int main(int argc,char **argv) {
  if(argc!=2)return 2;
  int result=1;
  np_app *a=np_open(argv[1]), *b=NULL;CHECK(a);
  int platform=calcdef_get_platform(sim_get_calcdef(a->sim));
  int arch=calcdef_get_arch(sim_get_calcdef(a->sim));
  sim_advance(a->sim,100000);
  bool lit=false;for(int i=0;i<15;i++)lit|=a->display[i]!=0;
  if(platform==PLATFORM_VOYAGER || (platform==PLATFORM_COCONUT&&!lit)) {
    sim_key(a->sim,platform==PLATFORM_VOYAGER?41:1,true);sim_advance(a->sim,20000);
    sim_key(a->sim,platform==PLATFORM_VOYAGER?41:1,false);sim_advance(a->sim,100000);press(a,8);
  }
  if(platform==PLATFORM_COCONUT)press(a,8);
  press(a,'0');press(a,'2');press(a,(platform==PLATFORM_KISS||platform==PLATFORM_CRICKET)?'+':13);
  press(a,'3');press(a,platform==PLATFORM_CRICKET?'=':'+');
  sim_stop(a->sim);
  CHECK(strchr(np_display_text(a),'5'));
  segment_bitmap_t visible[15];memcpy(visible,a->display,sizeof visible);
  char text[64];snprintf(text,sizeof text,"%s",np_display_text(a));
  CHECK(np_state_save(a,"paused-display.nst"));
  uint64_t before=registers(a);
  b=np_open(argv[1]);CHECK(b);sim_stop(b->sim);
  CHECK(np_state_restore(b,"paused-display.nst"));
  fprintf(stderr,"%s paused display before=[%s] after=[%s]\n",a->kml->model,text,np_display_text(b));
  CHECK(!sim_running(b->sim));if(platform!=PLATFORM_CRICKET)CHECK(sim_get_cycle_count(b->sim)==0);
  CHECK(!memcmp(visible,b->display,sizeof visible));CHECK(!strcmp(text,np_display_text(b)));
  uint64_t restored_cycles=sim_get_cycle_count(b->sim);
  sim_event(b->sim,NULL,event_restore_completed,0,0,NULL);
  CHECK(sim_get_cycle_count(b->sim)==restored_cycles);CHECK(!sim_running(b->sim));
  CHECK(!memcmp(visible,b->display,sizeof visible));
  /* The affected LED architectures must preserve every serialized chip word. */
  if(arch==ARCH_CLASSIC||arch==ARCH_WOODSTOCK)CHECK(before==registers(b));
  /* Replacing a stale lit frontend frame must work too, while still paused. */
  memset(b->display,0xff,sizeof b->display);
  CHECK(np_state_restore(b,"paused-display.nst"));CHECK(!sim_running(b->sim));
  CHECK(!memcmp(visible,b->display,sizeof visible));if(platform!=PLATFORM_CRICKET)CHECK(sim_get_cycle_count(b->sim)==0);
  if(arch==ARCH_CLASSIC||arch==ARCH_WOODSTOCK)CHECK(before==registers(b));
  np_render(b);
  if(arch==ARCH_CLASSIC||arch==ARCH_WOODSTOCK) {
    chip_t *cpu=sim_get_next_chip(a->sim,NULL);uint64_t off=0;
    int reg=sim_find_register(a->sim,cpu,"display_enable");CHECK(reg>=0);
    CHECK(sim_write_register(a->sim,cpu,reg,0,&off));
    CHECK(np_state_save(a,"paused-display.nst"));before=registers(a);
    CHECK(np_state_restore(b,"paused-display.nst"));
    CHECK(!sim_running(b->sim)&&sim_get_cycle_count(b->sim)==0);
    for(int i=0;i<15;i++)CHECK(!b->display[i]);
    CHECK(before==registers(b));
  }
  puts("paused fresh/existing/repeated and dark restore display, preserved registers PASS");result=0;
 cleanup:
  np_close(a);np_close(b);remove("paused-display.nst");return result;
}
