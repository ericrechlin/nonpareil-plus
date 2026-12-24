/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "mod1_file.h"
#include <libxml/parser.h>
#include <stdio.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(int argc,char **argv){
 if(argc!=2)return 2;
 mod1_file_header_t header={0};memcpy(header.FileFormat,"MOD1",5);
 memcpy(header.Title,"M\xfc" "cke & <Time>",15);header.Hardware=HARDWARE_TIMER;
 FILE *f=fopen("latin1-time.mod","wb");CHECK(f);CHECK(fwrite(&header,1,sizeof header,f)==sizeof header);CHECK(!fclose(f));
 np_app *a=np_open(argv[1]);CHECK(a);sim_stop(a->sim);
 CHECK(np_module_load(a,"latin1-time.mod"));
 chip_t *clock=sim_find_chip(a->sim,"Phineas clock",0);CHECK(clock);
 int counter=sim_find_register(a->sim,clock,"update_counter");CHECK(counter>=0);
 uint64_t phase=0;CHECK(sim_read_register(a->sim,clock,counter,0,&phase));CHECK(phase==67);
 CHECK(np_state_save(a,"latin1-time.xml"));
 xmlDoc *doc=xmlReadFile("latin1-time.xml",NULL,XML_PARSE_NONET);CHECK(doc);
 bool title=false;
 for(xmlNode *n=xmlDocGetRootElement(doc)->children;n;n=n->next)if(!xmlStrcmp(n->name,BAD_CAST "module")){
  xmlChar *name=xmlGetProp(n,BAD_CAST "name");CHECK(name);
  title=!xmlStrcmp(name,BAD_CAST "M\xc3\xbc" "cke & <Time>");xmlFree(name);
 }
 CHECK(title);xmlFreeDoc(doc);
 np_app *b=np_open(argv[1]);CHECK(b);CHECK(np_state_restore(b,"latin1-time.xml"));
 clock=sim_find_chip(b->sim,"Phineas clock",0);CHECK(clock);
 counter=sim_find_register(b->sim,clock,"update_counter");CHECK(sim_read_register(b->sim,clock,counter,0,&phase));CHECK(phase==67);
 np_close(b);np_close(a);remove("latin1-time.xml");remove("latin1-time.mod");
 puts("Module title and hot-installed timer persistence: PASS");return 0;
}
