/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "skin_switch.h"
#include "trace.h"
#include "breakpoint.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif
#define CHECK(x) do { if(!(x)){fprintf(stderr,"skin switch line %d: %s (%s)\n",__LINE__,#x,error);return 1;} } while(0)
static void reserve(char *path) {
#ifdef _WIN32
 char folder[MAX_PATH];GetTempPathA(sizeof folder,folder);GetTempFileNameA(folder,"npt",0,path);
#else
 strcpy(path,"/tmp/np-skin-switch-XXXXXX");int fd=mkstemp(path);if(fd<0)abort();close(fd);
#endif
}
static uint64_t reg(np_app *a,const char *name) {
 chip_t *c=sim_get_next_chip(a->sim,NULL);uint64_t v=UINT64_MAX;
 int r=sim_find_register(a->sim,c,(char *)name);
 if(r>=0)sim_read_register(a->sim,c,r,0,&v);return v;
}
int main(int argc,char **argv) {
 if(argc!=5)return 2; /* stock, same-model variant, different model, module */
 char path[4096],error[512]="";
 np_app *a=np_open(argv[1]);CHECK(a);
 CHECK(np_module_load(a,argv[4]));
 sim_advance(a->sim,100000);
 uint64_t value=0x123456789abcdULL;CHECK(sim_write_ram(a->sim,0x100,&value));
 uint64_t pc=reg(a,"pc"),c=reg(a,"c");
 CHECK(np_set_speed(a,2.0));
 reserve(path);CHECK(np_trace_start(a,path,false,0,1024*1024));
 CHECK(np_breakpoint_set(a,"1#1234"));
 sim_t *sim=a->sim;struct np_trace *trace=a->trace;
 plugin_module_t *module=plugin_module_get_by_port(a->sim,1);CHECK(module);
 CHECK(a->paper);
 a->paper_lines=1;a->paper[5]=0x1f;uint8_t *paper=a->paper;
 for(int running=0;running<2;running++) {
  if(running)sim_start(a->sim);else sim_stop(a->sim);
  CHECK(np_select_skin(a,argv[running?1:2],error,sizeof error));
  CHECK(a->sim==sim&&a->trace==trace);
  char bp[64];CHECK(sim_breakpoint_count(a->sim)==1);
  CHECK(np_breakpoint_format(a,0,bp,sizeof bp)&&strstr(bp,"1234"));
  CHECK(sim_running(a->sim)==(bool)running);
  CHECK(reg(a,"pc")==pc&&reg(a,"c")==c);
  uint64_t actual=0;CHECK(sim_read_ram(a->sim,0x100,&actual)&&actual==value);
  CHECK(plugin_module_get_by_port(a->sim,1)==module);
  CHECK(a->speed_ratio==2.0);
  CHECK(a->paper==paper&&a->paper_lines==1&&a->paper[5]==0x1f);
  CHECK(np_render(a));
 }
 kml_t *skin=a->kml;uint32_t *pixels=a->pixels;
 CHECK(!np_select_skin(a,argv[3],error,sizeof error));
 CHECK(reg(a,"pc")==pc&&reg(a,"c")==c&&sim_running(a->sim));
 CHECK(!np_select_skin(a,"/nonexistent/skin.kml",error,sizeof error));
 CHECK(a->kml==skin&&a->pixels==pixels&&a->sim==sim&&a->trace==trace);
 a->pressed=1;CHECK(!np_select_skin(a,argv[2],error,sizeof error));
 CHECK(a->pressed==1&&reg(a,"pc")==pc);a->pressed=NP_NO_KEY;
 char malformed[4096];reserve(malformed);
 FILE *bad=fopen(malformed,"w");CHECK(bad);fputs("switch 999999\nend\n",bad);fclose(bad);
 CHECK(!np_select_skin(a,malformed,error,sizeof error));remove(malformed);
 CHECK(a->kml==skin&&a->pixels==pixels&&a->sim==sim&&a->trace==trace);
 /* Unsupported parsed behavior is rejected before candidate publication. */
 const char *unsupported[]={"scancode \"q\" press 1 end",
                            "button 7 ondown map 0 1 end end",
                            "button 9 onup map 0 1 end end"};
 const char *diagnostics[]={"Unsupported KML command 'press' in scancode 113.",
                            "Unsupported KML hook 'ondown' in button 7.",
                            "Unsupported KML hook 'onup' in button 9."};
 for(unsigned i=0;i<sizeof unsupported/sizeof *unsupported;i++) {
  reserve(malformed);bad=fopen(malformed,"w");CHECK(bad);
  fprintf(bad,"global model \"41cv\" end\n%s\n",unsupported[i]);CHECK(!fclose(bad));
  CHECK(!np_select_skin(a,malformed,error,sizeof error));remove(malformed);
  CHECK(!strcmp(error,diagnostics[i]));
  CHECK(a->kml==skin && a->pixels==pixels && a->sim==sim && a->trace==trace);
  CHECK(reg(a,"pc")==pc && reg(a,"c")==c && sim_running(sim));
  uint64_t unchanged=0;CHECK(sim_read_ram(sim,0x100,&unchanged) && unchanged==value);
  CHECK(plugin_module_get_by_port(sim,1)==module && sim_breakpoint_count(sim)==1);
  CHECK(a->paper==paper && a->paper_lines==1 && a->paper[5]==0x1f);
  CHECK(a->speed_ratio==2.0 && a->pressed==NP_NO_KEY);
 }
 CHECK(!np_select_skin(NULL,argv[2],NULL,0));
 CHECK(!np_select_skin(NULL,argv[2],NULL,17));
 CHECK(!np_select_skin(a,"/nonexistent/skin.kml",NULL,17));
 unsigned char guard[5]={0xa1,0xb2,0xc3,0xd4,0xe5};
 CHECK(!np_select_skin(NULL,argv[2],(char *)guard+1,0));
 CHECK(guard[0]==0xa1&&guard[1]==0xb2&&guard[2]==0xc3);
 CHECK(!np_select_skin(NULL,argv[2],(char *)guard+1,1));
 CHECK(guard[0]==0xa1&&guard[1]==0&&guard[2]==0xc3);
 CHECK(!np_select_skin(NULL,argv[2],(char *)guard+1,3));
 CHECK(guard[0]==0xa1&&guard[1]=='O'&&guard[2]=='p'&&guard[3]==0&&guard[4]==0xe5);
 CHECK(np_select_skin(a,argv[2],NULL,17));
 CHECK(a->sim==sim&&a->trace==trace&&a->paper==paper&&sim_breakpoint_count(sim)==1);
 np_close(a);remove(path);puts("skin transaction PASS");return 0;
}
