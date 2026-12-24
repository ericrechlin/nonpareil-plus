/* SPDX-License-Identifier: GPL-2.0-or-later
 * Games-only ROM input/display/paper acceptance. No simulated memory writes.
 */
#define NP_STANDARD_IDENTITY_NO_MAIN
#include "standard_identity.c"
static unsigned csv(char *s,char **v) {unsigned n=0;for(char *p=strtok(s,",");p;p=strtok(NULL,",")){CHECK(n<64);v[n++]=p;}return n;}
int main(int argc,char **argv) {
 CHECK(argc==6);np_app *a=np_open(argv[1]);CHECK(a);sim_advance(a->sim,100000);if(a->printer_chip)sim_set_switch(a->sim,1,0);
 for(int i=2;i<=3;i++)if(strcmp(argv[i],"-")){unsigned before=a->card_completed;CHECK(np_card_insert(a,argv[i],false,true)&&completed(a,before));}
 if(strstr(argv[4],".examples")){CHECK(examples(a,argv[4],false));CHECK(!a->paper_lines);np_close(a);puts("PASS seeded/deterministic numeric scenario; no MAN paper");return 0;}
 FILE *f=fopen(argv[4],"r");CHECK(f);char line[4096];unsigned sequence=0,checks=0;bool hp67=!strcmp(a->kml->model,"67");
 while(fgets(line,sizeof line,f)) {
  char cmd[32],v[128],final[128],timed[1024],printed[1024],lcd97[1024];int n=sscanf(line,"%31s %127s %127s %1023s %1023s %1023s",cmd,v,final,timed,printed,lcd97);
  if(n<=0||cmd[0]=='#')continue;
  if(!strcmp(cmd,"input")) {
   CHECK(n==2);for(char *p=v;*p;p++){CHECK(strchr("0123456789.e-",*p));if(*p=='e'||*p=='-'){key(a,*p=='e'?(hp67?43:-23):(hp67?42:-22));continue;}int c=*p;np_key(a,c,true);sim_advance(a->sim,2000);np_key(a,c,false);sim_advance(a->sim,20000);}
  }else if(!strcmp(cmd,"store")) {
   CHECK(n==2&&strlen(v)==1&&strchr("ABCDE",*v));key(a,hp67?33:35);key(a,11+*v-'A');
  }else if(!strcmp(cmd,"dsp")) {
   CHECK(n==3&&strlen(v)==1&&*v>='0'&&*v<='9');static const int d67[]={82,72,73,74,62,63,64,52,53,54},d97[]={-61,-52,-53,-54,-42,-43,-44,-32,-33,-34};np_paper_clear(a);key(a,hp67?23:-63);key(a,(hp67?d67:d97)[*v-'0']);char text[128];compact(a,text);CHECK(!strcmp(text,final)&&!a->paper_lines);checks++;
  }else if(!strcmp(cmd,"observe")) {
   CHECK(n==5||n==6);char *wanted[64],*paper_values[64],*lcd_values[64];unsigned lc=n==6?csv(lcd97,lcd_values):0,ls=0;unsigned count=!strcmp(timed,"-")?0:csv(timed,wanted),pc=!strcmp(printed,"-")?0:csv(printed,paper_values),seen=0;
   int code;if(!strcmp(v,"RS"))code=hp67?84:51;
   else {CHECK(strlen(v)==1&&strchr("ABCDEabcde",*v));char c=*v;if(c>='a'){key(a,hp67?31:16);c-=32;}code=11+c-'A';}
   np_paper_clear(a);char path[4096];CHECK(snprintf(path,sizeof path,"%s-%u",argv[5],sequence++)<(int)sizeof path);char history[4096];CHECK(snprintf(history,sizeof history,"%s.txt",path)<(int)sizeof history);FILE *h=fopen(history,"w");CHECK(h);
   sim_key(a->sim,code,true);sim_advance(a->sim,2000);sim_key(a->sim,code,false);char text[128],previous[128]="";
   for(unsigned i=0;i<50000;i++){sim_advance(a->sim,1000);compact(a,text);if(strcmp(text,previous)){fprintf(h,"%u [%s]\n",i*1000,text);if(seen<count&&!strcmp(text,wanted[seen]))seen++;if(ls<lc&&!strcmp(text,!strcmp(lcd_values[ls],"_")?"":lcd_values[ls]))ls++;strcpy(previous,text);}}
   fclose(h);fprintf(stderr,"HP%s %s final expected[%s] actual[%s], timed %u/%u\n",a->kml->model,v,final,text,seen,count);CHECK(strcmp(final,"-")?!strcmp(text,final):(count||pc));if(hp67||!pc)CHECK(seen==count);if(!hp67&&lc){fprintf(stderr,"HP97 additional LCD sequence %u/%u\n",ls,lc);CHECK(ls==lc);}
   /* SPACE feeds may be blank; paper() still rejects every unexpected inked row. */
   if(pc||a->paper_lines)paper(a,path,(const char**)paper_values,pc);checks++;
  }else CHECK(false);
 }
 CHECK(!ferror(f)&&checks);fclose(f);np_close(a);puts("PASS Games published final + model-specific timed/paper contracts");return 0;
}
