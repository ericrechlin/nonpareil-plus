/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "calcdef.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif
static int checks;
#define CHECK(x) do { checks++; if(!(x)) { fprintf(stderr,"line %d: %s (%s)\n",__LINE__,#x,calcdef_last_error());exit(1); } } while(0)
static const char *prefix="<calcdef version='1.0' arch='Nut' platform='Voyager' model='test'>";
static const char *clockchip="<chip type='nut_cpu'><inst_clock freq='215000'/></chip>";
static void file(const char *path,const char *text) {FILE *f=fopen(path,"wb");CHECK(f);CHECK(fwrite(text,1,strlen(text),f)==strlen(text));CHECK(!fclose(f));}
static void reject(const char *path,const char *text) {
 file(path,text);sim_t *s=sim_init((char *)path,NULL,NULL);CHECK(!s);CHECK(*calcdef_last_error());
}
int main(int argc,char **argv) {
 if(argc!=2)return 2;
 np_app *live=np_open(argv[1]);CHECK(live);
 char path[128],text[4096];snprintf(path,sizeof path,"ncd-errors-%ld.ncd",(long)getpid());
 const char *bad[]={
 "<memory addr_space='inst' base_addr='0' size='1'/>",
 "<loc addr='0' data='1'/>","<key user_keycode='1' hw_keycode='1'/>",
 "<chip type='nut_cpu'><memory addr_space='inst' base_addr='0' size='4294967295'/></chip>",
 "<chip type='nut_cpu'><memory addr_space='inst' base_addr='65535' size='2'/></chip>",
 "<chip type='nut_cpu'><memory addr_space='inst' base_addr='0' size='2' banks='z'/></chip>",
 "<chip type='nut_cpu'><memory addr_space='inst' base_addr='0' size='2' banks='f'/></chip>",
 "<chip type='nut_cpu'><memory base_addr='0' size='2'/></chip>",
 "<chip type='nut_cpu'><memory addr_space='inst' base_addr='0'/></chip>",
 "<chip type='nut_cpu'><memory addr_space='inst' base_addr='0' size='2'><loc addr='2' data='1'/></memory></chip>",
 "<chip type='nut_cpu'><memory addr_space='inst' base_addr='0' size='2'><loc data='1'/></memory></chip>",
 "<chip type='nut_cpu'><memory addr_space='inst' base_addr='0' size='2'><loc addr='0' data='1024'/></memory></chip>",
 "<keyboard><key hw_keycode='1'/></keyboard>",
 "<keyboard><key user_keycode='1'/></keyboard>",
 "<keyboard><key user_keycode='99999999999999999' hw_keycode='1'/></keyboard>",
 "<keyboard><key user_keycode='1' hw_keycode='1' ret_line='bogus'/></keyboard>",
 "<keyboard/><keyboard/>","<keyboard><switch/></keyboard>",
 "<keyboard><switch number='1'><switch_pos/></switch></keyboard>",
 "<keyboard><switch number='1'><switch_pos position='0'><flag number='bogus' value='1'/></switch_pos></switch></keyboard>",
 "<chip type='nut_cpu'><chargen type='segment' count='1'><char id='0'>?</char></chargen></chip>",
 "<chip type='nut_cpu'><chargen type='bitmap' count='2'><char id='0'>*</char></chargen></chip>",
 "<chip type='nut_cpu'><chargen type='segment' count='1'><char id='256'>a</char></chargen></chip>",
 "<chip type='nut_cpu'><chargen type='segment' count='1'><char id=''>a</char></chargen></chip>",
 "<chip type='nut_cpu'><chargen type='bitmap' count='65'/></chip>",
 "<chip type='nut_cpu'><lcd digits='1' segments='1'><segment segment='a' reg='9' bit='1'/></lcd></chip>",
 "<chip type='nut_cpu'><lcd digits='1' segments='1'><digit digit='1'/></lcd></chip>",
 "<chip type='nut_cpu'><lcd digits='1' segments='1'/><lcd digits='1' segments='1'/></chip>",
 "<chip type='nut_cpu'><lcd digits='1' segments='1'><digit digit='0'><segment segment='a' reg='9' bit='56'/></digit></lcd></chip>",
 "<chip type='voyager_r2d2' index='2147483647'/>","<chip type='woodstock_act'/>",
 "<chip type='nut_cpu'><inst_clock freq='nan'/></chip>",
 "<chip type='nut_cpu'><inst_clock freq='inf'/></chip>",
 "<chip type='nut_cpu'><inst_clock freq='0'/></chip>",
 "<chip type='nut_cpu'><inst_clock freq=''/></chip>",
 "<chip type='nut_cpu'><memory addr_space='data' base_addr='1024' size='1'/></chip>",
 "<chip type='nut_hepax' index='0'/>",
 "<chip type='voyager_r2d2' index='0'/><chip type='coconut_lcd' index='0' id='coconut_lcd_0'><chargen type='segment' count='1'><char id='0'>a</char></chargen></chip>",
 "<unknown/>","<calcdef arch='Nut' platform='Voyager' model='nested'/>"
 };
 for(unsigned i=0;i<sizeof bad/sizeof *bad;i++) {
  snprintf(text,sizeof text,"%s%s%s</calcdef>",prefix,clockchip,bad[i]);reject(path,text);
  /* A separate running calculator remains usable after each rejected load. */
  np_tick(live,0.001);CHECK(live->sim);
 }
 reject(path,"<calcdef arch='Cricket' platform='Cricket' model='01'><chip type='cricket_rom'><inst_clock freq='153600'/><memory addr_space='data' base_addr='0' size='1'/></chip></calcdef>");
 reject(path,"<calcdef arch='Cricket' platform='Cricket' model='01'><chip type='spice_act'><inst_clock freq='153600'/></chip></calcdef>");
 reject(path,"<calcdef>");reject(path,"<calcdef/>");
 reject(path,"<!DOCTYPE calcdef [<!ENTITY x SYSTEM 'file:///etc/passwd'>]><calcdef>&x;</calcdef>");
 reject(path,"<calcdef arch='Nut' platform='Coconut' model='bad'><chip type='nut_cpu'><inst_clock freq='215000'/></chip><chip type='voyager_r2d2' index='0'/></calcdef>");
 reject(path,"<calcdef arch='Woodstock' platform='Voyager' model='bad'><chip type='woodstock_act'><inst_clock freq='215000'/></chip></calcdef>");
 reject(path,"<calcdef arch='Classic' platform='Classic' model='bad'><chip type='classic_ctc'><inst_clock freq='215000'/><memory addr_space='data' base_addr='0' size='1000'/></chip></calcdef>");
 /* No loc elements: valid ROM storage must still be initialized, not NULL. */
 snprintf(text,sizeof text,"%s%s<chip type='nut_rom'><memory addr_space='inst' base_addr='0' size='16'/></chip></calcdef>",prefix,clockchip);
 file(path,text);sim_t *valid=sim_init(path,NULL,NULL);CHECK(valid);CHECK(!*calcdef_last_error());sim_quit(valid);
 /* An oversized file is rejected before XML allocation. */
 FILE *f=fopen(path,"wb");CHECK(f);CHECK(!fseek(f,8*1024*1024,SEEK_SET));CHECK(fputc('x',f)!=EOF);CHECK(!fclose(f));CHECK(!sim_init(path,NULL,NULL));CHECK(*calcdef_last_error());
 /* Per-definition allocation limits apply even to a short XML file. */
 f=fopen(path,"wb");CHECK(f);fputs(prefix,f);fputs(clockchip,f);
 for(int i=0;i<17;i++)fputs("<chip type='nut_rom'><memory addr_space='inst' base_addr='0' size='65536'/></chip>",f);
 fputs("</calcdef>",f);CHECK(!fclose(f));CHECK(!sim_init(path,NULL,NULL));CHECK(*calcdef_last_error());
 f=fopen(path,"wb");CHECK(f);fputs(prefix,f);fputs(clockchip,f);
 for(int i=0;i<257;i++)fputs("<chip type='nut_rom'/>",f);
 fputs("</calcdef>",f);CHECK(!fclose(f));CHECK(!sim_init(path,NULL,NULL));CHECK(*calcdef_last_error());
 f=fopen(path,"wb");CHECK(f);fputs("<calcdef arch='Nut' platform='Voyager' model='test'",f);
 for(int i=0;i<33;i++)fprintf(f," extra%d='0'",i);
 fputs("></calcdef>",f);CHECK(!fclose(f));CHECK(!sim_init(path,NULL,NULL));CHECK(strstr(calcdef_last_error(),"attributes"));
 CHECK(!sim_init(NULL,NULL,NULL));CHECK(*calcdef_last_error());
 /* A later KML/open failure must not reuse the previous NCD diagnostic. */
 CHECK(!np_open(NULL));CHECK(*np_open_error());CHECK(!strstr(np_open_error(),"missing NCD filename"));
 remove(path);np_close(live);
 /* A fresh normal load succeeds after all parser failures. */
 live=np_open(argv[1]);CHECK(live);CHECK(!*np_open_error());np_tick(live,0.1);np_close(live);
 printf("PASS NCD recoverable errors and retained live calculator: %d checks\n",checks);return 0;
}
