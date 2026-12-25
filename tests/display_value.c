/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "display_value.h"
#include "memory_edit.h"
#include "platform.h"
#include "display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int failures;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line%d: %s\n",__LINE__,#x);++failures;}}while(0)
static void number(const char *text,char radix,bool display,const char *want){
 char out[128];bool ok=np_value_number(text,radix,display,out,sizeof out);
 if(!ok||strcmp(out,want)){fprintf(stderr,"number %s => %s wanted %s\n",text,out,want);++failures;}
}
static void key(np_app *a,int k){sim_key(a->sim,k,true);sim_advance(a->sim,4000);sim_key(a->sim,k,false);sim_advance(a->sim,20000);}
static void replay(np_app *a,np_paste_keys *p){for(size_t i=0;i<p->count;++i)key(a,p->keys[i]);}
static void visible(np_app *a,const char *want){char out[128];np_value_kind kind=np_display_value(a,out,sizeof out);printf("display [%s] value [%s] kind%d\n",np_display_text(a),out,kind);CHECK(!strcmp(out,want));}
static void parser(void){
 number(" 1,114_      ",'.',true,"1114");number(" 1,114     12",'.',true,"1.114E15");
 number("-1.234,50",',',false,"-1234.50");number("+.25e-3",'.',false,"2.5E-4");number("001.20E+2",'.',false,"1.2E2");number(" 1.234567 12",'.',true,"1.234567E12");
 const char *bad[]={"1,23","1 2","1\n2","1E","1e+","1.2.3","1__","NaN","Inf","0x12","","_","1,234,56","1,234.5,6"};
 for(size_t i=0;i<sizeof bad/sizeof *bad;++i){char out[128]="unchanged";CHECK(!np_value_number(bad[i],'.',false,out,sizeof out));CHECK(!out[0]);}
 char long_input[129];memset(long_input,'9',128);long_input[128]=0;
 char long_output[128];CHECK(!np_value_number(long_input,'.',false,long_output,sizeof long_output));
 unsigned rng=7;
 for(unsigned sample=0;sample<10000;++sample){
  char input[128],output[130];memset(output,0xa5,sizeof output);
  unsigned n=sample%128;for(unsigned i=0;i<n;++i){rng=rng*1664525u+1013904223u;input[i]="0123., Ee+-_\t\nXYZ"[rng%18];}input[n]=0;
  (void)np_value_number(input,sample&1?',':'.',sample&2,output+1,128);
  CHECK((unsigned char)output[0]==0xa5&&(unsigned char)output[129]==0xa5);
 }
 char guard[4]={'a','b','c','d'};CHECK(!np_value_number("1234",'.',false,guard,3));CHECK(guard[0]==0&&guard[3]=='d');
}
int main(int argc,char **argv){
 if(argc==1)parser();
 if(argc==3||argc==4){
  np_app *a=np_open_for_keyboard(argv[1]);CHECK(a);if(!a)return 1;sim_advance(a->sim,1000000);
  if(calcdef_get_platform(sim_get_calcdef(a->sim))==PLATFORM_VOYAGER)key(a,41);
  np_key(a,'0',true);sim_advance(a->sim,4000);np_key(a,'0',false);sim_advance(a->sim,20000);
  char result[128];
  CHECK(np_display_value(a,result,sizeof result)!=NP_VALUE_ERROR);
  if(!strcmp(argv[2],"--locale")){
    np_paste_keys plan;char error[128];
    CHECK(np_paste_plan(a,"1234.56",&plan,error,sizeof error));replay(a,&plan);
    CHECK(strstr(np_display_text(a),"1,234.56"));visible(a,"1234.56");
    CHECK(np_paste_plan(a,"2,345.67",&plan,error,sizeof error));
    CHECK(!np_paste_plan(a,"2.345,67",&plan,error,sizeof error));CHECK(!plan.count);
    key(a,35);CHECK(np_paste_plan(a,"-1,234.56",&plan,error,sizeof error));replay(a,&plan);visible(a,"-1234.56");
    /* Actual ROM power-on decimal key chord; no RAM/register injection.
       ON must wake the single-key Voyager scanner before decimal is held. */
    key(a,41);sim_key(a->sim,41,true);sim_advance(a->sim,64);
    sim_key(a->sim,48,true);sim_advance(a->sim,100000);
    sim_key(a->sim,48,false);sim_key(a->sim,41,false);sim_advance(a->sim,100000);
    CHECK(strstr(np_display_text(a),"1.234,56"));visible(a,"-1234.56");
    CHECK(np_paste_plan(a,"2.345,67",&plan,error,sizeof error));
    CHECK(!np_paste_plan(a,"2,345.67",&plan,error,sizeof error));CHECK(!plan.count);
    key(a,35);CHECK(np_paste_plan(a,"-2.345,67",&plan,error,sizeof error));replay(a,&plan);visible(a,"-2345.67");
    /* Actual FIX 0 retains an explicit radix even for grouped integers. */
    key(a,42);key(a,47);key(a,35);CHECK(np_paste_plan(a,"1234",&plan,error,sizeof error));replay(a,&plan);
    visible(a,"1234");CHECK(np_paste_plan(a,"1,25",&plan,error,sizeof error));
    /* Synthetic missing-radix control: a lone period could be grouping or
       radix; do not guess. The actual 12C screen above is unambiguous. */
    segment_bitmap_t grouped[15];memcpy(grouped,a->display,sizeof grouped);
    for(unsigned i=0;i<15;++i)if((a->display[i]&0x180)==0x180)a->display[i]&=~(segment_bitmap_t)0x180;
    char ambiguous[128];CHECK(np_display_value(a,ambiguous,sizeof ambiguous)==NP_VALUE_TEXT);
    CHECK(!np_paste_plan(a,"1,25",&plan,error,sizeof error));CHECK(!plan.count);
    memcpy(a->display,grouped,sizeof grouped);
    /* Invalid numeric screen text must not be used as a locale hint. */
    segment_bitmap_t screen[15];memcpy(screen,a->display,sizeof screen);
    memset(a->display,0,sizeof a->display);a->display[0]=0x79;a->display[1]=0x50|0x80; /* Er. */
    CHECK(!np_paste_plan(a,"1.25",&plan,error,sizeof error));CHECK(!plan.count);
    memcpy(a->display,screen,sizeof screen);
    np_close(a);printf("locale failures %d\n",failures);return failures?1:0;
  }
  if(!strcmp(argv[2],"--display-smoke")){np_close(a);return failures?1:0;}
  np_paste_keys plan;char error[128];bool ok=np_paste_plan(a,argv[2],&plan,error,sizeof error);
  if(!ok){fprintf(stderr,"PLAN: %s\n",error);np_close(a);return 2;}
  replay(a,&plan);char out[128];np_value_kind kind=np_display_value(a,out,sizeof out);
  printf("%s: [%s] => [%s]\n",a->kml->model,np_display_text(a),out);
  CHECK(kind==NP_VALUE_NUMBER);CHECK(strtod(out,NULL)==strtod(argc==4?argv[3]:argv[2],NULL));np_close(a);return failures?1:0;
 }
 if(argc==2){
  np_app *a=np_open_for_keyboard(argv[1]);CHECK(a);if(!a)return 1;
  sim_advance(a->sim,1000000);key(a,44); /* HP41 MEMORY LOST acknowledgement */
  np_paste_keys plan;char error[128];
  CHECK(np_paste_plan(a,"1114",&plan,error,sizeof error));replay(a,&plan);visible(a,"1114");
  key(a,43);key(a,72);key(a,73);visible(a,"1.114E15");
  key(a,41);key(a,44);
  CHECK(np_paste_plan(a,"-1.25E-3\r\n2",&plan,error,sizeof error));CHECK(plan.values==2);replay(a,&plan);visible(a,"2");
  size_t saved=plan.count;CHECK(saved);CHECK(!np_paste_plan(a,"123\n1,23",&plan,error,sizeof error));CHECK(!plan.count);
  sim_stop(a->sim);CHECK(!np_paste_plan(a,"1",&plan,error,sizeof error));CHECK(!sim_running(a->sim));sim_start(a->sim);
  key(a,4);CHECK(np_paste_plan(a,"ABC 12?",&plan,error,sizeof error));CHECK(plan.alpha);replay(a,&plan);visible(a,"ABC 12?");
  CHECK(!np_paste_plan(a,"a\nb",&plan,error,sizeof error));CHECK(!plan.count);
  char old_alpha[25];CHECK(np_mem_alpha_read(a,old_alpha)==NP_MEM_OK);
  CHECK(np_mem_alpha_write(a,"A_")==NP_MEM_OK);
  segment_bitmap_t saved_display[15];memcpy(saved_display,a->display,sizeof saved_display);
  const segment_bitmap_t *gen=calcdef_get_char_gen(sim_get_calcdef(a->sim),"coconut_lcd_0");
  for(unsigned i=0;i<15;++i)a->display[i]=gen[32];
  a->display[0]=gen[1];a->display[1]=gen[31];visible(a,"A_"); /* stored underscore, no cursor */
  a->display[2]=gen[31];visible(a,"A_"); /* stored underscore plus actual cursor */
  /* Synthetic LCD/ALPHA fixtures: underscore-only cases cannot be reached
     through the limited normal host ALPHA key map, so label them explicitly. */
  CHECK(np_mem_alpha_write(a,"_")==NP_MEM_OK);
  for(unsigned i=0;i<15;++i)a->display[i]=gen[32];
  a->display[0]=gen[31];visible(a,"_"); /* literal alone, no cursor */
  a->display[1]=gen[31];visible(a,"_"); /* literal plus cursor */
  CHECK(np_mem_alpha_write(a,"")==NP_MEM_OK);a->display[1]=gen[32];
  char empty_alpha[128];CHECK(np_display_value(a,empty_alpha,sizeof empty_alpha)==NP_VALUE_EMPTY);
  CHECK(!empty_alpha[0]); /* empty ALPHA's cursor alone */
  CHECK(np_mem_alpha_write(a,old_alpha)==NP_MEM_OK);memcpy(a->display,saved_display,sizeof saved_display);
  CHECK(np_paste_plan(a,"12345678901",&plan,error,sizeof error)); /* ALPHA digits are characters */
  key(a,4);key(a,41);key(a,44);CHECK(np_mem_flag_write(a,28,false)==NP_MEM_OK);
  CHECK(np_paste_plan(a,"1,25",&plan,error,sizeof error));replay(a,&plan);visible(a,"1.25");
  CHECK(!np_paste_plan(a,"12345678901",&plan,error,sizeof error));CHECK(!plan.count);
  CHECK(!np_paste_plan(a,"1E100",&plan,error,sizeof error));CHECK(!plan.count);
  CHECK(!np_paste_plan(a,"1\n\n2",&plan,error,sizeof error));CHECK(!plan.count);
  key(a,41);
  CHECK(np_paste_plan(a,"1\n2\n",&plan,error,sizeof error));CHECK(plan.values==2&&plan.count==3);
  np_close(a);
 }
 printf("%d failures\n",failures);return failures?1:0;
}
