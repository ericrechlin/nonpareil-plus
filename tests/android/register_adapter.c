/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Host tests exercise the Android adapter against real models and setters. */
#include "app.h"
#include "state_io.h"
#define NP_ANDROID_REGISTERS_HOST_TEST
#include "android_registers.h"
#include "mod1_file.h"
#include <assert.h>

static char model_root[4096];
static np_app *open_model(const char *model) {
 char path[4600];snprintf(path,sizeof path,"%s/%s/%s.kml",model_root,model,model);
 np_app *a=np_open(path);assert(a);sim_advance(a->sim,100000);return a;
}
static int find(np_ar_session *s,const char *name,bool exact) {
 for(size_t i=0;i<s->rows.count;i++)if(exact?!strcmp(s->rows.rows[i].label,name):strstr(s->rows.rows[i].label,name)!=NULL)return (int)i;
 return -1;
}
static uint64_t hash(np_ar_session *s) {
 uint64_t h=14695981039346656037ULL;
 for(size_t i=0;i<s->rows.count;i++){uint64_t value;if(np_rr_read(s->app,&s->rows.rows[i],&value))h=np_rr_hash(h,value);}
 return h;
}
static void close_model(np_app *a){np_ar_close(a);np_close(a);}
static void representative(const char *name) {
 np_app *a=open_model(name);np_ar_session *s=np_ar_sync(a);assert(s&&s->rows.count);
 char token[17];np_ar_token(s,token);bool running=sim_running(a->sim);
 int target=find(s,": a[0]",false);if(target<0)target=find(s,": a[",false);
 if(!strcmp(name,"01"))target=find(s,": frozen_start_us[0]",false);
 assert(target>=0);uint64_t old;assert(np_rr_read(a,&s->rows.rows[target],&old));
 const char *value=!strcmp(name,"01")?"0020000000000001":"123";
 assert(!np_ar_apply(a,token,&target,&value,1));assert(sim_running(a->sim)==running);
 uint64_t actual;assert(np_rr_read(a,&s->rows.rows[target],&actual));assert(actual==strtoull(value,NULL,16));
 sim_stop(a->sim);value="0";assert(!np_ar_apply(a,token,&target,&value,1));assert(!sim_running(a->sim));
 const char *invalid[]={"","-1","+1"," 1","1 ","0x","xyz","10000000000000000"};
 for(size_t i=0;i<sizeof invalid/sizeof *invalid;i++){uint64_t before=hash(s);assert(np_ar_apply(a,token,&target,&invalid[i],1));assert(before==hash(s)&&!sim_running(a->sim));}
 int invalid_row=-1;value="1";assert(np_ar_apply(a,token,&invalid_row,&value,1));
 int display=find(s,"read-only",false);if(display<0)display=find(s,"Display (algebraic",false);
 if(display>=0){uint64_t before=hash(s);assert(np_ar_apply(a,token,&display,&value,1));assert(before==hash(s));}
 bool algebraic=!strcmp(name,"01")||!strcmp(name,"10");
 if(algebraic)assert(find(s,"T",true)<0);
 else {assert(!strcmp(s->rows.rows[0].label,"T"));assert(!strcmp(s->rows.rows[1].label,"Z"));assert(!strcmp(s->rows.rows[2].label,"Y"));}
 assert(find(s,"(return)",false)>=0);
 int duplicate[]={target,target};const char *duplicate_values[]={"1","2"};uint64_t before=hash(s);
 assert(np_ar_apply(a,token,duplicate,duplicate_values,2));assert(before==hash(s));
 np_ar_invalidate(a);assert(np_ar_apply(a,token,&target,&value,1));s=np_ar_sync(a);assert(s);assert(before==hash(s));
 char replacement[17];np_ar_token(s,replacement);assert(strcmp(token,replacement));
 close_model(a);a=open_model(name);s=np_ar_sync(a);assert(s);assert(np_ar_apply(a,replacement,&target,&value,1));close_model(a);
 printf("PASS %s: exact words, no auto-pause, malformed/read-only/stale/duplicate rejection, logical/hardware rows\n",name);
}
static void pick(const char *name) {
 np_app *a=open_model(name);sim_stop(a->sim);np_ar_session *s=np_ar_sync(a);char token[17];np_ar_token(s,token);
 int t=find(s,"T",true);assert(t>=0);
 const char *fields[]={": key_head[0]",": key_count[0]",": print_buffer[0]",": cr_timer[0]",": home_timer[0]"};
 const char *invalid[]={"7","8","40","41B","835"};
 for(int k=0;k<5;k++){
  int ids[]={t,find(s,fields[k],false)};assert(ids[1]>=0);const char *values[]={"123",invalid[k]};uint64_t before=hash(s);
  assert(np_ar_apply(a,token,ids,values,2));assert(before==hash(s)&&!sim_running(a->sim));
 }
 close_model(a);printf("PASS %s: invalid PICK batch never writes preceding T\n",name);
}
static void hepax(void) {
 const char *path="android-register-hepax.mod";FILE *f=fopen(path,"wb");assert(f);
 mod1_file_header_t header={0};memcpy(header.FileFormat,"MOD1",5);strcpy(header.Title,"Android register test");header.Hardware=HARDWARE_HEPAX;header.NumPages=4;assert(fwrite(&header,1,sizeof header,f)==sizeof header);
 for(int i=0;i<4;i++){mod1_file_page_t page={0};page.PageGroup=1;page.Page=POSITION_EVEN;page.Bank=i+1;page.BankGroup=1;page.Image[0]=i+1;assert(fwrite(&page,1,sizeof page,f)==sizeof page);}assert(!fclose(f));
 np_app *a=open_model("41cv");np_ar_session *s=np_ar_sync(a);char oldtoken[17];np_ar_token(s,oldtoken);
 assert(np_module_load(a,path));sim_stop(a->sim);s=np_ar_sync(a);char token[17];np_ar_token(s,token);assert(strcmp(oldtoken,token));
 int relocation=find(s,"HEPAX: rom_page[0]",false),t=find(s,"T",true);assert(relocation>=0&&t>=0);
 uint64_t home;assert(np_rr_read(a,&s->rows.rows[relocation],&home));char hex[17];snprintf(hex,sizeof hex,"%llX",(unsigned long long)(home==7?6:7));
 int ids[]={t,relocation};const char *values[]={"123",hex};uint64_t before=hash(s);
 assert(np_ar_apply(a,token,ids,values,2));assert(before==hash(s));
 const char *one=hex;assert(!np_ar_apply(a,token,&relocation,&one,1));assert(!sim_running(a->sim));
 assert(np_ar_apply(a,token,&t,&one,1));s=np_ar_sync(a);assert(np_rr_read(a,&s->rows.rows[relocation],&home));assert(home==strtoull(hex,NULL,16));
 close_model(a);remove(path);puts("PASS HEPAX: topology detection, mixed batch unchanged, separate relocation invalidates old identities");
}
int main(int argc,char **argv) {
 assert(argc==2);snprintf(model_root,sizeof model_root,"%s",argv[1]);
 const char *models[]={"41cv","15c","35","25","31e","01","10"};
 for(size_t i=0;i<sizeof models/sizeof *models;i++)representative(models[i]);
 pick("97");pick("19c");hepax();
 np_app *a=open_model("35");assert(np_ar_sync(a));np_ar_next_generation=UINT64_MAX;np_ar_invalidate(a);
 assert(!np_ar_sync(a));close_model(a);assert(!np_ar_sessions);puts("PASS generation exhaustion disables identities without reuse");return 0;
}
