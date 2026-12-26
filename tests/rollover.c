/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "app.h"
#include "state_io.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include <assert.h>
#include <string.h>
#include <unistd.h>
static nut_reg_t *cpu(np_app *a){return get_chip_data(sim_get_next_chip(a->sim,NULL));}
static void raw(np_app*a,int k,bool down){sim_event(a->sim,sim_get_next_chip(a->sim,NULL),event_key,k,down,NULL);}
static void clr(np_app*a){cpu(a)->op_fcn[0x3c8](a->sim,0x3c8);}
static bool test(np_app*a){cpu(a)->op_fcn[0x3cc](a->sim,0x3cc);return cpu(a)->carry;}
static void key(np_app*a,int k){np_key(a,k,true);sim_advance(a->sim,1000);np_key(a,k,false);sim_advance(a->sim,20000);}
static void touch_down(np_app *a, int user) {
  for (unsigned i = 0; i < KML_MAX_BUTTON; i++) {
    kml_button_t *b = a->kml->button[i];
    if (b && b->user_keycode == user) {
      np_pointer_id(a, 3, b->offset.x + b->size.width / 2, b->offset.y + b->size.height / 2, true);
      return;
    }
  }
  assert(false);
}
static void touch_hold(np_app *a, int user, int ms) {
  touch_down(a, user);
  for (int t = 0; t < 500; t += 50) np_tick(a, .05);
  bool latched = np_pointer_hold(a, 3);
  for (int t = 500; t < ms; t += 50) np_tick(a, .05);
  fprintf(stderr, "key %d at %d ms [%s] latched=%d", user, ms, np_display_text(a), latched);
  bool cancelled = strstr(np_display_text(a), "NULL") != NULL;
  np_pointer_id(a, 3, 0, 0, false);
  for (int t = 0; t < 500; t += 50) np_tick(a, .05);
  fprintf(stderr, " released [%s]\n", np_display_text(a));
  assert(!latched && !np_latched_count(a) && np_inputs_idle(a));
  assert(cancelled == (ms == 3000));
}
int main(int argc,char**argv){
 assert(argc==2||argc==3);np_app*a=np_open(argv[1]);assert(a&&np_has_rollover(a));
 sim_stop(a->sim);nut_reg_t*r=cpu(a);r->awake=true;r->kb_state=KB_IDLE;
 if(argc==3) {
   r->key_down=false;r->key_buf=0;r->min_clrkey=0;
   const int ops[][2]={{'D',0x10},{'D',0x30},{'U',0x10},{'C',0},{'C',0},{'T',0},{'C',0},{'T',0},{'T',0},{'U',0x30},{'C',0},{'C',0},{'C',0},{'T',0},
    {'D',0x10},{'D',0x30},{'D',0x31},{'U',0x10},{'C',0},{'C',0},{'C',0},{'T',0},{'U',0x31},{'C',0},{'T',0},{'T',0}};
   for(unsigned i=0;i<sizeof ops/sizeof ops[0];i++) {
     switch(ops[i][0]){case 'D':raw(a,ops[i][1],true);break;case 'U':raw(a,ops[i][1],false);break;case 'C':clr(a);break;case 'T':test(a);break;}
     printf("TRACE %u %d %d %u\n",i,r->key_down,r->key_buf,r->min_clrkey);
   }
   np_close(a);return 0;
 }

 /* Expected V41 R9O transitions: SetKeyDown/Up, CLRKEY, ?KEY. */
 raw(a,0x10,true);raw(a,0x30,true);assert(r->key_buf==0x10);
 raw(a,0x10,false);clr(a);clr(a);assert(test(a)&&r->key_buf==0x10);
 clr(a);assert(!test(a)&&!r->key_down);assert(test(a)&&r->key_buf==0x30);
 raw(a,0x30,false);clr(a);clr(a);clr(a);assert(!test(a)&&r->kb_state==KB_IDLE);
 raw(a,0x10,true);raw(a,0x30,true);raw(a,0x30,false);clr(a);clr(a);clr(a);
 assert(test(a)&&r->key_buf==0x10);raw(a,0x10,false);clr(a);assert(!test(a));
 /* Same-column contention retains the old latch until only one remains. */
 raw(a,0x10,true);raw(a,0x30,true);raw(a,0x31,true);raw(a,0x10,false);
 clr(a);clr(a);clr(a);assert(test(a)&&r->key_buf==0x10);
 raw(a,0x31,false);clr(a);assert(!test(a));assert(test(a)&&r->key_buf==0x30);
 np_release(a);clr(a);clr(a);clr(a);assert(!test(a));
 r->awake=false;r->display_enable=false;
 raw(a,0x10,true);assert(!r->awake&&r->kb_state==KB_IDLE);raw(a,0x10,false);
 /* When off, a startup key may still be latched before pressing ON. */
 touch_down(a,44);assert(np_pointer_hold(a,3));
 np_pointer_id(a,3,0,0,false);assert(np_latched_count(a)==1);
 np_release(a);
 raw(a,0x18,true);assert(r->awake&&r->key_buf==0x18);
 np_release(a);clr(a);clr(a);clr(a);assert(!test(a));
 uint64_t cycles=sim_get_cycle_count(a->sim);
 np_key_identity(a,100,'2',true);unsigned hw=r->key_buf;
 np_key_identity(a,101,'2',true);np_key_identity(a,100,0,false);
 assert(r->held_keys[hw]&&a->held_input_count==1);
 np_key_identity(a,999,0,false);assert(r->held_keys[hw]);
 np_key_identity(a,101,0,false);assert(!r->held_keys[hw]);
 /* Two touches plus keyboard aliases have independent owners. */
 np_key_identity(a,100,'2',true);
 int user=a->held_input[0].key;kml_button_t *button=NULL;
 for(unsigned i=0;i<KML_MAX_BUTTON;i++)if(a->kml->button[i]&&a->kml->button[i]->user_keycode==user)button=a->kml->button[i];
 assert(button);int x=button->offset.x+button->size.width/2,y=button->offset.y+button->size.height/2;
 np_pointer_id(a,3,x,y,true);np_pointer_id(a,5,x,y,true);
 np_pointer_id(a,3,0,0,false);np_key_identity(a,100,0,false);
 assert(r->held_keys[hw]&&a->held_input_count==1);
 np_release(a);assert(!a->held_input_count&&!r->held_keys[hw]);
 assert(sim_get_cycle_count(a->sim)==cycles);
 np_close(a);
 /* Actual stock firmware receives overlapping keys, with explicit test
    time progression only; input APIs never inject CPU cycles on Coconut. */
 a=np_open(argv[1]);assert(a);sim_advance(a->sim,100000);
 bool lit=false;for(int i=0;i<15;i++)if(a->display[i])lit=true;
 if(!lit){sim_key(a->sim,1,true);sim_advance(a->sim,20000);sim_key(a->sim,1,false);sim_advance(a->sim,100000);}
 key(a,8);key(a,8);key(a,'0');
 np_key(a,'2',true);sim_advance(a->sim,1000);
 np_key(a,'3',true);sim_advance(a->sim,1000);
 np_key(a,'2',false);sim_advance(a->sim,2000);
 np_key(a,'3',false);sim_advance(a->sim,20000);
 key(a,13);
 fprintf(stderr,"overlap display: %s\n",np_display_text(a));
 assert(strstr(np_display_text(a),"23.00"));
 key(a,'2');key(a,'+');fprintf(stderr,"sum: %s\n",np_display_text(a));assert(strstr(np_display_text(a),"25.00"));
 np_key(a,'4',true);assert(a->held_input_count);
 assert(np_state_save(a,"rollover-test.nst"));assert(!a->held_input_count);
 sim_stop(a->sim);
 assert(np_state_restore(a,"rollover-test.nst"));assert(!a->held_input_count&&!sim_running(a->sim));
 sim_start(a->sim);
 for(int i=0;i<256;i++)assert(!cpu(a)->held_keys[i]);
 cpu(a)->held_keys[0x55]=true;
 np_release(a);assert(!cpu(a)->held_keys[0x55]);
 cpu(a)->kb_state=KB_WAIT_CYC;
 sim_event(a->sim,NULL,event_restore_completed,0,0,NULL);
 assert(cpu(a)->kb_state==KB_RELEASED);
 sim_advance(a->sim,100000);key(a,8);key(a,'5');key(a,13);
 assert(strstr(np_display_text(a),"5.00"));
 /* Release 1/x before NULL to execute, or after NULL to cancel. */
 touch_hold(a,12,600);assert(strstr(np_display_text(a),"0.20"));
 touch_hold(a,12,3000);assert(strstr(np_display_text(a),"0.20"));
 touch_hold(a,35,3000);assert(strstr(np_display_text(a),"0.20")); /* SST */
 key(a,'7');assert(strstr(np_display_text(a),"7"));
 touch_down(a,1);assert(np_pointer_hold(a,3)); /* ON still latches for chords. */
 np_pointer_id(a,3,0,0,false);assert(np_latched_count(a)==1);
 np_release(a);
 unlink("rollover-test.nst");np_close(a);puts("HP41 rollover scanner, source ownership, firmware and restore PASS");return 0;
}
