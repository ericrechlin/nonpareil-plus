/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Opt-in actual V41 serialization harness; no application-ROM conformance claim. */
#include "app.h"
#include "mod1_file.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned failures;
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"RAMBOX line %d: %s\n",__LINE__,#x);failures++;return false;} } while(0)
static bool put(np_app *a,const char *name,unsigned index,uint64_t value){
 chip_t *cpu=sim_get_next_chip(a->sim,NULL);int r=sim_find_register(a->sim,cpu,(char *)name);
 return r>=0&&sim_write_register(a->sim,cpu,r,index,&value);
}
static uint64_t get(np_app *a,const char *name,unsigned index){
 uint64_t value=UINT64_MAX;chip_t *cpu=sim_get_next_chip(a->sim,NULL);int r=sim_find_register(a->sim,cpu,(char *)name);
 if(r>=0)sim_read_register(a->sim,cpu,r,index,&value);return value;
}
static plugin_module_t *rambox(np_app *a){
 for(plugin_module_t *m=sim_get_next_module(a->sim,NULL);m;m=sim_get_next_module(a->sim,m))
  if(plugin_module_get_hardware(m)==HARDWARE_WWRAMBOX)return m;
 return NULL;
}
static bool instruction(np_app *a,rom_word_t opcode,unsigned banks){
 rom_word_t original[2]={0};
 for(unsigned b=0;b<banks;b++){
  CHECK(sim_read_rom(a->sim,b,0x8000,&original[b]));
  CHECK(sim_write_rom(a->sim,b,0x8000,&opcode));
 }
 CHECK(put(a,"pc",0,0x8000));CHECK(put(a,"awake",0,1));CHECK(put(a,"inst_state",0,inst_normal));
 sim_single_inst(a->sim);
 for(unsigned b=0;b<banks;b++)CHECK(sim_write_rom(a->sim,b,0x8000,&original[b]));
 return true;
}
static bool fixture(const char *name,unsigned count,unsigned hardware,unsigned position){
 FILE *f=fopen(name,"wb");CHECK(f);mod1_file_header_t h={0};memcpy(h.FileFormat,"MOD1",5);
 strcpy(h.Title,"RAMBOX regression fixture");h.Hardware=hardware;h.NumPages=count;
 if(hardware==HARDWARE_WWRAMBOX)h.HeaderCustom[0]=position;
 CHECK(fwrite(&h,1,sizeof h,f)==sizeof h);
 for(unsigned i=0;i<count;i++){
  mod1_file_page_t p={0};p.Page=hardware==HARDWARE_WWRAMBOX?8+i%8:position;
  p.Bank=1+i/8;p.BankGroup=hardware==HARDWARE_WWRAMBOX?1:0;
  p.RAM=hardware==HARDWARE_WWRAMBOX&&i%8!=0;p.Image[0]=i+1;
  if(hardware==HARDWARE_HEPAX){p.Page=POSITION_EVEN;p.PageGroup=1;p.Bank=i+1;p.BankGroup=1;}
  CHECK(fwrite(&p,1,sizeof p,f)==sizeof p);
 }
 CHECK(!fclose(f));return true;
}

static bool verify(np_app *a, unsigned banks, const char *original) {
 plugin_module_t *m=rambox(a);CHECK(m);
 CHECK(plugin_module_get_rambox_bank(m)==3);
 if(original) {
  FILE *f=fopen(original,"rb");CHECK(f);mod1_file_header_t header;
  CHECK(mod1_read_file_header(f,&header));CHECK(!fclose(f));
  CHECK(header.Hardware==HARDWARE_WWRAMBOX&&header.NumPages==banks*8);
  CHECK(!strncmp(plugin_module_get_name(m),header.Title,sizeof header.Title));
  printf("Reference fixture metadata: %s, hardware %u, %u source pages\n",plugin_module_get_name(m),header.Hardware,header.NumPages);
 }
 for(unsigned i=0;i<banks*8;i++) {
  unsigned bank,page;bool ram;rom_word_t word;
  CHECK(sim_module_page_info(a->sim,m,i,&bank,&page,&ram,NULL));
  CHECK(bank==i/8&&page==8+i%8&&ram==(i%8!=0));
  if(ram){CHECK(sim_module_page_read(a->sim,m,i,0x234,&word));CHECK(word==0x100+i);}
 }
 CHECK(!sim_module_page_info(a->sim,m,banks*8,NULL,NULL,NULL,NULL));
 for(unsigned page=8;page<=9;page++) {
  plugin_module_t *owner=NULL;rom_word_t word;
  CHECK(sim_get_page_info(a->sim,0,page,&owner,NULL,NULL));CHECK(owner&&owner!=m);
  CHECK(sim_read_rom(a->sim,0,page*4096,&word));CHECK(word==1);
 }
 /* V41 reapplies HeaderCustom's parity latch on load, not an arbitrary
    previous active-bank snapshot. Overlaid pages keep their own selection. */
 for(unsigned page=10;page<16;page++)CHECK(get(a,"active_bank",page)==(banks==2?1:0));
 return true;
}
static bool export_fixture(np_app *a,unsigned banks,const char *path,const char *module) {
 const char *name=module?module:"interop-rambox.mod";
 if(!module)CHECK(fixture(name,banks*8,HARDWARE_WWRAMBOX,0));
 CHECK(np_module_load(a,name));plugin_module_t *m=rambox(a);CHECK(m);
 for(unsigned i=0;i<banks*8;i++) {
  unsigned bank,page;bool ram;rom_word_t word=0x100+i;
  CHECK(sim_module_page_info(a->sim,m,i,&bank,&page,&ram,NULL));
  CHECK(bank==i/8&&page==8+i%8&&ram==(i%8!=0));
  if(ram)CHECK(sim_module_page_write(a->sim,m,i,0x234,&word));
 }
 CHECK(instruction(a,0x100,banks));CHECK(instruction(a,0x180,banks));
 CHECK(instruction(a,0x140,banks));CHECK(plugin_module_get_rambox_bank(m)==3);
 CHECK(fixture("interop-overlay8.mod",1,HARDWARE_NONE,8));
 CHECK(fixture("interop-overlay9.mod",1,HARDWARE_NONE,9));
 CHECK(np_module_load(a,"interop-overlay8.mod"));CHECK(np_module_load(a,"interop-overlay9.mod"));
 CHECK(put(a,"pc",0,0));CHECK(put(a,"awake",0,0));
 CHECK(put(a,"inst_state",0,inst_normal));sim_stop(a->sim);
 CHECK(np_hp41_export_lod(a,path));return true;
}
int main(int argc,char **argv) {
 if(argc<5||argc>6)return 2;
 unsigned banks=!strcmp(argv[3],"I")?1:!strcmp(argv[3],"II")?2:0;
 if(!banks)return 2;
 np_app *a=np_open(argv[1]);if(!a)return 1;sim_stop(a->sim);
 bool ok=false;
 if(!strcmp(argv[2],"export"))ok=export_fixture(a,banks,argv[4],argc==6?argv[5]:NULL);
 else if(!strcmp(argv[2],"verify"))ok=np_hp41_import_lod(a,argv[4])&&verify(a,banks,argc==6?argv[5]:NULL);
 np_close(a);printf("RAMBOX %s %s: %s (%u failures)\n",argv[3],argv[2],ok?"PASS":"FAIL",failures);
 return ok?0:1;
}
