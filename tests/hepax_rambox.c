/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Coexistence and owner-page invariants; actual ROM arithmetic is a separate
   bounded smoke, never substituted with patched firmware. */
#include "app.h"
#include "mod1_file.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <dirent.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif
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
static uint64_t digest(np_app *a,plugin_module_t *m,unsigned count){
 uint64_t hash=14695981039346656037ULL;
 for(unsigned i=0;i<count;i++){unsigned bank=0,page=0;bool ram=false,we=false;bool exists=sim_module_page_info(a->sim,m,i,&bank,&page,&ram,&we);
  hash=(hash^exists)*1099511628211ULL;if(!exists)continue;
  hash=(hash^(bank|(page<<8)|(ram<<16)|(we<<17)))*1099511628211ULL;
  for(unsigned j=0;j<4096;j++){rom_word_t v=0;sim_module_page_read(a->sim,m,i,j,&v);hash=(hash^v)*1099511628211ULL;}
 }return hash;
}
static bool same_file(const char *left,const char *right){FILE *a=fopen(left,"rb"),*b=fopen(right,"rb");CHECK(a&&b);int x,y;do{x=fgetc(a);y=fgetc(b);if(x!=y){fclose(a);fclose(b);return false;}}while(x!=EOF);bool ok=!ferror(a)&&!ferror(b);fclose(a);fclose(b);return ok;}
static bool case_run(const char *model,const char *ram_path,const char *hep_path,bool odd){
 np_app *a=np_open(model);CHECK(a);sim_stop(a->sim);CHECK(np_module_load(a,ram_path));
 if(odd){CHECK(fixture("combo-obstacle.mod",HARDWARE_NONE,1,12,1));CHECK(np_module_load(a,"combo-obstacle.mod"));}
 CHECK(np_module_load(a,hep_path));plugin_module_t *r=module(a,HARDWARE_WWRAMBOX),*h=module(a,HARDWARE_HEPAX);CHECK(r&&h);
 unsigned start=home(a),bank,page;CHECK(start<16);CHECK(sim_module_page_info(a->sim,h,0,&bank,&page,NULL,NULL));CHECK(page==start);
 if(odd){CHECK(start==9);CHECK(plugin_module_get_port(h)==3);}
 CHECK(seed(a,r,0x100));CHECK(seed(a,h,0x200));
 unsigned rn=page_count(a,r),hn=page_count(a,h);uint64_t rhash=digest(a,r,rn);
 CHECK(move(a,7));CHECK(home(a)==7);CHECK(digest(a,r,rn)==rhash);CHECK(markers(a,h,0x200));
 for(unsigned i=0;i<4;i++){CHECK(sim_module_page_info(a->sim,h,i,&bank,&page,NULL,NULL));CHECK(bank==i&&page==7);}
 /* Foreign bank3 content is preserved below the four-bank ROMBLK overlay,
    matching V41 HP41Kernel.cpp::HepaxROMBLK's chain-push semantics. */
 CHECK(fixture("combo-target.mod",HARDWARE_NONE,1,15,3));CHECK(np_module_load(a,"combo-target.mod"));
 plugin_module_t *target=NULL;CHECK(sim_get_page_info(a->sim,2,15,&target,NULL,NULL));CHECK(target&&target!=h&&target!=r);
 CHECK(sim_create_page(a->sim,4,15,true,target));rom_word_t hidden=0x2ad;CHECK(sim_write_rom(a->sim,4,0xf123,&hidden));
 CHECK(move(a,15));CHECK(home(a)==15);CHECK(digest(a,r,rn)==rhash);
 rom_word_t v=0;CHECK(sim_module_page_read(a->sim,target,0,0,&v));CHECK(v==1);
 CHECK(move(a,start));CHECK(home(a)==start);CHECK(digest(a,r,rn)==rhash);CHECK(markers(a,h,0x200));
 CHECK(sim_get_page_info(a->sim,2,15,&target,NULL,NULL));CHECK(target&&plugin_module_get_hardware(target)==HARDWARE_NONE);
 rom_word_t hidden_after=0;plugin_module_t *hidden_owner=NULL;CHECK(sim_get_page_info(a->sim,4,15,&hidden_owner,NULL,NULL));CHECK(hidden_owner==target);CHECK(sim_read_rom(a->sim,4,0xf123,&hidden_after));CHECK(hidden_after==hidden);CHECK(sim_destroy_page(a->sim,4,15));
 bool writable=false;CHECK(sim_module_page_info(a->sim,h,4,NULL,NULL,NULL,&writable));
 CHECK(execute(a,start,0x1f0));bool changed=false;CHECK(sim_module_page_info(a->sim,h,4,NULL,NULL,NULL,&changed));CHECK(changed!=writable);CHECK(digest(a,r,rn)==rhash);
 CHECK(execute(a,start,0x1f0));CHECK(sim_module_page_info(a->sim,h,4,NULL,NULL,NULL,&changed));CHECK(changed==writable);
 CHECK(move(a,7));CHECK(np_state_save(a,"combo.xml"));
 np_app *b=np_open(model);CHECK(b);CHECK(np_state_restore(b,"combo.xml"));CHECK(home(b)==7);CHECK(markers(b,module(b,HARDWARE_WWRAMBOX),0x100));CHECK(markers(b,module(b,HARDWARE_HEPAX),0x200));np_close(b);
#ifdef _WIN32
 CHECK(!_mkdir("combo-export"));
#else
 CHECK(!mkdir("combo-export",0700));
#endif
 CHECK(np_hp41_export_lod(a,"combo-export/combo.lod"));b=np_open(model);CHECK(b);CHECK(np_hp41_import_lod(b,"combo-export/combo.lod"));CHECK(home(b)==7);
 CHECK(markers(b,module(b,HARDWARE_WWRAMBOX),0x100));CHECK(markers(b,module(b,HARDWARE_HEPAX),0x200));sim_reset(b->sim);CHECK(home(b)==start);np_close(b);
 DIR *directory=opendir("combo-export");CHECK(directory);struct dirent *entry;
 while((entry=readdir(directory))){if(!strcmp(entry->d_name,".")||!strcmp(entry->d_name,".."))continue;char path[512];CHECK(snprintf(path,sizeof path,"combo-export/%s",entry->d_name)<(int)sizeof path);CHECK(!remove(path));}
 closedir(directory);CHECK(!rmdir("combo-export"));
 /* Low-level chip-owning removal must decline without disturbing ownership. */
 uint64_t hhash=digest(a,h,hn);CHECK(!sim_remove_module(a->sim,h));CHECK(home(a)==7);CHECK(digest(a,h,hn)==hhash);CHECK(digest(a,r,rn)==rhash);
 sim_reset(a->sim);CHECK(home(a)==start);CHECK(digest(a,r,rn)==rhash);CHECK(markers(a,h,0x200));
 /* Corrupt/missing fourth source bank: ROMBLK must not move the other three. */
 CHECK(sim_destroy_page(a->sim,3,start));hhash=digest(a,h,hn);rhash=digest(a,r,rn);
 CHECK(move(a,7));CHECK(home(a)==start);CHECK(digest(a,h,hn)==hhash);CHECK(digest(a,r,rn)==rhash);
 np_close(a);
 /* Reverse order legitimately collides with installed HEPAX ROM/RAM. */
 a=np_open(model);CHECK(a);CHECK(np_module_load(a,hep_path));CHECK(np_state_save(a,"combo-before.xml"));
 CHECK(!np_module_load(a,ram_path));CHECK(np_state_save(a,"combo-after.xml"));CHECK(same_file("combo-before.xml","combo-after.xml"));np_close(a);return true;
}
static bool export_directory(const char *name,bool create){
 if(create){
#ifdef _WIN32
  CHECK(!_mkdir(name));
#else
  CHECK(!mkdir(name,0700));
#endif
 }else{DIR *dir=opendir(name);CHECK(dir);struct dirent *e;while((e=readdir(dir))){if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;char path[512];CHECK(snprintf(path,sizeof path,"%s/%s",name,e->d_name)<(int)sizeof path);CHECK(!remove(path));}closedir(dir);CHECK(!rmdir(name));}return true;
}
static bool variant(const char *from,const char *to,int mode,int comment){
 FILE *in=fopen(from,"rb"),*out=fopen(to,"wb");CHECK(in&&out);char line[8192];
 while(fgets(line,sizeof line,in)){
  char *marker=strstr(line,"; Nonpareil HEPAX ROM page");
  if(marker){if(comment==1)CHECK(fputs(line,out)>=0);else{*marker=0;CHECK(fputs(line,out)>=0);CHECK(fputc('\n',out)!=EOF);}continue;}
  if(mode>=0&&!strncmp(line,":sleep_mode ",12)){fprintf(out,":sleep_mode %d\n",mode==3?2:mode);continue;}
  if(mode>=0&&!strncmp(line,":dis_mode ",10)){fprintf(out,":dis_mode %d\n",mode==1||mode==2);continue;}
  CHECK(fputs(line,out)>=0);
 }
 if(comment==1)fputs(":PC_REG 0000 ; Nonpareil HEPAX ROM page 9\n",out);
 if(comment==2)fputs(":PC_REG 0000 ; Nonpareil HEPAX ROM page nonsense\n",out);
 CHECK(!ferror(in));fclose(in);CHECK(!fclose(out));return true;
}
static bool underlay(np_app *a){
 plugin_module_t *foreign=module(a,HARDWARE_NONE);CHECK(foreign);unsigned bank,page;bool ram,we;rom_word_t word=0;
 CHECK(sim_module_page_info(a->sim,foreign,0,&bank,&page,&ram,&we));CHECK(bank==0&&page==9&&!ram&&!we);CHECK(sim_module_page_read(a->sim,foreign,0,0,&word));CHECK(word==1);
 for(unsigned i=0;i<4;i++){CHECK(sim_module_page_info(a->sim,module(a,HARDWARE_HEPAX),i,&bank,&page,NULL,NULL));CHECK(bank==i&&page==9);}return true;
}
static bool snapshot_edges(const char *model){
 np_app *a=np_open(model);CHECK(a);CHECK(np_module_load(a,"combo-r2.mod"));CHECK(fixture("combo-nine.mod",HARDWARE_NONE,1,9,1));CHECK(np_module_load(a,"combo-nine.mod"));CHECK(np_module_load(a,"combo-h.mod"));CHECK(home(a)==10);
 CHECK(seed(a,module(a,HARDWARE_WWRAMBOX),0x100));CHECK(seed(a,module(a,HARDWARE_HEPAX),0x200));CHECK(move(a,9));CHECK(underlay(a));CHECK(np_state_save(a,"combo-nine.xml"));
 np_app *b=np_open(model);CHECK(b);CHECK(np_state_restore(b,"combo-nine.xml"));CHECK(underlay(b));CHECK(move(b,7));plugin_module_t *owner=NULL;CHECK(sim_get_page_info(b->sim,0,9,&owner,NULL,NULL));CHECK(owner==module(b,HARDWARE_NONE));np_close(b);
 CHECK(export_directory("combo-edge-export",true));CHECK(np_hp41_export_lod(a,"combo-edge-export/source.lod"));b=np_open(model);CHECK(b);CHECK(np_hp41_import_lod(b,"combo-edge-export/source.lod"));CHECK(underlay(b));CHECK(markers(b,module(b,HARDWARE_WWRAMBOX),0x100));CHECK(move(b,7));CHECK(sim_get_page_info(b->sim,0,9,&owner,NULL,NULL));CHECK(owner==module(b,HARDWARE_NONE));np_close(b);
 /* The CX occupies page 5 with built-in X-functions; C/CV leave it free. */
 unsigned free_page=!strcmp(a->kml->model,"41cx")?6:5;
 for(int mode=0;mode<4;mode++){
  CHECK(variant("combo-edge-export/source.lod","combo-edge-export/external.lod",mode,0));b=np_open(model);CHECK(b);CHECK(np_hp41_import_lod(b,"combo-edge-export/external.lod"));CHECK(home(b)==(mode==3?10:free_page));
  unsigned page;CHECK(sim_module_page_info(b->sim,module(b,HARDWARE_HEPAX),4,NULL,&page,NULL,NULL));CHECK(page==10);CHECK(markers(b,module(b,HARDWARE_HEPAX),0x200));np_close(b);
 }
 CHECK(np_state_save(a,"combo-before.xml"));
 for(int kind=1;kind<3;kind++){CHECK(variant("combo-edge-export/source.lod","combo-edge-export/invalid.lod",-1,kind));CHECK(!np_hp41_import_lod(a,"combo-edge-export/invalid.lod"));CHECK(np_state_save(a,"combo-after.xml"));CHECK(same_file("combo-before.xml","combo-after.xml"));}
 CHECK(np_module_remove(a,plugin_module_get_port(module(a,HARDWARE_HEPAX))));CHECK(!module(a,HARDWARE_HEPAX)&&module(a,HARDWARE_WWRAMBOX));sim_reset(a->sim);np_close(a);
 CHECK(export_directory("combo-edge-export",false));
 /* ROM-only HEPAX may vacate its home. XML retains a new foreign owner;
    canonical-home LOD cannot represent that and must preserve destination. */
 CHECK(fixture("combo-rom-only.mod",HARDWARE_HEPAX,4,POSITION_EVEN,0));a=np_open(model);CHECK(a);CHECK(np_module_load(a,"combo-r2.mod"));CHECK(np_module_load(a,"combo-rom-only.mod"));unsigned start=home(a);CHECK(move(a,7));CHECK(fixture("combo-home-owner.mod",HARDWARE_NONE,1,start,1));CHECK(np_module_load(a,"combo-home-owner.mod"));
 FILE *f=fopen("combo-sentinel.lod","wb");CHECK(f);CHECK(fputs("sentinel",f)>=0);CHECK(!fclose(f));CHECK(!np_hp41_export_lod(a,"combo-sentinel.lod"));f=fopen("combo-sentinel.lod","rb");CHECK(f);char text[10]={0};CHECK(fread(text,1,9,f)==8);fclose(f);CHECK(!strcmp(text,"sentinel"));
 CHECK(np_state_save(a,"combo-rom.xml"));b=np_open(model);CHECK(b);CHECK(np_state_restore(b,"combo-rom.xml"));CHECK(home(b)==7);
 for(unsigned invalid=0;invalid<2;invalid++){
  FILE *source=fopen("combo-rom.xml","rb"),*broken=fopen("combo-rom-invalid.xml","wb");CHECK(source&&broken);char line[8192];
  while(fgets(line,sizeof line,source)){if(strstr(line,"</state>"))CHECK(fputs(invalid?"<memory as=\"ram\"><loc addr=\"3\" data=\"invalid\"/></memory>\n":"<module port=\"4\" path=\"missing-after-hepax-suspension.mod\"/>\n",broken)>=0);CHECK(fputs(line,broken)>=0);}CHECK(!ferror(source));fclose(source);CHECK(!fclose(broken));
  sim_t *original=b->sim;CHECK(np_state_save(b,"combo-before.xml"));CHECK(!np_state_restore(b,"combo-rom-invalid.xml"));CHECK(b->sim==original);CHECK(np_state_save(b,"combo-after.xml"));CHECK(same_file("combo-before.xml","combo-after.xml"));
 }
 CHECK(np_module_remove(b,plugin_module_get_port(module(b,HARDWARE_WWRAMBOX))));CHECK(!module(b,HARDWARE_WWRAMBOX)&&module(b,HARDWARE_HEPAX));unsigned physical;CHECK(sim_module_page_info(b->sim,module(b,HARDWARE_HEPAX),0,NULL,&physical,NULL,NULL));CHECK(home(b)==physical);sim_reset(b->sim);CHECK(home(b)==physical);np_close(b);np_close(a);return true;
}
static bool advanced_placement(const char *model,const char *ram,const char *advanced){
 np_app *a=np_open(model);CHECK(a);CHECK(np_module_load(a,ram));CHECK(fixture("combo-nine.mod",HARDWARE_NONE,1,9,1));CHECK(np_module_load(a,"combo-nine.mod"));CHECK(np_module_load(a,advanced));
 plugin_module_t *h=module(a,HARDWARE_HEPAX),*owner=NULL;CHECK(h);CHECK(home(a)==10);
 for(unsigned i=4;i<8;i++){unsigned bank,page;bool writable;CHECK(sim_module_page_info(a->sim,h,i,&bank,&page,&writable,NULL));CHECK(writable&&page==6+i);}
 CHECK(sim_get_page_info(a->sim,0,8,&owner,NULL,NULL));CHECK(owner==module(a,HARDWARE_WWRAMBOX));
 CHECK(sim_get_page_info(a->sim,0,9,&owner,NULL,NULL));CHECK(owner==module(a,HARDWARE_NONE));np_close(a);return true;
}
static void press_host(np_app *a,int key){
 np_key(a,key,true);sim_advance(a->sim,1000);np_key(a,key,false);sim_advance(a->sim,20000);
}
static bool boot_arithmetic(const char *model,const char *ram_path,const char *hep_path){
 np_app *a=np_open(model);CHECK(a);CHECK(np_module_load(a,ram_path));CHECK(np_module_load(a,hep_path));
 sim_reset(a->sim);sim_start(a->sim);sim_advance(a->sim,10000000);
 chip_t *lcd=sim_find_chip(a->sim,"Coconut LCD",0);CHECK(lcd);int enable=sim_find_register(a->sim,lcd,"enable");uint64_t on=0;
 CHECK(sim_read_register(a->sim,lcd,enable,0,&on));
 if(!on){sim_key(a->sim,1,true);sim_advance(a->sim,10000);sim_key(a->sim,1,false);sim_advance(a->sim,1000000);}
 /* W&W RAMBOX II manual section1.6.4 (printed16/PDF18): cold start
    asks CLR RAMBOX? then TEST RAMBOX?, accepting J/Y or N only.
    https://literature.hpcalc.org/community/ww-rambox-de.pdf
    Decode the actual LCD character registers, not font/OCR approximations;
    alpha N is the ENTER physical key (user41, Nut keycode0x13). */
 for(unsigned prompt=0;prompt<4;prompt++){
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
 if(x!=UINT64_C(0x05000000000000))fprintf(stderr,"Unmodified RAMBOX %s arithmetic X=%014llX display=%s\n",hep_path,(unsigned long long)x,np_display_text(a));
 bool ok=x==UINT64_C(0x05000000000000);
 if(!ok)failures++;
 CHECK(np_state_save(a,"combo-boot.xml"));
 np_app *b=np_open(model);CHECK(b);CHECK(np_state_restore(b,"combo-boot.xml"));
 uint64_t restored_x=0;CHECK(sim_read_ram(b->sim,3,&restored_x));CHECK(restored_x==x);
 CHECK(module(b,HARDWARE_HEPAX)&&module(b,HARDWARE_WWRAMBOX));
 CHECK(!strcmp(plugin_module_get_name(module(a,HARDWARE_HEPAX)),plugin_module_get_name(module(b,HARDWARE_HEPAX))));
 CHECK(!strcmp(plugin_module_get_name(module(a,HARDWARE_WWRAMBOX)),plugin_module_get_name(module(b,HARDWARE_WWRAMBOX))));
 np_close(b);remove("combo-boot.xml");
 np_close(a);return ok;
}
int main(int argc,char **argv){
 if(argc!=2&&argc!=3)return 2;
 if(!fixture("combo-r1.mod",HARDWARE_WWRAMBOX,8,0,0)||!fixture("combo-r2.mod",HARDWARE_WWRAMBOX,16,0,0)||!fixture("combo-h.mod",HARDWARE_HEPAX,6,POSITION_EVEN,0)||!fixture("combo-ha.mod",HARDWARE_HEPAX,8,POSITION_EVEN,0)||!fixture("combo-odd.mod",HARDWARE_HEPAX,6,POSITION_LOWER,0))return 1;
 bool ok=case_run(argv[1],"combo-r1.mod","combo-h.mod",false)&&case_run(argv[1],"combo-r2.mod","combo-ha.mod",false)&&case_run(argv[1],"combo-r2.mod","combo-odd.mod",true)&&snapshot_edges(argv[1]);
 if(ok&&argc==3)for(unsigned r=0;r<2&&ok;r++)for(unsigned h=0;h<2&&ok;h++){
  char rp[4096],hp[4096];snprintf(rp,sizeof rp,"%s/WWRAMBOX%s.MOD",argv[2],r?"II":"I");snprintf(hp,sizeof hp,"%s/%s",argv[2],h?"HepaxAdv.mod":"HEPAX.MOD");ok=case_run(argv[1],rp,hp,false)&&boot_arithmetic(argv[1],rp,hp)&&(h?advanced_placement(argv[1],rp,hp):true);
 }
 const char *files[]={"combo-r1.mod","combo-r2.mod","combo-h.mod","combo-ha.mod","combo-odd.mod","combo-obstacle.mod","combo-target.mod","combo.xml","combo-before.xml","combo-after.xml","combo-nine.mod","combo-nine.xml","combo-rom-only.mod","combo-home-owner.mod","combo-sentinel.lod","combo-rom.xml","combo-rom-invalid.xml"};
 for(unsigned i=0;i<sizeof files/sizeof *files;i++)remove(files[i]);printf("HEPAX/RAMBOX: %s (%u failures)\n",ok?"PASS":"FAIL",failures);return ok?0:1;
}
