/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "hp41_dump.h"
#include "mod1_file.h"
#include "platform.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"DM41 line %d: %s\n",__LINE__,#x); return 1; } } while (0)
static bool write_bytes(const char *path, const void *data, size_t size) {
  FILE *f=fopen(path,"wb"); if(!f)return false;
  bool ok=fwrite(data,1,size,f)==size;
  return fclose(f)==0 && ok;
}
static bool dump(const char *rows, const char *suffix) {
  FILE *f=fopen("dump-test.d41","wb"); if(!f)return false;
  fprintf(f,"DM41\n%sA: 00000000000000\nB: 00000000000000\nC: 00000000000000\nM: 00000000000000\nN: 00000000000000\nG: 00\nS: 00000000000000\n%s",rows,suffix);
  bool ok=!ferror(f);return fclose(f)==0&&ok;
}
static bool qrom(void) {
  mod1_file_header_t h={0}; memcpy(h.FileFormat,"MOD2",5);strcpy(h.Title,"DM41 QROM preservation");h.NumPages=1;
  unsigned char page[36+8192+32]={0};memcpy(page,"QROM",4);page[29]=8;page[31]=1;page[33]=1;
  FILE *f=fopen("dump-qrom.mod","wb");if(!f)return false;
  bool ok=fwrite(&h,1,sizeof h,f)==sizeof h && fwrite(page,1,sizeof page,f)==sizeof page;
  return fclose(f)==0&&ok;
}
static char *read_file(const char *path, size_t *length) {
  FILE *f=fopen(path,"rb");if(!f)return NULL;
  if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}long n=ftell(f);rewind(f);
  if(n<0){fclose(f);return NULL;}char *data=malloc((size_t)n+1);
  if(!data){fclose(f);return NULL;}
  bool ok=fread(data,1,(size_t)n,f)==(size_t)n && !ferror(f);fclose(f);
  if(!ok){free(data);return NULL;}data[n]=0;*length=(size_t)n;return data;
}
static bool replace_attr(const char *source, const char *attribute) {
  size_t n;char *s=read_file(source,&n);if(!s)return false;
  char *p=strstr(s,"<state ");if(!p){free(s);return false;}p+=7;
  size_t add=strlen(attribute);char *out=malloc(n+add+1);if(!out){free(s);return false;}
  size_t before=(size_t)(p-s);memcpy(out,s,before);memcpy(out+before,attribute,add);memcpy(out+before+add,p,n-before+1);
  bool ok=write_bytes("dump-bad.nst",out,n+add);free(out);free(s);return ok;
}
int main(int argc,char **argv) {
  CHECK(argc==2);np_app *a=np_open(argv[1]);CHECK(a);
  if(calcdef_get_platform(sim_get_calcdef(a->sim))!=PLATFORM_COCONUT) {
    CHECK(np_hp41_xmem_count(a->sim)==-1);
    CHECK(!np_hp41_ensure_xmem(a->sim,1));
    CHECK(dump("", ""));CHECK(!np_hp41_import_dump(a,"dump-test.d41"));
    CHECK(np_state_save(a,"dump-base.nst"));CHECK(replace_attr("dump-base.nst","hp41_xmem=\"1\" "));
    sim_t *original=a->sim;CHECK(!np_state_restore(a,"dump-bad.nst"));CHECK(a->sim==original);
    np_close(a);remove("dump-test.d41");remove("dump-base.nst");remove("dump-bad.nst");
    puts("PASS DM41 unsupported model and XML attribute rejection");return 0;
  }
  int original_count=np_hp41_xmem_count(a->sim);CHECK(original_count>=0);
  uint64_t value=0x123456789abcdULL,check=0;CHECK(sim_write_ram(a->sim,3,&value));
  sim_start(a->sim);sim_t *original=a->sim;
  /* Valid expansion rows followed by malformed CPU data cannot allocate RAM. */
  CHECK(dump("300  00000000000000  123456789abcde  00000000000000  00000000000000\n","G: 100\n"));
  CHECK(!np_hp41_import_dump(a,"dump-test.d41"));CHECK(a->sim==original&&sim_running(a->sim));
  CHECK(np_hp41_xmem_count(a->sim)==original_count);CHECK(sim_read_ram(a->sim,3,&check)&&check==value);
  /* Reserved holes are not memory, even when an expansion would be added. */
  CHECK(dump("200  00000000000001  123456789abcde  00000000000000  00000000000000\n",""));
  CHECK(!np_hp41_import_dump(a,"dump-test.d41"));CHECK(np_hp41_xmem_count(a->sim)==original_count);
  CHECK(sim_read_ram(a->sim,3,&check)&&check==value);
  CHECK(dump("200  00000000000000  123456789abcde  00000000000000  00000000000000\n",""));
  size_t length;char *data=read_file("dump-test.d41",&length);CHECK(data);data[length-1]=0;
  CHECK(write_bytes("dump-nul.d41",data,length));free(data);
  CHECK(!np_hp41_import_dump(a,"dump-nul.d41"));CHECK(np_hp41_xmem_count(a->sim)==original_count);
  CHECK(!np_hp41_import_dump(a,NULL));CHECK(!np_hp41_export_dump(a,NULL));
  /* Import must preserve the live module and modified writable-ROM words. */
  CHECK(qrom());CHECK(np_module_load(a,"dump-qrom.mod"));
  plugin_module_t *module=sim_get_next_module(a->sim,NULL);CHECK(module);
  rom_word_t word=0x2ab;CHECK(sim_write_rom(a->sim,0,0x8010,&word));
  original=a->sim;sim_start(a->sim);
  CHECK(dump("200  00000000000000  123456789abcde  00000000000000  00000000000000\n300  00000000000000  9876543210abcd  00000000000000  00000000000000\n",""));
  CHECK(np_hp41_import_dump(a,"dump-test.d41"));CHECK(a->sim==original&&sim_running(a->sim));
  CHECK(sim_get_next_module(a->sim,NULL)==module);word=0;CHECK(sim_read_rom(a->sim,0,0x8010,&word)&&word==0x2ab);
  CHECK(np_hp41_xmem_count(a->sim)==3);CHECK(sim_read_ram(a->sim,0x201,&check)&&check==0x123456789abcdeULL);
  CHECK(sim_read_ram(a->sim,0x301,&check)&&check==0x9876543210abcdULL);
  CHECK(!sim_read_ram(a->sim,0x200,&check));CHECK(!sim_read_ram(a->sim,0x2f0,&check));CHECK(!sim_read_ram(a->sim,0x300,&check));CHECK(!sim_read_ram(a->sim,0x3f0,&check));
  CHECK(!np_hp41_ensure_xmem(a->sim,4));CHECK(np_state_save(a,"dump-expanded.nst"));
  data=read_file("dump-expanded.nst",&length);CHECK(data&&strstr(data,"hp41_xmem=\"3\""));
  char *attr=strstr(data,"hp41_xmem=\"3\"");attr[strlen("hp41_xmem=\"")]='4';CHECK(write_bytes("dump-bad.nst",data,length));free(data);
  CHECK(!np_state_restore(a,"dump-bad.nst"));CHECK(a->sim==original);
  data=read_file("dump-expanded.nst",&length);CHECK(data);
  attr=strstr(data,"hp41_xmem=\"3\"");CHECK(attr);attr[strlen("hp41_xmem=\"")]='0';
  CHECK(write_bytes("dump-bad.nst",data,length));free(data);
  CHECK(!np_state_restore(a,"dump-bad.nst"));CHECK(a->sim==original);
  np_close(a);a=np_open(argv[1]);CHECK(a);CHECK(np_state_restore(a,"dump-expanded.nst"));
  CHECK(np_hp41_xmem_count(a->sim)==3);CHECK(sim_read_ram(a->sim,0x201,&check)&&check==0x123456789abcdeULL);
  CHECK(sim_read_ram(a->sim,0x301,&check)&&check==0x9876543210abcdULL);
  word=0;CHECK(sim_read_rom(a->sim,0,0x8010,&word)&&word==0x2ab);
  CHECK(np_hp41_export_dump(a,"dump-export.d41"));np_close(a);a=np_open(argv[1]);CHECK(a);
  sim_stop(a->sim);CHECK(np_hp41_import_dump(a,"dump-export.d41"));CHECK(!sim_running(a->sim));CHECK(np_hp41_xmem_count(a->sim)==3);
  /* An explicit all-zero extended row still requests the documented RAM. */
  np_close(a);a=np_open(argv[1]);CHECK(a);
  CHECK(dump("300  00000000000000  00000000000000  00000000000000  00000000000000\n",""));
  CHECK(np_hp41_import_dump(a,"dump-test.d41"));CHECK(np_hp41_xmem_count(a->sim)==3);
  /* Partial and nonconsecutive configurations are rejected unchanged. */
  np_close(a);a=np_open(argv[1]);CHECK(a);CHECK(sim_create_ram(a->sim,0x201,1));
  original=a->sim;CHECK(!np_hp41_import_dump(a,"dump-test.d41"));CHECK(a->sim==original);
  CHECK(sim_read_ram(a->sim,0x201,&check));CHECK(!sim_read_ram(a->sim,0x202,&check));
  np_close(a);a=np_open(argv[1]);CHECK(a);CHECK(sim_create_ram(a->sim,0x301,0xef));
  CHECK(!np_hp41_ensure_xmem(a->sim,3));CHECK(!np_hp41_import_dump(a,"dump-test.d41"));
  CHECK(!sim_read_ram(a->sim,0x201,&check));np_close(a);
  const char *files[]={"dump-test.d41","dump-nul.d41","dump-expanded.nst","dump-bad.nst","dump-export.d41","dump-qrom.mod"};
  for(unsigned i=0;i<sizeof files/sizeof *files;i++)remove(files[i]);
  puts("PASS DM41 automatic X-memory, invalid-input isolation, module/QROM preservation and XML roundtrip");return 0;
}
