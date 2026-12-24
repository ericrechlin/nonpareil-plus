/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Opt-in actual V41 coexistence serialization harness. */
#include "app.h"
#include "mod1_file.h"
#include "hepax.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned failures;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"HEPAX/RAMBOX line %d: %s\n",__LINE__,#x);failures++;return false;}}while(0)
static plugin_module_t *module(np_app *a,unsigned hardware){
 for(plugin_module_t *m=sim_get_next_module(a->sim,NULL);m;m=sim_get_next_module(a->sim,m))if(plugin_module_get_hardware(m)==hardware)return m;
 return NULL;
}
static bool fixture(const char *path,unsigned hardware,unsigned count,unsigned page,unsigned bank){
 FILE *f=fopen(path,"wb");CHECK(f);mod1_file_header_t h={0};memcpy(h.FileFormat,"MOD1",5);strcpy(h.Title,"HEPAX RAMBOX regression");h.Hardware=hardware;h.NumPages=count;
 CHECK(fwrite(&h,1,sizeof h,f)==sizeof h);
 for(unsigned i=0;i<count;i++){
  mod1_file_page_t p={0};p.Page=page;p.Bank=bank;p.Image[0]=i+1;
  if(hardware==HARDWARE_WWRAMBOX){p.Page=8+i%8;p.Bank=1+i/8;p.BankGroup=1;p.RAM=i%8!=0;}
  if(hardware==HARDWARE_HEPAX){p.PageGroup=1;p.Page=i<5?page:i==5?(page==POSITION_EVEN?POSITION_ODD:POSITION_UPPER):POSITION_ORDERED;p.Bank=i<4?i+1:1;p.BankGroup=i<4?1:0;p.RAM=i>=4;}
  CHECK(fwrite(&p,1,sizeof p,f)==sizeof p);
 }
 CHECK(!fclose(f));return true;
}
static bool reg_write(np_app *a,const char *name,uint64_t value){chip_t *c=sim_get_next_chip(a->sim,NULL);int r=sim_find_register(a->sim,c,(char*)name);return r>=0&&sim_write_register(a->sim,c,r,0,&value);}
static unsigned home(np_app *a){chip_t *c=sim_find_chip(a->sim,"HEPAX",0);uint64_t value=99;if(c){int r=sim_find_register(a->sim,c,"rom_page");if(r>=0)sim_read_register(a->sim,c,r,0,&value);}return (unsigned)value;}
static bool execute(np_app *a,unsigned page,rom_word_t opcode){
 rom_word_t previous;CHECK(sim_read_rom(a->sim,0,0x100,&previous));CHECK(sim_write_rom(a->sim,0,0x100,&opcode));
 CHECK(reg_write(a,"c",page));CHECK(reg_write(a,"pc",0x100));CHECK(reg_write(a,"awake",1));CHECK(reg_write(a,"inst_state",inst_normal));sim_single_inst(a->sim);
 CHECK(sim_write_rom(a->sim,0,0x100,&previous));return true;
}
static bool move(np_app *a,unsigned page){return execute(a,page,0x030);}
static unsigned page_count(np_app *a,plugin_module_t *m){unsigned n=0;while(n<255&&sim_module_page_info(a->sim,m,n,NULL,NULL,NULL,NULL))n++;return n;}
static bool seed(np_app *a,plugin_module_t *m,unsigned prefix){
 for(unsigned i=0;i<page_count(a,m);i++){bool ram;CHECK(sim_module_page_info(a->sim,m,i,NULL,NULL,&ram,NULL));if(ram){rom_word_t v=prefix+i;CHECK(sim_module_page_write(a->sim,m,i,0x321,&v));}}return true;
}
static bool markers(np_app *a,plugin_module_t *m,unsigned prefix){
 CHECK(m);for(unsigned i=0;i<page_count(a,m);i++){bool ram;CHECK(sim_module_page_info(a->sim,m,i,NULL,NULL,&ram,NULL));if(ram){rom_word_t v=0;CHECK(sim_module_page_read(a->sim,m,i,0x321,&v));CHECK(v==prefix+i);}}return true;
}

static bool export_case(np_app *a,const char *lod,const char *rp,const char *hp) {
 CHECK(np_module_load(a,rp));
 bool foreign9=true;
 if(foreign9){CHECK(fixture("interop-foreign9.mod",HARDWARE_NONE,1,9,1));CHECK(np_module_load(a,"interop-foreign9.mod"));}
 CHECK(np_module_load(a,hp));
 plugin_module_t *r=module(a,HARDWARE_WWRAMBOX),*h=module(a,HARDWARE_HEPAX);CHECK(r&&h);
 CHECK(seed(a,r,0x100));CHECK(seed(a,h,0x200));
 CHECK(move(a,7));CHECK(home(a)==7);
 FILE *f=fopen("expected.txt","w");CHECK(f);
 fprintf(f,"%u %u\n",(unsigned)hepax_home_page(a->sim),foreign9);
 for(unsigned k=0;k<2;k++) {
  plugin_module_t *m=k?h:r;unsigned count=page_count(a,m);fprintf(f,"%u\n",count);
  for(unsigned i=0;i<count;i++) {unsigned bank,page;bool ram;CHECK(sim_module_page_info(a->sim,m,i,&bank,&page,&ram,NULL));fprintf(f,"%u %u %u\n",bank,page,ram);}
 }
 CHECK(!fclose(f));
 CHECK(reg_write(a,"awake",0));CHECK(reg_write(a,"pc",0));CHECK(reg_write(a,"inst_state",inst_normal));
 chip_t *lcd=sim_find_chip(a->sim,"Coconut LCD",0);CHECK(lcd);uint64_t on=1;
 CHECK(sim_write_register(a->sim,lcd,sim_find_register(a->sim,lcd,"enable"),0,&on));
 sim_stop(a->sim);CHECK(np_hp41_export_lod(a,lod));return true;
}
static bool verify_case(np_app *a,const char *lod,unsigned expected_rom){
 CHECK(np_hp41_import_lod(a,lod));fprintf(stderr,"Imported ROM=%X expected=%X home=%X\n",home(a),expected_rom,hepax_home_page(a->sim));CHECK(home(a)==expected_rom);
 FILE *f=fopen("expected.txt","r");CHECK(f);unsigned expected_home,foreign9;CHECK(fscanf(f,"%u %u",&expected_home,&foreign9)==2);
 CHECK(hepax_home_page(a->sim)==(int)expected_home);
 for(unsigned k=0;k<2;k++) {
  plugin_module_t *m=module(a,k?HARDWARE_HEPAX:HARDWARE_WWRAMBOX);CHECK(m);unsigned count;CHECK(fscanf(f,"%u",&count)==1);CHECK(page_count(a,m)==count);
  CHECK(markers(a,m,k?0x200:0x100));
  for(unsigned i=0;i<count;i++) {
   unsigned eb,ep,er,bank,page;bool ram;CHECK(fscanf(f,"%u %u %u",&eb,&ep,&er)==3);
   CHECK(sim_module_page_info(a->sim,m,i,&bank,&page,&ram,NULL));CHECK(bank==eb&&ram==(bool)er);
   CHECK(page==((k&&!ram)?expected_rom:ep));
  }
 }
 CHECK(!fclose(f));plugin_module_t *owner=NULL;rom_word_t v=0;
 if(foreign9){CHECK(sim_get_page_info(a->sim,0,9,&owner,NULL,NULL));CHECK(owner&&plugin_module_get_hardware(owner)==HARDWARE_NONE);
 CHECK(sim_read_rom(a->sim,0,0x9000,&v));CHECK(v==1);}
 printf("Verified ROM page %X, physical home %X, all owned RAM addresses/markers; foreign9=%u\n",expected_rom,expected_home,foreign9);
 return true;
}
int main(int argc,char **argv){
 if(argc!=5&&argc!=6)return 2;
 np_app *a=np_open(argv[1]);if(!a)return 1;sim_stop(a->sim);bool ok=false;
 if(argc==6&&!strcmp(argv[2],"export"))ok=export_case(a,argv[3],argv[4],argv[5]);
 else if(argc==5&&!strcmp(argv[2],"verify"))ok=verify_case(a,argv[3],(unsigned)strtoul(argv[4],NULL,16));
 np_close(a);printf("HEPAX/RAMBOX interop %s: %s (%u failures)\n",argv[2],ok?"PASS":"FAIL",failures);return ok?0:1;
}
