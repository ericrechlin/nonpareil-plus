/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "mod1_file.h"
#include "elapsed_time_us.h"
#include <libxml/xmlmemory.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <errno.h>
#include <dirent.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef __APPLE__
#include "state_writer_hooks.h"
#define WRITER_ALLOC_CALLS np_writer_hooks_calls()
#define WRITER_ALLOC_LIVE np_writer_hooks_live()
#define WRITER_ALLOC_PEAK np_writer_hooks_peak()
static void writer_alloc_fail_after(size_t n){np_writer_hooks_fail_after(n);}
static void writer_alloc_begin(size_t *before){np_writer_hooks_begin(before);}
#else
typedef union {size_t size;long double align;void *ptr;} allocation;
static size_t live,peak,calls;
static size_t fail_after=SIZE_MAX;
static void *tracked_malloc(size_t n){
 if(calls>=fail_after || n>SIZE_MAX-sizeof(allocation))return NULL;
 allocation *p=malloc(sizeof(*p)+n);if(!p)return NULL;
 p->size=n;live+=n;if(live>peak)peak=live;calls++;return p+1;
}
static void tracked_free(void *v){if(v){allocation *p=(allocation*)v-1;live-=p->size;free(p);}}
static void *tracked_realloc(void *v,size_t n){
 if(!v)return tracked_malloc(n);
 if(!n){tracked_free(v);return NULL;}
 allocation *old=(allocation*)v-1;size_t oldsize=old->size;
 if(calls>=fail_after || n>SIZE_MAX-sizeof(allocation))return NULL;
 allocation *p=realloc(old,sizeof(*p)+n);if(!p)return NULL;
 p->size=n;live=live-oldsize+n;if(live>peak)peak=live;calls++;return p+1;
}
static char *tracked_strdup(const char *s){size_t n=strlen(s)+1;char *p=tracked_malloc(n);if(p)memcpy(p,s,n);return p;}
#define WRITER_ALLOC_CALLS calls
#define WRITER_ALLOC_LIVE live
#define WRITER_ALLOC_PEAK peak
static void writer_alloc_fail_after(size_t n){fail_after=n;}
static void writer_alloc_begin(size_t *before){*before=live;peak=live;calls=0;}
#endif
#ifdef NP_WRITER_IO_TEST
static int io_failure;
extern size_t __real_fwrite(const void *,size_t,size_t,FILE *);
extern int __real_fflush(FILE *),__real_fclose(FILE *),__real_fsync(int),__real_rename(const char *,const char *);
size_t __wrap_fwrite(const void *p,size_t s,size_t n,FILE *f){if(io_failure==1){io_failure=0;errno=ENOSPC;return 0;}return __real_fwrite(p,s,n,f);}
int __wrap_fflush(FILE *f){if(io_failure==2){io_failure=0;errno=EIO;return EOF;}return __real_fflush(f);}
int __wrap_fsync(int fd){if(io_failure==3){io_failure=0;errno=EIO;return -1;}return __real_fsync(fd);}
int __wrap_fclose(FILE *f){int r=__real_fclose(f);if(io_failure==4){io_failure=0;errno=EIO;return EOF;}return r;}
int __wrap_rename(const char *a,const char *b){if(io_failure==5){io_failure=0;errno=EACCES;return -1;}return __real_rename(a,b);}
#endif
static void quiet_xml(void *context,const char *format,...){(void)context;(void)format;}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"state writer line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static int fixture(const char *path,unsigned hardware,unsigned count){
 FILE *f=fopen(path,"wb");CHECK(f);mod1_file_header_t h={0};memcpy(h.FileFormat,"MOD1",5);
 strcpy(h.Title,"A&B <C> \"\xe9\"\t\n\r\x01");h.Hardware=hardware;h.NumPages=count;CHECK(fwrite(&h,1,sizeof h,f)==sizeof h);
 for(unsigned i=0;i<count;i++){
  mod1_file_page_t p={0};
  if(hardware==HARDWARE_WWRAMBOX){p.Page=8+i%8;p.Bank=1+i/8;p.BankGroup=1;p.RAM=i%8!=0;}
  else {p.PageGroup=1;p.Page=i<5?POSITION_EVEN:i==5?POSITION_ODD:POSITION_ORDERED;p.Bank=i<4?i+1:1;p.BankGroup=i<4?1:0;p.RAM=i>=4;}
  CHECK(fwrite(&p,1,sizeof p,f)==sizeof p);
 }
 CHECK(!fclose(f));return 0;
}
static uint64_t ram_digest(np_app *a,bool seed){
 uint64_t hash=UINT64_C(1469598103934665603);
 for(plugin_module_t *m=sim_get_next_module(a->sim,NULL);m;m=sim_get_next_module(a->sim,m))
  for(unsigned origin=0;origin<255;origin++) {
   bool ram;if(!sim_module_page_info(a->sim,m,origin,NULL,NULL,&ram,NULL)||!ram)continue;
   for(unsigned offset=0;offset<4096;offset++) {
    rom_word_t word=(origin*67+offset*13)&1023;
    if(seed && !sim_module_page_write(a->sim,m,origin,offset,&word))return 0;
    if(!sim_module_page_read(a->sim,m,origin,offset,&word))return 0;
    hash=(hash^word)*UINT64_C(1099511628211);
   }
  }
 return hash;
}
static int no_temporary(void){
 DIR *d=opendir(".");CHECK(d);struct dirent *e;
 while((e=readdir(d)))CHECK(strncmp(e->d_name,"writer-state.xml.np-save-",25));
 CHECK(!closedir(d));return 0;
}
static int sentinel(bool write){
 FILE *f=fopen("writer-state.xml",write?"wb":"rb");CHECK(f);
 if(write)CHECK(fputs("previous snapshot",f)>=0);
 else {char text[32]={0};CHECK(fread(text,1,sizeof text-1,f)==17);CHECK(!strcmp(text,"previous snapshot"));}
 CHECK(!fclose(f));return 0;
}
static int errors(np_app *a,size_t allocations){
 xmlSetGenericErrorFunc(NULL,quiet_xml);
#ifdef NP_WRITER_IO_TEST
 for(int mode=1;mode<=5;mode++){
  CHECK(!sentinel(true));io_failure=mode;bool ok=np_state_save(a,"writer-state.xml");io_failure=0;
  CHECK(!ok);CHECK(!sentinel(false));CHECK(!no_temporary());
 }
#endif
 for(size_t i=0;i<allocations;i++){
  CHECK(!sentinel(true));writer_alloc_begin(&(size_t){0});writer_alloc_fail_after(i);bool ok=np_state_save(a,"writer-state.xml");writer_alloc_fail_after(SIZE_MAX);
  CHECK(!ok);CHECK(!sentinel(false));CHECK(!no_temporary());xmlResetLastError();
 }
 CHECK(np_state_save(a,"writer-state.xml"));CHECK(!no_temporary());return 0;
}
static int metadata(const char *r,const char *h){
 xmlDoc *doc=xmlReadFile("writer-state.xml",NULL,XML_PARSE_NONET);CHECK(doc);
 unsigned modules=0;for(xmlNode *n=xmlDocGetRootElement(doc)->children;n;n=n->next)if(n->type==XML_ELEMENT_NODE&&!xmlStrcmp(n->name,BAD_CAST "module")){
  xmlChar *name=xmlGetProp(n,BAD_CAST "name"),*path=xmlGetProp(n,BAD_CAST "path");CHECK(name&&path);
  CHECK(!strcmp((char*)name,"A&B <C> \"\xc3\xa9\"\t\n\r\xef\xbf\xbd"));CHECK(!strcmp((char*)path,modules?h:r));
  xmlFree(name);xmlFree(path);modules++;
 }
 CHECK(modules==2);xmlFreeDoc(doc);return 0;
}
static int bad_paths(const char *model){
#ifndef _WIN32
 const char *paths[]={"writer-invalid-\x01.mod","writer-invalid-\xc0\xaf.mod","writer-invalid-\xef\xbf\xbe.mod"};
 for(unsigned i=0;i<sizeof paths/sizeof *paths;i++){
  FILE *probe=fopen(paths[i],"wb");
  if(!probe){
#ifdef __APPLE__
   CHECK(errno==EILSEQ); /* APFS rejects some non-UTF-8 names. */
   continue;
#else
   CHECK(probe);
#endif
  }
  CHECK(!fclose(probe));CHECK(!remove(paths[i]));
  CHECK(!fixture(paths[i],HARDWARE_NONE,0));np_app *a=np_open(model);CHECK(a);CHECK(np_module_load(a,paths[i]));
  CHECK(!sentinel(true));CHECK(!np_state_save(a,"writer-state.xml"));CHECK(!sentinel(false));CHECK(!no_temporary());
  CHECK(np_module_remove(a,1));CHECK(np_state_save(a,"writer-state.xml"));np_close(a);CHECK(!remove(paths[i]));
 }
#else
 (void)model;
#endif
 return 0;
}
static int factory_reset_state(np_app *a,const char *kml,uint64_t original) {
  sim_stop(a->sim);
  sim_t *before=a->sim;
  kml_t *skin=a->kml;
  uint64_t value=0;
  CHECK(!sentinel(true));
  char ncd[sizeof a->ncd];
  strcpy(ncd,a->ncd);
  strcpy(a->ncd,"writer-absent-firmware.ncd");
  CHECK(!np_factory_reset(a,"writer-state.xml"));
  strcpy(a->ncd,ncd);
  CHECK(a->sim==before&&!sentinel(false));
#ifdef NP_WRITER_IO_TEST
  io_failure=5; /* The fresh state was written, but replacement is refused. */
  bool ok=np_factory_reset(a,"writer-state.xml");
  io_failure=0;
  CHECK(!ok);
#else
  CHECK(!np_factory_reset(a,"writer-missing-parent/writer-state.xml"));
#endif
  CHECK(a->sim==before&&!sim_running(a->sim)&&a->kml==skin);
  CHECK(sim_get_next_module(a->sim,NULL)&&sim_read_ram(a->sim,3,&value)&&value==original);
  CHECK(!sentinel(false));CHECK(!no_temporary());

  CHECK(np_factory_reset(a,"writer-state.xml"));
  CHECK(a->sim!=before&&!sim_running(a->sim)&&a->kml==skin);
  CHECK(!sim_get_next_module(a->sim,NULL)&&sim_read_ram(a->sim,3,&value)&&!value);
  np_app *fresh=np_open(kml);CHECK(fresh);
  CHECK(np_state_restore(fresh,"writer-state.xml"));
  CHECK(!sim_get_next_module(fresh->sim,NULL)&&sim_read_ram(fresh->sim,3,&value)&&!value);
  np_close(fresh);
  CHECK(!no_temporary());
  return 0;
}
int main(int argc,char **argv){
 if(argc!=2&&argc!=4)return 2;
#ifdef __APPLE__
 {
  size_t before=np_writer_hooks_calls();
  void *probe=malloc(64);
  CHECK(probe);
  ((volatile unsigned char *)probe)[0]=1; /* Keep malloc before the counter read. */
  CHECK(np_writer_hooks_calls()>before);
  free(probe);
 }
#else
 CHECK(!xmlMemSetup(tracked_free,tracked_malloc,tracked_realloc,tracked_strdup));
#endif
 CHECK(elapsed_time_us_init());
#ifdef _WIN32
 const char *ram_name="writer & rambox.mod";
#else
 const char *ram_name="writer &\t\n\r\"<\xc3\xa9>.mod";
#endif
 const char *r=argc==4?argv[2]:ram_name,*h=argc==4?argv[3]:"writer & hepax.mod";
 if(argc==2){CHECK(!fixture(r,HARDWARE_WWRAMBOX,16));CHECK(!fixture(h,HARDWARE_HEPAX,8));}
 np_app *a=np_open(argv[1]);CHECK(a);CHECK(np_module_load(a,r));CHECK(np_module_load(a,h));
 uint64_t digest=ram_digest(a,argc==2);CHECK(digest);
 uint64_t x=UINT64_C(0x05000000000000);CHECK(sim_write_ram(a->sim,3,&x));
 size_t allocations=0;
 for(unsigned run=0;run<3;run++){
  size_t before;writer_alloc_begin(&before);uint64_t start=get_elapsed_time_us();
  CHECK(np_state_save(a,"writer-state.xml"));uint64_t duration=get_elapsed_time_us()-start;
  allocations=WRITER_ALLOC_CALLS;
  FILE *f=fopen("writer-state.xml","rb");CHECK(f);CHECK(!fseek(f,0,SEEK_END));long bytes=ftell(f);CHECK(!fclose(f));
  printf("save run=%u us=%llu bytes=%ld xml_peak_extra=%zu xml_allocations=%zu xml_retained=%zu\n",run,(unsigned long long)duration,bytes,WRITER_ALLOC_PEAK-before,WRITER_ALLOC_CALLS,WRITER_ALLOC_LIVE-before);
 }
 if(argc==2)CHECK(!metadata(r,h));
 CHECK(!errors(a,allocations));
 np_app *b=np_open(argv[1]);CHECK(b);CHECK(np_state_restore(b,"writer-state.xml"));uint64_t value=0;CHECK(sim_read_ram(b->sim,3,&value));CHECK(value==x);
 CHECK(sim_get_next_module(b->sim,NULL));CHECK(ram_digest(b,false)==digest);np_close(b);
 CHECK(!factory_reset_state(a,argv[1],x));np_close(a);
 CHECK(!bad_paths(argv[1]));remove("writer-state.xml");if(argc==2){remove(r);remove(h);}puts("state writer PASS");return 0;
}
