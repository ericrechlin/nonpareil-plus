/* SPDX-License-Identifier: GPL-2.0-or-later */
/* One isolated fixture per process. Does not execute module ROM instructions. */
#include "app.h"
#include "module_info.h"
#include "mod1_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint64_t mix(uint64_t h,uint64_t v){for(unsigned i=0;i<8;i++){h^=v&255;h*=UINT64_C(1099511628211);v>>=8;}return h;}
static uint64_t digest(np_app *a){
 uint64_t h=UINT64_C(14695981039346656037),v;
 for(unsigned i=0;i<1024;i++){bool exists=sim_read_ram(a->sim,i,&v);h=mix(h,exists);if(exists)h=mix(h,v);}
 for(unsigned b=0;b<(unsigned)sim_get_max_rom_bank(a->sim);b++)for(unsigned p=0;p<16;p++){
  bool ram=false,we=false,exists=sim_get_page_info(a->sim,b,p,NULL,&ram,&we);
  h=mix(h,exists);if(!exists)continue;h=mix(h,ram);h=mix(h,we);
  for(unsigned i=0;i<4096;i++){rom_word_t word=0;bool read=sim_read_rom(a->sim,b,p*4096+i,&word);h=mix(h,read);h=mix(h,word);}
 }
 return h;
}
static char *report(np_app *a){size_t n=np_module_report(a,NULL,0);if(n>4*1024*1024)return NULL;char *s=malloc(n+1);if(s)np_module_report(a,s,n+1);return s;}
int main(int argc,char **argv){
 if(argc!=4){fprintf(stderr,"usage: module-corpus model.kml module.mod scratch-state.xml\n");return 2;}
 mod1_file_header_t header={0};FILE *f=fopen(argv[2],"rb");if(!f)return 2;
 bool header_ok=mod1_read_file_header(f,&header);fclose(f);
 np_app *a=np_open(argv[1]);if(!a)return 2;
 sim_stop(a->sim);uint64_t before=digest(a);char *initial=report(a);
 if(!initial){np_close(a);return 2;}
 bool loaded=np_module_load(a,argv[2]);char *text=report(a);int result=0;
 if(!text)result=1;
 else if(!loaded){
  if(digest(a)!=before||strcmp(initial,text)||sim_running(a->sim))result=1;
 }else{
  uint64_t expected=digest(a);
  if(!np_state_save(a,argv[3])){fprintf(stderr,"FAIL save\n");result=1;}
  else {
   /* Restore into a separate fresh calculator, not the already-loaded one. */
   np_app *restored=np_open(argv[1]);
   if(!restored)result=1;
   else {
    if(!np_state_restore(restored,argv[3])){fprintf(stderr,"FAIL restore\n");result=1;}
    else {char *again=report(restored);if(!again||strcmp(again,text)){fprintf(stderr,"FAIL metadata comparison\n");result=1;}if(digest(restored)!=expected){fprintf(stderr,"FAIL RAM/ROM comparison\n");result=1;}free(again);}
    np_close(restored);
   }
  }
 }
 printf("CORPUS %s header=%s hardware=%u category=%u pages=%u main=%u xmem=%u\n",
        result?"FAIL":loaded?"LOADED_PERSISTED":"REJECTED_PRESERVED",header_ok?"read":"invalid",
        header.Hardware,header.Category,header.NumPages,header.MemModules,header.XMemModules);
 free(text);free(initial);np_close(a);if(!result)remove(argv[3]);return result;
}
