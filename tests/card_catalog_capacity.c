/* SPDX-License-Identifier: GPL-2.0-or-later */ /* Production web bridge admission, native parser; synthetic metadata only. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "card_library.h"
#include "card_catalog_limits.h"
#define EMSCRIPTEN_KEEPALIVE
static np_app *app;
#include "card_web_section.inc"
#define NP_STR2(x) #x
#define NP_STR(x) NP_STR2(x)
#define LIMIT_TEXT NP_STR(NP_CARD_CATALOG_COLLECTIONS) " collections"

static void manifest(const char *path, unsigned count) {
  FILE *f=fopen(path,"w");assert(f);
  fputs("<library version='1'><pac id='p' name='Fixture'/>",f);
  for(unsigned i=0;i<count;i++)fprintf(f,"<card kind='hp67-xml'><pac>p</pac><id>C%u</id><title>Metadata fixture</title><file>c%u.xml</file><provenance>No program execution</provenance></card>",i,i);
  fputs("</library>",f);assert(!fclose(f));
}
int main(void) {
  char dir[]="/tmp/np-capacity-XXXXXX",path[256];assert(mkdtemp(dir));
  snprintf(path,sizeof path,"%s/manifest.xml",dir);
  assert(npw_library_limit(0)==512 && npw_library_limit(1)==NP_CARD_CATALOG_COLLECTIONS && npw_library_limit(2)==8192);
  assert(!npw_library_limit(-1) && !npw_library_limit(7));
  manifest(path,513);assert(!npw_library_open(path));assert(strstr(npw_library_error(),"512"));
  manifest(path,512);
  int handles[NP_CARD_CATALOG_COLLECTIONS];
  for(int i=0;i<16;i++){handles[i]=npw_library_open(path);assert(handles[i]>0);assert(npw_library_count(handles[i])==512);}
  assert(web_card_count()==8192);assert(!npw_library_open(path));assert(strstr(npw_library_error(),"8192"));
  manifest(path,1);assert(!npw_library_open(path));assert(web_card_count()==8192);
  np_app fixture={0};kml_t kml={0};kml.model="67";fixture.kml=&kml;app=&fixture;
  assert(!npw_library_capture(path,"Capacity", "", "", "", "", ""));assert(strstr(npw_library_error(),"8192"));
  for(int i=0;i<16;i++){assert(npw_library_count(handles[i])==512);npw_library_close(handles[i]);}
  for(int i=0;i<NP_CARD_CATALOG_COLLECTIONS;i++){handles[i]=npw_library_open(path);assert(handles[i]==i+1);}
  assert(!npw_library_open(path));assert(strstr(npw_library_error(),LIMIT_TEXT));
  assert(!npw_library_capture(path,"Capacity", "", "", "", "", ""));assert(strstr(npw_library_error(),LIMIT_TEXT));
  assert(!npw_library_count(NP_CARD_CATALOG_COLLECTIONS+1) && !npw_library_count(-1));npw_library_close(NP_CARD_CATALOG_COLLECTIONS+1);npw_library_close(-1);
  npw_library_close(handles[31]);assert(npw_library_open(path)==handles[31]);
  for(int i=0;i<NP_CARD_CATALOG_COLLECTIONS;i++){assert(npw_library_count(handles[i])==1);npw_library_close(handles[i]);}
  assert(!web_card_count());assert(!unlink(path));assert(!rmdir(dir));
  puts("PASS native production web handles: 512/513, 8192/+1, " LIMIT_TEXT "/+1, capture pre-admission, slot reuse; metadata only");
}
