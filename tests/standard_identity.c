/* SPDX-License-Identifier: GPL-2.0-or-later
 * Standard-manual identity acceptance. Reuses the existing ROM key/card
 * harness unchanged; adds bounded display sampling and real paper inspection.
 * No program/card/register writes except stock-ROM keys and card transactions.
 */
#define main existing_stamp_main
#include "../tools/stamp_card.c"
#undef main
#define CHECK(x) do {if(!(x)){fprintf(stderr,"standard:%d: %s\n",__LINE__,#x);exit(1);}} while(0)
static void compact(np_app *a,char out[128]) {unsigned n=0;for(const char *p=np_display_text(a);*p&&n<127;p++)if(!isspace((unsigned char)*p)&&*p!=',')out[n++]=*p;out[n]=0;}
static void set67(np_app *a) {
 key(a,35);key(a,51);key(a,82); /* SF0 */
 key(a,35);key(a,51);key(a,74); /* SF3 */
 key(a,35);key(a,61);key(a,72); /* CF1 */
 key(a,35);key(a,61);key(a,73); /* CF2 */
 key(a,35);key(a,42); /* RAD */
 key(a,31);key(a,23);key(a,23);key(a,72); /* FIX, DSP1 */
}
static void keys67(np_app *a,const char *path) {
 set67(a);sim_set_switch(a->sim,1,0);sim_advance(a->sim,10000);
 FILE *f=fopen(path,"r");CHECK(f);char line[256];unsigned step=0;
 while(fgets(line,sizeof line,f)) {char *p=line,*end;while(isspace(*p))p++;if(!*p||*p=='#')continue;
  unsigned number=strtoul(p,&end,10);CHECK(number==++step&&*end==':');p=end+1;
  while(*p){while(isspace(*p))p++;if(!*p||*p=='#')break;long code=strtol(p,&end,10);CHECK(end!=p&&physical_key(a,code));p=end;}
 }
 CHECK(!ferror(f)&&step==224);fclose(f);sim_set_switch(a->sim,1,1);sim_advance(a->sim,10000);
 fprintf(stderr,"PASS HP67 manual224 slots keyed through real ROM\n");
}
static void paper(np_app *a,const char *prefix,const char **expected,unsigned count) {
 if(!a->printer_chip){CHECK(a->paper_lines==0);return;}
 const segment_bitmap_t *font=calcdef_get_char_gen(sim_get_calcdef(a->sim),"pick");CHECK(font);
 const char map[]="0123456789.-+* ";
 unsigned checked=0;
 for(unsigned row=0;row<a->paper_lines;row++) {
  char text[25];
  for(unsigned col=0;col<24;col++) {text[col]='?';
   for(unsigned ch=0;ch<63;ch++) {if(ch<48&&ch!=7&&ch!=16&&ch!=37&&ch!=36)continue;segment_bitmap_t bits=font[ch];uint8_t glyph[7]={0};
    for(int i=0;i<5;i++){glyph[6-i]=((bits<<6)&0x40)+(bits&0x20)+((bits>>6)&0x10)+((bits>>12)&8)+((bits>>18)&4)+((bits>>24)&2)+((bits>>30)&1);bits>>=1;}
    if(!memcmp(glyph,a->paper+row*NP_PAPER_WIDTH+col*7,7)){text[col]=ch>=48?map[ch-48]:ch==7?'T':ch==16?'Y':ch==37?'Z':'X';break;}
   }
  }text[24]=0;fprintf(stderr,"PAPER %u [%s]\n",row,text);
  char value[25];unsigned n=0;for(unsigned i=0;i<24;i++)if(text[i]!=' ')value[n++]=text[i];value[n]=0;
  if(n){CHECK(checked<count);if(strcmp(value,expected[checked]))fprintf(stderr,"PAPER expected [%s] observed [%s]\n",expected[checked],value);CHECK(!strcmp(value,expected[checked++]));}
 }
 char path[4096];CHECK(strlen(prefix)+11<sizeof path);strcpy(path,prefix);strcat(path,"-paper.pbm");CHECK(np_paper_save(a,path));CHECK(checked==count);
}
static void diagnostic(np_app *a,bool hp67,const char *prefix) {
 const char *first=hp67?"57.0":"-7.777777770-77";
 const char *last=hp67?"-8.888888888-88":"10000000.00";
 if(a->printer_chip)sim_set_switch(a->sim,1,0); /* manual's MAN printer mode */
 np_paper_clear(a);
 bool actual67=!strcmp(a->kml->model,"67");key(a,actual67?35:24);if(actual67)key(a,22); /* RTN */
 sim_key(a->sim,11,true);sim_advance(a->sim,2000);sim_key(a->sim,11,false);
 bool seen=false,final=false,format1=false,format2=false;char text[128],previous[128]="";
 char path[4096];snprintf(path,sizeof path,"%s-displays.txt",prefix);FILE *f=fopen(path,"w");CHECK(f);
 for(unsigned i=0;i<150000;i++) {sim_advance(a->sim,1000);compact(a,text);
  if(strcmp(text,previous)){fprintf(f,"%u %s\n",i*1000,text);strcpy(previous,text);}
  if(!strcmp(text,first))seen=true;
  if(hp67&&!strcmp(text,"-888.9-90"))format1=true;
  if(hp67&&!strcmp(text,"-8.889-88"))format2=true;
  if(seen&&!strcmp(text,last)&&i>2000){sim_advance(a->sim,100000);compact(a,text);if(!strcmp(text,last)){final=true;break;}}
 }
 fclose(f);fprintf(stderr,"HP%s first %s: %s; final %s observed %s: %s\n",a->kml->model,first,seen?"PASS":"FAIL",last,text,final?"PASS":"FAIL");
 CHECK(seen&&final);if(hp67&&!a->printer_chip){CHECK(format1&&format2);fprintf(stderr,"PASS HP67 timed ENG/SCI display checkpoints; no paper output\n");}
 const char *p97[]={"1.+07","10.000+06***","1.0000+07***"};
 const char *p67[]={"-888.9-90***","-8.889-88***","-8.888888888-88***"};
 paper(a,prefix,hp67?p67:p97,3);
}
#ifndef NP_STANDARD_IDENTITY_NO_MAIN
int main(int argc,char **argv) {
 CHECK(argc==6);np_app *a=np_open(argv[2]);CHECK(a);sim_advance(a->sim,100000);
 bool is67=!strcmp(a->kml->model,"67");
 if(!strcmp(argv[1],"--key67")) {
  CHECK(is67);keys67(a,argv[3]);
  key(a,35);key(a,22);sim_set_switch(a->sim,1,0);sim_advance(a->sim,10000);
  char dump[4096];snprintf(dump,sizeof dump,"%s-sst.txt",argv[5]);FILE *df=fopen(dump,"w");CHECK(df);
  for(unsigned i=0;i<224;i++){key(a,25);fprintf(df,"%s\n",np_display_text(a));}fclose(df);
  sim_set_switch(a->sim,1,1);sim_advance(a->sim,10000);
  diagnostic(a,true,argv[5]);
  sim_set_switch(a->sim,1,0);sim_advance(a->sim,10000);
  for(unsigned s=0;s<2;s++){char path[4096];snprintf(path,sizeof path,"%s-%u.xml",argv[4],s+1);CHECK(access(path,F_OK)!=0);
   unsigned before=a->card_completed;CHECK(np_card_insert(a,NULL,true,false)&&completed(a,before));CHECK(a->card&&((crc_card_side_t*)a->card)->dirty&&np_card_save(a,path));fprintf(stderr,"PASS ROM write %s\n",path);}
 } else {
  CHECK(!strcmp(argv[1],"--load")||!strcmp(argv[1],"--triangle")||!strcmp(argv[1],"--vector"));
  for(unsigned s=0;s<2;s++){char path[4096];snprintf(path,sizeof path,"%s-%u.xml",argv[3],s+1);unsigned before=a->card_completed;CHECK(np_card_insert(a,path,false,true)&&completed(a,before));}
  if(!strcmp(argv[1],"--vector")) {
   if(a->printer_chip)sim_set_switch(a->sim,1,0);CHECK(examples(a,argv[4],false));np_paper_clear(a);
   bool seen[4]={0};const char *values[]={"0.00","90.00","216.97","219.64"};char text[128];
   sim_key(a->sim,11,true);sim_advance(a->sim,2000);sim_key(a->sim,11,false);
   for(unsigned i=0;i<50000;i++){sim_advance(a->sim,1000);compact(a,text);for(unsigned j=0;j<4;j++)if(!strcmp(text,values[j]))seen[j]=true;}
   CHECK(!strcmp(text,"219.64"));
   if(is67){for(unsigned j=0;j<4;j++)CHECK(seen[j]);CHECK(!a->paper_lines);fprintf(stderr,"PASS HP67 Vector published T/Z/Y/X timed display review, no paper\n");}
   else {const char *printed[]={"0.00T","90.00Z","216.97Y","219.64X"};paper(a,argv[5],printed,4);fprintf(stderr,"PASS HP97 Vector published T/Z/Y/X MAN paper\n");}
  } else if(!strcmp(argv[1],"--triangle")) {
   if(a->printer_chip)sim_set_switch(a->sim,1,0);np_paper_clear(a);CHECK(examples(a,argv[4],false));
   const char *outputs[]={"2.00***","129.84***","1.00***","33.95***","2.75***","16.21***","0.77***","171.63***","98.20***","297.35***","27.83***","363.91***","53.97***","25256.21***","140.00***","66.98***","25.00***","103.00***","132.24***","10.02***","1610.64***"};
   paper(a,argv[5],outputs,21);
  } else diagnostic(a,!strcmp(argv[4],"67"),argv[5]);
 }
 np_close(a);return 0;
}

#endif
