/* SPDX-License-Identifier: GPL-2.0-or-later */
/* RAMBOX protocol and persistence checks. ROM patches execute only isolated
   test instructions, not a claim of application-ROM functional conformance. */
#include "app.h"
#include "mod1_file.h"
#include "trace.h"
#include "debug.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif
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
static bool same_file(const char *left,const char *right){
 FILE *a=fopen(left,"rb"),*b=fopen(right,"rb");CHECK(a&&b);
 int x,y;do{x=fgetc(a);y=fgetc(b);if(x!=y){fclose(a);fclose(b);return false;}}while(x!=EOF);
 bool ok=!ferror(a)&&!ferror(b);fclose(a);fclose(b);return ok;
}
static bool contents(np_app *a,unsigned banks){
 plugin_module_t *m=rambox(a);CHECK(m);
 for(unsigned i=0;i<banks*8;i++){
  unsigned b,p;bool ram,we;rom_word_t word=0;
  CHECK(sim_module_page_info(a->sim,m,i,&b,&p,&ram,&we));CHECK(b==i/8&&p==8+i%8&&ram==(i%8!=0));
  if(ram){CHECK(sim_module_page_read(a->sim,m,i,0x234,&word));CHECK(word==(0x100+i));}
 }
 return true;
}
static bool run(const char *model,const char *module,unsigned banks){
 np_app *a=np_open(model);CHECK(a);sim_stop(a->sim);CHECK(np_module_load(a,module));
 plugin_module_t *m=rambox(a);CHECK(m);
 for(unsigned i=0;i<banks*8;i++){
  unsigned b,p;bool ram,we;CHECK(sim_module_page_info(a->sim,m,i,&b,&p,&ram,&we));
  CHECK(b==i/8&&p==8+i%8&&ram==(i%8!=0));
  if(ram){rom_word_t value=0x100+i;CHECK(sim_module_page_write(a->sim,m,i,0x234,&value));}
 }
 CHECK(!sim_module_page_info(a->sim,m,banks*8,NULL,NULL,NULL,NULL));
 rom_word_t sentinel=0x321;
 CHECK(!sim_module_page_read(a->sim,m,banks*8,0,&sentinel));CHECK(sentinel==0x321);
 CHECK(!sim_module_page_read(a->sim,m,1,4096,&sentinel));CHECK(sentinel==0x321);
 CHECK(!sim_module_page_write(a->sim,m,1,4096,&sentinel));
 CHECK(!sim_module_page_write_enable(a->sim,m,banks*8,true));
 np_app *foreign=np_open(model);CHECK(foreign);CHECK(np_module_load(foreign,module));
 CHECK(!sim_module_page_info(a->sim,rambox(foreign),0,NULL,NULL,NULL,NULL));
 CHECK(!sim_module_page_read(a->sim,rambox(foreign),1,0,&sentinel));CHECK(sentinel==0x321);
 np_close(foreign);
 CHECK(np_state_save(a,"rambox-before.xml"));
 CHECK(!np_module_load(a,module));CHECK(np_state_save(a,"rambox-after.xml"));
 CHECK(same_file("rambox-before.xml","rambox-after.xml"));
 CHECK(fixture("rambox-invalid.mod",8,HARDWARE_WWRAMBOX,4));
 CHECK(!np_module_load(a,"rambox-invalid.mod"));CHECK(np_state_save(a,"rambox-after.xml"));
 CHECK(same_file("rambox-before.xml","rambox-after.xml"));
 np_app *invalid=np_open(model);CHECK(invalid);CHECK(!np_module_load(invalid,"rambox-invalid.mod"));CHECK(!rambox(invalid));np_close(invalid);
 CHECK(instruction(a,0x100,banks));CHECK(plugin_module_get_rambox_bank(m)==0);
 CHECK(instruction(a,0x180,banks));CHECK(plugin_module_get_rambox_bank(m)==1);
 for(unsigned p=8;p<16;p++)CHECK(get(a,"active_bank",p)==(banks==2&&(p&1)?1:0));
 CHECK(instruction(a,0x140,banks));CHECK(plugin_module_get_rambox_bank(m)==3);
 for(unsigned p=8;p<16;p++)CHECK(get(a,"active_bank",p)==(banks==2?1:0));
 CHECK(instruction(a,0x060,banks));CHECK(get(a,"awake",0)==0);
 for(unsigned p=8;p<16;p++)CHECK(get(a,"active_bank",p)==(banks==2?1:0));
 sim_reset(a->sim);CHECK(plugin_module_get_rambox_bank(m)==3);
 for(unsigned p=8;p<16;p++)CHECK(get(a,"active_bank",p)==0);
 CHECK(instruction(a,0x100,banks));CHECK(plugin_module_get_rambox_bank(m)==0);
 CHECK(instruction(a,0x1c0,banks));CHECK(plugin_module_get_rambox_bank(m)==3);
 for(unsigned p=8;p<16;p++)CHECK(get(a,"active_bank",p)==0); /* ENBANK4 only latches mask. */
 CHECK(np_state_save(a,"rambox.xml"));
 np_app *snapshot=np_open(model);CHECK(snapshot);CHECK(np_state_restore(snapshot,"rambox.xml"));
 CHECK(plugin_module_get_rambox_bank(rambox(snapshot))==3);
 for(unsigned p=8;p<16;p++)CHECK(get(snapshot,"active_bank",p)==0);
 np_close(snapshot);
 CHECK(instruction(a,0x100,banks));
 /* WROM uses C[6:3] as address, C[2:0] as value; protection is CPU-visible. */
 CHECK(sim_module_page_write_enable(a->sim,m,1,false));
 CHECK(put(a,"c",0,UINT64_C(0x92342ab)));CHECK(instruction(a,0x040,banks));
 rom_word_t value=0;CHECK(sim_module_page_read(a->sim,m,1,0x234,&value));CHECK(value==0x101);
 CHECK(sim_module_page_write_enable(a->sim,m,1,true));
 CHECK(instruction(a,0x040,banks));CHECK(sim_module_page_read(a->sim,m,1,0x234,&value));CHECK(value==0x2ab);
 value=0x101;CHECK(sim_module_page_write(a->sim,m,1,0x234,&value));
 CHECK(instruction(a,0x1c0,banks));
 /* ROM modules overlay page8 OS and first available RAM page9. */
 CHECK(fixture("rambox-fixed.mod",1,HARDWARE_NONE,8));CHECK(np_module_load(a,"rambox-fixed.mod"));
 CHECK(fixture("rambox-any.mod",1,HARDWARE_NONE,POSITION_ANY));CHECK(np_module_load(a,"rambox-any.mod"));
 plugin_module_t *owner=NULL;CHECK(sim_get_page_info(a->sim,0,9,&owner,NULL,NULL));CHECK(owner&&owner!=m);
 CHECK(contents(a,banks));CHECK(!np_module_load(a,"rambox-fixed.mod"));CHECK(contents(a,banks));
 uint64_t active[16];for(unsigned p=8;p<16;p++)active[p]=get(a,"active_bank",p);
 CHECK(np_state_save(a,"rambox.xml"));
 np_app *b=np_open(model);CHECK(b);CHECK(np_state_restore(b,"rambox.xml"));CHECK(contents(b,banks));
 CHECK(plugin_module_get_rambox_bank(rambox(b))==3);
 for(unsigned p=8;p<16;p++)CHECK(get(b,"active_bank",p)==active[p]);np_close(b);
#ifdef _WIN32
 CHECK(!_mkdir("rambox-export"));
#else
 CHECK(!mkdir("rambox-export",0700));
#endif
 CHECK(np_hp41_export_lod(a,"rambox-export/rambox.lod"));
 b=np_open(model);CHECK(b);CHECK(np_hp41_import_lod(b,"rambox-export/rambox.lod"));CHECK(contents(b,banks));
 CHECK(plugin_module_get_rambox_bank(rambox(b))==3);
 for(unsigned p=10;p<16;p++)CHECK(get(b,"active_bank",p)==(banks==2?1:0));np_close(b);
 DIR *directory=opendir("rambox-export");CHECK(directory);struct dirent *entry;
 while((entry=readdir(directory))){if(!strcmp(entry->d_name,".")||!strcmp(entry->d_name,".."))continue;
  char path[512];CHECK(snprintf(path,sizeof path,"rambox-export/%s",entry->d_name)<(int)sizeof path);CHECK(!remove(path));}
 closedir(directory);CHECK(!rmdir("rambox-export"));
 CHECK(sim_remove_module(a->sim,owner));
 m=rambox(a);CHECK(m);CHECK(sim_get_page_info(a->sim,0,9,&owner,NULL,NULL));CHECK(owner==m);CHECK(contents(a,banks));
 CHECK(np_trace_start(a,"rambox-trace.txt",false,NP_TRACE_CPU,65536));
 CHECK(sim_get_page_info(a->sim,0,8,&owner,NULL,NULL));CHECK(owner&&owner!=m);
 CHECK(np_module_remove(a,plugin_module_get_port(m)));CHECK(!rambox(a));CHECK(a->trace==NULL);
 CHECK(sim_get_page_info(a->sim,0,8,&owner,NULL,NULL));CHECK(owner);CHECK(plugin_module_get_port(owner)==1);
 CHECK(np_module_remove(a,plugin_module_get_port(owner)));
 /* 0.16: a removal turns the calculator off and on again (hp41_power.h);
    it then idles in light sleep until a key wakes the CPU. */
 sim_key(a->sim,44,true);CHECK(np_debug_steps(a,1)==1);sim_key(a->sim,44,false);np_trace_stop(a);
 np_close(a);return true;
}
static bool reject_unchanged(np_app *a,const char *module){
 CHECK(np_state_save(a,"rambox-before.xml"));CHECK(!np_module_load(a,module));
 CHECK(np_state_save(a,"rambox-after.xml"));CHECK(same_file("rambox-before.xml","rambox-after.xml"));return true;
}
static bool edge_cases(const char *model){
 CHECK(fixture("rambox-hepax.mod",4,HARDWARE_HEPAX,0));
 np_app *a=np_open(model);CHECK(a);CHECK(np_module_load(a,"rambox-ii.mod"));
 CHECK(np_module_load(a,"rambox-hepax.mod"));np_close(a);
 a=np_open(model);CHECK(a);CHECK(np_module_load(a,"rambox-hepax.mod"));
 CHECK(reject_unchanged(a,"rambox-ii.mod"));np_close(a);
 a=np_open(model);CHECK(a);CHECK(fixture("rambox-occupied.mod",1,HARDWARE_NONE,9));
 CHECK(np_module_load(a,"rambox-occupied.mod"));CHECK(reject_unchanged(a,"rambox-ii.mod"));np_close(a);
 a=np_open(model);CHECK(a);CHECK(np_module_load(a,"rambox-ii.mod"));
 CHECK(instruction(a,0x180,2));CHECK(get(a,"active_bank",9)==1);
 nut_reg_t *cpu=get_chip_data(sim_get_next_chip(a->sim,NULL));int group=cpu->bank_group[9];CHECK(group!=0);
 CHECK(fixture("rambox-any.mod",1,HARDWARE_NONE,POSITION_ANY));CHECK(np_module_load(a,"rambox-any.mod"));
 plugin_module_t *overlay=NULL;CHECK(sim_get_page_info(a->sim,0,9,&overlay,NULL,NULL));CHECK(overlay!=rambox(a));
 CHECK(get(a,"active_bank",9)==1);CHECK(cpu->bank_group[9]==group);
 /* Removing an inactive bank must not clobber the currently selected group. */
 CHECK(sim_remove_module(a->sim,overlay));CHECK(get(a,"active_bank",9)==1);CHECK(cpu->bank_group[9]==group);
 CHECK(np_module_load(a,"rambox-any.mod"));CHECK(sim_get_page_info(a->sim,0,9,&overlay,NULL,NULL));
 sim_reset(a->sim);CHECK(get(a,"active_bank",9)==0);CHECK(cpu->bank_group[9]==0);
 /* Ordinary ENBANK2 must not select another module's RAMBOX bank. */
 for(unsigned pass=0;pass<2;pass++){
  if(pass)sim_set_page_bank_group(a->sim,0,9,99);
  rom_word_t original,op=0x180;CHECK(sim_read_rom(a->sim,0,0x9000,&original));CHECK(sim_write_rom(a->sim,0,0x9000,&op));
  CHECK(put(a,"pc",0,0x9000));CHECK(put(a,"awake",0,1));CHECK(put(a,"inst_state",0,inst_normal));sim_single_inst(a->sim);
  CHECK(get(a,"active_bank",9)==0);CHECK(sim_write_rom(a->sim,0,0x9000,&original));
 }
 CHECK(sim_remove_module(a->sim,overlay));CHECK(cpu->bank_group[9]==group);CHECK(get(a,"active_bank",9)==0);
 /* Removing RAMBOX while its bank1 is active falls back safely to bank0. */
 CHECK(instruction(a,0x180,2));CHECK(get(a,"active_bank",9)==1);
 CHECK(sim_remove_module(a->sim,rambox(a)));CHECK(get(a,"active_bank",9)==0);CHECK(cpu->bank_group[9]==0);
 np_close(a);return true;
}
static void press_host(np_app *a,int key){
 np_key(a,key,true);sim_advance(a->sim,1000);np_key(a,key,false);sim_advance(a->sim,20000);
}
static bool boot_arithmetic(const char *model,const char *module){
 np_app *a=np_open(model);CHECK(a);if(module)CHECK(np_module_load(a,module));
 sim_reset(a->sim);sim_start(a->sim);sim_advance(a->sim,10000000);
 chip_t *lcd=sim_find_chip(a->sim,"Coconut LCD",0);CHECK(lcd);int enable=sim_find_register(a->sim,lcd,"enable");uint64_t on=0;
 CHECK(sim_read_register(a->sim,lcd,enable,0,&on));
 if(!on){sim_key(a->sim,1,true);sim_advance(a->sim,10000);sim_key(a->sim,1,false);sim_advance(a->sim,1000000);}
 /* W&W RAMBOX II manual section1.6.4 (printed16/PDF18): cold start
    asks CLR RAMBOX? then TEST RAMBOX?, accepting J/Y or N only.
    https://literature.hpcalc.org/community/ww-rambox-de.pdf
    Decode the actual LCD character registers, not font/OCR approximations;
    alpha N is the ENTER physical key (user41, Nut keycode0x13). */
 for(unsigned prompt=0;module&&prompt<4;prompt++){
  uint64_t la=0,lb=0;CHECK(sim_read_register(a->sim,lcd,sim_find_register(a->sim,lcd,"a"),0,&la));
  CHECK(sim_read_register(a->sim,lcd,sim_find_register(a->sim,lcd,"b"),0,&lb));
  char text[13];for(unsigned i=0;i<12;i++){unsigned shift=(11-i)*4,c=((la>>shift)&15)|(((lb>>shift)&3)<<4);text[i]=(char)(c<32?c+64:c);}text[12]=0;
  fprintf(stderr,"RAMBOX startup prompt: [%s]\n",text);
  char compact[13];unsigned length=0;for(unsigned i=0;i<12;i++)if(text[i]!=' ')compact[length++]=text[i];compact[length]=0;
  if(strcmp(compact,"CLRRAMBOX?")&&strcmp(compact,"TESTRAMBOX?"))break;
  press_host(a,13);sim_advance(a->sim,1000000);
 }
 press_host(a,8); /* acknowledge cold-start MEMORY LOST */
 press_host(a,'0');press_host(a,'2');press_host(a,13);press_host(a,'3');press_host(a,'+');
 uint64_t x=0;CHECK(sim_read_ram(a->sim,3,&x));
 if(x!=UINT64_C(0x05000000000000))fprintf(stderr,"Unmodified RAMBOX %s arithmetic X=%014llX display=%s\n",module,(unsigned long long)x,np_display_text(a));
 bool ok=x==UINT64_C(0x05000000000000);
 if(!ok){fprintf(stderr,"CPU pc=%llx awake=%llu key=%llx state=%llx running=%d\n",(unsigned long long)get(a,"pc",0),(unsigned long long)get(a,"awake",0),(unsigned long long)get(a,"key_buf",0),(unsigned long long)get(a,"kb_state",0),sim_running(a->sim));char listing[4096];np_debug_disassembly(a,listing,sizeof listing);fputs(listing,stderr);
 uint64_t la=0,lb=0,lc=0;sim_read_register(a->sim,lcd,sim_find_register(a->sim,lcd,"a"),0,&la);sim_read_register(a->sim,lcd,sim_find_register(a->sim,lcd,"b"),0,&lb);sim_read_register(a->sim,lcd,sim_find_register(a->sim,lcd,"c"),0,&lc);
 fprintf(stderr,"LCD a=%llx b=%llx c=%llx\n",(unsigned long long)la,(unsigned long long)lb,(unsigned long long)lc);failures++;}
 np_close(a);return ok;
}
int main(int argc,char **argv){
 if(argc==5&&!strcmp(argv[4],"--boot")){
  bool base=boot_arithmetic(argv[1],NULL),one=boot_arithmetic(argv[1],argv[2]),two=boot_arithmetic(argv[1],argv[3]);
  printf("Boot arithmetic baseline=%d RAMBOXI=%d RAMBOXII=%d\n",base,one,two);return base&&one&&two?0:1;
 }
 if(argc!=2&&argc!=4)return 2;
 if(!fixture("rambox-i.mod",8,HARDWARE_WWRAMBOX,0)||!fixture("rambox-ii.mod",16,HARDWARE_WWRAMBOX,0))return 1;
 bool ok=run(argv[1],"rambox-i.mod",1)&&run(argv[1],"rambox-ii.mod",2)&&edge_cases(argv[1]);
 if(ok&&argc==4)ok=run(argv[1],argv[2],1)&&run(argv[1],argv[3],2)&&boot_arithmetic(argv[1],argv[2])&&boot_arithmetic(argv[1],argv[3]);
 const char *files[]={"rambox-i.mod","rambox-ii.mod","rambox-fixed.mod","rambox-any.mod","rambox.xml","rambox.lod","rambox-before.xml","rambox-after.xml","rambox-invalid.mod","rambox-trace.txt","rambox-hepax.mod","rambox-occupied.mod"};
 for(unsigned i=0;i<sizeof files/sizeof *files;i++)remove(files[i]);
 printf("RAMBOX tests: %s (%u failures)\n",ok?"PASS":"FAIL",failures);return ok?0:1;
}
