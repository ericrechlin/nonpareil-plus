/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "state_io.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_woodstock.h"
#include "pick.h"
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static uint64_t reg(np_app *a,const char *name){uint64_t v=0;int r=sim_find_register(a->sim,a->printer_chip,name);CHECK(r>=0&&sim_read_register(a->sim,a->printer_chip,r,0,&v));return v;}
static xmlNode *pick_node(xmlNode *n){for(;n;n=n->next){if(n->type==XML_ELEMENT_NODE&&!xmlStrcmp(n->name,BAD_CAST "chip")){xmlChar *v=xmlGetProp(n,BAD_CAST "name");bool found=v&&!xmlStrcmp(v,BAD_CAST "PICK");xmlFree(v);if(found)return n;}xmlNode *r=pick_node(n->children);if(r)return r;}return NULL;}
static void variant(const char *name,const char *value,bool legacy){
 xmlDoc *d=xmlReadFile("pick-mid.nst",NULL,XML_PARSE_NONET);CHECK(d);
 xmlNode *p=pick_node(xmlDocGetRootElement(d));CHECK(p);
 if(legacy){for(xmlNode *n=p->children,*next;n;n=next){next=n->next;xmlUnlinkNode(n);xmlFreeNode(n);}}
 else {bool found=false;for(xmlNode *box=p->children;box;box=box->next)for(xmlNode *n=box->children;n;n=n->next){xmlChar *v=xmlGetProp(n,BAD_CAST "name");if(v&&!xmlStrcmp(v,BAD_CAST name)){xmlSetProp(n,BAD_CAST "data",BAD_CAST value);found=true;}xmlFree(v);}CHECK(found);}
 CHECK(xmlSaveFormatFileEnc("pick-variant.nst",d,"UTF-8",1)>0);xmlFreeDoc(d);
}
int main(int argc,char **argv){
 if(argc!=2)return 2;
 np_app *a=np_open(argv[1]);CHECK(a&&a->printer_chip);sim_advance(a->sim,100000);
 bool sting=!strcmp(a->kml->model,"19c");unsigned columns=sting?21:20;
 sim_set_switch(a->sim,sting?2:1,0);np_paper_clear(a);
 act_reg_t *cpu=get_chip_data(sim_get_next_chip(a->sim,NULL));
 // Advance the empty ring to its last slot, then queue across wraparound.
 for(int i=0;i<6;i++){sim_event(a->sim,a->printer_chip,event_key,0x54,1,NULL);cpu->ram_rd_fcn[RAMADDR_PICK](a->sim);}
 binary_to_reg(UINT64_C(0xfffffffffffff5),cpu->c,WSIZE);
 cpu->op_fcn[01720](a->sim,01720);
 for(int i=0;i<20;i++)sim_event(a->sim,a->printer_chip,event_cycle,0,0,NULL);
 // Queue actual matrix keycodes without letting the ACT consume them yet.
 sim_key(a->sim,sting?53:-53,true);sim_key(a->sim,sting?53:-53,false);
 sim_key(a->sim,sting?54:-54,true);sim_key(a->sim,sting?54:-54,false);
 CHECK(reg(a,"key_head")==6&&reg(a,"key_tail")==1);
 CHECK(reg(a,"key_count")==2);CHECK(reg(a,"print_left")==columns-1);CHECK(reg(a,"home_timer")==80);
 np_paper_clear(a);CHECK(reg(a,"home_timer")==80); // clear paper is not controller reset.
 CHECK(np_state_save(a,"pick-mid.nst"));
 np_app *b=np_open(argv[1]);CHECK(b&&np_state_restore(b,"pick-mid.nst"));
 CHECK(reg(b,"key_count")==2&&reg(b,"home_timer")==80&&reg(b,"print_left")==columns-1);
 sim_advance(a->sim,100000);sim_advance(b->sim,100000);
 CHECK(a->paper_lines==1&&a->paper_lines==b->paper_lines);
 CHECK(!memcmp(a->paper,b->paper,NP_PAPER_WIDTH*a->paper_lines));
 CHECK(!memcmp(a->display,b->display,sizeof a->display));

 for(int r=0;;r++){const reg_info_t *info=sim_get_register_info(a->sim,a->printer_chip,r);if(!info)break;for(int i=0;i<info->array_element_count;i++){uint64_t x,y;CHECK(sim_read_register(a->sim,a->printer_chip,r,i,&x));CHECK(sim_read_register(b->sim,b->printer_chip,r,i,&y));CHECK(x==y);}}
 sim_t *original=b->sim;
 const char *names[]={"key_count","key_head","key_tail","print_left","print_buffer","cr_timer","home_timer","keycode"};
 const char *values[]={"8","7","6","16","40","800","1000","100"};
 for(unsigned i=0;i<sizeof names/sizeof names[0];i++){variant(names[i],values[i],false);CHECK(!np_state_restore(b,"pick-variant.nst"));CHECK(b->sim==original);CHECK(reg(b,"key_count")==0);}
 variant(NULL,NULL,true);CHECK(np_state_restore(b,"pick-variant.nst"));CHECK(reg(b,"key_count")==0&&reg(b,"home_timer")==0&&reg(b,"print_left")==columns);
 sim_reset(a->sim);CHECK(reg(a,"key_count")==0&&reg(a,"home_timer")==0&&reg(a,"print_left")==columns);
 np_close(a);np_close(b);remove("pick-mid.nst");remove("pick-variant.nst");return 0;
}
