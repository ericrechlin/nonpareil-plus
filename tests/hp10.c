/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_woodstock.h"
#include "helios.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif
#define CHECK(x) do {if(!(x)){fprintf(stderr,"HP10:%d: %s\n",__LINE__,#x);return 1;}}while(0)
static void reserve(char *path) {
#ifdef _WIN32
 char folder[MAX_PATH];GetTempPathA(sizeof folder,folder);GetTempFileNameA(folder,"nph",0,path);
#else
 const char *folder=getenv("TMPDIR");
 if(!folder||!*folder)folder=".";
 int length=snprintf(path,4096,"%s/np-hp10-state-XXXXXX",folder);
 if(length<0||length>=4096)abort();
 int fd=mkstemp(path);if(fd<0)abort();close(fd);
#endif
}
static bool corrupt_position(xmlNode *node){
 for(;node;node=node->next){
  xmlChar *name=xmlGetProp(node,BAD_CAST "name");
  bool found=name&&!xmlStrcmp(name,BAD_CAST "hp10_position");xmlFree(name);
  if(found){xmlSetProp(node,BAD_CAST "data",BAD_CAST "15");return true;}
  if(corrupt_position(node->children))return true;
 }return false;
}
static void press(np_app *a,int key){
 sim_key(a->sim,key,true);sim_advance(a->sim,3000);
 sim_key(a->sim,key,false);sim_advance(a->sim,100000);
}
static void host_key(np_app *a,int key){
 np_key(a,key,true);sim_advance(a->sim,3000);
 np_key(a,key,false);sim_advance(a->sim,100000);
}
static uint64_t readreg(np_app *a,char *name){
 chip_t *c=sim_get_next_chip(a->sim,NULL);uint64_t v=UINT64_MAX;
 int n=sim_find_register(a->sim,c,name);if(n>=0)sim_read_register(a->sim,c,n,0,&v);return v;
}
static bool writereg(np_app *a,char *name,unsigned index,uint64_t value){
 chip_t *c=sim_get_next_chip(a->sim,NULL);int n=sim_find_register(a->sim,c,name);
 return n>=0&&sim_write_register(a->sim,c,n,index,&value);
}
static void paper(np_app *a){
 for(unsigned row=0;row<a->paper_lines;row++){
  printf("PAPER|");
  for(unsigned col=0;col<20;col++){
   const uint8_t *g=a->paper+row*NP_PAPER_WIDTH+col*7+1;char ch='?';
   for(int c=32;c<127;c++)if(!memcmp(g,helios_chargen[c],5)){ch=c;break;}
   putchar(ch);
  }puts("|");
 }
}
static void show(np_app *a,const char *tag){printf("%-8s a=%014llx b=%014llx p=%llu\n",tag,(unsigned long long)readreg(a,"a"),(unsigned long long)readreg(a,"b"),(unsigned long long)readreg(a,"p"));}
int main(int argc,char **argv){
 if(argc!=2)return 2;
 np_app *a=np_open(argv[1]);CHECK(a);sim_advance(a->sim,100000);show(a,"boot");
 press(a,31);show(a,"7");press(a,54);show(a,"7+");press(a,42);show(a,"7+5");press(a,54);show(a,"7+5=");
 CHECK(readreg(a,"a")==0xfffffffff12b00ULL);
 /* Independently boot and verify2+3+=5; no test-written ROM in these flows. */
 sim_reset(a->sim);sim_advance(a->sim,100000);
 press(a,52);press(a,54);press(a,53);press(a,54);
 CHECK(readreg(a,"a")==0xffffffffff5b00ULL);
 /* Firmware-controlled ALL prints numeric entries and operations. */
 sim_set_switch(a->sim,2,1);np_paper_clear(a);sim_reset(a->sim);sim_advance(a->sim,100000);
 press(a,52);press(a,54);press(a,53);press(a,54);press(a,34);paper(a);
 CHECK(a->paper_lines==4);CHECK(readreg(a,"a")==0xffffffffff5b00ULL);
 const char *expected[]={"             2.00 + ","             3.00 + ","             5.00 T ","                    "};
 for(int row=0;row<4;row++)for(int col=0;col<20;col++)
  CHECK(!memcmp(a->paper+row*NP_PAPER_WIDTH+col*7+1,helios_chargen[(unsigned char)expected[row][col]],5));
 /* PRT retains calculation and paper but deliberately blanks the display. */
 sim_set_switch(a->sim,2,2);np_paper_clear(a);sim_reset(a->sim);sim_advance(a->sim,100000);
 press(a,52);press(a,54);press(a,53);press(a,54);CHECK(a->paper_lines>0);
 for(int i=0;i<15;i++)CHECK(!a->display[i]);
 sim_set_switch(a->sim,2,0);
 /* Reference GUI disables execution on OFF and resets volatile RAM on ON. */
 uint64_t marker=0x123456789abcdULL,got=0;
 CHECK(sim_write_ram(a->sim,2,&marker));CHECK(sim_set_switch(a->sim,1,0));
 uint64_t off_cycles=sim_get_cycle_count(a->sim),off_pc=readreg(a,"pc");
 sim_advance(a->sim,100000);CHECK(sim_get_cycle_count(a->sim)==off_cycles&&readreg(a,"pc")==off_pc);
 for(int i=0;i<15;i++)CHECK(!a->display[i]);
 char off_state[4096];reserve(off_state);CHECK(np_state_save(a,off_state));
 np_app *off=np_open(argv[1]);CHECK(off);CHECK(np_state_restore(off,off_state));remove(off_state);
 uint8_t position=9;CHECK(sim_get_switch(off->sim,1,&position)&&position==0);
 uint64_t restored_cycles=sim_get_cycle_count(off->sim);sim_advance(off->sim,100000);
 CHECK(sim_get_cycle_count(off->sim)==restored_cycles);for(int i=0;i<15;i++)CHECK(!off->display[i]);
 sim_reset(off->sim);sim_advance(off->sim,1000);CHECK(sim_get_switch(off->sim,1,&position)&&position==0);
 for(int i=0;i<15;i++)CHECK(!off->display[i]);
 CHECK(sim_set_switch(off->sim,1,1));CHECK(sim_read_ram(off->sim,2,&got)&&got==0);
 CHECK(sim_get_switch(off->sim,1,&position)&&position==1);sim_advance(off->sim,100000);
 CHECK(readreg(off,"a")==0xffffffffff0b00ULL);np_close(off);
 CHECK(sim_set_switch(a->sim,1,1));CHECK(sim_read_ram(a->sim,2,&got)&&got==0);
 sim_advance(a->sim,100000);CHECK(readreg(a,"a")==0xffffffffff0b00ULL);
 host_key(a,'2');host_key(a,13);host_key(a,'3');host_key(a,'+');
 CHECK(readreg(a,"a")==0xffffffffff5b00ULL);
 act_reg_t *cpu=get_chip_data(sim_get_next_chip(a->sim,NULL));
 /* Isolated instruction-level checks use original dispatch functions. */
 cpu->s[3]=true;cpu->key_flag=false;cpu->key_buf=-1;cpu->op_fcn[01320](a->sim,01320);CHECK(cpu->s[3]);
 cpu->s[3]=false;cpu->key_flag=true;cpu->key_buf=1;cpu->op_fcn[01320](a->sim,01320);CHECK(cpu->s[3]);
 cpu->s[5]=true;cpu->op_fcn[00110](a->sim,00110);CHECK(!cpu->s[5]);
 cpu->s[15]=false;cpu->s[5]=false;cpu->key_flag=true;
 /* ROM0000 is a jump; no explicit status write, so neither external line injects. */
 cpu->pc=0;cpu->inst_state=inst_normal;sim_single_inst(a->sim);CHECK(!cpu->s[5]&&!cpu->s[15]);
 CHECK(writereg(a,"hp10_position",0,20));CHECK(!writereg(a,"hp10_position",0,21));CHECK(!writereg(a,"hp10_position",0,UINT64_MAX));CHECK(readreg(a,"hp10_position")==20);
 CHECK(writereg(a,"hp10_buffer",0,63));CHECK(!writereg(a,"hp10_buffer",0,64));
 /* Partial print line + P sentinel + pending PIK key survive a fresh restore. */
 cpu->key_flag=true;cpu->key_buf=0020;cpu->p=14;
 CHECK(writereg(a,"hp10_position",0,19));CHECK(writereg(a,"hp10_buffer",19,23));
 char snapshot[4096];reserve(snapshot);CHECK(np_state_save(a,snapshot));
 np_app *b=np_open(argv[1]);CHECK(b);CHECK(np_state_restore(b,snapshot));
 act_reg_t *restored=get_chip_data(sim_get_next_chip(b->sim,NULL));
 CHECK(restored->p==14&&restored->key_flag&&restored->key_buf==0020);
 CHECK(restored->hp10_position==19&&restored->hp10_buffer[19]==23);
 np_paper_clear(a);np_paper_clear(b);
 cpu->op_fcn[01220](a->sim,01220);restored->op_fcn[01220](b->sim,01220);
 CHECK(a->paper_lines==1&&b->paper_lines==1&&!memcmp(a->paper,b->paper,NP_PAPER_WIDTH));
 restored->op_fcn[00620](b->sim,00620);CHECK(restored->p==13);
 restored->ram_addr=255;restored->op_fcn[01770](b->sim,01770);
 CHECK(restored->c[2]==1&&restored->c[1]==0&&restored->key_buf==-1);
 xmlDoc *doc=xmlReadFile(snapshot,NULL,XML_PARSE_NONET);CHECK(doc);
 CHECK(corrupt_position(xmlDocGetRootElement(doc)));CHECK(xmlSaveFile(snapshot,doc)>0);xmlFreeDoc(doc);
 sim_t *old=b->sim;uint64_t before=readreg(b,"a");CHECK(!np_state_restore(b,snapshot));
 CHECK(b->sim==old&&readreg(b,"a")==before);remove(snapshot);np_close(b);
 np_close(a);puts("HP10 arithmetic/status/bounds PASS");return 0;
}
