/* SPDX-License-Identifier: GPL-2.0-or-later */ /* Production Windows catalog algorithms with POSIX filesystem API shims.
 * This tests admission/discovery, not Windows API or GUI behavior. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include "card_library.h"
#include "card_catalog_limits.h"
#define NP_CL_LIBRARIES NP_CARD_CATALOG_COLLECTIONS
#define NP_STR2(x) #x
#define NP_STR(x) NP_STR2(x)
#define _stricmp strcasecmp
#define FILE_ATTRIBUTE_DIRECTORY 16
#define INVALID_HANDLE_VALUE NULL
typedef unsigned long DWORD;
typedef struct {DWORD dwFileAttributes;char cFileName[256];} WIN32_FIND_DATAA;
typedef DIR *HANDLE;
static DWORD GetFullPathNameA(const char *path,size_t size,char *out,void *unused) {
  (void)unused;size_t n=strlen(path);if(n>=size)return n;
  for(size_t i=0;i<=n;i++)out[i]=path[i]=='\\'?'/':path[i];return n;
}
static bool FindNextFileA(HANDLE dir,WIN32_FIND_DATAA *entry) {
  struct dirent *item=readdir(dir);if(!item)return false;
  strcpy(entry->cFileName,item->d_name);struct stat st;
  entry->dwFileAttributes=!fstatat(dirfd(dir),item->d_name,&st,0)&&S_ISDIR(st.st_mode)?FILE_ATTRIBUTE_DIRECTORY:0;
  return true;
}
static HANDLE FindFirstFileA(const char *pattern,WIN32_FIND_DATAA *entry) {
  char path[4096];GetFullPathNameA(pattern,sizeof path,path,NULL);
  char *end=strrchr(path,'/');assert(end);*end=0;DIR *dir=opendir(path);
  if(dir&&!FindNextFileA(dir,entry)){closedir(dir);return NULL;}return dir;
}
static void FindClose(HANDLE dir) {closedir(dir);}
static struct {unsigned count;char notes[1024];char paths[NP_CL_LIBRARIES][4096];np_card_library *libraries[NP_CL_LIBRARIES];bool bundled[NP_CL_LIBRARIES];} np_cl;
#include "card_win_section.inc"
static void close_all(void){for(unsigned i=0;i<np_cl.count;i++)np_card_library_close(np_cl.libraries[i]);memset(&np_cl,0,sizeof np_cl);}
static void write_file(const char *path,const char *text){FILE *f=fopen(path,"w");assert(f);fputs(text,f);assert(!fclose(f));}
static void make(const char *root,int index,int cards) {
  char dir[2048],path[4096];snprintf(dir,sizeof dir,"%s/p%03d",root,index);mkdir(dir,0700);snprintf(path,sizeof path,"%s/manifest.xml",dir);
  FILE *f=fopen(path,"w");assert(f);fputs("<library version='1'><pac id='p'/>",f);
  for(int i=0;i<cards;i++)fprintf(f,"<card><pac>p</pac><id>C%d</id><title>Metadata</title><file>c%d.prog</file><provenance>Fixture</provenance></card>",i,i);
  fputs("</library>",f);assert(!fclose(f));
}
static void remove_one(const char *root,const char *name){char p[4096];snprintf(p,sizeof p,"%s/%s/manifest.xml",root,name);assert(!unlink(p));snprintf(p,sizeof p,"%s/%s",root,name);assert(!rmdir(p));}
static bool loaded(const char *name){for(unsigned i=0;i<np_cl.count;i++)if(strstr(np_cl.paths[i],name))return true;return false;}
int main(int argc,char **argv) {
  assert(argc==4);if(strcmp(argv[1],"-")){np_cl_discover(argv[1],NULL);assert(np_cl.count==strtoul(argv[2],NULL,10)&&np_cl_card_count()==strtoul(argv[3],NULL,10)&&!np_cl.notes[0]);
  assert(loaded("stat"));printf("PASS real %u collections/%zu cards including Statistics, production discovery with POSIX shims\n",np_cl.count,np_cl_card_count());close_all();}
  char root[]="/tmp/np-win-capacity-XXXXXX",inventory[64];assert(mkdtemp(root));snprintf(inventory,sizeof inventory,"%s/models.json",root);
  /* One collection over the limit: the two the inventory lists come first, the last of the rest is named. */
  char listed[160];snprintf(listed,sizeof listed,"{\"models\":[],\"card_pacs\":{\"version\":1,\"collections\":[{\"id\":\"p%03d\",\"cards\":[]},{\"id\":\"p%03d\"}]}}",NP_CL_LIBRARIES,NP_CL_LIBRARIES-1);
  for(int i=NP_CL_LIBRARIES;i>=0;i--)make(root,i,1);
  char top[8],next[8],skipped[64];snprintf(top,sizeof top,"p%03d",NP_CL_LIBRARIES);snprintf(next,sizeof next,"p%03d",NP_CL_LIBRARIES-1);
  snprintf(skipped,sizeof skipped,"p%03d (over the limit of %d collections",NP_CL_LIBRARIES-2,NP_CL_LIBRARIES);
  char compact[128];snprintf(compact,sizeof compact,"{\"card_pacs\":{\"collections\":[{\"id\":\"%s\"},{\"id\":\"%s\"}]}}",top,next);
  for(int packaged=0;packaged<=1;packaged++) {
    write_file(inventory,packaged?compact:listed);
    np_cl_discover(root,inventory);
    assert(np_cl.count==NP_CL_LIBRARIES&&strstr(np_cl.notes,skipped));
    assert(np_cl.bundled[0]&&strstr(np_cl.paths[0],next)&&np_cl.bundled[1]&&strstr(np_cl.paths[1],top));
    for(unsigned i=2;i<np_cl.count;i++) {
      char name[16];snprintf(name,sizeof name,"/p%03u/",i-2);
      assert(!np_cl.bundled[i]&&strstr(np_cl.paths[i],name));
    }
    np_card_library *first=np_cl.libraries[0];np_cl_discover(root,inventory);assert(np_cl.count==NP_CL_LIBRARIES&&np_cl.libraries[0]==first);
    close_all();
  }
  /* An unreadable manifest is named; everything else still loads. */
  char bad[4096];snprintf(bad,sizeof bad,"%s/broken",root);mkdir(bad,0700);strcat(bad,"/manifest.xml");write_file(bad,"<library");
  for(int i=8;i<=NP_CL_LIBRARIES;i++){char n[8];snprintf(n,sizeof n,"p%03d",i);remove_one(root,n);}
  np_cl_discover(root,inventory);
  assert(np_cl.count==8&&strstr(np_cl.notes,"broken (manifest.xml can't be read)")&&!strstr(np_cl.notes,"over the limit"));
  close_all();remove_one(root,"broken");
  for(int i=0;i<8;i++){char n[8];snprintf(n,sizeof n,"p%03d",i);remove_one(root,n);}
  /* The card limit: 16 x 512 cards fill it; a 17th collection is named, not loaded. */
  for(int i=0;i<17;i++)make(root,i,i<16?512:1);
  np_cl_discover(root,NULL);assert(np_cl.count==16&&np_cl_card_count()==8192&&strstr(np_cl.notes,"p016 (over the limit"));
  close_all();
  for(int i=0;i<17;i++){char n[8];snprintf(n,sizeof n,"p%03d",i);remove_one(root,n);}
  assert(!unlink(inventory)&&!rmdir(root));
  puts("PASS Windows production discovery with POSIX shims: bundled first, over-limit and unreadable folders named, never emptied; NOT Windows runtime evidence");
}
