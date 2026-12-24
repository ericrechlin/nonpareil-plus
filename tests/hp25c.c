/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "calcdef.h"
#include "state_io.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_woodstock.h"
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL %d: %s (%s)\n",__LINE__,#x,np_display_text(a));np_close(a);return 1;}}while(0)
static void key(np_app *a,int k){sim_key(a->sim,k,true);sim_advance(a->sim,1000);sim_key(a->sim,k,false);sim_advance(a->sim,30000);}
static void host(np_app *a,int k){np_key(a,k,true);sim_advance(a->sim,1000);np_key(a,k,false);sim_advance(a->sim,30000);}
static bool rejects_volatile_definition(const char *ncd)
{
 const char *path = "25c-without-cmos-test.ncd";
 const char *attribute = " arch_variant=\"8\"";
 FILE *src = fopen(ncd, "rb");
 if (!src) return false;
 FILE *out = fopen(path, "wb");
 if (!out) { fclose(src); return false; }
 char line[4096];
 bool changed = false;
 while (fgets(line, sizeof line, src)) {
  char *flag = strstr(line, attribute);
  if (flag) {
   memmove(flag, flag + strlen(attribute), strlen(flag + strlen(attribute)) + 1);
   changed = true;
  }
  fputs(line, out);
 }
 bool copied = changed && !ferror(src) && !ferror(out);
 fclose(src);
 if (fclose(out)) copied = false;
 sim_t *probe = copied ? sim_init((char *)path, NULL, NULL) : NULL;
 bool rejected = copied && !probe && strstr(calcdef_last_error(), "CMOS RAM flag");
 if (probe) sim_quit(probe);
 remove(path);
 return rejected;
}
int main(int argc,char **argv){
 if(argc!=2)return 2;
 np_app *a=np_open(argv[1]); if(!a)return 1;
 bool continuous=!strcmp(a->kml->model,"25c");
 if(continuous) CHECK(rejects_volatile_definition(a->ncd));
 sim_advance(a->sim,100000);
 // Real key entry: save 7 in R0, record digit 9 in program memory, then 2+3.
 host(a,'7');key(a,23);host(a,'0');
 sim_set_switch(a->sim,1,0);sim_advance(a->sim,10000);host(a,'9');
 sim_set_switch(a->sim,1,1);sim_advance(a->sim,10000);
 host(a,'2');host(a,13);host(a,'3');host(a,'+');
 CHECK(strchr(np_display_text(a),'5'));
 uint64_t before[16],v;
 for(int i=0;i<16;i++)CHECK(sim_read_ram(a->sim,i,&before[i]));
 CHECK(before[0]);CHECK(before[8]);
 bool program=false;for(int i=9;i<16;i++)program|=before[i]!=0;CHECK(program);
 CHECK(sim_set_switch(a->sim,0,0));
 act_reg_t *cpu=get_chip_data(sim_get_next_chip(a->sim,NULL));
 unsigned pc=cpu->pc;sim_advance(a->sim,100000);CHECK(cpu->pc==pc);
 for(int i=0;i<15;i++)CHECK(!a->display[i]);
 sim_reset(a->sim); sim_advance(a->sim,10000); CHECK(cpu->pc==0);
 for(int i=0;i<15;i++)CHECK(!a->display[i]);
 CHECK(np_state_save(a,"25c-off.nst"));
 CHECK(np_state_restore(a,"25c-off.nst"));
 uint8_t position=255; CHECK(sim_get_switch(a->sim,0,&position) && position==0);
 for(int i=0;i<15;i++)CHECK(!a->display[i]);
 cpu=get_chip_data(sim_get_next_chip(a->sim,NULL));pc=cpu->pc;
 sim_advance(a->sim,100000);CHECK(cpu->pc==pc);
 CHECK(sim_set_switch(a->sim,0,1));
 CHECK(sim_get_switch(a->sim,0,&position) && position==1);
 CHECK(cpu->pc==0);
 for(int i=0;i<WSIZE;i++)CHECK(cpu->y[i]==0 && cpu->z[i]==0 && cpu->t[i]==0);
 sim_advance(a->sim,100000);
 CHECK(strchr(np_display_text(a),'0'));CHECK(!strchr(np_display_text(a),'5'));
 for(int i=0;i<16;i++){CHECK(sim_read_ram(a->sim,i,&v));CHECK(v==(continuous?before[i]:0));}
 // Power-up restarts at program step 00, then R/S executes recorded 9.
 if(continuous){key(a,74);sim_advance(a->sim,100000);CHECK(strchr(np_display_text(a),'9'));}
 // User f REG must still clear the eight data registers (ordinary writes).
 key(a,14);key(a,33);
 for(int i=0;i<8;i++){CHECK(sim_read_ram(a->sim,i,&v));CHECK(v==0);}
 if(continuous){CHECK(sim_read_ram(a->sim,8,&v));CHECK(v==before[8]);}
 // Power-on starts with carry clear: ROM 0000 is "if n/c go to pwo". Switch
 // OFF just after an instruction that set carry; every power-on must still run
 // pwo (normal FIX 2 display) and keep (25C) or clear (25) memory.
 for(int n=0;n<4;n++){
  host(a,'7');key(a,23);host(a,'0');sim_advance(a->sim,100000);
  CHECK(sim_read_ram(a->sim,0,&v)&&v);
  int guard=0;
  for(int skip=0;skip<=n;skip++){
   while(cpu->carry&&guard<200000){sim_advance(a->sim,1);guard++;}
   while(!cpu->carry&&guard<200000){sim_advance(a->sim,1);guard++;}
  }
  CHECK(cpu->carry);
  CHECK(sim_set_switch(a->sim,0,0));sim_advance(a->sim,10000);
  CHECK(sim_set_switch(a->sim,0,1));sim_advance(a->sim,300000);
  CHECK(!strcmp(np_display_text(a)," 0.00        "));
  CHECK(sim_read_ram(a->sim,0,&v));CHECK(continuous?v!=0:v==0);
 }
 remove("25c-off.nst");np_close(a);return 0;
}
